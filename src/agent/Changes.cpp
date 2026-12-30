// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/Changes.h"

#include "agent/Words.h"
#include "app/Appearance.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <functional>
#include <numeric>
#include <utility>

namespace splitrock::agent {

namespace {

QVariantMap no(const QString &why)
{
    return {{QStringLiteral("problem"), why}};
}

QString quoted(const QString &word)
{
    QString q = word;
    return QLatin1Char('\'') + q.replace(QLatin1Char('\''), QLatin1String("'\\''")) + QLatin1Char('\'');
}

QStringList ids(const QStringList &listed)
{
    QStringList found;
    for (const QString &entry : listed)
        found.append(entry.section(QLatin1Char(' '), 0, 0));
    return found;
}

// A name reads as what it is. One with characters that break a line, or turn
// the words after it round, could make a plan say what it doesn't do. The
// joiners that Persian, Hindi and many emoji are written with are fine.
bool readsPlainly(const QString &name)
{
    const QList<uint> letters = name.toUcs4();
    return std::all_of(letters.cbegin(), letters.cend(), [](uint c) { return QChar::isPrint(c) || c == 0x200c || c == 0x200d; });
}

// The name people know it by, from "BreezeDark (Breeze Dark)".
QString called(const QStringList &listed, const QString &id)
{
    for (const QString &entry : listed) {
        if (entry.section(QLatin1Char(' '), 0, 0) == id) {
            const QString name = entry.section(QLatin1Char('('), 1).section(QLatin1Char(')'), 0, -2).trimmed();
            return name.isEmpty() || !readsPlainly(name) ? id : name.left(60);
        }
    }
    return id;
}

QString shell(const QString &script)
{
    QProcess process;
    process.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), script});
    if (!process.waitForFinished(5000)) {
        process.kill();
        process.waitForFinished(1000);
        return {};
    }
    return QString::fromUtf8(process.readAllStandardOutput());
}

QString pointerSize()
{
    const QString file = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kcminputrc");
    const int size = QSettings(file, QSettings::IniFormat).value(QStringLiteral("Mouse/cursorSize")).toInt();
    return QString::number(size > 0 ? size : 24);
}

// A pointer theme in its maker's own words, such as "Black and rounded edge",
// since its name alone seldom says which is the black one.
QString pointerWords(const QString &theme)
{
    const QStringList folders = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("icons/") + theme,
                                                          QStandardPaths::LocateDirectory)
        + QStringList{QDir::homePath() + QStringLiteral("/.icons/") + theme};
    for (const QString &folder : folders) {
        QFile file(folder + QStringLiteral("/index.theme"));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        for (const QByteArray &line : file.read(8192).split('\n')) {
            if (line.startsWith("Comment="))
                return QString::fromUtf8(line.mid(8)).simplified().left(80);
        }
    }
    return {};
}

const QStringList PointerSizes{QStringLiteral("24"), QStringLiteral("32"), QStringLiteral("48")};

QString listed(const QStringList &names)
{
    if (names.size() <= Changes::NamesInWords)
        return names.join(QStringLiteral(", "));
    return names.mid(0, Changes::NamesInWords).join(QStringLiteral(", ")) + QStringLiteral(" and %1 more").arg(names.size() - Changes::NamesInWords);
}

} // namespace

Changes::Changes(const Setup &setup)
    : m_setup(setup)
{
    m_setup.home = QFileInfo(m_setup.home).canonicalFilePath();
}

QStringList Changes::areas() const
{
    QStringList here{QStringLiteral("look"), QStringLiteral("pointer"), QStringLiteral("startup")};
    if (!QStandardPaths::findExecutable(QStringLiteral("powerprofilesctl")).isEmpty())
        here.append(QStringLiteral("power"));
    return here;
}

