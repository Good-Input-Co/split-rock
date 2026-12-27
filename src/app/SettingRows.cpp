// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/SettingRows.h"

#include "app/ShuffleSettings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QMap>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace splitrock {

namespace {

const QString Outputs = QStringLiteral("kwinoutputconfig.json");
const QString Applets = QStringLiteral("plasma-org.kde.plasma.desktop-appletsrc");
const QString Shortcuts = QStringLiteral("kglobalshortcutsrc");

// Files whose old values, written again with KDE's own tool and the desktop
// told, take effect at once. The rest open their settings page.
const QStringList Written{QStringLiteral("kwinrc"),        QStringLiteral("kwinrulesrc"),   QStringLiteral("kxkbrc"),
                          QStringLiteral("powerdevilrc"),  QStringLiteral("kscreenlockerrc"), QStringLiteral("plasmanotifyrc"),
                          QStringLiteral("mimeapps.list")};

QString capitalised(QString text)
{
    if (!text.isEmpty())
        text[0] = text.at(0).toUpper();
    return text;
}

// "blurEnabled" as "blur enabled", "TurnOffDisplayIdleTimeoutSec" as "turn
// off display idle timeout sec".
QString keyWords(const QString &key);

// A theme's id as its name: "ShuffleDark" is "Shuffle Dark", and
// "org.kde.breezedark.desktop" is "Breezedark".
QString themeName(const QString &id)
{
    QString name = id;
    if (name.count(QLatin1Char('.')) >= 2) {
        name = name.section(QLatin1Char('.'), -2, -2);
        if (name == QLatin1String("desktop") || name.isEmpty())
            name = id.section(QLatin1Char('.'), -3, -3);
    }
    QString words;
    for (qsizetype i = 0; i < name.size(); ++i) {
        const QChar ch = name.at(i);
        if (ch == QLatin1Char('-') || ch == QLatin1Char('_')) {
            words += QLatin1Char(' ');
            continue;
        }
        if (ch.isUpper() && i > 0 && name.at(i - 1).isLower())
            words += QLatin1Char(' ');
        words += i == 0 ? ch.toUpper() : ch;
    }
    return words.simplified();
}

// "Colors changed from Breeze Dark to Shuffle Dark", "Colors set to Shuffle
// Dark", "Colors back to the default, from Shuffle Dark".
QString changedWords(const QString &what, const SettingsChange &c, const QString &before, const QString &after)
{
    if (!c.wasSet)
        return QStringLiteral("%1 set to %2").arg(what, after);
    if (!c.isSet)
        return QStringLiteral("%1 back to the default, from %2").arg(what, before);
    return QStringLiteral("%1 changed from %2 to %3").arg(what, before, after);
}
QString themeChange(const QString &what, const SettingsChange &c)
{
    return changedWords(what, c, themeName(c.before), themeName(c.after));
}

bool isIcons(const SettingsChange &c)
{
    return c.file == QLatin1String("kdeglobals") && c.group == QLatin1String("Icons") && c.key == QLatin1String("Theme");
}
bool isPointer(const SettingsChange &c)
{
    return c.file == QLatin1String("kcminputrc") && c.group == QLatin1String("Mouse") && c.key == QLatin1String("cursorTheme");
}
bool isPointerSize(const SettingsChange &c)
{
    return c.file == QLatin1String("kcminputrc") && c.group == QLatin1String("Mouse") && c.key == QLatin1String("cursorSize");
}

// An icon or pointer set goes by its folder's name: nothing that could name
// another place, or be read as an option.
bool isSetName(const QString &id)
{
    return !id.isEmpty() && !id.startsWith(QLatin1Char('.')) && !id.startsWith(QLatin1Char('-')) && !id.contains(QLatin1Char('/'));
}

// Where an icon or pointer set is installed, as Plasma looks; empty when it
// isn't here.
QString setFolder(const QString &id, const QString &holds)
{
    if (!isSetName(id))
        return {};
    QStringList roots = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("icons"),
                                                  QStandardPaths::LocateDirectory);
    roots.append(QDir::homePath() + QStringLiteral("/.icons"));
    for (const QString &root : std::as_const(roots)) {
        const QString folder = root + QLatin1Char('/') + id;
        if (QFileInfo::exists(folder + QLatin1Char('/') + holds))
            return folder;
    }
    return {};
}
QString iconsFolder(const QString &id)
{
    return setFolder(id, QStringLiteral("index.theme"));
}
QString pointerFolder(const QString &id)
{
    return setFolder(id, QStringLiteral("cursors"));
}

// The look of Shuffle's that a color scheme belongs to, "dark" or "light".
QString lookOf(const QString &scheme)
{
    return scheme == QLatin1String("ShuffleDark") ? QStringLiteral("dark") : scheme == QLatin1String("ShuffleLight") ? QStringLiteral("light") : QString();
}
// Shuffle's own tool wears a look whole, the panels' style, the icons and the
// wallpaper's light with the colors; Plasma's changes the colors alone. It
// needs the look set up, which this file of its own says.
bool wearsLooks()
{
    const QString state = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation);
    return !QStandardPaths::findExecutable(QStringLiteral("shuffle-setup")).isEmpty()
        && QFileInfo::exists(state + QStringLiteral("/shuffle/appearance/backup.json"));
}

bool isColors(const SettingsChange &c)
{
    return c.file == QLatin1String("kdeglobals") && c.group == QLatin1String("General") && c.key == QLatin1String("ColorScheme");
}

// The name a set gives itself, or its folder's in words. A set may be a
// stranger's: only a plain file of a sensible size is read, and a name of a
// sensible length taken.
QString setName(const QString &folder, const QString &id)
{
    const QFileInfo about(folder + QStringLiteral("/index.theme"));
    QFile file(about.filePath());
    if (!folder.isEmpty() && about.isFile() && about.size() <= 1024 * 1024 && file.open(QIODevice::ReadOnly)) {
        bool own = false;
        for (const QByteArray &line : file.readAll().split('\n')) {
            const QByteArray text = line.trimmed();
            if (text.startsWith('['))
                own = text == "[Icon Theme]";
            else if (own && text.startsWith("Name=") && text.size() > 5) {
                const QString name = QString::fromUtf8(text.mid(5)).simplified().left(60);
                if (name.isEmpty() || name != name.toLower())
                    return name.isEmpty() ? themeName(id) : name;
                // With no capital in it, as "char-white", it is most often
                // the folder's: Char White, as Shuffle's Settings shows it.
                static const QRegularExpression gap(QStringLiteral("[-_ ]+"));
                QStringList words = name.split(gap, Qt::SkipEmptyParts);
                for (QString &word : words)
                    word = capitalised(word);
                return words.isEmpty() ? name : words.join(QLatin1Char(' '));
            }
        }
    }
    return themeName(id);
}

const QRegularExpression &darkOrLight()
{
    static const QRegularExpression twin(QStringLiteral("[-_ ](dark|light)$"), QRegularExpression::CaseInsensitiveOption);
    return twin;
}

// An icon set as the person chose it: a dark and a light half are one pack,
// and the one Shuffle's looks wear is Shuffle's, as its Settings says.
QString iconsName(const QString &id)
{
    if (shuffleSettingsHere() && (id == QLatin1String("Colloid") || id == QLatin1String("Colloid-Dark")))
        return QStringLiteral("Shuffle");
    const QString pack = QString(id).remove(darkOrLight());
    if (const QString folder = iconsFolder(pack); !folder.isEmpty())
        return setName(folder, pack);
    return setName(iconsFolder(id), id);
}

// The sets a change went from and to. The halves of one pack are told apart.
std::pair<QString, QString> setNames(const SettingsChange &c)
{
    if (isPointer(c))
        return {setName(pointerFolder(c.before), c.before), setName(pointerFolder(c.after), c.after)};
    std::pair<QString, QString> names{iconsName(c.before), iconsName(c.after)};
    if (c.wasSet && c.isSet && names.first == names.second) {
        const auto half = [](const QString &id) {
            return id.endsWith(QLatin1String("dark"), Qt::CaseInsensitive) ? QStringLiteral(", dark") : QStringLiteral(", light");
        };
        names.first += half(c.before);
        names.second += half(c.after);
    }
    return names;
}

