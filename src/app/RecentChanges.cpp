// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/RecentChanges.h"

#include "app/Admin.h"
#include "app/Product.h"
#include "settings/StartFiles.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QLocale>
#include <QMap>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <memory>

namespace splitrock {

namespace {

// Run as the person: nothing here changes anything. Each section starts with
// a line "@@ name".
const QString LookScript = QStringLiteral(R"SH(export LANG=C LC_ALL=C
since=$(date -d "-14 days" +%Y-%m-%d 2>/dev/null)
echo "@@ snapper"
command -v snapper >/dev/null 2>&1 && [ -f /etc/snapper/configs/root ] && echo yes
# The restore points, for a change of ours that never reached its "after"
# one: cut off, as by the power going, though pacman's log may not have kept
# a line of it (0.2.test4 D4). The start, to tell one still running.
echo "@@ points"
command -v snapper >/dev/null 2>&1 && [ -f /etc/snapper/configs/root ] && snapper -c root --jsonout list 2>/dev/null
echo "@@ boot"
awk '/^btime / { print $2 }' /proc/stat 2>/dev/null
# inputOS's own record of an update still open, and pacman's last command:
# inside the restore point a cut sends the PC to, snapper can't list (its
# root is no btrfs subvolume), but these two are kept outside every restore
# point (0.2.test5 D4).
echo "@@ guard"
cat /var/lib/inputos/update-open 2>/dev/null
echo "@@ last-run"
[ -r /var/log/pacman.log ] && grep -a '\[PACMAN\] Running ' /var/log/pacman.log | tail -n 1
# pacman's changes since, less the system's own setting up: the installer
# runs pacman from outside on the new system's folder (pacstrap's
# "pacman -r /mnt"), and that is no change the person made (0.2.test3 R1b).
ours() {
    # Each transaction ends its own: a tool that logs no Running line
    # (PackageKit, pamac) right after the installer still counts.
    grep -a -e '\[PACMAN\] Running ' -e '\[ALPM\] transaction completed' \
            -e '\[ALPM\] \(installed\|upgraded\|removed\|downgraded\|reinstalled\) ' /var/log/pacman.log \
        | awk -v s="[$since" '/\[PACMAN\] Running / { outside = ($0 ~ / (-r|--root|--sysroot)[ =]/); next }
            /\[ALPM\] transaction completed/ { outside = 0; next }
            !outside && $1 >= s'
}
echo "@@ pacman"
[ -r /var/log/pacman.log ] && ours | grep -a '\[ALPM\] \(installed\|upgraded\|removed\|downgraded\|reinstalled\) ' | tail -n 4000
echo "@@ flatpak"
command -v flatpak >/dev/null 2>&1 && flatpak history --since="$since 00:00:00" --columns=time,change,application 2>/dev/null \
    | tail -n 400
# The commit each app came from, to go back to; an older Flatpak without
# these columns leaves this section empty and nothing else.
echo "@@ flatpak-commits"
command -v flatpak >/dev/null 2>&1 && flatpak history --since="$since 00:00:00" \
    --columns=time,change,application,installation,commit,old-commit 2>/dev/null | tail -n 400
echo "@@ settings"
find "${XDG_CONFIG_HOME:-$HOME/.config}" -maxdepth 2 \( -type f -o -type l \) -newermt "$since" -printf '%T@ %P\n' 2>/dev/null \
    | head -n 3000
find "${XDG_DATA_HOME:-$HOME/.local/share}/kscreen" -type f -newermt "$since" -printf '%T@ kscreen/%P\n' 2>/dev/null \
    | head -n 200
echo "@@ failed"
for scope in system user; do
    flag=
    [ "$scope" = user ] && flag=--user
    systemctl $flag --failed --type=service --no-legend --plain 2>/dev/null | awk '{print $1}' | while read -r unit; do
        at=$(systemctl $flag show -p StateChangeTimestamp --value --timestamp=unix "$unit" 2>/dev/null)
        what=$(systemctl $flag show -p Description --value "$unit" 2>/dev/null)
        # What it said last, for whoever helps: one line, its own bars made slashes.
        said=$(journalctl $flag -u "$unit" -n 12 -o cat --no-pager -q 2>/dev/null | tr '|' '/' | tr '\n' '\037')
        echo "$scope|$unit|${at#@}|$said|$what"
    done
done
echo "@@ kernel"
uname -r
# Missing only counts where kernels are installed as packages at all.
if [ -d "/usr/lib/modules/$(uname -r)" ] || [ -z "$(ls -A /usr/lib/modules 2>/dev/null)" ]; then echo present; else echo missing; fi
# The packages still in pacman's cache, where an older version can come back from.
echo "@@ cache"
ls /var/cache/pacman/pkg 2>/dev/null | grep -v '\.sig$' | tail -n 20000
# What went wrong since, for whoever helps.
echo "@@ errors"
journalctl -p 3 --since "$since" -o short-unix --no-pager -q 2>/dev/null | tail -n 300
# The app a package brings, by the name its launcher shows, as
# "package|launcher|Name": for those installed or updated, from what pacman lists; for
# those removed, from the copy in pacman's cache. Last, as the slowest.
echo "@@ apps"
launcher() {
    awk -F= '/^\[/ { entry = ($0 == "[Desktop Entry]") }
        entry && $1 == "Name" && name == "" { name = substr($0, 6) }
        entry && ($1 == "NoDisplay" || $1 == "Hidden") && $2 == "true" { hidden = 1 }
        entry && $1 == "Type" && $2 != "Application" { hidden = 1 }
        END { if (name != "" && !hidden) print name }'
}
if [ -r /var/log/pacman.log ]; then
    added=$(ours | grep -a '\[ALPM\] \(installed\|upgraded\|downgraded\|reinstalled\) ' \
        | awk '{ print $4 }' | sort -u | head -n 4000)
    # Sieved before the shell reads them: a full update lists a file on each
    # of some hundred thousand lines.
    [ -n "$added" ] && pacman -Ql $added 2>/dev/null | grep ' /usr/share/applications/[^/]*\.desktop$' | while read -r pkg path; do
        name=$(launcher < "$path")
        [ -n "$name" ] && echo "$pkg|${path##*/}|$name"
    done
    command -v bsdtar >/dev/null 2>&1 && ours | grep -a '\[ALPM\] removed ' \
        | awk '{ v = $5; gsub(/[()]/, "", v); print $4, v }' | sort -u | head -n 40 \
        | while read -r pkg version; do
            for file in /var/cache/pacman/pkg/"$pkg-$version"-*.pkg.tar.*; do
                case "$file" in *.sig) continue ;; esac
                [ -r "$file" ] || continue
                bsdtar -tf "$file" 2>/dev/null | grep '^usr/share/applications/[^/]*\.desktop$' | while read -r path; do
                    name=$(bsdtar -xOf "$file" "$path" 2>/dev/null | launcher)
                    [ -n "$name" ] && echo "$pkg|${path##*/}|$name"
                done
                break
            done
        done
fi
echo "@@ end"
)SH");

QDateTime logTime(const QString &line)
{
    // pacman's own stamp, "[2026-10-09T21:02:14-0500]", or an older one,
    // "[2026-10-09 21:02]".
    static const QRegularExpression stamp(QStringLiteral(R"(^\[(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d)([+-]\d\d)(\d\d)\])"));
    if (const QRegularExpressionMatch m = stamp.match(line); m.hasMatch())
        return QDateTime::fromString(m.captured(1) + m.captured(2) + QLatin1Char(':') + m.captured(3), Qt::ISODate).toLocalTime();
    static const QRegularExpression old(QStringLiteral(R"(^\[(\d{4}-\d\d-\d\d \d\d:\d\d)\])"));
    if (const QRegularExpressionMatch m = old.match(line); m.hasMatch())
        return QDateTime::fromString(m.captured(1), QStringLiteral("yyyy-MM-dd HH:mm"));
    return {};
}

// flatpak's "Oct  9 21:02:14", in this year unless that is still to come.
QDateTime flatpakTime(const QString &text, const QDateTime &now)
{
    const QStringList parts = text.simplified().split(QLatin1Char(' '));
    if (parts.size() != 3)
        return {};
    const QLocale c = QLocale::c();
    for (int year : {now.date().year(), now.date().year() - 1}) {
        const QDateTime at = c.toDateTime(QStringLiteral("%1 %2 %3 %4").arg(parts.at(0), parts.at(1)).arg(year).arg(parts.at(2)),
                                          QStringLiteral("MMM d yyyy HH:mm:ss"));
        if (at.isValid() && at <= now.addSecs(60))
            return at;
    }
    return {};
}

// "a, b and c", with at most four named and the rest counted.
QString listed(QStringList names, const QString &others = QStringLiteral("more"))
{
    names.removeDuplicates();
    if (names.size() > 4) {
        const qsizetype rest = names.size() - 3;
        names = names.mid(0, 3);
        names.append(QStringLiteral("%1 %2").arg(rest).arg(others));
    }
    if (names.size() <= 1)
        return names.value(0);
    return names.mid(0, names.size() - 1).join(QStringLiteral(", ")) + QStringLiteral(" and ") + names.last();
}

QString lowerFirst(QString text)
{
    if (!text.isEmpty() && !text.startsWith(QLatin1String("I ")))
        text[0] = text.at(0).toLower();
    return text;
}

// "on Thursday", "today", "yesterday".
QString onDay(const QDate &day, const QDate &today)
{
    const QString words = RecentChanges::dayWords(day, today);
    if (day == today || day == today.addDays(-1))
        return words.toLower();
    return QStringLiteral("on ") + words;
}

// Each package's app by the name its launcher shows, from the look's
// "package|launcher|Name" lines. Where a package brings several, the launcher
// named after the package says it best: elisa's org.kde.elisa.desktop.
QHash<QString, QString> appNames(const QStringList &lines)
{
    // The launcher named as the package is its name; else, where it brings
    // several, the words they all begin with: LibreOffice's Writer, Calc and
    // Base are "LibreOffice", never the first of them (0.2.test4 D4).
    QHash<QString, QString> names;
    QHash<QString, QStringList> all;
    QSet<QString> matched;
    for (const QString &line : lines) {
        const QStringList parts = line.split(QLatin1Char('|'));
        if (parts.size() < 3 || parts.at(0).isEmpty() || parts.at(2).trimmed().isEmpty())
            continue;
        const QString &package = parts.at(0);
        const QString name = parts.mid(2).join(QLatin1Char('|')).trimmed();
        const QString launcher = parts.at(1).section(QLatin1Char('.'), 0, -2).toLower();
        const bool own = launcher == package || launcher.endsWith(QLatin1Char('.') + package);
        if (matched.contains(package))
            continue;
        if (own) {
            names.insert(package, name);
            matched.insert(package);
        } else if (!all.value(package).contains(name)) {
            all[package].append(name);
        }
    }
    for (auto it = all.cbegin(); it != all.cend(); ++it) {
        if (matched.contains(it.key()))
            continue;
        QStringList shared = it.value().first().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        for (const QString &name : it.value()) {
            const QStringList words = name.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            qsizetype n = 0;
            while (n < shared.size() && n < words.size() && shared.at(n) == words.at(n))
                ++n;
            shared = shared.mid(0, n);
        }
        names.insert(it.key(), shared.isEmpty() ? it.value().first() : shared.join(QLatin1Char(' ')));
    }
    return names;
}

// App parts and runtimes a person never installed by name.
bool flatpakPart(const QString &id)
{
    static const QRegularExpression part(QStringLiteral(R"(\.(Platform|Sdk|GL|GL32|Locale|Debug|Sources|KStyle|PlatformTheme|Gtk3theme|openh264|ffmpeg-full|Codecs|VAAPI)(\.|$))"));
    return part.match(id).hasMatch() || id.startsWith(QLatin1String("org.freedesktop.")) || id.startsWith(QLatin1String("org.gtk.Gtk3theme"));
}

// What a service said last that says why, past systemd's own lines about
// starting and stopping it.
QString lastWords(const QStringList &log)
{
    static const QRegularExpression systemd(QStringLiteral(
        R"(^(Started|Stopped|Starting|Stopping|Failed to start|Scheduled restart|Start request repeated)|: (Main process exited|Failed with result|Consumed|Scheduled restart|Deactivated))"));
    for (qsizetype i = log.size() - 1; i >= 0; --i) {
        const QString line = log.at(i).trimmed();
        if (!line.isEmpty() && !systemd.match(line).hasMatch())
            return line.size() > 120 ? line.left(117) + QStringLiteral("...") : line;
    }
    return {};
}

// What went wrong in the two days after a moment, from the journal's
// errors, each said once: "Errors since: none recorded" when there were none.
QString errorsAfter(const QStringList &lines, const QDateTime &from)
{
    static const QRegularExpression line(QStringLiteral(R"(^(\d+)(?:\.\d+)?\s+\S+\s+([^:\[]+)(?:\[\d+\])?:\s*(.*)$)"));
    QStringList said;
    for (const QString &each : lines) {
        const QRegularExpressionMatch m = line.match(each);
        if (!m.hasMatch())
            continue;
        const QDateTime at = QDateTime::fromSecsSinceEpoch(m.captured(1).toLongLong());
        if (at < from || at > from.addDays(2))
            continue;
        const QString words = QStringLiteral("- %1: %2").arg(m.captured(2).trimmed(), m.captured(3).trimmed());
        if (!said.contains(words))
            said.append(words);
        if (said.size() >= 6)
            break;
    }
    if (said.isEmpty())
        return QStringLiteral("Errors since: none recorded.");
    return QStringLiteral("Errors since:\n") + said.join(QLatin1Char('\n'));
}

} // namespace