QVariantMap Changes::look(const QString &area) const
{
    const auto choice = [](const QString &now, const QStringList &can) {
        return QVariantMap{{QStringLiteral("now"), now}, {QStringLiteral("can be"), can}};
    };
    if (area == QLatin1String("look")) {
        const Appearance now = Appearance::current();
        return {{QStringLiteral("colours"), choice(now.colorScheme.isEmpty() ? QStringLiteral("BreezeLight") : now.colorScheme, ids(now.schemes))}};
    }
    if (area == QLatin1String("pointer")) {
        const Appearance now = Appearance::current();
        QVariantMap themes = choice(now.cursorTheme.isEmpty() ? QStringLiteral("breeze_cursors") : now.cursorTheme, ids(now.cursors));
        QVariantMap about;
        for (const QString &theme : ids(now.cursors)) {
            if (const QString words = pointerWords(theme); !words.isEmpty())
                about.insert(theme, words);
        }
        if (!about.isEmpty())
            themes.insert(QStringLiteral("what they look like"), about);
        return {{QStringLiteral("theme"), themes},
                {QStringLiteral("size"), choice(pointerSize(), PointerSizes)}};
    }
    if (area == QLatin1String("startup")) {
        // The skill's own look-around, which leaves out the desktop's parts:
        // "file: Name (on)", a line each.
        QFile skill(m_setup.skills + QStringLiteral("/startup.md"));
        if (!skill.open(QIODevice::ReadOnly))
            return no(QStringLiteral("The list of apps that open at sign-in can't be read here."));
        const QString text = QString::fromUtf8(skill.readAll());
        const QString script = text.section(QStringLiteral("```sh\n"), 1, 1).section(QStringLiteral("```"), 0, 0);
        static const QRegularExpression line(QStringLiteral("^([A-Za-z0-9._@+-]+): (.+) \\((on|off)\\)$"));
        QVariantMap apps;
        for (const QString &l : shell(script).split(QLatin1Char('\n'))) {
            const QRegularExpressionMatch m = line.match(l);
            if (m.hasMatch())
                apps.insert(m.captured(1), QVariantMap{{QStringLiteral("is"), m.captured(2)},
                                                       {QStringLiteral("now"), m.captured(3)},
                                                       {QStringLiteral("can be"), QStringList{QStringLiteral("on"), QStringLiteral("off")}}});
        }
        return apps;
    }
    if (area == QLatin1String("power")) {
        // "* balanced:" for the one in use, "  performance:" for the rest.
        static const QRegularExpression line(QStringLiteral("^(\\*)?\\s*([a-z][a-z-]*):\\s*$"));
        QStringList can;
        QString now;
        for (const QString &l : shell(QStringLiteral("LC_ALL=C powerprofilesctl list 2>/dev/null")).split(QLatin1Char('\n'))) {
            const QRegularExpressionMatch m = line.match(l);
            if (!m.hasMatch())
                continue;
            can.append(m.captured(2));
            if (!m.captured(1).isEmpty())
                now = m.captured(2);
        }
        if (now.isEmpty())
            return no(QStringLiteral("This computer doesn't say which power profile it uses."));
        return {{QStringLiteral("profile"), choice(now, can)}};
    }
    return no(QStringLiteral("There is no area called %1. There are: %2.").arg(area.left(40), areas().join(QStringLiteral(", "))));
}

QString Changes::said(const QString &path) const
{
    return path == m_setup.home ? QStringLiteral("Home") : path.mid(m_setup.home.size() + 1);
}