// A corner or an edge of the screen, by KWin's name for it, "TopRight", and
// by its number, 1; empty for any other.
QString edgeName(const QString &edge)
{
    static const QMap<QString, QString> names{
        {QStringLiteral("Top"), QStringLiteral("Top edge")},             {QStringLiteral("0"), QStringLiteral("Top edge")},
        {QStringLiteral("TopRight"), QStringLiteral("Top right corner")}, {QStringLiteral("1"), QStringLiteral("Top right corner")},
        {QStringLiteral("Right"), QStringLiteral("Right edge")},         {QStringLiteral("2"), QStringLiteral("Right edge")},
        {QStringLiteral("BottomRight"), QStringLiteral("Bottom right corner")},
        {QStringLiteral("3"), QStringLiteral("Bottom right corner")},
        {QStringLiteral("Bottom"), QStringLiteral("Bottom edge")},       {QStringLiteral("4"), QStringLiteral("Bottom edge")},
        {QStringLiteral("BottomLeft"), QStringLiteral("Bottom left corner")},
        {QStringLiteral("5"), QStringLiteral("Bottom left corner")},
        {QStringLiteral("Left"), QStringLiteral("Left edge")},           {QStringLiteral("6"), QStringLiteral("Left edge")},
        {QStringLiteral("TopLeft"), QStringLiteral("Top left corner")},   {QStringLiteral("7"), QStringLiteral("Top left corner")}};
    return names.value(edge);
}
bool isEdge(const SettingsChange &c)
{
    return c.file == QLatin1String("kwinrc") && c.group == QLatin1String("ElectricBorders") && !edgeName(c.key).isEmpty();
}
// What a corner does, in the words of Shuffle's Settings and KDE's.
QString edgeDoes(const SettingsChange &c, const QString &value, bool set)
{
    const QString action = set ? value.toLower() : QStringLiteral("none");
    if (action == QLatin1String("none") || action.isEmpty()) {
        // Shuffle's Table has the top left while KWin has nothing there.
        return c.key == QLatin1String("TopLeft") && shuffleSettingsHere() ? QStringLiteral("Table") : QStringLiteral("Nothing");
    }
    static const QMap<QString, QString> does{{QStringLiteral("nothing"), QStringLiteral("Nothing")},
                                             {QStringLiteral("showdesktop"), QStringLiteral("Show desktop")},
                                             {QStringLiteral("lockscreen"), QStringLiteral("Lock the screen")},
                                             {QStringLiteral("krunner"), QStringLiteral("KRunner")},
                                             {QStringLiteral("activitymanager"), QStringLiteral("Activity manager")},
                                             {QStringLiteral("applicationlauncherview"), QStringLiteral("Application launcher")},
                                             {QStringLiteral("applicationlauncher"), QStringLiteral("Application launcher")}};
    return does.value(action, capitalised(keyWords(value)));
}

// The corners an effect of KWin's opens from, such as Overview. Giving a
// corner something else to do takes it from there in the same moment.
bool isEffectCorner(const SettingsChange &c)
{
    return c.file == QLatin1String("kwinrc") && c.key == QLatin1String("BorderActivate") && c.group.startsWith(QLatin1String("Effect-"));
}
QString effectCorners(const SettingsChange &c, const QString &value, bool set)
{
    // Overview has the top left until its settings say otherwise.
    const QString corners = !set && c.group == QLatin1String("Effect-overview") ? QStringLiteral("7") : value;
    QStringList names;
    for (const QString &corner : corners.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        if (const QString name = edgeName(corner.trimmed()); !name.isEmpty())
            names.append(names.isEmpty() ? name : name.toLower());
    }
    return names.isEmpty() ? QStringLiteral("None") : names.join(QStringLiteral(", "));
}

QString keyWords(const QString &key)
{
    QString words;
    for (qsizetype i = 0; i < key.size(); ++i) {
        const QChar c = key.at(i);
        if (c == QLatin1Char('_') || c == QLatin1Char('-')) {
            words += QLatin1Char(' ');
            continue;
        }
        if (c.isUpper() && i > 0 && key.at(i - 1).isLower())
            words += QLatin1Char(' ');
        words += c.toLower();
    }
    return words.simplified();
}

bool builtIn(const QString &connector)
{
    return connector.startsWith(QLatin1String("eDP")) || connector.startsWith(QLatin1String("LVDS"))
        || connector.startsWith(QLatin1String("DSI"));
}

// KWin keeps every screen it has known; a second one on the same connector
// is named "DP-1 (its EDID)" (settings/SettingsHistory.h).
QString connectorOf(const QString &group)
{
    return group.section(QStringLiteral(" ("), 0, 0);
}

QString screenName(const QString &group)
{
    const QString connector = connectorOf(group);
    return builtIn(connector) ? QStringLiteral("Built-in screen") : QStringLiteral("Screen on %1").arg(connector);
}

QString percent(const QString &scale)
{
    bool ok = false;
    const double value = scale.toDouble(&ok);
    return ok ? QStringLiteral("%1%").arg(qRound(value * 100)) : scale;
}

// "2560x1600@180000" as "2560 × 1600 at 180 Hz".
QString modeWords(const QString &mode)
{
    static const QRegularExpression shape(QStringLiteral(R"(^(\d+)x(\d+)@(\d+)$)"));
    const QRegularExpressionMatch m = shape.match(mode);
    if (!m.hasMatch())
        return mode;
    return QStringLiteral("%1 × %2 at %3 Hz").arg(m.captured(1), m.captured(2)).arg(qRound(m.captured(3).toDouble() / 1000));
}

QString turnWords(const QString &transform)
{
    static const QMap<QString, QString> words{{QStringLiteral("Normal"), QStringLiteral("upright")},
                                              {QStringLiteral("Rotated90"), QStringLiteral("turned left")},
                                              {QStringLiteral("Rotated180"), QStringLiteral("upside down")},
                                              {QStringLiteral("Rotated270"), QStringLiteral("turned right")}};
    return words.value(transform, transform);
}

// A shortcut's field, "Meta+T\tMeta+Shift+T,Meta+T,Tile windows": the keys
// now, the default and the action's name.
struct Shortcut {
    QString keys;
    QString name;
    // The keys it has by default, as its app gives them.
    QString defaults;
};
Shortcut shortcut(const QString &group, const QString &key, const QString &value)
{
    if (group.startsWith(QLatin1String("services][")))
        return {value == QLatin1String("none") ? QString() : value, SettingRows::appName(group.mid(10)), QString()};
    // The name may hold commas; the keys and the default never do, except
    // as the key itself, which KDE writes as "\\,".
    const QStringList parts = value.split(QLatin1Char(','));
    QString keys = parts.value(0);
    if (keys == QLatin1String("none"))
        keys.clear();
    keys.replace(QLatin1Char('\t'), QStringLiteral(" or "));
    QString defaults = parts.value(1);
    if (defaults == QLatin1String("none"))
        defaults.clear();
    defaults.replace(QLatin1Char('\t'), QStringLiteral(" or "));
    // With no name written, the action's own id in words: "MoveZoomDown" is
    // "Move zoom down".
    const QString name = parts.size() >= 3 ? parts.mid(2).join(QLatin1Char(',')).trimmed() : QString();
    return {keys, name.isEmpty() ? capitalised(keyWords(key)) : name, defaults};
}

QString pluginName(const QString &plugin)
{
    static const QMap<QString, QString> names{
        {QStringLiteral("digitalclock"), QStringLiteral("Digital clock")},
        {QStringLiteral("kickoff"), QStringLiteral("Application launcher")},
        {QStringLiteral("kicker"), QStringLiteral("Application menu")},
        {QStringLiteral("icontasks"), QStringLiteral("Task manager")},
        {QStringLiteral("taskmanager"), QStringLiteral("Task manager")},
        {QStringLiteral("systemtray"), QStringLiteral("System tray")},
        {QStringLiteral("showdesktop"), QStringLiteral("Show desktop")},
        {QStringLiteral("panelspacer"), QStringLiteral("Spacer")},
        {QStringLiteral("marginsseparator"), QStringLiteral("Spacer")},
        {QStringLiteral("notes"), QStringLiteral("Sticky note")},
        {QStringLiteral("volume"), QStringLiteral("Audio volume")},
        {QStringLiteral("networkmanagement"), QStringLiteral("Networks")},
        {QStringLiteral("devicenotifier"), QStringLiteral("Disks and devices")},
        {QStringLiteral("panel"), QStringLiteral("panel")},
        {QStringLiteral("folder"), QStringLiteral("Folder view")},
    };
    const QString last = plugin.section(QLatin1Char('.'), -1);
    return names.value(last, capitalised(keyWords(last)));
}

QString fileName(QString path)
{
    if (path.startsWith(QLatin1String("file://")))
        path = path.mid(7);
    return path.section(QLatin1Char('/'), -1);
}