QVariantMap RecentChanges::Item::toMap(const QDate &today) const
{
    return {{QStringLiteral("id"), id},
            {QStringLiteral("at"), when.isValid() ? when.toUTC().toString(Qt::ISODate) : QString()},
            {QStringLiteral("way"), way()},
            {QStringLiteral("day"), dayWords(day, today)},
            {QStringLiteral("date"), day.toString(Qt::ISODate)},
            {QStringLiteral("kind"), kind},
            {QStringLiteral("title"), title},
            {QStringLiteral("detail"), detail},
            {QStringLiteral("action"), action},
            {QStringLiteral("actionLabel"), actionLabel},
            {QStringLiteral("change"), change},
            {QStringLiteral("question"), question},
            {QStringLiteral("help"), help.isEmpty() ? question : help},
            {QStringLiteral("page"), page},
            {QStringLiteral("exact"), exact},
            {QStringLiteral("confirmTitle"), confirmTitle},
            {QStringLiteral("confirmSub"), confirmSub},
            {QStringLiteral("confirmLines"), confirmLines},
            {QStringLiteral("password"), password},
            {QStringLiteral("undone"), undone},
            {QStringLiteral("parts"), parts},
            {QStringLiteral("settings"), settings}};
}

QString RecentChanges::Item::way() const
{
    static const QHash<QString, QString> ways{
        {QStringLiteral("undo"), QStringLiteral("You made it from a card, and Undo puts it back.")},
        {QStringLiteral("putback"), QStringLiteral("The value from before is kept.")},
        {QStringLiteral("goback"), QStringLiteral("It can go back to the version before.")},
        {QStringLiteral("restore"), QStringLiteral("A restore point can take the computer back.")},
        {QStringLiteral("settings"), QStringLiteral("You can change it back in Settings.")},
        {QStringLiteral("start"), QStringLiteral("It can be started again.")},
        {QStringLiteral("restart"), QStringLiteral("A restart finishes it.")},
        {QStringLiteral("protector"), QStringLiteral("Protector has the rest.")},
        {QStringLiteral("ask"), QStringLiteral("There is no automatic way back for this one.")},
    };
    if (action.isEmpty() && kind == QLatin1String("own"))
        return undone ? QStringLiteral("You undid it, so there is nothing left to put back.")
             : since ? QStringLiteral("You chose something else since, so Undo is gone. The newer change has its own way back.")
                      : QStringLiteral("It can't be undone from here.");
    return ways.value(action);
}

// The running desktop writes these files itself, and more beside: a screen's
// place with its scale, or a wallpaper's address in its own way.
static bool byDesktop(const SettingsChange &change)
{
    static const QStringList written{QStringLiteral("kwinoutputconfig.json"), QStringLiteral("kglobalshortcutsrc"),
                                     QStringLiteral("plasma-org.kde.plasma.desktop-appletsrc")};
    return written.contains(change.file);
}

// Whether a change of the settings was written by putting one back here, or
// by that one's Undo. nullopt where the files can't tell: then only the time
// says it.
static std::optional<bool> writtenByPutBack(const SettingsChange &change, const ChangeRunner::Record &record)
{
    if (!record.proposal.title.startsWith(QLatin1String("Put back")))
        return std::nullopt;
    const auto near = [&change](const QDateTime &at) { return at.isValid() && qAbs(at.secsTo(change.when)) <= 60; };
    const auto by = [&change](const QString &command) {
        if (SettingRows::sets(command, change))
            return SettingRows::writes(command, change);
        // A look brings its own half of the icons, and Plasma's tool may
        // write an accent beside the colors.
        static const QRegularExpression half(QStringLiteral("[-_ ](dark|light)$"), QRegularExpression::CaseInsensitiveOption);
        return (command.contains(QLatin1String("shuffle-setup look ")) && change.file == QLatin1String("kdeglobals")
                && change.group == QLatin1String("Icons") && QString(change.before).remove(half).compare(QString(change.after).remove(half), Qt::CaseInsensitive) == 0)
            || ((command.contains(QLatin1String("shuffle-setup look ")) || command.contains(QLatin1String("plasma-apply-colorscheme ")))
                && change.file == QLatin1String("kdeglobals") && change.key.contains(QLatin1String("Accent")));
    };
    if ((near(record.made) && by(record.proposal.command)) || (near(record.undone) && by(record.proposal.undo)))
        return true;
    if (byDesktop(change) && (near(record.made) || near(record.undone)))
        return std::nullopt;
    return false;
}

// Whether a setting that a change made here has been changed again since, so
// that undoing it would take the newer choice away.
static bool changedSince(const ChangeRunner::Record &record, const QList<SettingsChange> &changes)
{
    if (record.status != QLatin1String("done") || !record.made.isValid())
        return false;
    QMap<QString, SettingsChange> last;
    for (const SettingsChange &change : changes) {
        // What the desktop makes of a value takes it a moment.
        if (record.made.secsTo(change.when) >= (byDesktop(change) ? 60 : 0) && SettingRows::sets(record.proposal.command, change))
            last.insert(change.file + QLatin1Char('/') + change.group + QLatin1Char('/') + change.key, change);
    }
    return std::any_of(last.cbegin(), last.cend(), [&record](const SettingsChange &change) {
        return !SettingRows::writes(record.proposal.command, change);
    });
}

RecentChanges::RecentChanges(QObject *parent)
    : Chore(parent)
    , m_lookScript(LookScript)
{
}

bool RecentChanges::busy() const
{
    return stage() == QLatin1String("looking") || stage() == QLatin1String("working");
}

QString RecentChanges::dayWords(const QDate &day, const QDate &today)
{
    if (day == today)
        return QStringLiteral("Today");
    if (day == today.addDays(-1))
        return QStringLiteral("Yesterday");
    const QLocale c = QLocale::c();
    if (day > today.addDays(-7))
        return c.dayName(day.dayOfWeek());
    return c.toString(day, QStringLiteral("d MMMM"));
}