QString Changes::folderFor(const QString &words, bool missing, QString *problem) const
{
    const auto fail = [problem](const QString &why) {
        *problem = why;
        return QString();
    };
    QString name = words.trimmed();
    if (name.startsWith(QLatin1String("~/")))
        name = name.mid(2);
    else if (name == QLatin1String("~"))
        name.clear();
    // Asked to put photos with the others, a small model makes a new folder
    // called Photos beside Pictures.
    static const QHash<QString, QString> meant{{QStringLiteral("photos"), QStringLiteral("Pictures")}, {QStringLiteral("images"), QStringLiteral("Pictures")},
                                               {QStringLiteral("movies"), QStringLiteral("Videos")}, {QStringLiteral("docs"), QStringLiteral("Documents")},
                                               {QStringLiteral("songs"), QStringLiteral("Music")}};
    const QString top = name.section(QLatin1Char('/'), 0, 0);
    if (const QString other = meant.value(top.toLower()); !other.isEmpty() && !QFileInfo::exists(m_setup.home + QLatin1Char('/') + top) && QFileInfo(m_setup.home + QLatin1Char('/') + other).isDir())
        name = other + name.mid(top.size());
    const QString path = QDir::cleanPath(QDir::isAbsolutePath(name) ? name : m_setup.home + QLatin1Char('/') + name);
    if (path != m_setup.home && !path.startsWith(m_setup.home + QLatin1Char('/')))
        return fail(QStringLiteral("%1 isn't one of your own folders.").arg(words.left(80)));
    // Each step of the way is a plain folder, not a link that leads elsewhere,
    // and not a hidden one, which hold settings and keys.
    QString at = m_setup.home;
    for (const QString &step : path.mid(m_setup.home.size()).split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if (step.startsWith(QLatin1Char('.')))
            return fail(QStringLiteral("Hidden folders are left alone."));
        if (!readsPlainly(step))
            return fail(QStringLiteral("That isn't a folder's name."));
        at += QLatin1Char('/') + step;
        const QFileInfo info(at);
        if (info.isSymLink())
            return fail(QStringLiteral("%1 leads somewhere else, so it is left alone.").arg(said(at)));
        if (info.exists() && !info.isDir())
            return fail(QStringLiteral("%1 is a file, not a folder.").arg(said(at)));
        if (!info.exists() && !missing) {
            const QStringList there = QDir(m_setup.home).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
            return fail(QStringLiteral("There is no folder called %1. There are: %2.").arg(said(at), there.mid(0, 20).join(QStringLiteral(", "))));
        }
    }
    return path;
}

QVariantMap Changes::files(const QString &folder) const
{
    QString problem;
    const QString path = folderFor(folder, false, &problem);
    if (path.isEmpty())
        return no(problem);
    const QDir dir(path);
    const QFileInfoList all = dir.entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Name | QDir::IgnoreCase);
    QVariantMap names;
    // Added up here: a model that is left to do it says a wrong number.
    const qint64 whole = std::accumulate(all.cbegin(), all.cend(), qint64(0), [](qint64 sum, const QFileInfo &info) { return sum + info.size(); });
    for (const QFileInfo &info : all.mid(0, MostListed))
        names.insert(info.fileName(), QStringLiteral("%1, %2").arg(QLocale::c().formattedDataSize(info.size(), 1, QLocale::DataSizeTraditionalFormat),
                                                                    info.lastModified().toString(QStringLiteral("d MMM yyyy"))));
    QVariantMap result{{QStringLiteral("folder"), said(path)},
                       {QStringLiteral("files"), names},
                       {QStringLiteral("how many"), int(all.size())},
                       {QStringLiteral("the date by a file"), QStringLiteral("when it was last changed")},
                       {QStringLiteral("all the files together"), QLocale::c().formattedDataSize(whole, 1, QLocale::DataSizeTraditionalFormat)},
                       {QStringLiteral("folders inside"), dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name).mid(0, MostFiles)}};
    if (all.size() > MostListed)
        result.insert(QStringLiteral("note"), QStringLiteral("Only the first %1 of %2 files are listed.").arg(MostListed).arg(all.size()));
    return result;
}