// What a MIME type opens, in words: "web links", "PDFs".
QString openedWords(const QString &type)
{
    static const QMap<QString, QString> words{
        {QStringLiteral("x-scheme-handler/http"), QStringLiteral("web links")},
        {QStringLiteral("x-scheme-handler/https"), QStringLiteral("web links")},
        {QStringLiteral("text/html"), QStringLiteral("web pages")},
        {QStringLiteral("x-scheme-handler/mailto"), QStringLiteral("email links")},
        {QStringLiteral("inode/directory"), QStringLiteral("folders")},
        {QStringLiteral("application/pdf"), QStringLiteral("PDFs")},
        {QStringLiteral("text/plain"), QStringLiteral("text files")},
    };
    if (words.contains(type))
        return words.value(type);
    if (type.startsWith(QLatin1String("image/")))
        return QStringLiteral("pictures (%1)").arg(type.mid(6));
    if (type.startsWith(QLatin1String("video/")))
        return QStringLiteral("videos (%1)").arg(type.mid(6));
    if (type.startsWith(QLatin1String("audio/")))
        return QStringLiteral("music (%1)").arg(type.mid(6));
    return type;
}

QString appsWords(const QString &list)
{
    QStringList names;
    for (const QString &id : list.split(QLatin1Char(';'), Qt::SkipEmptyParts))
        names.append(SettingRows::appName(id));
    return names.isEmpty() ? QStringLiteral("none") : names.join(QStringLiteral(", "));
}

// Seconds as "5 minutes", "1 hour", "never" for 0 or less.
QString duration(const QString &seconds)
{
    bool ok = false;
    const int s = seconds.toInt(&ok);
    if (!ok)
        return seconds;
    if (s <= 0)
        return QStringLiteral("never");
    if (s % 3600 == 0)
        return s == 3600 ? QStringLiteral("1 hour") : QStringLiteral("%1 hours").arg(s / 3600);
    if (s % 60 == 0)
        return s == 60 ? QStringLiteral("1 minute") : QStringLiteral("%1 minutes").arg(s / 60);
    return QStringLiteral("%1 seconds").arg(s);
}

QString onOff(const QString &value)
{
    return value == QLatin1String("true") ? QStringLiteral("on") : value == QLatin1String("false") ? QStringLiteral("off") : value;
}

// A colour as KDE writes it, "61,174,233" or "#3daee9"; empty when it isn't one.
QList<int> rgb(const QString &value)
{
    static const QRegularExpression hex(QStringLiteral("^#([0-9a-fA-F]{2})([0-9a-fA-F]{2})([0-9a-fA-F]{2})$"));
    static const QRegularExpression numbers(QStringLiteral(R"(^(\d{1,3}),(\d{1,3}),(\d{1,3})(,\d{1,3})?$)"));
    const QRegularExpressionMatch h = hex.match(value);
    const QRegularExpressionMatch n = numbers.match(value);
    QList<int> color;
    for (int i = 1; i <= 3 && (h.hasMatch() || n.hasMatch()); ++i)
        color.append(h.hasMatch() ? h.captured(i).toInt(nullptr, 16) : n.captured(i).toInt());
    return std::any_of(color.cbegin(), color.cend(), [](int part) { return part > 255; }) ? QList<int>() : color;
}

// An accent colour as a person would call it, by its hue: "Blue".
QString colorName(const QString &value)
{
    const QList<int> color = rgb(value);
    if (color.isEmpty())
        return value;
    const auto [low, high] = std::minmax_element(color.cbegin(), color.cend());
    const int spread = *high - *low;
    if (spread < 24)
        return *high < 60 ? QStringLiteral("Black") : *low > 215 ? QStringLiteral("White") : QStringLiteral("Gray");
    const double sixth = *high == color.at(0) ? double(color.at(1) - color.at(2)) / spread
                       : *high == color.at(1) ? 2 + double(color.at(2) - color.at(0)) / spread
                                              : 4 + double(color.at(0) - color.at(1)) / spread;
    const double hue = std::fmod(sixth * 60 + 360, 360);
    struct Hue {
        int until;
        QString name;
    };
    static const QList<Hue> hues{{15, QStringLiteral("Red")},     {42, QStringLiteral("Orange")}, {70, QStringLiteral("Yellow")},
                                 {165, QStringLiteral("Green")},  {195, QStringLiteral("Teal")},  {255, QStringLiteral("Blue")},
                                 {290, QStringLiteral("Purple")}, {342, QStringLiteral("Pink")},  {361, QStringLiteral("Red")}};
    return std::find_if(hues.cbegin(), hues.cend(), [hue](const Hue &each) { return hue < each.until; })->name;
}

// The picture file of a wallpaper: itself, or the largest one inside a
// wallpaper folder.
QString pictureOf(QString path)
{
    if (path.startsWith(QLatin1String("file://")))
        path = path.mid(7);
    // A surface draws it, so only a file with something in it is named: a
    // pipe or a device would never come to an end.
    const auto ordinary = [](const QString &file) {
        const QFileInfo info(file);
        return info.isFile() && info.size() > 0 ? file : QString();
    };
    if (!QFileInfo(path).isDir())
        return ordinary(path);
    const QDir images(path + QStringLiteral("/contents/images"));
    static const QRegularExpression size(QStringLiteral(R"(^(\d+)x(\d+)\.)"));
    QString largest;
    int widest = -1;
    for (const QString &name : images.entryList(QDir::Files, QDir::Name)) {
        const int wide = size.match(name).captured(1).toInt();
        if (wide > widest) {
            widest = wide;
            largest = images.filePath(name);
        }
    }
    return ordinary(largest);
}

QString valueOr(const QString &value, bool set)
{
    return !set ? QStringLiteral("not set") : value.isEmpty() ? QStringLiteral("empty") : value;
}

} // namespace

QString SettingRows::quoted(const QString &word)
{
    QString inner = word;
    inner.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + inner + QLatin1Char('\'');
}

namespace
{
// The name an installed app's launcher shows, by its desktop file, or empty.
QString launcherName(const QString &id)
{
    const QString path = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, id);
    QFile file(path);
    if (!path.isEmpty() && file.open(QIODevice::ReadOnly)) {
        for (const QByteArray &line : file.readAll().split('\n')) {
            if (line.startsWith("Name="))
                return QString::fromUtf8(line.mid(5)).trimmed();
        }
    }
    return {};
}
}

QString SettingRows::appName(const QString &desktopId)
{
    QString id = desktopId;
    if (!id.endsWith(QLatin1String(".desktop")))
        id += QStringLiteral(".desktop");
    const QString shown = launcherName(id);
    return shown.isEmpty() ? capitalised(id.chopped(8).section(QLatin1Char('.'), -1)) : shown;
}

QString SettingRows::flatpakName(const QString &id)
{
    if (const QString shown = launcherName(id + QStringLiteral(".desktop")); !shown.isEmpty())
        return shown;
    // The last part names the app, unless it only says what kind of thing it is.
    static const QStringList generic{QStringLiteral("Client"), QStringLiteral("App"), QStringLiteral("app"),
                                     QStringLiteral("Desktop"), QStringLiteral("desktop"), QStringLiteral("Launcher")};
    QString name = id.section(QLatin1Char('.'), -1);
    if (generic.contains(name) && id.count(QLatin1Char('.')) >= 2)
        name = id.section(QLatin1Char('.'), -2, -2);
    return capitalised(name);
}

QString SettingRows::timeWords(const QDateTime &when)
{
    return QLocale::c().toString(when.toLocalTime().time(), QStringLiteral("h:mm ap")).toLower();
}

QString SettingRows::area(const QString &file)
{
    static const QMap<QString, QString> areas{
        {QStringLiteral("kdeglobals"), QStringLiteral("Look, colors and fonts")},
        {QStringLiteral("kwinrc"), QStringLiteral("Windows and effects")},
        {QStringLiteral("kwinrulesrc"), QStringLiteral("Window rules")},
        {Applets, QStringLiteral("Panels and desktop widgets")},
        {QStringLiteral("plasmarc"), QStringLiteral("Plasma style")},
        {QStringLiteral("kcminputrc"), QStringLiteral("Mouse, touchpad and pointer")},
        {QStringLiteral("touchpadxlibinputrc"), QStringLiteral("Mouse, touchpad and pointer")},
        {QStringLiteral("kxkbrc"), QStringLiteral("Keyboard layout")},
        {Shortcuts, QStringLiteral("Keyboard shortcuts")},
        {QStringLiteral("powerdevilrc"), QStringLiteral("Power and sleep")},
        {QStringLiteral("powermanagementprofilesrc"), QStringLiteral("Power and sleep")},
        {QStringLiteral("kscreenlockerrc"), QStringLiteral("Screen lock")},
        {QStringLiteral("bluedevilglobalrc"), QStringLiteral("Bluetooth")},
        {QStringLiteral("plasmanotifyrc"), QStringLiteral("Notifications")},
        {QStringLiteral("mimeapps.list"), QStringLiteral("Default apps")},
        {QStringLiteral("kcmfonts"), QStringLiteral("Look, colors and fonts")},
        {QStringLiteral("baloofilerc"), QStringLiteral("File search")},
        {QStringLiteral("kaccessrc"), QStringLiteral("Accessibility")},
        {QStringLiteral("ktimezonedrc"), QStringLiteral("Date and time")},
        {QStringLiteral("plasma-localerc"), QStringLiteral("Language and region")},
        {Outputs, QStringLiteral("Displays")},
    };
    return areas.value(file, file);
}