QStringList RecentChanges::noticeable(const QMap<QString, QString> &updated)
{
    struct Part {
        QRegularExpression name;
        QString words;
        bool version;
    };
    static const QList<Part> parts{
        {QRegularExpression(QStringLiteral("^plasma-workspace$")), QStringLiteral("the Plasma desktop"), true},
        {QRegularExpression(QStringLiteral("^linux(-zen|-lts|-hardened|-rt|-cachyos[a-z0-9-]*)?$")), QStringLiteral("the Linux kernel"), true},
        {QRegularExpression(QStringLiteral("^mesa$")), QStringLiteral("the graphics drivers"), false},
        {QRegularExpression(QStringLiteral("^nvidia(-open)?(-dkms)?$|^nvidia-utils$")), QStringLiteral("the NVIDIA driver"), false},
        {QRegularExpression(QStringLiteral("^linux-firmware$")), QStringLiteral("the devices' firmware"), false},
        {QRegularExpression(QStringLiteral("^systemd$")), QStringLiteral("the system's core services"), false},
        {QRegularExpression(QStringLiteral("^pipewire$")), QStringLiteral("sound"), false},
        {QRegularExpression(QStringLiteral("^networkmanager$")), QStringLiteral("the network"), false},
        {QRegularExpression(QStringLiteral("^bluez$")), QStringLiteral("Bluetooth"), false},
        {QRegularExpression(QStringLiteral("^cups$")), QStringLiteral("printing"), false},
        {QRegularExpression(QStringLiteral("^firefox$")), QStringLiteral("Firefox"), false},
        {QRegularExpression(QStringLiteral("^chromium$")), QStringLiteral("Chromium"), false},
        {QRegularExpression(QStringLiteral("^google-chrome$")), QStringLiteral("Chrome"), false},
        {QRegularExpression(QStringLiteral("^thunderbird$")), QStringLiteral("Thunderbird"), false},
        {QRegularExpression(QStringLiteral("^libreoffice-(fresh|still)$")), QStringLiteral("LibreOffice"), false},
        {QRegularExpression(QStringLiteral("^steam$")), QStringLiteral("Steam"), false},
        {QRegularExpression(QStringLiteral("^vlc$")), QStringLiteral("VLC"), false},
    };
    static const QRegularExpression release(QStringLiteral(R"(^(\d+(\.\d+)*))"));
    QStringList said;
    for (const Part &part : parts) {
        for (auto it = updated.cbegin(); it != updated.cend(); ++it) {
            if (!part.name.match(it.key()).hasMatch())
                continue;
            const QString version = release.match(it.value()).captured(1);
            const QString words = part.version && !version.isEmpty() ? QStringLiteral("%1 %2").arg(part.words, version) : part.words;
            if (!said.contains(words))
                said.append(words);
            break;
        }
    }
    return said;
}

QString RecentChanges::settingsName(const QString &file)
{
    static const QMap<QString, QString> names{
        {QStringLiteral("kdeglobals"), QStringLiteral("Look, colors and fonts")},
        {QStringLiteral("kwinrc"), QStringLiteral("Windows and effects")},
        {QStringLiteral("kwinrulesrc"), QStringLiteral("Window rules")},
        {QStringLiteral("plasma-org.kde.plasma.desktop-appletsrc"), QStringLiteral("Panels and desktop widgets")},
        {QStringLiteral("plasmarc"), QStringLiteral("Plasma style")},
        {QStringLiteral("kcminputrc"), QStringLiteral("Mouse, touchpad and pointer")},
        {QStringLiteral("touchpadxlibinputrc"), QStringLiteral("Mouse, touchpad and pointer")},
        {QStringLiteral("kxkbrc"), QStringLiteral("Keyboard layout")},
        {QStringLiteral("kglobalshortcutsrc"), QStringLiteral("Keyboard shortcuts")},
        {QStringLiteral("powerdevilrc"), QStringLiteral("Power and sleep")},
        {QStringLiteral("powermanagementprofilesrc"), QStringLiteral("Power and sleep")},
        {QStringLiteral("kscreenlockerrc"), QStringLiteral("Screen lock")},
        {QStringLiteral("bluedevilglobalrc"), QStringLiteral("Bluetooth")},
        {QStringLiteral("plasmanotifyrc"), QStringLiteral("Notifications")},
        {QStringLiteral("mimeapps.list"), QStringLiteral("Default apps")},
        {QStringLiteral("kcmfonts"), QStringLiteral("Look, colors and fonts")},
        {QStringLiteral("baloofilerc"), QStringLiteral("File search")},
        {QStringLiteral("kwalletrc"), QStringLiteral("Password storage")},
        {QStringLiteral("kaccessrc"), QStringLiteral("Accessibility")},
        {QStringLiteral("ktimezonedrc"), QStringLiteral("Date and time")},
        {QStringLiteral("plasma-localerc"), QStringLiteral("Language and region")},
        {QStringLiteral("kwinoutputconfig.json"), QStringLiteral("Displays")},
    };
    if (file.startsWith(QLatin1String("kscreen/")))
        return QStringLiteral("Displays");
    if (file.startsWith(QLatin1String("autostart/")))
        return QStringLiteral("Apps that start at sign-in");
    if (file.startsWith(QLatin1String("systemd/user/")))
        return QStringLiteral("Background services");
    return names.value(file);
}