QVariantMap Changes::named(const QStringList &words) const
{
    // Far enough down for folders a person made, and no further than a moment.
    constexpr int Deep = 3, MostSeen = 4000;
    QVariantMap found;
    if (words.isEmpty())
        return found;
    int seen = 0;
    const std::function<void(const QString &, int)> in = [&](const QString &path, int depth) {
        // One at a time, so a folder with a hundred thousand files is left
        // where the count ends.
        QStringList inside;
        for (QDirIterator all(path, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks); all.hasNext();) {
            all.next();
            const QFileInfo info = all.fileInfo();
            if (++seen > MostSeen || found.size() > MostNamed)
                return;
            if (info.isDir()) {
                inside.append(info.filePath());
                continue;
            }
            const QStringList name = Words::telling(info.completeBaseName());
            if (std::any_of(words.cbegin(), words.cend(), [&name](const QString &word) { return name.contains(word); }))
                found.insert(said(info.filePath()), QStringLiteral("%1, %2").arg(QLocale::c().formattedDataSize(info.size(), 1, QLocale::DataSizeTraditionalFormat),
                                                                                   info.lastModified().toString(QStringLiteral("d MMM yyyy"))));
        }
        for (const QString &folder : std::as_const(inside)) {
            if (depth < Deep)
                in(folder, depth + 1);
        }
    };
    const QStringList usual{QStringLiteral("Desktop"), QStringLiteral("Documents"), QStringLiteral("Downloads"), QStringLiteral("Music"), QStringLiteral("Pictures"), QStringLiteral("Videos")};
    for (const QString &folder : usual) {
        QString problem;
        if (const QString path = folderFor(folder, false, &problem); !path.isEmpty())
            in(path, 1);
    }
    // Then those they made beside them, and nothing further down there.
    for (const QString &folder : QDir(m_setup.home).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name)) {
        if (!usual.contains(folder))
            in(m_setup.home + QLatin1Char('/') + folder, Deep);
    }
    // A word that half of them have names none.
    return found.size() > MostNamed ? QVariantMap() : found;
}