SettingRows::Words SettingRows::words(const SettingsChange &c)
{
    const QString was = valueOr(c.before, c.wasSet);
    const QString now = valueOr(c.after, c.isSet);
    const QString generic = QStringLiteral("%1: %2").arg(area(c.file), keyWords(c.key));
    const QString genericWasNow = QStringLiteral("Was %1, now %2").arg(was, now);

    if (c.file == Outputs) {
        const QString screen = screenName(c.group);
        if (c.key == QLatin1String("scale"))
            return {QStringLiteral("%1: scale %2 to %3").arg(screen, percent(c.before), percent(c.after)), {}};
        if (c.key == QLatin1String("mode"))
            return {QStringLiteral("%1: resolution changed").arg(screen),
                    QStringLiteral("Was %1, now %2").arg(modeWords(c.before), modeWords(c.after))};
        if (c.key == QLatin1String("transform"))
            return {QStringLiteral("%1: %2 to %3").arg(screen, turnWords(c.before), turnWords(c.after)), {}};
        if (c.key.startsWith(QLatin1String("enabled in ")))
            return {QStringLiteral("%1 turned %2").arg(screen, onOff(c.after)), QStringLiteral("With %1").arg(c.key.mid(11))};
        if (c.key.startsWith(QLatin1String("position in ")))
            return {QStringLiteral("%1 moved").arg(screen), QStringLiteral("Was at %1, now at %2").arg(was, now)};
        if (c.key == QLatin1String("brightness") || c.key == QLatin1String("sdrBrightness"))
            return {{}, {}, false};
        return {QStringLiteral("%1: %2").arg(screen, keyWords(c.key)), genericWasNow};
    }

    if (c.file == Shortcuts) {
        // KWin's own list of which action undoes which, written again in
        // either order whenever it starts: no key changes.
        if (c.group == QLatin1String("$InverseAction") || c.group.endsWith(QLatin1String("][$InverseAction")))
            return {{}, {}, false};
        const Shortcut before = shortcut(c.group, c.key, c.before);
        const Shortcut after = shortcut(c.group, c.key, c.after);
        // Only the name or the default written again: nobody changed it.
        if (before.keys == after.keys)
            return {{}, {}, false};
        // An app's own shortcut at its own keys coming or going, as when it
        // starts or stops offering it: nobody changed it either.
        if ((!c.wasSet && after.keys == after.defaults) || (!c.isSet && before.keys == before.defaults))
            return {{}, {}, false};
        const QString name = after.name.isEmpty() ? before.name : after.name;
        if (before.keys.isEmpty())
            return {QStringLiteral("Shortcut added for %1").arg(name), QStringLiteral("Now %1").arg(after.keys)};
        if (after.keys.isEmpty())
            return {QStringLiteral("Shortcut for %1 removed").arg(name), QStringLiteral("Was %1").arg(before.keys)};
        return {QStringLiteral("Shortcut for %1 changed").arg(name),
                QStringLiteral("Was %1, now %2").arg(before.keys, after.keys)};
    }

    if (c.file == Applets) {
        if (c.key == QLatin1String("Image"))
            return {QStringLiteral("Wallpaper changed"),
                    QStringLiteral("Was %1, now %2").arg(c.wasSet ? fileName(c.before) : QStringLiteral("the default"),
                                                          c.isSet ? fileName(c.after) : QStringLiteral("the default"))};
        const bool panel = !c.group.contains(QLatin1String("Applets"));
        const QString what = pluginName(c.isSet ? c.after : c.before);
        if (panel) {
            if (c.after == QLatin1String("org.kde.panel") || c.before == QLatin1String("org.kde.panel"))
                return {c.isSet ? QStringLiteral("A panel was added") : QStringLiteral("A panel was removed"), {}};
            return {{}, {}, false};
        }
        if (!c.wasSet)
            return {QStringLiteral("Added the %1 widget").arg(what), {}};
        if (!c.isSet)
            return {QStringLiteral("Removed the %1 widget").arg(what), {}};
        return {QStringLiteral("A widget changed to %1").arg(what), {}};
    }

    if (isEdge(c))
        return {QStringLiteral("%1 changed from %2 to %3").arg(edgeName(c.key), edgeDoes(c, c.before, c.wasSet), edgeDoes(c, c.after, c.isSet)), {},
                edgeDoes(c, c.before, c.wasSet) != edgeDoes(c, c.after, c.isSet)};
    if (isEffectCorner(c))
        return {QStringLiteral("Corner for %1 changed from %2 to %3")
                    .arg(capitalised(keyWords(c.group.mid(7))), effectCorners(c, c.before, c.wasSet), effectCorners(c, c.after, c.isSet)), {}};

    if (c.file == QLatin1String("kwinrc")) {
        if (c.group == QLatin1String("Plugins") && c.key.endsWith(QLatin1String("Enabled")))
            return {QStringLiteral("%1 effect turned %2").arg(capitalised(keyWords(c.key.chopped(7))), onOff(c.after)), {}};
        if (c.group == QLatin1String("NightColor") && c.key == QLatin1String("Active"))
            return {QStringLiteral("Night Light turned %1").arg(onOff(c.after)), {}};
        if (c.group == QLatin1String("NightColor"))
            return {QStringLiteral("Night Light: %1").arg(keyWords(c.key)), genericWasNow};
        // Shuffle tells its title bars here which windows wear its colors.
        // Those are its own notes, and nobody's to put back.
        if (c.group == QLatin1String("ShuffleTitleBar")
            && (c.key == QLatin1String("LookWindows") || c.key == QLatin1String("SurfaceWindows")
                || c.key == QLatin1String("SurfaceColors") || c.key == QLatin1String("PlainWindows")))
            return {{}, {}, false};
    }

    if (c.file == QLatin1String("kdeglobals")) {
        // Every colour of a scheme is written out beside its name, and again
        // with a new accent: the scheme or the accent is what changed.
        if (c.group.startsWith(QLatin1String("Colors:")) || c.group.startsWith(QLatin1String("ColorEffects:"))
            || c.group == QLatin1String("WM") || c.key == QLatin1String("ColorSchemeHash"))
            return {{}, {}, false};
        if (c.key == QLatin1String("ColorScheme"))
            return {themeChange(QStringLiteral("Colors"), c), {}};
        if (c.key == QLatin1String("LookAndFeelPackage"))
            return {themeChange(QStringLiteral("Global theme"), c), {}};
        if (isIcons(c))
            return {changedWords(QStringLiteral("Icons"), c, setNames(c).first, setNames(c).second), {}};
        if (c.key == QLatin1String("AccentColor"))
            return {QStringLiteral("Accent color changed"), genericWasNow};
        if (c.key == QLatin1String("font") || c.key == QLatin1String("fixed") || c.key.endsWith(QLatin1String("Font")))
            return {QStringLiteral("Font changed"), QStringLiteral("Was %1, now %2").arg(c.before.section(QLatin1Char(','), 0, 1),
                                                                                        c.after.section(QLatin1Char(','), 0, 1))};
    }

    // Between Shuffle's dark style and its light one it is the look that
    // changed, which the colors say, and it goes back with them.
    static const QRegularExpression shuffles(QStringLiteral("^shuffle(-light)?(-color)?$"));
    if (c.file == QLatin1String("plasmarc") && c.group == QLatin1String("Theme") && c.key == QLatin1String("name")
        && shuffles.match(c.before).hasMatch() && shuffles.match(c.after).hasMatch()
        && c.before.contains(QLatin1String("-light")) != c.after.contains(QLatin1String("-light")))
        return {{}, {}, false};
    if (c.file == QLatin1String("plasmarc") && c.group == QLatin1String("Theme") && c.key == QLatin1String("name"))
        return {themeChange(QStringLiteral("Plasma style"), c), {}};

    if (isPointer(c))
        return {changedWords(QStringLiteral("Pointer"), c, setNames(c).first, setNames(c).second), {}};
    if (isPointerSize(c))
        return {changedWords(QStringLiteral("Pointer size"), c, c.before, c.after), {}};

    if (c.file == QLatin1String("kxkbrc") && c.group == QLatin1String("Layout") && c.key == QLatin1String("LayoutList"))
        return {QStringLiteral("Keyboard layouts changed"), genericWasNow};

    if (c.file == QLatin1String("powerdevilrc")) {
        // "AC][Display", "Battery][SuspendAndShutdown", "LowBattery][...".
        const QString when = c.group.startsWith(QLatin1String("AC")) ? QStringLiteral("Plugged in")
                           : c.group.startsWith(QLatin1String("LowBattery")) ? QStringLiteral("On low battery")
                           : c.group.startsWith(QLatin1String("Battery")) ? QStringLiteral("On battery")
                           : area(c.file);
        if (c.key.endsWith(QLatin1String("TimeoutSec"))) {
            const QString what = c.key.startsWith(QLatin1String("TurnOffDisplay")) ? QStringLiteral("screen turns off")
                               : c.key.startsWith(QLatin1String("DimDisplay")) ? QStringLiteral("screen dims")
                               : c.key.startsWith(QLatin1String("AutoSuspend")) ? QStringLiteral("computer sleeps")
                               : keyWords(c.key.chopped(10));
            return {QStringLiteral("%1, the %2 after %3").arg(when, what, duration(c.after)),
                    QStringLiteral("Was after %1").arg(duration(c.before))};
        }
        return {QStringLiteral("%1: %2").arg(when, keyWords(c.key)), genericWasNow};
    }

    if (c.file == QLatin1String("kscreenlockerrc") && c.group == QLatin1String("Daemon")) {
        if (c.key == QLatin1String("Autolock"))
            return {QStringLiteral("Locking by itself turned %1").arg(onOff(c.after)), {}};
        if (c.key == QLatin1String("Timeout")) {
            // 0, or none, is never by itself.
            const auto minutes = [](const QString &value, bool set) {
                const int n = set ? value.toInt() : 0;
                return n <= 0 ? QString() : n == 1 ? QStringLiteral("1 minute") : QStringLiteral("%1 minutes").arg(n);
            };
            const QString after = minutes(c.after, c.isSet);
            const QString before = minutes(c.before, c.wasSet);
            return {after.isEmpty() ? QStringLiteral("Screen no longer locks by itself") : QStringLiteral("Screen locks after %1").arg(after),
                    before.isEmpty() ? QStringLiteral("Was: never") : QStringLiteral("Was after %1").arg(before)};
        }
        if (c.key == QLatin1String("LockOnResume"))
            return {QStringLiteral("Locking after sleep turned %1").arg(onOff(c.after)), {}};
    }

    if (c.file == QLatin1String("plasmanotifyrc")) {
        if (c.key == QLatin1String("Until") || c.key == QLatin1String("Seen"))
            return {{}, {}, false};
    }

    if (c.file == QLatin1String("mimeapps.list")) {
        if (c.group != QLatin1String("Default Applications"))
            return {{}, {}, false};
        return {QStringLiteral("Default app for %1 changed").arg(openedWords(c.key)),
                QStringLiteral("Was %1, now %2").arg(c.wasSet ? appsWords(c.before) : QStringLiteral("not set"),
                                                     c.isSet ? appsWords(c.after) : QStringLiteral("not set"))};
    }

    return {generic, genericWasNow};
}