RecentChanges::Look RecentChanges::readLook(const QString &output, const QList<ChangeRunner::Record> &records, const QDateTime &now,
                                            const QList<SettingRow> &settings, const QDateTime &keptSince, const QSet<QString> &newer)
{
    const QMap<QString, QStringList> found = sections(output);
    const QDate today = now.toLocalTime().date();
    const QDate since = today.addDays(-Days);
    Look look;
    look.whole = found.contains(QStringLiteral("end"));
    look.restorePoints = found.value(QStringLiteral("snapper")).contains(QStringLiteral("yes"));
    const QString backAction = look.restorePoints ? QStringLiteral("restore") : QStringLiteral("ask");
    const QString backLabel = look.restorePoints ? QStringLiteral("Go back") : QStringLiteral("Ask about it");

    // Changes made from Do it cards.
    for (const ChangeRunner::Record &record : records) {
        if (!record.made.isValid() || record.made.date() < since || record.status == QLatin1String("making"))
            continue;
        Item item;
        item.id = QStringLiteral("own-") + record.id;
        item.day = record.made.date();
        item.when = record.made;
        item.kind = QStringLiteral("own");
        item.title = record.proposal.title;
        item.change = record.id;
        item.undone = record.status == QLatin1String("undone");
        // The person's own Put back, from here or from Core's corner, says so.
        const bool back = record.proposal.title.startsWith(QLatin1String("Put back"));
        item.password = record.pre > 0 && record.post > record.pre;
        if (record.status == QLatin1String("undone") && back) {
            item.detail = QStringLiteral("Undone %1").arg(lowerFirst(dayWords(record.undone.date(), today)));
        } else if (record.status == QLatin1String("done") && back) {
            item.detail = QStringLiteral("You put it back");
        } else if (record.status == QLatin1String("undone")) {
            item.detail = QStringLiteral("Put back %1").arg(lowerFirst(dayWords(record.undone.date(), today)));
        } else if (record.status == QLatin1String("failed")) {
            item.detail = QStringLiteral("Tried from a card, and it didn't work");
        } else if (record.status == QLatin1String("undoFailed")) {
            item.detail = QStringLiteral("Made from a card; putting it back didn't work");
        } else {
            item.detail = QStringLiteral("Made from a card you approved, at %1").arg(SettingRows::timeWords(record.made));
        }
        item.since = newer.contains(record.id);
        if (item.since)
            item.detail = QStringLiteral("Changed again since");
        if (record.canUndo() && !item.since) {
            item.action = QStringLiteral("undo");
            item.actionLabel = QStringLiteral("Undo");
            item.confirmTitle = QStringLiteral("Undo it?");
            item.confirmSub = QStringLiteral("%1, made %2 at %3.%4")
                                  .arg(item.title, onDay(item.day, today), SettingRows::timeWords(record.made),
                                       item.password ? QStringLiteral(" Needs your password.") : QString());
        }
        look.items.append(item);
    }

    // What the package manager did, a day at a time.
    const QStringList cache = found.value(QStringLiteral("cache"));
    const QStringList errors = found.value(QStringLiteral("errors"));
    const QString restoreWords = look.restorePoints ? QStringLiteral("This computer takes restore points, so the restore point "
                                                                     "from before can put it all back.")
                                                    : QStringLiteral("This computer has no restore points.");
    {
        // A package is said by its app's name, "Elisa", or a known one's,
        // "VLC"; one with no app is a part of the system, named only in the
        // details for whoever helps.
        const QHash<QString, QString> apps = appNames(found.value(QStringLiteral("apps")));
        const auto appName = [&apps](const QString &package) {
            if (const auto it = apps.constFind(package); it != apps.cend())
                return it.value();
            const QString known = noticeable({{package, QString()}}).value(0);
            return known.startsWith(QLatin1String("the ")) || known == QLatin1String("sound") || known == QLatin1String("printing")
                    || known == QLatin1String("Bluetooth")
                ? QString()
                : known;
        };
        const auto partsWords = [](qsizetype n, const QString &done) {
            return n == 1 ? QStringLiteral("1 part of the system %1").arg(done)
                          : QStringLiteral("%1 parts of the system %2").arg(n).arg(done);
        };
        struct Day {
            QMap<QString, QString> updated;
            // Each package's "old -> new", or the version installed or removed.
            QMap<QString, QString> versions;
            QStringList installed;
            QStringList parts;
            QStringList removed;
            QDateTime first;
            // The last update, install and removal of the day.
            QDateTime lastUpdate;
            QDateTime lastInstall;
            QDateTime lastRemoval;
        };
        QMap<QDate, Day> days;
        static const QRegularExpression entry(QStringLiteral(R"(\[ALPM\] (installed|upgraded|removed|downgraded|reinstalled) (\S+) \((.*)\)\s*$)"));
        for (const QString &line : found.value(QStringLiteral("pacman"))) {
            const QDateTime at = logTime(line);
            const QRegularExpressionMatch m = entry.match(line);
            if (!at.isValid() || !m.hasMatch() || at.date() < since || at.date() > today)
                continue;
            Day &day = days[at.date()];
            if (!day.first.isValid() || at < day.first)
                day.first = at;
            const QString what = m.captured(1);
            const QString name = m.captured(2);
            const QString versions = m.captured(3);
            day.versions.insert(name, versions);
            if (what == QLatin1String("upgraded") || what == QLatin1String("downgraded") || what == QLatin1String("reinstalled")) {
                day.updated.insert(name, versions.section(QStringLiteral(" -> "), -1));
                day.lastUpdate = at;
            } else if (what == QLatin1String("installed")) {
                day.lastInstall = at;
                if (day.installed.contains(name))
                    continue;
                if (!appName(name).isEmpty())
                    day.installed.append(name);
                else if (!day.parts.contains(name))
                    day.parts.append(name);
            } else {
                day.lastRemoval = at;
                if (!day.removed.contains(name))
                    day.removed.append(name);
            }
        }
        // Each package with its versions, as "mesa 26.1.2-1 to 26.1.3-1".
        const auto versionLines = [](const Day &day, const QStringList &names) {
            QStringList lines;
            for (const QString &name : names) {
                if (lines.size() >= 60) {
                    lines.append(QStringLiteral("- and %1 more").arg(names.size() - 60));
                    break;
                }
                lines.append(QStringLiteral("- %1 %2").arg(name, QString(day.versions.value(name)).replace(QStringLiteral(" -> "), QStringLiteral(" to "))));
            }
            return lines.join(QLatin1Char('\n'));
        };
        // The same for a place that shows and searches them all: known parts
        // by their names, first, and versions without the packager's number
        // where that isn't what changed.
        const auto partList = [&apps](const Day &day, const QStringList &names) {
            QStringList known;
            QStringList rest;
            const auto shortened = [](const QString &version) {
                static const QRegularExpression packaging(QStringLiteral(R"(^(\d+:)?(.+?)-[\d.]+$)"));
                const QRegularExpressionMatch m = packaging.match(version);
                return m.hasMatch() ? m.captured(2) : version;
            };
            for (const QString &name : names) {
                QString said = apps.value(name);
                if (said.isEmpty())
                    said = noticeable({{name, QString()}}).value(0);
                if (said.startsWith(QLatin1String("the ")))
                    said.remove(0, 4);
                if (!said.isEmpty())
                    said[0] = said.at(0).toUpper();
                const QString versions = day.versions.value(name);
                const bool both = versions.contains(QLatin1String(" -> "));
                QString before = both ? versions.section(QStringLiteral(" -> "), 0, 0) : day.removed.contains(name) ? versions : QString();
                QString after = both ? versions.section(QStringLiteral(" -> "), 1) : day.removed.contains(name) ? QString() : versions;
                if (shortened(before) != shortened(after)) {
                    before = shortened(before);
                    after = shortened(after);
                }
                const QString full = said.isEmpty() || said.compare(name, Qt::CaseInsensitive) == 0 ? (said.isEmpty() ? name : said)
                                                                                                 : QStringLiteral("%1 (%2)").arg(said, name);
                (said.isEmpty() ? rest : known).append(QStringList{full, before, after}.join(QLatin1Char('\t')));
            }
            return known + rest;
        };
        // How many of the versions from before are still in pacman's cache.
        const auto inCache = [&cache](const QString &name, const QString &version) {
            const QString prefix = name + QLatin1Char('-') + version + QLatin1Char('-');
            return std::any_of(cache.cbegin(), cache.cend(), [&prefix](const QString &file) { return file.startsWith(prefix); });
        };
        const auto cacheWords = [&inCache](const Day &day, const QStringList &names, bool old) {
            int kept = 0;
            for (const QString &name : names) {
                const QString versions = day.versions.value(name);
                if (inCache(name, old ? versions.section(QStringLiteral(" -> "), 0, 0) : versions))
                    ++kept;
            }
            const QString which = old ? QStringLiteral("the versions from before") : QStringLiteral("them");
            if (kept == 0)
                return QStringLiteral("None of %1 are left in the package cache, /var/cache/pacman/pkg.").arg(which);
            if (kept == names.size())
                return QStringLiteral("All of %1 are still in the package cache, /var/cache/pacman/pkg, so each can be put back.").arg(which);
            return QStringLiteral("%1 of %2 are still in the package cache, /var/cache/pacman/pkg.").arg(kept).arg(names.size());
        };
        for (auto it = days.cbegin(); it != days.cend(); ++it) {
            const QDate &date = it.key();
            const Day &day = it.value();
            const QString key = date.toString(Qt::ISODate);
            const QString after = errorsAfter(errors, day.first);
            if (!day.updated.isEmpty()) {
                const QString at = SettingRows::timeWords(day.lastUpdate);
                QStringList noticed = noticeable(day.updated);
                QStringList brought;
                for (auto updated = day.updated.cbegin(); updated != day.updated.cend(); ++updated) {
                    if (const QString app = apps.value(updated.key()); !app.isEmpty()) {
                        brought.append(app);
                        if (noticeable({{updated.key(), updated.value()}}).isEmpty())
                            noticed.append(app);
                    }
                }
                Item item;
                item.id = QStringLiteral("update-") + key;
                item.day = date;
                item.when = day.lastUpdate;
                item.kind = QStringLiteral("update");
                const qsizetype n = day.updated.size();
                const bool onlyApps = brought.size() == n;
                item.title = onlyApps ? QStringLiteral("Updated %1").arg(listed(brought)) : partsWords(n, QStringLiteral("updated"));
                item.detail = onlyApps ? at
                            : (noticed.isEmpty() ? QStringLiteral("Nothing a person would notice by name")
                                                 : QStringLiteral("Including %1").arg(listed(noticed, QStringLiteral("others"))))
                                  + QStringLiteral(" · ") + at;
                item.parts = partList(day, day.updated.keys());
                item.action = backAction;
                item.actionLabel = backLabel;
                item.question = QStringLiteral("My computer updated %1 parts of the system %2%3. Could that be why "
                                               "something stopped working, and how do I put it right?")
                                    .arg(n)
                                    .arg(onDay(date, today),
                                         noticed.isEmpty() ? QString() : QStringLiteral(", including %1").arg(listed(noticed)));
                item.help = QStringLiteral("My computer updated %1 parts of the system %2 at %3. Something may have stopped "
                                           "working since.\n\nWhat changed, old to new:\n%4\n\nThe way back: %5 %6\n%7\n\n"
                                           "Which of these could be the cause, and how do I put it back?")
                                .arg(n)
                                .arg(onDay(date, today), at, versionLines(day, day.updated.keys()),
                                     cacheWords(day, day.updated.keys(), true), restoreWords, after);
                look.items.append(item);
            }
            if (!day.installed.isEmpty() || !day.parts.isEmpty()) {
                const QString at = SettingRows::timeWords(day.lastInstall);
                QStringList names;
                for (const QString &name : day.installed)
                    names.append(appName(name));
                const QString what = names.isEmpty() ? QString() : listed(names);
                Item item;
                item.id = QStringLiteral("install-") + key;
                item.day = date;
                item.when = day.lastInstall;
                item.kind = QStringLiteral("install");
                item.title = names.isEmpty() ? partsWords(day.parts.size(), QStringLiteral("installed"))
                                             : QStringLiteral("Installed %1").arg(what);
                item.detail = names.isEmpty() || day.parts.isEmpty() ? at
                            : day.parts.size() == 1 ? QStringLiteral("And 1 part of the system · ") + at
                                                    : QStringLiteral("And %1 parts of the system · %2").arg(day.parts.size()).arg(at);
                item.parts = partList(day, day.installed + day.parts);
                item.action = backAction;
                item.actionLabel = backLabel;
                item.question = QStringLiteral("I installed %1 %2. Could that be why something stopped working?")
                                    .arg(names.isEmpty() ? QStringLiteral("some parts of the system") : what, onDay(date, today));
                item.help = QStringLiteral("I installed these on my computer %1 at %2:\n%3\n\nThe way back would be to remove "
                                           "them. %4\n%5\n\nCould that be why something stopped working, and how do I put it right?")
                                .arg(onDay(date, today), at, versionLines(day, day.installed + day.parts), restoreWords, after);
                look.items.append(item);
            }
            if (!day.removed.isEmpty()) {
                const QString at = SettingRows::timeWords(day.lastRemoval);
                QStringList names;
                qsizetype parts = 0;
                for (const QString &name : day.removed) {
                    if (const QString app = appName(name); !app.isEmpty())
                        names.append(app);
                    else
                        ++parts;
                }
                const QString what = names.isEmpty() ? QString() : listed(names, QStringLiteral("others"));
                Item item;
                item.id = QStringLiteral("remove-") + key;
                item.day = date;
                item.when = day.lastRemoval;
                item.kind = QStringLiteral("remove");
                item.title = names.isEmpty() ? partsWords(parts, QStringLiteral("removed")) : QStringLiteral("Removed %1").arg(what);
                item.detail = names.isEmpty() || parts == 0 ? at
                            : parts == 1 ? QStringLiteral("And 1 part of the system · ") + at
                                         : QStringLiteral("And %1 parts of the system · %2").arg(parts).arg(at);
                item.parts = partList(day, day.removed);
                item.action = backAction;
                item.actionLabel = backLabel;
                item.question = QStringLiteral("These were removed from my computer %1: %2. Could that be why something "
                                               "stopped working?").arg(onDay(date, today), day.removed.mid(0, 20).join(QStringLiteral(", ")));
                item.help = QStringLiteral("These were removed from my computer %1 at %2:\n%3\n\nThe way back would be to "
                                           "install them again. %4 %5\n%6\n\nCould that be why something stopped working?")
                                .arg(onDay(date, today), at, versionLines(day, day.removed), cacheWords(day, day.removed, false),
                                     restoreWords, after);
                look.items.append(item);
            }
        }
    }

    // Flatpak apps. One updated from a commit Flathub still keeps has a row
    // of its own, to go back to it; the rest of a day's apps share one.
    {
        struct Back {
            QString installation;
            QString commit;
        };
        QHash<QString, Back> backs;
        static const QRegularExpression hex(QStringLiteral("^[0-9a-f]{64}$"));
        for (const QString &line : found.value(QStringLiteral("flatpak-commits"))) {
            const QStringList words = line.simplified().split(QLatin1Char(' '));
            if (words.size() < 7 || !words.join(QLatin1Char(' ')).contains(QLatin1String("update")))
                continue;
            const QDateTime at = flatpakTime(words.mid(0, 3).join(QLatin1Char(' ')), now);
            const QString old = words.constLast();
            if (!at.isValid() || !hex.match(old).hasMatch() || !hex.match(words.at(words.size() - 2)).hasMatch())
                continue;
            const QString installation = words.at(words.size() - 3);
            const QString app = words.at(words.size() - 4);
            backs.insert(app + QLatin1Char('@') + QString::number(at.toSecsSinceEpoch()), {installation, old});
        }
        struct Day {
            QStringList updated;
            QStringList installed;
            QStringList removed;
            QDateTime last;
        };
        QMap<QDate, Day> days;
        for (const QString &line : found.value(QStringLiteral("flatpak"))) {
            // "Oct  9 21:02:14  deploy update  org.mozilla.firefox": the time,
            // what was done, in words, and the app.
            static const QRegularExpression row(QStringLiteral(R"(^\s*(\w{3}\s+\d{1,2}\s+\d\d:\d\d:\d\d)\s+(.+?)\s+(\S+)\s*$)"));
            const QRegularExpressionMatch m = row.match(line);
            if (!m.hasMatch())
                continue;
            const QDateTime at = flatpakTime(m.captured(1), now);
            const QString change = m.captured(2);
            const QString id = m.captured(3);
            if (!at.isValid() || at.date() < since || flatpakPart(id))
                continue;
            if (change.contains(QLatin1String("update")) && !change.contains(QLatin1String("install"))) {
                const auto back = backs.constFind(id + QLatin1Char('@') + QString::number(at.toSecsSinceEpoch()));
                if (back != backs.cend()) {
                    Item item;
                    item.id = QStringLiteral("app-") + id + QLatin1Char('-') + QString::number(at.toSecsSinceEpoch());
                    item.day = at.date();
                    item.when = at;
                    item.kind = QStringLiteral("apps");
                    item.title = QStringLiteral("%1 updated").arg(SettingRows::flatpakName(id));
                    item.detail = QStringLiteral("From Flathub · %1").arg(SettingRows::timeWords(at));
                    item.action = QStringLiteral("goback");
                    item.actionLabel = QStringLiteral("Go back");
                    item.app = id;
                    item.installation = back->installation;
                    item.commit = back->commit;
                    item.password = back->installation != QLatin1String("user");
                    item.confirmTitle = QStringLiteral("Go back to the %1 you had before?").arg(SettingRows::flatpakName(id));
                    item.confirmSub = QStringLiteral("It updated %1 at %2.%3")
                                          .arg(onDay(at.date(), today), SettingRows::timeWords(at),
                                               item.password ? QStringLiteral(" Needs your password.") : QString());
                    item.confirmLines = {QStringLiteral("The version before\n%1 as it was before %2").arg(SettingRows::flatpakName(id), SettingRows::timeWords(at)),
                                         QStringLiteral("Undo\nYour next update brings the new version again")};
                    item.question = QStringLiteral("%1 (%2), a Flathub app, updated on my computer %3 at %4. Could that be "
                                                   "why something stopped working?")
                                        .arg(SettingRows::flatpakName(id), id, onDay(at.date(), today), SettingRows::timeWords(at));
                    item.help = item.question + QStringLiteral("\n\nThe way back: flatpak update --commit=%1 %2").arg(back->commit, id);
                    item.exact = {QStringLiteral("flatpak update --%1 --commit=%2 %3").arg(back->installation, back->commit, id)};
                    look.items.append(item);
                    continue;
                }
            }
            Day &day = days[at.date()];
            day.last = std::max(day.last, at);
            if (change.contains(QLatin1String("uninstall")))
                day.removed.append(SettingRows::flatpakName(id));
            else if (change.contains(QLatin1String("install")))
                day.installed.append(SettingRows::flatpakName(id));
            else if (change.contains(QLatin1String("update")))
                day.updated.append(SettingRows::flatpakName(id));
        }
        for (auto it = days.cbegin(); it != days.cend(); ++it) {
            const Day &day = it.value();
            QStringList said;
            if (!day.updated.isEmpty())
                said.append(QStringLiteral("updated %1").arg(listed(day.updated)));
            if (!day.installed.isEmpty())
                said.append(QStringLiteral("installed %1").arg(listed(day.installed)));
            if (!day.removed.isEmpty())
                said.append(QStringLiteral("removed %1").arg(listed(day.removed)));
            if (said.isEmpty())
                continue;
            Item item;
            item.id = QStringLiteral("apps-") + it.key().toString(Qt::ISODate);
            item.day = it.key();
            item.when = day.last;
            item.kind = QStringLiteral("apps");
            item.title = QStringLiteral("Apps from Flathub");
            QString detail = said.join(QStringLiteral("; "));
            detail[0] = detail.at(0).toUpper();
            item.detail = detail + QStringLiteral(" · ") + SettingRows::timeWords(day.last);
            item.action = QStringLiteral("ask");
            item.actionLabel = QStringLiteral("Copy for help");
            item.question = QStringLiteral("These Flathub apps changed on my computer %1: %2. Could that be why something "
                                           "stopped working?").arg(onDay(it.key(), today), said.join(QStringLiteral("; ")));
            item.help = item.question + QStringLiteral(" The last change was at %1.").arg(SettingRows::timeWords(day.last));
            look.items.append(item);
        }
    }

    // The desktop's settings. Since Core began keeping copies of them, each
    // change is a row of its own, in words, with its way back; before then a
    // file can only be named, by the day it was last written.
    {
        QMap<QDate, QStringList> days;
        QMap<QDate, QDateTime> last;
        for (const QString &line : found.value(QStringLiteral("settings"))) {
            const qsizetype space = line.indexOf(QLatin1Char(' '));
            if (space < 0)
                continue;
            bool ok = false;
            const double seconds = line.left(space).toDouble(&ok);
            const QString name = settingsName(line.mid(space + 1));
            if (!ok || name.isEmpty())
                continue;
            const QDateTime at = QDateTime::fromSecsSinceEpoch(qint64(seconds));
            if (at.date() < since || at.date() > today || (keptSince.isValid() && at >= keptSince))
                continue;
            if (!days[at.date()].contains(name))
                days[at.date()].append(name);
            last[at.date()] = std::max(last.value(at.date()), at);
        }
        for (auto it = days.cbegin(); it != days.cend(); ++it) {
            QStringList names = it.value();
            std::sort(names.begin(), names.end());
            Item item;
            item.id = QStringLiteral("settings-") + it.key().toString(Qt::ISODate);
            item.day = it.key();
            item.when = last.value(it.key());
            item.kind = QStringLiteral("settings");
            // A settings file is written by the person's own changes and, for
            // some, by the desktop keeping its state, so the card says both.
            item.title = QStringLiteral("Settings saved by you or the desktop");
            item.detail = names.join(QStringLiteral(" · "));
            item.action = QStringLiteral("ask");
            item.actionLabel = QStringLiteral("Copy for help");
            item.question = QStringLiteral("These settings changed on my computer %1: %2. What do they control, and how "
                                           "can I put one back?").arg(onDay(it.key(), today), names.join(QStringLiteral(", ")));
            item.help = item.question + QStringLiteral(" They were saved before %1 kept copies of them, so what changed in "
                                                       "them isn't known; the last was saved at %2.")
                                            .arg(productName(), SettingRows::timeWords(item.when));
            look.items.append(item);
        }
    }
    for (const SettingRow &row : settings) {
        if (!row.when.isValid() || row.when.date() < since || row.when.date() > today)
            continue;
        // Written by a change from a card here, which has its own row.
        const bool own = std::any_of(records.cbegin(), records.cend(), [&row](const ChangeRunner::Record &record) {
            const QString touched = record.proposal.command + QLatin1Char(' ') + record.proposal.undo;
            const SettingsChange &c = row.changes.constFirst();
            // Chosen again right after a put back, it is the person's own.
            if (const std::optional<bool> wrote = writtenByPutBack(c, record))
                return *wrote;
            const bool same = touched.contains(c.file)
                || (c.file == QLatin1String("kwinoutputconfig.json") && touched.contains(QLatin1String("kscreen-doctor")))
                || (c.file == QLatin1String("kglobalshortcutsrc") && touched.contains(QLatin1String("--set-shortcut")))
                || (c.key == QLatin1String("ColorScheme") && touched.contains(QLatin1String("plasma-apply-colorscheme")))
                || (c.key == QLatin1String("Image") && touched.contains(QLatin1String("plasma-apply-wallpaperimage")));
            const auto near = [&row](const QDateTime &at) { return at.isValid() && qAbs(at.secsTo(row.when)) <= 60; };
            return same && (near(record.made) || near(record.undone));
        });
        if (own)
            continue;
        Item item;
        item.id = row.id;
        item.day = row.when.date();
        item.when = row.when;
        item.kind = QStringLiteral("settings");
        item.title = row.title;
        item.detail = row.detail;
        item.page = row.page;
        item.exact = row.exact;
        for (const SettingsChange &change : row.changes) {
            const SettingRows::Sides sides = SettingRows::sides(change);
            item.settings.append(QVariantMap{{QStringLiteral("id"), SettingRows::partId(row.id, change)},
                                             {QStringLiteral("title"), SettingRows::words(change).title},
                                             {QStringLiteral("name"), SettingRows::name(change)},
                                             {QStringLiteral("back"), row.back.contains(SettingRows::partId(row.id, change))},
                                             {QStringLiteral("was"), sides.was},
                                             {QStringLiteral("now"), sides.now},
                                             {QStringLiteral("show"), sides.show},
                                             {QStringLiteral("wasValue"), sides.wasValue},
                                             {QStringLiteral("nowValue"), sides.nowValue},
                                             {QStringLiteral("putBack"), SettingRows::canPutBack(change, QStringLiteral("split-rock"))}});
        }
        item.question = row.question;
        item.help = row.question + QStringLiteral("\n\nExactly, in ~/.config:\n- ") + row.exact.join(QStringLiteral("\n- "));
        if (row.alreadyBack) {
            item.detail += QStringLiteral(" · Back as it was");
        } else if (row.way == QLatin1String("putback")) {
            item.action = QStringLiteral("putback");
            item.actionLabel = QStringLiteral("Put back");
            item.putBack = row.putBack;
            item.confirmTitle = QStringLiteral("Put it back as it was?");
            item.confirmSub = QStringLiteral("%1, at %2 %3. No password needed.")
                                  .arg(row.title, SettingRows::timeWords(row.when), onDay(row.when.date(), today));
            item.confirmLines = {QStringLiteral("%1\nGoes back as it was before %2").arg(row.putBack.what, SettingRows::timeWords(row.when)),
                                 QStringLiteral("Undo\nWhat changed keeps it, with Undo, like every change from a card")};
        } else if (row.way == QLatin1String("settings")) {
            item.action = QStringLiteral("settings");
            item.actionLabel = QStringLiteral("Open in Settings");
        } else {
            item.action = QStringLiteral("ask");
            item.actionLabel = QStringLiteral("Copy for help");
        }
        look.items.append(item);
    }

    // Background services that stopped working, each with what it said last.
    for (const QString &line : found.value(QStringLiteral("failed"))) {
        const QStringList parts = line.split(QLatin1Char('|'));
        if (parts.size() < 5 || parts.at(1).isEmpty())
            continue;
        const QString unit = parts.at(1);
        const QStringList log = parts.at(3).split(QChar(0x1f), Qt::SkipEmptyParts);
        const QString what = parts.mid(4).join(QLatin1Char('|')).trimmed();
        bool ok = false;
        const qint64 seconds = parts.at(2).toLongLong(&ok);
        const QDateTime at = ok && seconds > 0 ? QDateTime::fromSecsSinceEpoch(seconds) : now;
        const bool system = parts.at(0) != QLatin1String("user");
        const QString name = what.isEmpty() || what == unit ? unit : what;
        Item item;
        item.id = QStringLiteral("service-") + unit;
        item.day = std::max(at.date(), since);
        item.when = at;
        item.kind = QStringLiteral("service");
        item.title = QStringLiteral("Stopped working: %1").arg(name);
        const QString said = lastWords(log);
        item.detail = said.isEmpty() ? (system ? QStringLiteral("A background service, %1").arg(unit)
                                               : QStringLiteral("A background service of yours, %1").arg(unit))
                                     : QStringLiteral("Said \"%1\"").arg(said);
        item.detail += QStringLiteral(" · ") + SettingRows::timeWords(at);
        item.unit = unit;
        item.systemUnit = system;
        item.password = system;
        item.action = QStringLiteral("start");
        item.actionLabel = QStringLiteral("Start it again");
        item.confirmTitle = QStringLiteral("Start %1 again?").arg(name);
        item.confirmSub = QStringLiteral("It stopped %1 at %2.%3")
                              .arg(onDay(item.day, today), SettingRows::timeWords(at),
                                   system ? QStringLiteral(" It's part of the system, so it needs your password.")
                                          : QStringLiteral(" No password needed."));
        item.confirmLines = {said.isEmpty() ? QStringLiteral("It said nothing about why") : QStringLiteral("What it said last\n%1").arg(said),
                             QStringLiteral("Nothing to undo\nIt only starts the service again")};
        item.exact = log;
        item.question = QStringLiteral("The background service %1%2 stopped working on my computer %3. What does it do, "
                                       "and can you get it working again?")
                            .arg(unit, what.isEmpty() || what == unit ? QString() : QStringLiteral(" (%1)").arg(what),
                                 onDay(item.day, today));
        item.help = QStringLiteral("The background service %1%2 stopped working on my computer %3 at %4.\n\nWhat it said last:\n%5\n\n"
                                   "What does it do, and how do I get it working again?")
                        .arg(unit, what.isEmpty() || what == unit ? QString() : QStringLiteral(" (%1)").arg(what),
                             onDay(item.day, today), SettingRows::timeWords(at),
                             log.isEmpty() ? QStringLiteral("(nothing)") : log.join(QLatin1Char('\n')));
        look.items.append(item);
    }

    // A new kernel installed under the one running: the update finishes at
    // the next start.
    {
        const QStringList kernel = found.value(QStringLiteral("kernel"));
        if (kernel.size() >= 2 && kernel.at(1) == QLatin1String("missing") && !startFilesMissing()) {
            Item item;
            item.id = QStringLiteral("restart");
            item.day = today;
            item.when = now;
            item.kind = QStringLiteral("restart");
            item.title = QStringLiteral("A restart finishes the last update");
            item.detail = QStringLiteral("A new Linux kernel is installed; until a restart, some devices and apps may not work");
            item.action = QStringLiteral("restart");
            item.actionLabel = QStringLiteral("Restart");
            look.items.append(item);
        }
    }

    // A change of ours whose restore point before it has none after it, taken
    // before this start: it was cut off, as when the power went. pacman's log
    // may hold nothing of it, as the cut can come before its lines reach the
    // drive (0.2.test4 D4). One taken since this start may still be running.
    {
        bool known = false;
        const qint64 boot = found.value(QStringLiteral("boot")).value(0).toLongLong(&known);
        const QJsonDocument doc = QJsonDocument::fromJson(found.value(QStringLiteral("points")).join(QLatin1Char('\n')).toUtf8());
        QJsonArray rows;
        if (doc.isObject() && !doc.object().isEmpty())
            rows = doc.object().contains(QStringLiteral("root")) ? doc.object().value(QStringLiteral("root")).toArray()
                                                                  : doc.object().begin().value().toArray();
        QSet<int> paired;
        for (const QJsonValue &value : rows) {
            const QJsonObject row = value.toObject();
            if (row.value(QStringLiteral("type")).toString() == QLatin1String("post"))
                paired.insert(row.value(QStringLiteral("pre-number")).toInt());
        }
        QSet<int> cuts;
        auto addCut = [&](int number, const QDateTime &at, const QString &what) {
            cuts.insert(number);
            Item item;
            item.id = QStringLiteral("cut-%1").arg(number);
            item.day = at.date();
            item.when = at;
            item.kind = QStringLiteral("cut");
            item.title = QStringLiteral("Cut off: %1").arg(what);
            item.detail = QStringLiteral("It started at %1, and the computer stopped before it finished, as when the power goes")
                              .arg(SettingRows::timeWords(at));
            item.action = QStringLiteral("ask");
            item.actionLabel = QStringLiteral("Ask about it");
            item.question = QStringLiteral("My computer stopped while %1 %2. Is everything all right now?").arg(what, onDay(item.day, today));
            item.help = QStringLiteral("My computer stopped while %1 %2 at %3, before it finished (restore point %4 was taken just before it).\n\n"
                                       "Is everything all right now, and should I do it again?")
                            .arg(what, onDay(item.day, today), SettingRows::timeWords(at))
                            .arg(number);
            look.items.append(item);
        };
        static const QRegularExpression ours(QStringLiteral(R"(^(Split Rock|Shuffle Core|Genie): (.+)$)"));
        for (const QJsonValue &value : rows) {
            const QJsonObject row = value.toObject();
            const int number = row.value(QStringLiteral("number")).toInt();
            const QRegularExpressionMatch m = ours.match(row.value(QStringLiteral("description")).toString().simplified());
            // One whose change ended with no restore point after it, as on a
            // full drive, says so.
            const bool ended = row.value(QStringLiteral("userdata")).toObject().value(QStringLiteral("split-rock-ended")).toString()
                == QLatin1String("yes");
            if (!known || number == 0 || row.value(QStringLiteral("type")).toString() != QLatin1String("pre") || paired.contains(number)
                || ended || !m.hasMatch())
                continue;
            QDateTime at = QDateTime::fromString(row.value(QStringLiteral("date")).toString(), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
            if (!at.isValid() || at.toSecsSinceEpoch() >= boot || at.date() < since)
                continue;
            const QString job = m.captured(2);
            const QString what = job.startsWith(QLatin1String("Install ")) ? QStringLiteral("installing %1").arg(job.mid(8))
                : job.startsWith(QLatin1String("Remove ")) ? QStringLiteral("removing %1").arg(job.mid(7))
                : job == QLatin1String("Update") ? QStringLiteral("updating the computer")
                                                  : lowerFirst(job);
            addCut(number, at, what);
        }
        // Inside the restore point a cut sent the PC to, snapper lists
        // nothing; inputOS's record of the update kept open says the same:
        // its restore point, when it began, and pacman's last command says
        // what it was.
        const QJsonObject guard = QJsonDocument::fromJson(found.value(QStringLiteral("guard")).join(QLatin1Char('\n')).toUtf8()).object();
        const int pre = guard.value(QStringLiteral("pre")).toInt();
        const qint64 opened = guard.value(QStringLiteral("opened")).toInteger();
        const QDateTime at = QDateTime::fromSecsSinceEpoch(opened);
        // A finished one (its restore point after is listed) says nothing.
        if (known && pre > 0 && opened > 0 && opened < boot && at.date() >= since && !cuts.contains(pre) && !paired.contains(pre)) {
            static const QRegularExpression run(QStringLiteral(R"(^\[([^\]]+)\] \[PACMAN\] Running '(.*)'$)"));
            const QRegularExpressionMatch r = run.match(found.value(QStringLiteral("last-run")).value(0).trimmed());
            QString what = QStringLiteral("a change to the system");
            const QDateTime ran = r.hasMatch() ? QDateTime::fromString(r.captured(1), Qt::ISODate) : QDateTime();
            if (ran.isValid() && ran.toSecsSinceEpoch() >= opened - 120) {
                const QStringList words = r.captured(2).split(QLatin1Char(' '), Qt::SkipEmptyParts);
                // Options whose next word is their value, not a package.
                static const QStringList valued{QStringLiteral("--overwrite"), QStringLiteral("--ignore"), QStringLiteral("--ignoregroup"),
                    QStringLiteral("--assume-installed"), QStringLiteral("--dbpath"), QStringLiteral("--root"), QStringLiteral("--sysroot"),
                    QStringLiteral("--cachedir"), QStringLiteral("--config"), QStringLiteral("--logfile"), QStringLiteral("--gpgdir"),
                    QStringLiteral("--hookdir"), QStringLiteral("--arch"), QStringLiteral("--print-format"), QStringLiteral("--color")};
                QStringList names;
                QString op;
                bool value = false;
                for (const QString &w : words.mid(1)) {
                    if (value) {
                        value = false;
                        continue;
                    }
                    if (w.startsWith(QLatin1String("--"))) {
                        value = valued.contains(w);
                        continue;
                    }
                    if (w.startsWith(QLatin1Char('-')))
                        op += w.mid(1);
                    else if (!w.startsWith(QLatin1Char('/')))
                        names << w.section(QLatin1Char('/'), -1);   // extra/libreoffice-fresh
                }
                if (names.size() > 3)
                    names = names.mid(0, 2) << QStringLiteral("%1 more").arg(names.size() - 2);
                if (op.contains(QLatin1Char('S')) && op.contains(QLatin1Char('u')))
                    what = QStringLiteral("updating the computer");
                else if (op.contains(QLatin1Char('S')) && !names.isEmpty())
                    what = QStringLiteral("installing %1").arg(names.join(QStringLiteral(", ")));
                else if (op.contains(QLatin1Char('R')) && !names.isEmpty())
                    what = QStringLiteral("removing %1").arg(names.join(QStringLiteral(", ")));
            }
            addCut(pre, at, what);
        }
    }

    // What the register did that no other log shows: Protector's changes,
    // and what it raised. Updates, installs and removals it ran are already
    // rows from the package manager's log.
    {
        static const QStringList protectorJobs{
            QStringLiteral("remote-login"), QStringLiteral("firewall"), QStringLiteral("tightening"),
            QStringLiteral("startup-off"), QStringLiteral("quarantine-restore"), QStringLiteral("quarantine-delete"),
            QStringLiteral("protector-set"), QStringLiteral("protector-keep")};
        for (const QString &line : found.value(QStringLiteral("register"))) {
            const QJsonObject entry = QJsonDocument::fromJson(line.toUtf8()).object();
            const QString kind = entry.value(QStringLiteral("kind")).toString();
            const QString step = entry.value(QStringLiteral("step")).toString();
            const QDateTime when = QDateTime::fromString(entry.value(QStringLiteral("time")).toString(), Qt::ISODate).toLocalTime();
            if (!when.isValid() || when.date() < since)
                continue;
            Item item;
            item.id = QStringLiteral("register-") + entry.value(QStringLiteral("id")).toString();
            item.day = when.date();
            item.when = when;
            item.kind = QStringLiteral("protector");
            item.title = entry.value(QStringLiteral("title")).toString();
            item.action = QStringLiteral("protector");
            item.actionLabel = QStringLiteral("Open Protector");
            if (kind == QLatin1String("change") && protectorJobs.contains(entry.value(QStringLiteral("job")).toString())) {
                if (step == QLatin1String("done"))
                    item.detail = QStringLiteral("Through Protector, at %1").arg(SettingRows::timeWords(when));
                else if (step == QLatin1String("failed"))
                    item.detail = QStringLiteral("Tried through Protector, and it didn't work");
                else
                    continue;
            } else if (kind == QLatin1String("note") && entry.value(QStringLiteral("job")).toString() == QLatin1String("pc-report")) {
                item.kind = QStringLiteral("pc");
                item.detail = QStringLiteral("To Good Input, at %1").arg(SettingRows::timeWords(when));
                if (entry.value(QStringLiteral("arguments")).toArray().first().toString() == QLatin1String("taken-back"))
                    item.detail = QStringLiteral("Good Input deleted it, at %1").arg(SettingRows::timeWords(when));
                item.action = QStringLiteral("pc");
                item.actionLabel = QStringLiteral("Open Check this PC");
            } else if (kind == QLatin1String("protector") && step == QLatin1String("alert")
                       && entry.value(QStringLiteral("level")).toString() == QLatin1String("island")) {
                item.detail = entry.value(QStringLiteral("body")).toString();
            } else {
                continue;
            }
            if (item.title.isEmpty())
                continue;
            look.items.append(item);
        }
    }

    // Newest day first; within a day, a restart first, then newest first.
    const auto rank = [](const Item &item) { return item.kind == QLatin1String("restart") ? 0 : 1; };
    std::stable_sort(look.items.begin(), look.items.end(), [&rank](const Item &a, const Item &b) {
        if (a.day != b.day)
            return a.day > b.day;
        if (rank(a) != rank(b))
            return rank(a) < rank(b);
        return a.when > b.when;
    });
    return look;
}

QVariantList RecentChanges::itemList() const
{
    QVariantList list;
    const QDate today = QDate::currentDate();
    for (const Item &item : m_look.items)
        list.append(item.toMap(today));
    return list;
}

bool RecentChanges::undoLosesNewer(const QString &change)
{
    readSettings();
    if (!m_since.contains(change))
        return false;
    if (stage() == QLatin1String("ready")) {
        m_look = readLook(m_lastOutput, m_records ? m_records() : QList<ChangeRunner::Record>(), QDateTime::currentDateTime(),
                          m_settings, m_keptSince, m_since);
        settle();
        m_notice = undoLosesNewerWords();
        Q_EMIT changed();
    }
    return true;
}

QString RecentChanges::undoLosesNewerWords()
{
    return QStringLiteral("Nothing was undone: you chose something else since.");
}

QVariantMap RecentChanges::latestMap() const
{
    // With a setting changed after it, it isn't the last. The desktop may
    // write some of its own in the first minute.
    QDateTime newest;
    for (const Item &item : m_look.items) {
        if (item.kind == QLatin1String("settings") && !item.settings.isEmpty() && (!newest.isValid() || item.when > newest))
            newest = item.when;
    }
    for (const Item &item : m_look.items) {
        if (item.kind == QLatin1String("own") && newest.isValid() && item.when.secsTo(newest) > 60)
            return {};
        if (item.kind == QLatin1String("own") && item.action == QLatin1String("undo"))
            return item.toMap(QDate::currentDate());
    }
    return {};
}

QString RecentChanges::question() const
{
    if (m_look.items.isEmpty())
        return {};
    QString list;
    const QDate today = QDate::currentDate();
    for (const Item &item : m_look.items) {
        const QString line = QStringLiteral("- %1: %2%3\n")
                                 .arg(dayWords(item.day, today), item.title,
                                      item.detail.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(item.detail));
        if (list.size() + line.size() > 1500)
            break;
        list += line;
    }
    return QStringLiteral("Something on my computer isn't working the way it did. Here is what changed in the last two "
                          "weeks, newest first:\n%1Which of these could be the cause, and what should I do?").arg(list);
}

// The value each setting has now, each file read once.
static SettingRows::Current currentValues(const SettingsHistory &history)
{
    auto read = std::make_shared<QHash<QString, QMap<QString, QMap<QString, QString>>>>();
    return [history, read](const SettingsChange &change, bool *set) {
        if (!read->contains(change.file)) {
            QFile file(history.pathOf(change.file));
            const QByteArray text = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
            read->insert(change.file, change.file == QLatin1String("kwinoutputconfig.json") ? SettingsHistory::readOutputs(text)
                                                                                           : SettingsHistory::readIni(text));
        }
        const QMap<QString, QString> keys = read->value(change.file).value(change.group);
        *set = keys.contains(change.key);
        return keys.value(change.key);
    };
}

std::optional<ChangeProposal> RecentChanges::putBackAll(const QStringList &ids, QString *why)
{
    readSettings();
    QList<SettingsChange> chosen;
    for (const QString &id : ids) {
        const qsizetype before = chosen.size();
        for (const SettingRow &row : std::as_const(m_settings)) {
            for (const SettingsChange &change : row.changes) {
                if ((id == row.id || id == SettingRows::partId(row.id, change)) && !chosen.contains(change))
                    chosen.append(change);
            }
        }
        const bool known = chosen.size() > before || std::any_of(m_settings.cbegin(), m_settings.cend(), [&id](const SettingRow &row) {
            return id == row.id || id.startsWith(row.id + QLatin1Char('#'));
        });
        if (!known) {
            if (why)
                *why = QStringLiteral("That change isn't in the list any more.");
            return std::nullopt;
        }
    }
    if (chosen.isEmpty())
        return std::nullopt;
    const QString configHome = m_configHome.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                                                      : m_configHome;
    const SettingsHistory history(m_historyFolder.isEmpty() ? SettingsHistory::defaultFolder() : m_historyFolder, configHome);
    return SettingRows::putBack(chosen, m_program.isEmpty() ? QCoreApplication::applicationFilePath() : m_program,
                                currentValues(history), why);
}

void RecentChanges::readSettings()
{
    const QString configHome = m_configHome.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                                                      : m_configHome;
    SettingsHistory history(m_historyFolder.isEmpty() ? SettingsHistory::defaultFolder() : m_historyFolder, configHome);
    // A look of its own too, for what changed since Core's last; the first
    // ever only takes the copies.
    if (!m_onlyReads)
        history.look(QDateTime::currentDateTime());
    m_keptSince = history.keptSince();
    const QString program = m_program.isEmpty() ? QCoreApplication::applicationFilePath() : m_program;
    // What a put back wrote is its own row, so it neither joins what the
    // person changes next nor cancels it out.
    QList<SettingsChange> changes = history.changes(QDateTime::currentDateTime().addDays(-Days));
    const QList<ChangeRunner::Record> records = m_records ? m_records() : QList<ChangeRunner::Record>();
    m_since.clear();
    QList<QDateTime> between;
    for (const ChangeRunner::Record &record : records) {
        if (changedSince(record, changes))
            m_since.insert(record.id);
        if (record.proposal.title.startsWith(QLatin1String("Put back")))
            between << record.made << record.undone;
    }
    changes.removeIf([&records](const SettingsChange &change) {
        return std::any_of(records.cbegin(), records.cend(), [&change](const ChangeRunner::Record &record) {
            return writtenByPutBack(change, record).value_or(false);
        });
    });
    m_settings = SettingRows::rows(changes, program, currentValues(history), between);
}

void RecentChanges::check()
{
    if (busy())
        return;
    clearProgress();
    m_notice.clear();
    setStage(QStringLiteral("looking"));
    run(asPerson(m_lookScript), 30000, [this](int, const QString &output) {
        m_lastOutput = output + QLatin1Char('\n') + registerLook();
        readSettings();
        m_look = readLook(m_lastOutput, m_records ? m_records() : QList<ChangeRunner::Record>(), QDateTime::currentDateTime(),
                          m_settings, m_keptSince, m_since);
        settle();
    });
}

void RecentChanges::checkAt(const QString &id)
{
    m_openedAt = id;
    check();
}

QString RecentChanges::registerLook() const
{
    return registerSection(m_registerEntries ? m_registerEntries() : registerRead(QStringLiteral("Entries"), {Days}));
}

QString RecentChanges::registerSection(const QString &entries)
{
    QString section = QStringLiteral("@@ register\n");
    for (const QJsonValue &entry : QJsonDocument::fromJson(entries.toUtf8()).array())
        section += QString::fromUtf8(QJsonDocument(entry.toObject()).toJson(QJsonDocument::Compact)) + QLatin1Char('\n');
    return section;
}

void RecentChanges::refreshOwn()
{
    if (stage().isEmpty() || busy())
        return;
    readSettings();
    m_look = readLook(m_lastOutput, m_records ? m_records() : QList<ChangeRunner::Record>(), QDateTime::currentDateTime(),
                      m_settings, m_keptSince, m_since);
    settle();
}

std::optional<RecentChanges::Item> RecentChanges::find(const QString &id) const
{
    for (const Item &item : m_look.items) {
        if (item.id == id)
            return item;
    }
    return std::nullopt;
}

std::optional<ChangeProposal> RecentChanges::putBack(const QString &id) const
{
    const std::optional<Item> item = find(id);
    if (!item || item->action != QLatin1String("putback") || item->putBack.command.isEmpty())
        return std::nullopt;
    return item->putBack;
}

void RecentChanges::puttingBack(const QString &id)
{
    const std::optional<Item> item = find(id);
    m_notice.clear();
    setStage(QStringLiteral("working"));
    setNow(item ? QStringLiteral("Putting it back: %1").arg(item->title)
                : QStringLiteral("Putting it back"));
    Q_EMIT changed();
}

void RecentChanges::putBackDone(const ChangeRunner::Record &record)
{
    if (stage() != QLatin1String("working"))
        return;
    finishJob(record.status == QLatin1String("done")
                  ? QStringLiteral("Put back as it was. Undo is on its row, at the top.")
                  : whyFailed(record.output, record.exitCode, QStringLiteral("Putting it back")));
}

void RecentChanges::finishJob(const QString &said)
{
    // A fresh look, then what the job came to, under it.
    stopRunning();
    run(asPerson(m_lookScript), 30000, [this, said](int, const QString &output) {
        m_lastOutput = output + QLatin1Char('\n') + registerLook();
        readSettings();
        m_look = readLook(m_lastOutput, m_records ? m_records() : QList<ChangeRunner::Record>(), QDateTime::currentDateTime(),
                          m_settings, m_keptSince, m_since);
        settle();
        // Beside what the job came to, that the fresh look was cut short.
        m_notice = m_look.whole ? said : QStringList{said, m_notice}.join(QLatin1Char(' ')).trimmed();
        Q_EMIT changed();
    });
}

void RecentChanges::startAgain(const QString &id)
{
    const std::optional<Item> item = find(id);
    if (busy() || stage() == QLatin1String("working") || !item || item->action != QLatin1String("start"))
        return;
    const QString title = QStringLiteral("Start %1 again").arg(item->unit);
    QString error;
    if (!writeDown(item->id, title, QStringLiteral("Nothing to put back: it only starts the service again"), &error)) {
        m_notice = error;
        Q_EMIT changed();
        return;
    }
    const QStringList program = item->systemUnit
        ? asAdmin(QStringLiteral("start-service"), {item->unit})
        : asPerson(QStringLiteral("systemctl --user reset-failed -- \"$1\"; systemctl --user restart -- \"$1\" && sleep 2 && "
                                  "systemctl --user is-active --quiet -- \"$1\" || { journalctl --user -u \"$1\" -n 12 -o cat "
                                  "--no-pager -q; exit 1; }"),
                   {item->unit});
    if (program.isEmpty()) {
        m_notice = QStringLiteral("It can't be started from here: the system's part of %1 isn't installed as it should be.").arg(productName());
        Q_EMIT changed();
        return;
    }
    m_notice.clear();
    setStage(QStringLiteral("working"));
    setNow(QStringLiteral("Starting %1 again").arg(item->unit));
    const QString name = item->title.mid(QStringLiteral("Stopped working: ").size());
    run(program, 60000, [this, id = item->id, name](int exitCode, const QString &output) {
        report(id, exitCode == 0, {}, output);
        const QString said = lastWords(output.split(QLatin1Char('\n'), Qt::SkipEmptyParts));
        finishJob(exitCode == 0 ? QStringLiteral("%1 is running again.").arg(name)
                  : exitCode == 126 || exitCode == 127 ? QStringLiteral("It wasn't started: the password wasn't given.")
                  : said.isEmpty() ? QStringLiteral("%1 stopped again. Copy for help has what it said.").arg(name)
                                   : QStringLiteral("%1 stopped again. It said: %2").arg(name, said));
    });
    Q_EMIT changed();
}

void RecentChanges::goBack(const QString &id)
{
    const std::optional<Item> item = find(id);
    if (busy() || stage() == QLatin1String("working") || !item || item->action != QLatin1String("goback"))
        return;
    const QString name = SettingRows::flatpakName(item->app);
    const bool user = item->installation == QLatin1String("user");
    QString error;
    if (!writeDown(item->id, QStringLiteral("Take %1 back to the version before").arg(name),
                   QStringLiteral("Update it again: flatpak update %1%2").arg(user ? QStringLiteral("--user ") : QString(), item->app),
                   &error)) {
        m_notice = error;
        Q_EMIT changed();
        return;
    }
    const QStringList program = user
        ? asPerson(QStringLiteral("flatpak update --user -y --noninteractive --commit=\"$2\" -- \"$1\""), {item->app, item->commit})
        : asAdmin(QStringLiteral("flatpak-back"), {item->app, item->commit});
    if (program.isEmpty()) {
        m_notice = QStringLiteral("It can't go back from here: the system's part of %1 isn't installed as it should be.").arg(productName());
        Q_EMIT changed();
        return;
    }
    m_notice.clear();
    setStage(QStringLiteral("working"));
    setNow(QStringLiteral("Taking %1 back to the version before").arg(name));
    run(program, 600000, [this, id = item->id, name](int exitCode, const QString &output) {
        report(id, exitCode == 0, {}, output);
        finishJob(exitCode == 0 ? QStringLiteral("%1 is back to the version before.").arg(name)
                  : exitCode == 126 || exitCode == 127 ? QStringLiteral("It didn't go back: the password wasn't given.")
                                                       : whyFailed(output, exitCode, QStringLiteral("Going back")));
    });
    Q_EMIT changed();
}

void RecentChanges::openSettings(const QString &page)
{
    static const QRegularExpression shape(QStringLiteral("^kcm_[a-z0-9_]+$"));
    if (!shape.match(page).hasMatch())
        return;
    // Shuffle's Settings, where it is installed, opens its own page for one
    // of KDE's, or KDE's where it has none.
    const QString shuffle = QStandardPaths::findExecutable(QStringLiteral("shuffle-settings"));
    const QString settings = QStandardPaths::findExecutable(QStringLiteral("systemsettings"));
    if (!shuffle.isEmpty())
        QProcess::startDetached(shuffle, {QStringLiteral("--module"), page});
    else if (!settings.isEmpty())
        QProcess::startDetached(settings, {page});
    else
        QProcess::startDetached(QStringLiteral("kcmshell6"), {page});
}

void RecentChanges::settle()
{
    qInfo().noquote() << QStringLiteral("%1: %2 recent changes").arg(productName()).arg(m_look.items.size());
    // Cut short on a busy computer, the look may miss anything.
    if (!m_look.whole)
        m_notice = QStringLiteral("This computer was too busy to look at everything, so some changes may be missing. Look again in a moment.");
    setStage(m_look.items.isEmpty() ? QStringLiteral("nothing") : QStringLiteral("ready"));
    Q_EMIT changed();
}

} // namespace splitrock