Changes::Worked Changes::setting(const QString &area, const QString &name, const QString &value) const
{
    const auto refuse = [](const QString &why) { return Worked{{}, why, {}, {}, {}, {}, {}, {}}; };
    const QVariantMap now = look(area);
    if (now.contains(QStringLiteral("problem")))
        return refuse(now.value(QStringLiteral("problem")).toString());
    if (!now.contains(name)) {
        // A value given where its setting's name belongs: which setting it is.
        // On and off say nothing about which app or service was meant.
        const bool telling = value != QLatin1String("on") && value != QLatin1String("off");
        QStringList owners;
        for (auto it = now.cbegin(); it != now.cend(); ++it) {
            if (it->toMap().value(QStringLiteral("can be")).toStringList().contains(value))
                owners.append(it.key());
        }
        return refuse(QStringLiteral("%1 has nothing called %2. It has: %3.").arg(area, name.left(80), QStringList(now.keys()).join(QStringLiteral(", ")))
                      + (telling && owners.size() == 1 ? QStringLiteral(" %1 is a value for %2: call again with the name %2.").arg(value, owners.first()) : QString()));
    }
    const QVariantMap setting = now.value(name).toMap();
    const QStringList can = setting.value(QStringLiteral("can be")).toStringList();
    const QString was = setting.value(QStringLiteral("now")).toString();
    // "Can the pointer be black?" A name doesn't say which one that is.
    QString looks;
    const QVariantMap each = setting.value(QStringLiteral("what they look like")).toMap();
    for (auto one = each.begin(); one != each.end(); ++one)
        looks += QStringLiteral(" %1: %2").arg(one.key(), one.value().toString());
    if (!looks.isEmpty())
        looks.prepend(QStringLiteral(" What their makers say of them, and of no other is it known how it looks:"));
    // Every name that reaches a command below is one this computer gave.
    if (!can.contains(value))
        return refuse(QStringLiteral("%1 can be: %2.").arg(name, can.join(QStringLiteral(", "))) + looks);
    if (was == value)
        return {{}, {}, QStringLiteral("%1 is already %2.").arg(name, value) + looks, {}, {}, {}, {}, {}};

    ChangeProposal p;
    p.why = QStringLiteral("You asked for it.");
    QString so;
    if (area == QLatin1String("look")) {
        const auto set = [](const QString &scheme) {
            return QStringLiteral("plasma-apply-colorscheme %1 && [ \"$(kreadconfig6 --file kdeglobals --group General --key ColorScheme --default BreezeLight)\" = %1 ]").arg(quoted(scheme));
        };
        const QStringList schemes = Appearance::current().schemes;
        p.title = QStringLiteral("Colours: %1 to %2").arg(called(schemes, was), called(schemes, value));
        so = QStringLiteral("Your colours are %1 now.").arg(called(schemes, value));
        p.command = set(value);
        p.undo = set(was);
        p.check = QStringLiteral("kreadconfig6 --file kdeglobals --group General --key ColorScheme --default BreezeLight");
    } else if (area == QLatin1String("pointer")) {
        const Appearance look = Appearance::current();
        const QString theme = look.cursorTheme.isEmpty() ? QStringLiteral("breeze_cursors") : look.cursorTheme;
        const QString size = pointerSize();
        const auto set = [](const QString &t, const QString &s) {
            return QStringLiteral("plasma-apply-cursortheme --size %2 %1; [ \"$(kreadconfig6 --file kcminputrc --group Mouse --key cursorTheme --default breeze_cursors)\" = %1 ] "
                                  "&& [ \"$(kreadconfig6 --file kcminputrc --group Mouse --key cursorSize --default 24)\" = %2 ]")
                .arg(quoted(t), s);
        };
        const bool sizes = name == QLatin1String("size");
        p.title = sizes ? QStringLiteral("Pointer size: %1 to %2").arg(was, value)
                        : QStringLiteral("Pointer: %1 to %2").arg(called(look.cursors, was), called(look.cursors, value));
        so = sizes ? QStringLiteral("Your pointer is size %1 now.").arg(value) : QStringLiteral("Your pointer is %1 now.").arg(called(look.cursors, value));
        p.command = set(sizes ? theme : value, sizes ? value : size);
        p.undo = set(theme, size);
        p.check = QStringLiteral("kreadconfig6 --file kcminputrc --group Mouse --key %1").arg(sizes ? QStringLiteral("cursorSize") : QStringLiteral("cursorTheme"));
    } else if (area == QLatin1String("power")) {
        const auto set = [](const QString &profile) { return QStringLiteral("powerprofilesctl set %1").arg(quoted(profile)); };
        p.title = QStringLiteral("Power: %1 to %2").arg(was, value);
        so = QStringLiteral("Power is on %1 now.").arg(value);
        p.command = set(value);
        p.undo = set(was);
        p.check = QStringLiteral("powerprofilesctl get");
    } else {
        const QString script = QStringLiteral("sh %1 ").arg(quoted(m_setup.skills + QStringLiteral("/startup-app.sh")));
        const QString is = setting.value(QStringLiteral("is")).toString();
        const QString app = readsPlainly(is) ? is.left(60) : name;
        p.title = value == QLatin1String("off") ? QStringLiteral("%1 no longer opens at sign-in").arg(Words::named(app))
                                                : QStringLiteral("%1 opens at sign-in").arg(Words::named(app));
        p.command = script + value + QLatin1Char(' ') + quoted(name);
        p.undo = script + was + QLatin1Char(' ') + quoted(name);
        p.check = script + QStringLiteral("state ") + quoted(name);
    }
    p.what = p.title;
    if (so.isEmpty())
        so = p.title + QLatin1Char('.');
    // Where the makers say what each is, such as which pointer is the white one.
    QVariantMap choices;
    if (const QVariantMap says = setting.value(QStringLiteral("what they look like")).toMap(); !says.isEmpty()) {
        for (const QString &each : can)
            choices.insert(each, says.value(each));
    }
    return {p, {}, {}, was, {}, {}, {}, choices, so};
}