SettingRows::Sides SettingRows::sides(const SettingsChange &c)
{
    const auto each = [&c](const auto &said, const QString &unset) {
        return Sides{c.wasSet ? said(c.before) : unset, c.isSet ? said(c.after) : unset, {}, {}, {}};
    };
    const auto drawn = [&c](Sides sides, const QString &show, const auto &value) {
        sides.show = show;
        sides.wasValue = c.wasSet ? value(c.before) : QString();
        sides.nowValue = c.isSet ? value(c.after) : QString();
        return sides;
    };
    const auto itself = [](const QString &value) { return value; };
    const auto switched = [](const QString &value) { return capitalised(onOff(value)); };
    const QString theDefault = QStringLiteral("The default");
    const QString off = QStringLiteral("Not set");

    if (c.file == Outputs) {
        if (c.key == QLatin1String("scale"))
            return drawn(each(percent, off), QStringLiteral("scale"), itself);
        if (c.key == QLatin1String("mode"))
            return each(modeWords, off);
        if (c.key == QLatin1String("transform"))
            return each([](const QString &value) { return capitalised(turnWords(value)); }, off);
    }
    if (c.file == Shortcuts) {
        const auto keys = [&c](const QString &value) { return shortcut(c.group, c.key, value).keys; };
        const auto said = [&keys](const QString &value) {
            const QString pressed = keys(value);
            return pressed.isEmpty() ? QStringLiteral("None") : pressed;
        };
        return drawn(each(said, QStringLiteral("None")), QStringLiteral("keys"), keys);
    }
    if (c.file == Applets) {
        if (c.key == QLatin1String("Image"))
            return drawn(each(fileName, theDefault), QStringLiteral("wallpaper"), pictureOf);
        return each(pluginName, QStringLiteral("None"));
    }
    if (c.file == QLatin1String("kdeglobals") && c.key == QLatin1String("AccentColor"))
        return drawn(each(colorName, theDefault), QStringLiteral("color"), itself);
    if (isIcons(c) || isPointer(c)) {
        const auto [was, now] = setNames(c);
        return {c.wasSet ? was : theDefault, c.isSet ? now : theDefault, {}, {}, {}};
    }
    if (isPointerSize(c))
        return each(itself, theDefault);
    if (isEdge(c))
        return {edgeDoes(c, c.before, c.wasSet), edgeDoes(c, c.after, c.isSet), {}, {}, {}};
    if (isEffectCorner(c))
        return {effectCorners(c, c.before, c.wasSet), effectCorners(c, c.after, c.isSet), {}, {}, {}};
    if ((c.file == QLatin1String("kdeglobals")
         && (c.key == QLatin1String("ColorScheme") || c.key == QLatin1String("LookAndFeelPackage")))
        || (c.file == QLatin1String("plasmarc") && c.group == QLatin1String("Theme")))
        return each(themeName, theDefault);
    if (c.file == QLatin1String("powerdevilrc") && c.key.endsWith(QLatin1String("TimeoutSec")))
        return each([](const QString &value) { return capitalised(duration(value)); }, theDefault);
    if (c.file == QLatin1String("kscreenlockerrc") && c.key == QLatin1String("Timeout"))
        return each([](const QString &value) { return capitalised(duration(QString::number(value.toInt() * 60))); }, QStringLiteral("Never"));
    if (c.file == QLatin1String("mimeapps.list"))
        return each([](const QString &value) { return capitalised(appsWords(value)); }, off);
    if (c.key == QLatin1String("font") || c.key == QLatin1String("fixed") || c.key.endsWith(QLatin1String("Font")))
        return each([](const QString &value) { return value.section(QLatin1Char(','), 0, 1).replace(QLatin1Char(','), QLatin1Char(' ')); }, theDefault);
    if (QStringList{QStringLiteral("true"), QStringLiteral("false")}.contains(c.isSet ? c.after : c.before))
        return each(switched, theDefault);
    return each([](const QString &value) { return value.isEmpty() ? QStringLiteral("Empty") : value; }, off);
}

QString SettingRows::name(const SettingsChange &c)
{
    if (c.file == Outputs) {
        const QString screen = screenName(c.group);
        return c.key == QLatin1String("scale") ? QStringLiteral("%1 scale").arg(screen)
             : c.key == QLatin1String("mode") ? QStringLiteral("%1 resolution").arg(screen)
             : c.key == QLatin1String("transform") ? QStringLiteral("%1 rotation").arg(screen)
             : c.key.startsWith(QLatin1String("position in ")) ? QStringLiteral("%1 position").arg(screen)
             : c.key.startsWith(QLatin1String("enabled in ")) ? screen
                                                              : QStringLiteral("%1 %2").arg(screen, keyWords(c.key));
    }
    // Each font of the desktop changes with a title of its own kind only.
    if (c.file == QLatin1String("kdeglobals") && words(c).title == QLatin1String("Font changed"))
        return c.key == QLatin1String("font") ? QStringLiteral("Font")
             : c.key == QLatin1String("fixed") ? QStringLiteral("Fixed width font")
             : c.key == QLatin1String("smallestReadableFont") ? QStringLiteral("Small font")
                                                              : capitalised(keyWords(c.key));
    // What the title says happened, taken off its end.
    static const QRegularExpression happened(
        QStringLiteral(R"(( changed( from .*| to .*)?| turned (on|off)| removed| set to .*| back to the default.*| after .*|: .* to .*)$)"));
    QString title = words(c).title;
    title.remove(happened);
    if (c.file == Shortcuts && title.startsWith(QLatin1String("Shortcut added for ")))
        title.replace(0, 19, QStringLiteral("Shortcut for "));
    return title;
}

QString SettingRows::partId(const QString &rowId, const SettingsChange &change)
{
    return rowId + QLatin1Char('#') + change.group + QLatin1Char('/') + change.key;
}

bool SettingRows::canPutBack(const SettingsChange &change, const QString &program)
{
    return !command(change, true, program).isEmpty() && !command(change, false, program).isEmpty();
}