Changes::Worked Changes::move(const QString &fromWords, const QString &match, const QString &toWords, const QString &but) const
{
    const auto refuse = [](const QString &why) { return Worked{{}, why, {}, {}, {}, {}, {}, {}}; };
    QString problem;
    const QString from = folderFor(fromWords, false, &problem);
    if (from.isEmpty())
        return refuse(problem);
    const QString to = folderFor(toWords, true, &problem);
    if (to.isEmpty())
        return refuse(problem);
    if (from == to)
        return {{}, {}, QStringLiteral("What is in %1 is already there.").arg(said(to)), {}, {}, {}, {}, {}};
    QList<QRegularExpression> fits;
    // "*.jpg, *.png" is both.
    for (const QString &each : QFileInfo::exists(from + QLatin1Char('/') + match) ? QStringList{match} : match.split(QLatin1Char(','), Qt::SkipEmptyParts))
        fits.append(QRegularExpression(QRegularExpression::wildcardToRegularExpression(each.trimmed()), QRegularExpression::CaseInsensitiveOption));
    // A download still coming in is left to finish.
    static const QStringList unfinished{QStringLiteral("part"), QStringLiteral("crdownload"), QStringLiteral("tmp")};
    const QStringList all = QDir(from).entryList(QDir::Files | QDir::NoSymLinks, QDir::Name);
    QSet<QString> stays;
    // A name may have a comma in it.
    const QStringList buts = all.contains(but, Qt::CaseInsensitive) ? QStringList{but} : but.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &each : buts) {
        const QString one = each.trimmed();
        if (one.isEmpty())
            continue;
        const QRegularExpression these(QRegularExpression::wildcardToRegularExpression(one), QRegularExpression::CaseInsensitiveOption);
        const qsizetype before = stays.size();
        for (const QString &name : all) {
            if (these.match(name).hasMatch() || name.contains(one, Qt::CaseInsensitive))
                stays.insert(name);
        }
        // Never moved on a slip of the name.
        if (stays.size() == before)
            return refuse(QStringLiteral("Nothing in %1 fits %2, to be left there. Say its name as files_list gives it.").arg(said(from), one.left(80)));
    }
    QStringList names, taken, left;
    int unreadable = 0;
    for (const QString &name : all) {
        if (std::none_of(fits.cbegin(), fits.cend(), [&name](const QRegularExpression &each) { return each.match(name).hasMatch(); }) || unfinished.contains(QFileInfo(name).suffix().toLower()))
            continue;
        if (!readsPlainly(name)) {
            ++unreadable;
            continue;
        }
        if (stays.contains(name)) {
            left.append(name);
            continue;
        }
        const QFileInfo there(to + QLatin1Char('/') + name);
        (there.exists() || there.isSymLink() ? taken : names).append(name);
    }
    if (names.isEmpty())
        return refuse(taken.isEmpty()
            ? unreadable > 0 ? QStringLiteral("What fits %1 has a name that can't be shown plainly, so it is left alone.").arg(match.left(80))
                             : QStringLiteral("Nothing in %1 fits %2.").arg(said(from), match.left(80))
            : QStringLiteral("%1 already has a file by that name: %2. Nothing is replaced.").arg(said(to), listed(taken)));
    if (names.size() > MostFiles)
        return refuse(QStringLiteral("That is %1 files, more than the %2 moved at once.").arg(names.size()).arg(MostFiles));
    // The folders the move has to make, the outermost first.
    QStringList makes;
    for (QString at = to; at != m_setup.home && !QFileInfo::exists(at); at = QFileInfo(at).path())
        makes.prepend(at);
    // Asked to rename a file, a small model gives the new name as the folder,
    // and the file would end up inside a folder that is called like a file.
    if (const QString ending = QFileInfo(to).suffix(); !makes.isEmpty() && !ending.isEmpty()) {
        for (const QString &name : std::as_const(names)) {
            if (QFileInfo(name).suffix().compare(ending, Qt::CaseInsensitive) == 0)
                return refuse(QStringLiteral("There is no folder called %1, and a file can't be given a new name here. If that is what was asked for, say that it can't be done.").arg(said(to)));
        }
    }

    ChangeProposal p;
    p.why = QStringLiteral("You asked for it.");
    p.title = names.size() == 1 ? QStringLiteral("Moved %1 to %2").arg(Words::file(names.first()), said(to))
                                : QStringLiteral("Moved %1 files to %2").arg(names.size()).arg(said(to));
    p.what = names.size() == 1 ? QStringLiteral("Move %1").arg(Words::file(names.first()))
                               : QStringLiteral("Move %1 files: %2").arg(names.size()).arg(listed(names));
    p.what += QStringLiteral(", from ") + said(from) + QStringLiteral(" to ") + said(to);
    if (!makes.isEmpty())
        p.what += QStringLiteral(", a new folder");
    if (!left.isEmpty())
        p.what += QStringLiteral(". Left where %1: ").arg(left.size() == 1 ? QStringLiteral("it is") : QStringLiteral("they are")) + listed(left);
    if (!taken.isEmpty())
        p.what += QStringLiteral(". Left where they are, since ") + said(to) + QStringLiteral(" has files by those names: ") + listed(taken);
    if (unreadable > 0)
        p.what += unreadable == 1 ? QStringLiteral(". Left where it is: a file whose name can't be shown plainly")
                                  : QStringLiteral(". Left where they are: %1 files whose names can't be shown plainly").arg(unreadable);
    QStringList go;
    if (!makes.isEmpty())
        go << QStringLiteral("mkdir -p -- %1").arg(quoted(to));
    // To another drive a file has to be copied. It has a name of Core's own
    // until all of it is there, so half a file never stands under its name,
    // and the first one goes last. none-fail: a file that turned up there
    // meanwhile is never replaced. cp also fails where the other drive can't
    // hold all that a file has besides what is in it, and that is no reason
    // to stop. It never writes through what stands under its own name, such as
    // a link to another file. Each file is a shell of its own, which outlives this program and
    // finishes its file, or clears it.
    const QString move = QStringLiteral(
        "move() ( if [ ! -f \"$1\" ] || [ -L \"$1\" ]; then echo \"Not a file any more: $1\"; return 1; fi; "
        "mv -T --no-copy --update=none-fail -- \"$1\" \"$2\" 2>/dev/null && return 0; "
        "if [ -e \"$2\" ] || [ -L \"$2\" ]; then echo \"Already there: $2\"; return 1; fi; "
        "if { cp -T -a --remove-destination -- \"$1\" \"$3\" || { [ ! -L \"$3\" ] && cmp -s -- \"$1\" \"$3\"; }; } && mv -T --no-copy --update=none-fail -- \"$3\" \"$2\"; then "
        "rm -f -- \"$1\" && return 0; rm -f -- \"$2\"; return 1; fi; rm -f -- \"$3\"; return 1; ); ");
    QString back = move + QStringLiteral("left=0; back() { if [ -f \"$2\" ]; then move \"$2\" \"$1\" \"$3\" || left=1; "
                                  "elif [ ! -f \"$1\" ]; then echo \"Not there any more: $2\"; left=1; fi; }; ");
    QStringList each;
    for (const QString &name : std::as_const(names)) {
        const QString was = quoted(from + QLatin1Char('/') + name);
        const QString now = quoted(to + QLatin1Char('/') + name);
        const QString there = ChangeProposal::halfOf(from + QLatin1Char('/') + name, to);
        const QString here = ChangeProposal::halfOf(to + QLatin1Char('/') + name, from);
        p.halves << there << here;
        go << QStringLiteral("move ") + was + QLatin1Char(' ') + now + QLatin1Char(' ') + quoted(there);
        back += QStringLiteral("back ") + was + QLatin1Char(' ') + now + QLatin1Char(' ') + quoted(here) + QStringLiteral("; ");
        each << quoted(name);
    }
    // Only folders the move made, and only while they are empty.
    for (auto it = makes.crbegin(); it != makes.crend(); ++it)
        back += QStringLiteral("rmdir -- ") + quoted(*it) + QStringLiteral(" 2>/dev/null; ");
    // The last word keeps the shell from becoming the last file's own.
    p.command = move + go.join(QStringLiteral(" && ")) + QStringLiteral(" && true");
    p.undo = back + QStringLiteral("[ $left = 0 ]");
    p.check = QStringLiteral("n=0; for f in ") + each.join(QLatin1Char(' ')) + QStringLiteral("; do [ -f ") + quoted(to)
        + QStringLiteral("/\"$f\" ] && n=$((n+1)); done; echo \"$n of %1 are there\"").arg(names.size());
    const QString stood = from + QLatin1Char('\0') + to + QLatin1Char('\0') + names.join(QLatin1Char('\0'));
    return {p, {}, {}, QString::fromLatin1(QCryptographicHash::hash(stood.toUtf8(), QCryptographicHash::Sha256).toHex()),
            names, from, to, {},
            names.size() == 1 ? QStringLiteral("%1 is in %2 now.").arg(names.first(), said(to)) : QStringLiteral("%1 files are in %2 now.").arg(names.size()).arg(said(to))};
}

} // namespace splitrock::agent