std::optional<ChangeProposal> SettingRows::putBack(const QList<SettingsChange> &changes, const QString &program, const Current &current,
                                                   QString *why)
{
    const auto no = [why](const QString &said) {
        if (why)
            *why = said;
        return std::nullopt;
    };
    QList<SettingsChange> sorted = changes;
    std::stable_sort(sorted.begin(), sorted.end(), [](const SettingsChange &a, const SettingsChange &b) { return a.when < b.when; });
    // Each setting once, from what it is now to what it was before the first.
    QList<SettingsChange> each;
    for (const SettingsChange &change : std::as_const(sorted)) {
        auto same = std::find_if(each.begin(), each.end(), [&change](const SettingsChange &other) {
            return other.file == change.file && other.group == change.group && other.key == change.key;
        });
        if (same == each.end()) {
            each.append(change);
        } else {
            same->after = change.after;
            same->isSet = change.isSet;
        }
    }
    QStringList back;
    QStringList forward;
    QStringList reloads;
    QStringList named;
    ChangeProposal made;
    for (SettingsChange &change : each) {
        const QString title = words(change).title;
        if (current) {
            bool set = false;
            change.after = current(change, &set);
            change.isSet = set;
        }
        if (change.wasSet == change.isSet && change.before == change.after)
            continue;
        const QString to = command(change, true, program);
        const QString from = command(change, false, program);
        if (to.isEmpty() || from.isEmpty())
            return no(QStringLiteral("%1 can't be put back from here.").arg(title));
        if (change.file == Applets && !QFileInfo::exists(change.before.startsWith(QLatin1String("file://")) ? change.before.mid(7) : change.before))
            return no(QStringLiteral("The wallpaper from before, %1, isn't on this computer any more.").arg(fileName(change.before)));
        if (isIcons(change) && change.wasSet && iconsFolder(change.before).isEmpty())
            return no(QStringLiteral("The icons from before, %1, aren't on this computer any more.").arg(iconsName(change.before)));
        if (isPointer(change) && change.wasSet && pointerFolder(change.before).isEmpty())
            return no(QStringLiteral("The pointer from before, %1, isn't on this computer any more.").arg(themeName(change.before)));
        // One command sets the wallpaper of every screen.
        if (!back.contains(to)) {
            back.append(to);
            named.append(title);
        }
        if (!forward.contains(from))
            forward.append(from);
        if (const QString reloading = reload(change.file); !reloading.isEmpty() && !reloads.contains(reloading))
            reloads.append(reloading);
        if (change.file != Outputs && change.file != Shortcuts && change.file != Applets) {
            const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1Char('/') + change.file;
            if (!made.files.contains(path))
                made.files.append(path);
        }
    }
    if (back.isEmpty())
        return no(QStringLiteral("It is as it was already."));
    // Every one is tried, whatever becomes of another, and one that failed is
    // still said.
    const auto all = [&reloads](const QStringList &commands) {
        if (commands.size() == 1 && reloads.isEmpty())
            return commands.constFirst();
        QString script = QStringLiteral("failed=0 ; ");
        for (const QString &each : commands)
            script += each + QStringLiteral(" || failed=1 ; ");
        for (const QString &reloading : reloads)
            script += reloading + QStringLiteral(" ; ");
        return script + QStringLiteral("[ $failed = 0 ]");
    };
    made.title = named.size() == 1 ? QStringLiteral("Put back: %1").arg(named.constFirst()) : QStringLiteral("Put back %1 settings").arg(named.size());
    made.what = named.join(QStringLiteral("; "));
    made.why = QStringLiteral("You asked for it back as it was before %1.").arg(timeWords(sorted.constFirst().when));
    made.command = all(back);
    made.undo = all(forward);
    return made;
}

QString SettingRows::page(const SettingsChange &c)
{
    if (c.file == QLatin1String("kdeglobals")) {
        if (c.key == QLatin1String("ColorScheme") || c.key == QLatin1String("AccentColor"))
            return QStringLiteral("kcm_colors");
        if (c.group == QLatin1String("Icons"))
            return QStringLiteral("kcm_icons");
        if (c.key == QLatin1String("font") || c.key == QLatin1String("fixed") || c.key.endsWith(QLatin1String("Font")))
            return QStringLiteral("kcm_fonts");
        return QStringLiteral("kcm_lookandfeel");
    }
    if (c.file == QLatin1String("kcminputrc")) {
        if (c.group == QLatin1String("Mouse") && c.key.startsWith(QLatin1String("cursor")))
            return QStringLiteral("kcm_cursortheme");
        if (c.group.startsWith(QLatin1String("Keyboard")))
            return QStringLiteral("kcm_keyboard");
        return c.group.contains(QLatin1String("Touchpad"), Qt::CaseInsensitive) ? QStringLiteral("kcm_touchpad")
                                                                                 : QStringLiteral("kcm_mouse");
    }
    if (c.file == QLatin1String("kwinrc")) {
        if (c.group == QLatin1String("Plugins"))
            return QStringLiteral("kcm_kwin_effects");
        if (isEdge(c) || isEffectCorner(c))
            return QStringLiteral("kcm_kwinscreenedges");
        if (c.group == QLatin1String("NightColor"))
            return QStringLiteral("kcm_nightlight");
        return QStringLiteral("kcm_kwinoptions");
    }
    static const QMap<QString, QString> pages{
        {QStringLiteral("kwinrulesrc"), QStringLiteral("kcm_kwinrules")},
        {Applets, QStringLiteral("kcm_wallpaper")},
        {QStringLiteral("plasmarc"), QStringLiteral("kcm_desktoptheme")},
        {QStringLiteral("touchpadxlibinputrc"), QStringLiteral("kcm_touchpad")},
        {QStringLiteral("kxkbrc"), QStringLiteral("kcm_keyboard")},
        {Shortcuts, QStringLiteral("kcm_keys")},
        {QStringLiteral("powerdevilrc"), QStringLiteral("kcm_powerdevilprofilesconfig")},
        {QStringLiteral("powermanagementprofilesrc"), QStringLiteral("kcm_powerdevilprofilesconfig")},
        {QStringLiteral("kscreenlockerrc"), QStringLiteral("kcm_screenlocker")},
        {QStringLiteral("bluedevilglobalrc"), QStringLiteral("kcm_bluetooth")},
        {QStringLiteral("plasmanotifyrc"), QStringLiteral("kcm_notifications")},
        {QStringLiteral("mimeapps.list"), QStringLiteral("kcm_componentchooser")},
        {QStringLiteral("kcmfonts"), QStringLiteral("kcm_fonts")},
        {QStringLiteral("baloofilerc"), QStringLiteral("kcm_baloofile")},
        {QStringLiteral("kaccessrc"), QStringLiteral("kcm_access")},
        {QStringLiteral("ktimezonedrc"), QStringLiteral("kcm_clock")},
        {QStringLiteral("plasma-localerc"), QStringLiteral("kcm_regionandlang")},
        {Outputs, QStringLiteral("kcm_kscreen")},
    };
    return pages.value(c.file);
}

QString SettingRows::reload(const QString &file)
{
    // kwinrc is read again by the change runner itself (app/ChangeRunner.h).
    // The pointer, its size too, is drawn again at Plasma's own notice of it.
    if (file == QLatin1String("kcminputrc"))
        return QStringLiteral("dbus-send --session --type=signal /KGlobalSettings org.kde.KGlobalSettings.notifyChange int32:5 int32:0 || true");
    if (file == QLatin1String("kwinrulesrc"))
        return QStringLiteral("{ qdbus6 org.kde.KWin /KWin reconfigure || qdbus org.kde.KWin /KWin reconfigure; } >/dev/null 2>&1 || true");
    if (file == QLatin1String("kxkbrc"))
        return QStringLiteral("dbus-send --session --type=signal /Layouts org.kde.keyboard.reloadConfig || true");
    if (file == QLatin1String("powerdevilrc"))
        return QStringLiteral("{ qdbus6 org.kde.Solid.PowerManagement /org/kde/Solid/PowerManagement "
                              "org.kde.Solid.PowerManagement.reparseConfiguration; qdbus6 org.kde.Solid.PowerManagement "
                              "/org/kde/Solid/PowerManagement org.kde.Solid.PowerManagement.refreshStatus; } >/dev/null 2>&1 || true");
    if (file == QLatin1String("kscreenlockerrc"))
        return QStringLiteral("qdbus6 org.freedesktop.ScreenSaver /ScreenSaver configure >/dev/null 2>&1 || true");
    return {};
}

QString SettingRows::told(const QList<SettingsChange> &changes)
{
    // kwriteconfig6 sometimes ends before its --notify has left, and nothing
    // else tells Plasma of these. The default apps' list needs no notice:
    // every app looks at that file's time by itself.
    if (changes.isEmpty() || changes.constFirst().file != QLatin1String("plasmanotifyrc"))
        return {};
    QMap<QString, QStringList> groups;
    for (const SettingsChange &c : changes) {
        // The key as bytes: a b'' string would carry a closing nul, which no
        // watcher's name matches.
        QStringList bytes;
        const QByteArray key = c.key.toUtf8();
        for (const char byte : key)
            bytes.append(QString::number(uchar(byte)));
        groups[c.group].append(QStringLiteral("[byte %1]").arg(bytes.join(QLatin1String(", "))));
    }
    QStringList notice;
    for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
        QString group = it.key();
        group.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('\''), QLatin1String("\\'"));
        // KConfig parts a group within a group with this mark.
        group.replace(QLatin1String("]["), QLatin1String("\\u001d"));
        notice.append(QStringLiteral("'") + group + QStringLiteral("': [") + it->join(QLatin1String(", ")) + QLatin1Char(']'));
    }
    return QStringLiteral("gdbus emit --session --object-path /plasmanotifyrc --signal org.kde.kconfig.notify.ConfigChanged ")
        + quoted(QLatin1Char('{') + notice.join(QLatin1String(", ")) + QLatin1Char('}')) + QStringLiteral(" >/dev/null 2>&1 || true");
}

QString SettingRows::command(const SettingsChange &c, bool before, const QString &program)
{
    const bool set = before ? c.wasSet : c.isSet;
    const QString value = before ? c.before : c.after;

    if (c.file == Outputs) {
        // kscreen-doctor sets one output's setting on the running desktop,
        // and KWin keeps it: on the screen in that connector now.
        const QString connector = connectorOf(c.group);
        if (connector.isEmpty() || connector.contains(QLatin1Char(' ')) || !set || value.isEmpty())
            return {};
        const QString output = QStringLiteral("output.%1.").arg(connector);
        if (c.key == QLatin1String("scale"))
            return QStringLiteral("kscreen-doctor %1").arg(quoted(output + QStringLiteral("scale.") + value));
        if (c.key == QLatin1String("mode")) {
            static const QRegularExpression shape(QStringLiteral(R"(^(\d+)x(\d+)@(\d+)$)"));
            const QRegularExpressionMatch m = shape.match(value);
            if (!m.hasMatch())
                return {};
            return QStringLiteral("kscreen-doctor %1").arg(quoted(output + QStringLiteral("mode.%1x%2@%3").arg(m.captured(1), m.captured(2)).arg(qRound(m.captured(3).toDouble() / 1000))));
        }
        if (c.key == QLatin1String("transform")) {
            static const QMap<QString, QString> rotation{{QStringLiteral("Normal"), QStringLiteral("normal")},
                                                         {QStringLiteral("Rotated90"), QStringLiteral("left")},
                                                         {QStringLiteral("Rotated180"), QStringLiteral("inverted")},
                                                         {QStringLiteral("Rotated270"), QStringLiteral("right")}};
            if (!rotation.contains(value))
                return {};
            return QStringLiteral("kscreen-doctor %1").arg(quoted(output + QStringLiteral("rotation.") + rotation.value(value)));
        }
        return {};
    }

    if (c.file == Shortcuts) {
        // KDE's shortcuts live in the running desktop, which writes the file
        // itself; Split Rock asks it on the bus (src/main.cpp, --set-shortcut).
        if (program.isEmpty())
            return {};
        const Shortcut s = shortcut(c.group, c.key, set ? value : QString());
        QString keys = set ? value.section(QLatin1Char(','), 0, 0) : QString();
        if (c.group.startsWith(QLatin1String("services][")))
            keys = set ? value : QString();
        if (keys == QLatin1String("none"))
            keys.clear();
        const QString component = c.group.startsWith(QLatin1String("services][")) ? c.group.mid(10) : c.group;
        return QStringLiteral("%1 --set-shortcut %2 %3 %4 %5")
            .arg(quoted(program), quoted(component), quoted(c.key), quoted(keys), quoted(s.name));
    }

    if (c.file == Applets) {
        if (c.key != QLatin1String("Image") || !set || value.isEmpty())
            return {};
        // An address, with # and % spelled out, and #light or #dark after a
        // package kept to one of them, which the tool can't ask for. A name the
        // tool refuses, or accepts and never shows, is left to the settings page.
        const QUrl url(value);
        if (url.hasFragment())
            return {};
        const QString path = url.isLocalFile() ? url.toLocalFile() : value;
        static const QRegularExpression unshown(QStringLiteral(R"(['"#%?\\])"));
        if (path.contains(unshown))
            return {};
        return QStringLiteral("plasma-apply-wallpaperimage %1").arg(quoted(path));
    }

    // Plasma's own tool gives the colours to the running apps too, but only
    // the settings page writes an accent down, so that is done here. It can't
    // take one away again, so only a value that was there goes back.
    if (c.file == QLatin1String("kdeglobals") && c.group == QLatin1String("General") && set) {
        if (c.key == QLatin1String("AccentColor")) {
            const QList<int> color = rgb(value);
            return color.isEmpty() ? QString()
                                   : QStringLiteral("kwriteconfig6 --file kdeglobals --group General --key AccentColor --notify -- %4 && "
                                                    "plasma-apply-colorscheme --accent-color '#%1%2%3'")
                                         .arg(color.at(0), 2, 16, QLatin1Char('0'))
                                         .arg(color.at(1), 2, 16, QLatin1Char('0'))
                                         .arg(color.at(2), 2, 16, QLatin1Char('0'))
                                         .arg(quoted(value));
        }
        if (isColors(c) && !lookOf(value).isEmpty() && wearsLooks())
            return QStringLiteral("shuffle-setup look %1").arg(lookOf(value));
        if (c.key == QLatin1String("ColorScheme") && !value.isEmpty() && !value.startsWith(QLatin1Char('-')))
            return QStringLiteral("plasma-apply-colorscheme %1").arg(quoted(value));
    }

    // Icon and pointer sets are written as Plasma's own tools write them:
    // plasma-changeicons is in no one place on every system, and
    // plasma-apply-cursortheme does nothing for a size alone. Of the pointer's
    // file only these two are read again at once.
    const bool icons = isIcons(c);
    if ((icons || isPointer(c)) && set && !isSetName(value))
        return {};
    if (!Written.contains(c.file) && !icons && !isPointer(c) && !isPointerSize(c))
        return {};
    // KDE writes some values escaped; those are left to the settings page.
    static const QRegularExpression localised(QStringLiteral(R"(\[[^\]]*\]$)"));
    if (c.group.contains(QLatin1Char('\\')) || c.key.contains(QLatin1Char('\\')) || value.contains(QLatin1Char('\\'))
        || localised.match(c.key).hasMatch())
        return {};
    QStringList where{quoted(c.file)};
    for (const QString &part : c.group.split(QStringLiteral("][")))
        where << QStringLiteral("--group") << quoted(part);
    where << QStringLiteral("--key") << quoted(c.key);
    const QString at = where.join(QLatin1Char(' '));
    // Every icon on screen is drawn again at this notice, one for each kind
    // of icon KDE knows, and GTK apps follow at KConfig's own, which
    // kwriteconfig6 sometimes ends too soon to send.
    const QString drawn = icons ? QStringLiteral(" && { for kind in 0 1 2 3 4 5; do dbus-send --session --type=signal /KIconLoader "
                                                 "org.kde.KIconLoader.iconChanged int32:$kind || true; done ; gdbus emit --session --object-path /kdeglobals --signal "
                                                 "org.kde.kconfig.notify.ConfigChanged \"{'Icons': [[byte 84, 104, 101, 109, 101]]}\" "
                                                 ">/dev/null 2>&1 || true; }")
                                : QString();
    // The value after --, so one such as -1 isn't read as an option; then
    // read back, since kwriteconfig6 ends well even when it wrote nothing.
    if (set)
        return QStringLiteral("kwriteconfig6 --file %1 --notify -- %2 && [ \"$(kreadconfig6 --file %1)\" = %2 ]").arg(at, quoted(value)) + drawn;
    // Gone, it may read as the system's own default, so it isn't read back.
    return QStringLiteral("kwriteconfig6 --file %1 --notify --delete").arg(at) + drawn;
}

bool SettingRows::sets(const QString &command, const SettingsChange &c)
{
    if (isColors(c))
        return command.contains(QLatin1String("plasma-apply-colorscheme '")) || command.contains(QLatin1String("shuffle-setup look "));
    // The way to either value, up to the value.
    static const QString program = QStringLiteral("split-rock");
    const QString either = SettingRows::command(c, false, program);
    const QString way = either.isEmpty() ? SettingRows::command(c, true, program) : either;
    static const QRegularExpression named(QStringLiteral(
        R"(^(?:kwriteconfig6 .*? (?=--notify)|kscreen-doctor '.*\.(?:scale|mode|rotation)\.|plasma-apply-wallpaperimage ))"));
    if (c.file == Shortcuts) {
        const QString at = way.mid(way.indexOf(QLatin1String("--set-shortcut")));
        const QString component = c.group.startsWith(QLatin1String("services][")) ? c.group.mid(10) : c.group;
        const QString what = QStringLiteral("--set-shortcut %1 %2 ").arg(quoted(component), quoted(c.key));
        return at.startsWith(what) && command.contains(what);
    }
    const QString what = named.match(way).captured();
    return !what.isEmpty() && command.contains(what);
}

bool SettingRows::writes(const QString &command, const SettingsChange &c)
{
    if (!sets(command, c))
        return false;
    if (isColors(c)) {
        return c.isSet && (command.contains(QStringLiteral("plasma-apply-colorscheme %1").arg(quoted(c.after)))
                           || (!lookOf(c.after).isEmpty() && command.contains(QStringLiteral("shuffle-setup look %1").arg(lookOf(c.after)))));
    }
    QString way = SettingRows::command(c, false, QStringLiteral("split-rock"));
    // What follows the writing, the reading back and the notices, may have
    // been another in an earlier version.
    if (way.startsWith(QLatin1String("kwriteconfig6 ")))
        way = way.section(QStringLiteral(" && "), 0, 0);
    if (c.file == Shortcuts)
        way = way.mid(way.indexOf(QLatin1String("--set-shortcut")));
    return !way.isEmpty() && command.contains(way);
}

QList<SettingRow> SettingRows::rows(const QList<SettingsChange> &changes, const QString &program, const Current &current,
                                    const QList<QDateTime> &between)
{
    QList<SettingsChange> sorted;
    for (const SettingsChange &change : changes) {
        // The same change seen twice, by Core and by a look of its own.
        const bool seen = std::any_of(sorted.cbegin(), sorted.cend(), [&change](const SettingsChange &other) {
            return other.file == change.file && other.group == change.group && other.key == change.key
                && other.before == change.before && other.after == change.after
                && qAbs(other.when.secsTo(change.when)) <= 10;
        });
        if (!seen && words(change).meaningful)
            sorted.append(change);
    }
    std::stable_sort(sorted.begin(), sorted.end(), [](const SettingsChange &a, const SettingsChange &b) { return a.when < b.when; });

    // A shortcut taken out and written back as it was within the day, as
    // happens when the desktop restarts: nobody changed it.
    for (qsizetype i = 0; i < sorted.size(); ++i) {
        const SettingsChange &gone = sorted.at(i);
        if (gone.file != Shortcuts || gone.isSet || !gone.wasSet)
            continue;
        for (qsizetype j = i + 1; j < sorted.size(); ++j) {
            const SettingsChange &back = sorted.at(j);
            if (gone.when.secsTo(back.when) > 24 * 3600)
                break;
            if (back.file == Shortcuts && back.group == gone.group && back.key == gone.key && !back.wasSet
                && back.isSet && back.after == gone.before) {
                sorted.removeAt(j);
                sorted.removeAt(i);
                --i;
                break;
            }
            // Changed in between: what came back is a change of its own.
            if (back.group == gone.group && back.key == gone.key)
                break;
        }
    }

    // A screen's changes are one place each; any other file is one.
    const auto place = [](const SettingsChange &c) { return c.file == Outputs ? c.file + QLatin1Char('/') + c.group : c.file; };
    QList<QList<SettingsChange>> groups;
    for (const SettingsChange &change : std::as_const(sorted)) {
        bool joined = false;
        // Something was put back in between, which is a row of its own: what
        // comes after it is another change, not more of the one before.
        const auto parted = [&between, &change](const SettingsChange &last) {
            return std::any_of(between.cbegin(), between.cend(), [&](const QDateTime &at) { return last.when <= at && at <= change.when; });
        };
        for (qsizetype i = groups.size() - 1; i >= 0; --i) {
            QList<SettingsChange> &group = groups[i];
            if (place(group.constLast()) == place(change) && group.constLast().when.secsTo(change.when) <= 120
                && !parted(group.constLast())) {
                // The same setting changed again: one change, from the first
                // value to the last.
                auto again = std::find_if(group.begin(), group.end(), [&change](const SettingsChange &c) {
                    return c.group == change.group && c.key == change.key;
                });
                if (again != group.end()) {
                    again->after = change.after;
                    again->isSet = change.isSet;
                    again->when = change.when;
                } else {
                    group.append(change);
                }
                joined = true;
                break;
            }
        }
        if (!joined)
            groups.append({change});
    }

    QList<SettingRow> rows;
    for (QList<SettingsChange> group : std::as_const(groups)) {
        // Changed and changed back within the two minutes.
        group.erase(std::remove_if(group.begin(), group.end(), [](const SettingsChange &c) {
                        return c.wasSet == c.isSet && c.before == c.after;
                    }),
                    group.end());
        if (group.isEmpty())
            continue;
        const SettingsChange &first = group.constFirst();
        SettingRow row;
        row.changes = group;
        row.when = group.constLast().when;
        row.area = area(first.file);
        row.id = QStringLiteral("setting-%1-%2").arg(first.file, QString::number(first.when.toSecsSinceEpoch()));
        if (first.file == Outputs)
            row.id += QLatin1Char('-') + first.group;
        row.page = page(first);
        // A corner given something to do says more than the effect that had it.
        const auto telling = std::find_if_not(group.cbegin(), group.cend(), isEffectCorner);
        const Words said = words(telling == group.cend() ? first : *telling);
        const QString at = timeWords(row.when);
        if (group.size() == 1) {
            row.title = said.title;
            row.detail = (said.wasNow.isEmpty() ? QStringList{row.area, at} : QStringList{said.wasNow, row.area, at})
                             .join(QStringLiteral(" · "));
        } else {
            row.title = QStringLiteral("%1 and %2 more").arg(said.title).arg(group.size() - 1);
            row.detail = QStringList{row.area, at}.join(QStringLiteral(" · "));
        }

        QStringList forward;
        QStringList back;
        QStringList reloads;
        QStringList named;
        bool every = true;
        bool alreadyBack = static_cast<bool>(current);
        for (const SettingsChange &c : std::as_const(group)) {
            const Words w = words(c);
            named.append(w.wasNow.isEmpty() ? w.title : QStringLiteral("%1 (%2)").arg(w.title, w.wasNow));
            row.exact.append(QStringLiteral("%1 [%2] %3: %4 to %5")
                                 .arg(c.file, c.group, c.key, valueOr(c.before, c.wasSet), valueOr(c.after, c.isSet)));
            const QString to = command(c, true, program);
            const QString from = command(c, false, program);
            if (to.isEmpty() || from.isEmpty())
                every = false;
            back.append(to);
            forward.append(from);
            const QString reloading = reload(c.file);
            if (!reloading.isEmpty() && !reloads.contains(reloading))
                reloads.append(reloading);
            if (current) {
                bool set = false;
                const QString now = current(c, &set);
                if (set != c.wasSet || (set && now != c.before))
                    alreadyBack = false;
                else
                    row.back.append(partId(row.id, c));
            }
        }
        const QString notice = told(group);
        if (!notice.isEmpty())
            reloads.append(notice);
        row.alreadyBack = alreadyBack;
        row.question = QStringLiteral("This setting changed on my computer at %1 on %2: %3. %4")
                           .arg(at, QLocale::c().toString(row.when.toLocalTime().date(), QStringLiteral("d MMMM")),
                                named.join(QStringLiteral("; ")),
                                QStringLiteral("How do I put it back the way it was?"));
        if (every) {
            row.way = QStringLiteral("putback");
            // The desktop is told either way, and the whole still ends as
            // the writing did, so one that didn't take isn't called done.
            const QString tail = reloads.isEmpty() ? QString()
                                                   : QStringLiteral(" ; wrote=$? ; ") + reloads.join(QStringLiteral(" ; "))
                    + QStringLiteral(" ; ( exit $wrote )");
            row.putBack.title = QStringLiteral("Put back: %1").arg(said.title);
            row.putBack.what = named.join(QStringLiteral("; "));
            row.putBack.why = QStringLiteral("You asked for it back as it was before %1.").arg(at);
            row.putBack.command = back.join(QStringLiteral(" && ")) + tail;
            row.putBack.undo = forward.join(QStringLiteral(" && ")) + tail;
            if (first.file != Outputs && first.file != Shortcuts && first.file != Applets) {
                const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                    + QLatin1Char('/') + first.file;
                row.putBack.files = {path};
            }
        } else {
            row.way = row.page.isEmpty() || (first.file == Applets && first.key != QLatin1String("Image")) ? QStringLiteral("help")
                                                                                                         : QStringLiteral("settings");
        }
        rows.append(row);
    }
    std::stable_sort(rows.begin(), rows.end(), [](const SettingRow &a, const SettingRow &b) { return a.when > b.when; });
    return rows;
}

} // namespace splitrock
