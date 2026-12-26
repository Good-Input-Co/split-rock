// SPDX-License-Identifier: GPL-2.0-or-later
#include "hands/Hands.h"

#include "app/Appearance.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

namespace splitrock::hands {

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

const QStringList PointerSizes{QStringLiteral("24"), QStringLiteral("32"), QStringLiteral("48")};

QString listed(const QStringList &names)
{
    constexpr int shown = 6;
    if (names.size() <= shown)
        return names.join(QStringLiteral(", "));
    return names.mid(0, shown).join(QStringLiteral(", ")) + QStringLiteral(" and %1 more").arg(names.size() - shown);
}

} // namespace

Hands::Hands(ChangeRunner *runner, const Setup &setup, QObject *parent)
    : QObject(parent)
    , m_runner(runner)
    , m_setup(setup)
{
    m_setup.home = QFileInfo(m_setup.home).canonicalFilePath();
    const auto answer = [this](const QVariantMap &result) {
        if (const Reply reply = std::exchange(m_waiting, {}))
            reply(result);
    };
    connect(m_runner, &ChangeRunner::made, this, [answer](const ChangeRunner::Record &record) {
        const bool done = record.status == QLatin1String("done");
        QVariantMap result{{QStringLiteral("id"), record.id},
                           {QStringLiteral("what"), record.proposal.what},
                           {QStringLiteral("checked"), record.checked.trimmed()},
                           {QStringLiteral("canUndo"), record.canUndo()}};
        if (!done) {
            const QString why = record.output.trimmed().section(QLatin1Char('\n'), -1).left(300);
            result.insert(QStringLiteral("problem"), QStringLiteral("It was tried, and it did not take.") + (why.isEmpty() ? QString() : QStringLiteral(" The computer said: ") + why));
        }
        answer(result);
    });
    connect(m_runner, &ChangeRunner::undone, this, [answer](const ChangeRunner::Record &record) {
        if (record.status == QLatin1String("undone"))
            answer({{QStringLiteral("id"), record.id}, {QStringLiteral("what"), QStringLiteral("Put back: %1").arg(record.proposal.title)}});
        else
            answer(no(QStringLiteral("Not all of it could be put back. %1").arg(record.output.trimmed().section(QLatin1Char('\n'), -1).left(300))));
    });
}

QVariantMap Hands::look(const QString &area) const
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
        return {{QStringLiteral("theme"), choice(now.cursorTheme.isEmpty() ? QStringLiteral("breeze_cursors") : now.cursorTheme, ids(now.cursors))},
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
    return no(QStringLiteral("There is no area called %1. There are look, pointer and startup.").arg(area.left(40)));
}

QString Hands::said(const QString &path) const
{
    return path == m_setup.home ? QStringLiteral("Home") : path.mid(m_setup.home.size() + 1);
}

QString Hands::folderFor(const QString &words, bool missing, QString *problem) const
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
    const QString path = QDir::cleanPath(QDir::isAbsolutePath(name) ? name : m_setup.home + QLatin1Char('/') + name);
    if (path != m_setup.home && !path.startsWith(m_setup.home + QLatin1Char('/')))
        return fail(QStringLiteral("%1 isn't one of your own folders.").arg(words.left(80)));
    // Each step of the way is a plain folder, not a link that leads elsewhere,
    // and not a hidden one, which hold settings and keys.
    QString at = m_setup.home;
    for (const QString &step : path.mid(m_setup.home.size()).split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if (step.startsWith(QLatin1Char('.')))
            return fail(QStringLiteral("Hidden folders are left alone."));
        if (std::any_of(step.cbegin(), step.cend(), [](QChar c) { return !c.isPrint(); }))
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

QVariantMap Hands::files(const QString &folder) const
{
    QString problem;
    const QString path = folderFor(folder, false, &problem);
    if (path.isEmpty())
        return no(problem);
    const QDir dir(path);
    const QFileInfoList all = dir.entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Name | QDir::IgnoreCase);
    QVariantMap names;
    for (const QFileInfo &info : all.mid(0, MostFiles))
        names.insert(info.fileName(), QStringLiteral("%1, %2").arg(QLocale::c().formattedDataSize(info.size(), 1, QLocale::DataSizeTraditionalFormat),
                                                                    info.lastModified().toString(QStringLiteral("d MMM yyyy"))));
    QVariantMap result{{QStringLiteral("folder"), said(path)},
                       {QStringLiteral("files"), names},
                       {QStringLiteral("folders inside"), dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name).mid(0, MostFiles)}};
    if (all.size() > MostFiles)
        result.insert(QStringLiteral("note"), QStringLiteral("Only the first %1 of %2 files are listed.").arg(MostFiles).arg(all.size()));
    return result;
}

QVariantList Hands::changes() const
{
    QVariantList list;
    for (const ChangeRunner::Record &r : m_runner->records().mid(0, 50))
        list.append(QVariantMap{{QStringLiteral("id"), r.id},
                                {QStringLiteral("when"), r.made.toString(QStringLiteral("ddd d MMM HH:mm"))},
                                {QStringLiteral("what"), r.proposal.what},
                                {QStringLiteral("state"), r.status},
                                {QStringLiteral("can put back"), r.canUndo()}});
    return list;
}

QVariantMap Hands::logLines(const QString &name) const
{
    static const QRegularExpression plain(QStringLiteral("\\A[A-Za-z0-9][A-Za-z0-9._@-]{0,79}\\z"));
    if (!plain.match(name).hasMatch())
        return no(QStringLiteral("That isn't a program's or a service's name."));
    const QString lines = shell(QStringLiteral("{ journalctl -b -n 40 --no-pager -o short -u %1; journalctl -b -n 40 --no-pager -o short -t %1; } 2>/dev/null "
                                               "| grep -v -- '^-- ' | tail -n 40").arg(quoted(name)));
    return lines.trimmed().isEmpty() ? no(QStringLiteral("Nothing called %1 wrote to the log since the computer started.").arg(name))
                                     : QVariantMap{{QStringLiteral("lines"), lines.right(6000)}};
}

QVariantMap Hands::settingsFile(const QString &path) const
{
    const QString name = path.startsWith(QLatin1String("~/")) ? m_setup.home + path.mid(1) : path;
    const QFileInfo info(name);
    const QString real = info.canonicalFilePath();
    const QString own = m_setup.home + QStringLiteral("/.config/");
    // The system's settings, and the desktop's own at the top of .config,
    // whose names end in rc. Never an app's folder, and never what holds a key.
    const bool system = real.startsWith(QLatin1String("/etc/"));
    const bool desktop = real.startsWith(own) && !real.mid(own.size()).contains(QLatin1Char('/')) && real.endsWith(QLatin1String("rc"));
    static const QRegularExpression keys(QStringLiteral("shadow|passw|secret|token|cred|key|ssl|ssh|gnupg|pki|wpa|wireguard|vpn|networkmanager|iwd|kwallet|sudoers"),
                                         QRegularExpression::CaseInsensitiveOption);
    if (real.isEmpty() || !info.isFile() || !(system || desktop))
        return no(QStringLiteral("Only a settings file under /etc, or one of the desktop's own, can be looked at."));
    if (keys.match(real.mid(desktop ? own.size() : 0)).hasMatch())
        return no(QStringLiteral("That file may hold a password or a key, so it is left alone."));
    QFile file(real);
    if (info.size() > 64 * 1024 || !file.open(QIODevice::ReadOnly))
        return no(QStringLiteral("That file can't be read here."));
    const QByteArray text = file.readAll();
    if (text.contains('\0'))
        return no(QStringLiteral("That file isn't text."));
    return {{QStringLiteral("file"), real}, {QStringLiteral("text"), QString::fromUtf8(text).left(8000)}};
}

ChangeProposal Hands::proposalFor(const QString &area, const QString &name, const QString &value, QString *problem) const
{
    const auto fail = [problem](const QString &why) {
        *problem = why;
        return ChangeProposal{};
    };
    const QVariantMap now = look(area);
    if (now.contains(QStringLiteral("problem")))
        return fail(now.value(QStringLiteral("problem")).toString());
    if (!now.contains(name))
        return fail(QStringLiteral("%1 has nothing called %2. It has: %3.").arg(area, name.left(80), QStringList(now.keys()).join(QStringLiteral(", "))));
    const QVariantMap setting = now.value(name).toMap();
    const QStringList can = setting.value(QStringLiteral("can be")).toStringList();
    const QString was = setting.value(QStringLiteral("now")).toString();
    if (!can.contains(value))
        return fail(QStringLiteral("%1 can be: %2.").arg(name, can.join(QStringLiteral(", "))));
    if (was == value)
        return fail(QStringLiteral("%1 is already %2.").arg(name, value));

    ChangeProposal p;
    p.why = QStringLiteral("You asked for it.");
    if (area == QLatin1String("look")) {
        const auto set = [](const QString &scheme) {
            return QStringLiteral("plasma-apply-colorscheme %1 && [ \"$(kreadconfig6 --file kdeglobals --group General --key ColorScheme --default BreezeLight)\" = %1 ]").arg(quoted(scheme));
        };
        p.title = QStringLiteral("Colours: %1 to %2").arg(was, value);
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
        p.title = QStringLiteral("Pointer %1: %2 to %3").arg(name, was, value);
        p.command = set(sizes ? theme : value, sizes ? value : size);
        p.undo = set(theme, size);
        p.check = QStringLiteral("kreadconfig6 --file kcminputrc --group Mouse --key %1").arg(sizes ? QStringLiteral("cursorSize") : QStringLiteral("cursorTheme"));
    } else {
        const QString script = QStringLiteral("sh %1 ").arg(quoted(m_setup.skills + QStringLiteral("/startup-app.sh")));
        const QString app = setting.value(QStringLiteral("is")).toString();
        p.title = value == QLatin1String("off") ? QStringLiteral("%1 no longer opens at sign-in").arg(app)
                                                : QStringLiteral("%1 opens at sign-in").arg(app);
        p.command = script + value + QLatin1Char(' ') + quoted(name);
        p.undo = script + was + QLatin1Char(' ') + quoted(name);
        p.check = script + QStringLiteral("state ") + quoted(name);
    }
    p.what = p.title;
    return p;
}

QVariantMap Hands::wouldChange(const QString &area, const QString &name, const QString &value) const
{
    QString problem;
    const ChangeProposal p = proposalFor(area, name, value, &problem);
    return problem.isEmpty() ? QVariantMap{{QStringLiteral("what"), p.what}} : no(problem);
}

void Hands::change(const QString &area, const QString &name, const QString &value, const Reply &reply)
{
    QString problem;
    const ChangeProposal p = proposalFor(area, name, value, &problem);
    if (!problem.isEmpty())
        reply(no(problem));
    else
        make(p, reply);
}

QString Hands::Move::seen() const
{
    const QString all = from + QLatin1Char('\0') + to + QLatin1Char('\0') + names.join(QLatin1Char('\0'));
    return QString::fromLatin1(QCryptographicHash::hash(all.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QString Hands::Move::what() const
{
    return names.size() == 1 ? QStringLiteral("Move %1").arg(names.first())
                             : QStringLiteral("Move %1 files: %2").arg(names.size()).arg(listed(names));
}

Hands::Move Hands::moveFor(const QString &from, const QString &match, const QString &to) const
{
    Move move;
    move.from = folderFor(from, false, &move.problem);
    if (!move.problem.isEmpty())
        return move;
    move.to = folderFor(to, true, &move.problem);
    if (!move.problem.isEmpty())
        return move;
    if (move.from == move.to) {
        move.problem = QStringLiteral("They are in %1 already.").arg(said(move.to));
        return move;
    }
    const QRegularExpression fits(QRegularExpression::wildcardToRegularExpression(match),
                                  QRegularExpression::CaseInsensitiveOption);
    // A download still coming in is left to finish.
    static const QStringList unfinished{QStringLiteral("part"), QStringLiteral("crdownload"), QStringLiteral("tmp")};
    for (const QString &name : QDir(move.from).entryList(QDir::Files | QDir::NoSymLinks, QDir::Name)) {
        if (!fits.match(name).hasMatch() || unfinished.contains(QFileInfo(name).suffix().toLower()))
            continue;
        if (std::any_of(name.cbegin(), name.cend(), [](QChar c) { return c.category() == QChar::Other_Control; }))
            continue;
        const QFileInfo there(move.to + QLatin1Char('/') + name);
        (there.exists() || there.isSymLink() ? move.taken : move.names).append(name);
    }
    if (move.names.isEmpty()) {
        move.problem = move.taken.isEmpty()
            ? QStringLiteral("Nothing in %1 fits %2.").arg(said(move.from), match.left(80))
            : QStringLiteral("%1 already has a file by that name: %2. Nothing is replaced.").arg(said(move.to), listed(move.taken));
        return move;
    }
    if (move.names.size() > MostFiles) {
        move.problem = QStringLiteral("That is %1 files, more than the %2 moved at once.").arg(move.names.size()).arg(MostFiles);
        return move;
    }
    for (QString at = move.to; at != m_setup.home && !QFileInfo::exists(at); at = QFileInfo(at).path())
        move.makes.prepend(at);
    return move;
}

QVariantMap Hands::wouldMove(const QString &from, const QString &match, const QString &to) const
{
    const Move move = moveFor(from, match, to);
    if (!move.problem.isEmpty())
        return no(move.problem);
    QString what = QStringLiteral("%1, from %2 to %3").arg(move.what(), said(move.from), said(move.to));
    if (!move.makes.isEmpty())
        what += QStringLiteral(", a new folder");
    if (!move.taken.isEmpty())
        what += QStringLiteral(". Left where they are, since %1 has files by those names: %2").arg(said(move.to), listed(move.taken));
    return {{QStringLiteral("what"), what}, {QStringLiteral("seen"), move.seen()}, {QStringLiteral("files"), move.names}};
}

void Hands::move(const QString &from, const QString &match, const QString &to, const QString &seen, const Reply &reply)
{
    const Move move = moveFor(from, match, to);
    if (!move.problem.isEmpty()) {
        reply(no(move.problem));
        return;
    }
    if (move.seen() != seen) {
        reply(no(QStringLiteral("The files changed since you were asked, so nothing was moved.")));
        return;
    }
    ChangeProposal p;
    p.why = QStringLiteral("You asked for it.");
    p.title = QStringLiteral("%1 to %2").arg(move.names.size() == 1 ? QStringLiteral("Moved %1").arg(move.names.first())
                                                                     : QStringLiteral("Moved %1 files").arg(move.names.size()),
                                              said(move.to));
    p.what = QStringLiteral("%1, from %2 to %3").arg(move.what(), said(move.from), said(move.to));
    QStringList go;
    if (!move.makes.isEmpty())
        go << QStringLiteral("mkdir -p -- %1").arg(quoted(move.to));
    // none-fail: a file that turned up there meanwhile is never replaced.
    QString back = QStringLiteral("left=0; back() { if [ -f \"$2\" ]; then mv -T --update=none-fail -- \"$2\" \"$1\" || left=1; "
                                  "elif [ ! -f \"$1\" ]; then echo \"Not there any more: $2\"; left=1; fi; }; ");
    for (const QString &name : move.names) {
        const QString was = quoted(move.from + QLatin1Char('/') + name);
        const QString now = quoted(move.to + QLatin1Char('/') + name);
        go << QStringLiteral("mv -T --update=none-fail -- %1 %2").arg(was, now);
        back += QStringLiteral("back %1 %2; ").arg(was, now);
    }
    // Only folders the move made, and only while they are empty.
    for (auto it = move.makes.crbegin(); it != move.makes.crend(); ++it)
        back += QStringLiteral("rmdir -- %1 2>/dev/null; ").arg(quoted(*it));
    p.command = go.join(QStringLiteral(" && "));
    p.undo = back + QStringLiteral("[ $left = 0 ]");
    // Put together piece by piece: a file's name may hold a "%1" of its own.
    QStringList all;
    for (const QString &name : move.names)
        all << quoted(name);
    p.check = QStringLiteral("n=0; for f in ") + all.join(QLatin1Char(' ')) + QStringLiteral("; do [ -f ") + quoted(move.to)
        + QStringLiteral("/\"$f\" ] && n=$((n+1)); done; echo \"$n of %1 are there\"").arg(move.names.size());
    make(p, reply);
}

void Hands::make(const ChangeProposal &proposal, const Reply &reply)
{
    if (m_waiting || m_runner->busy()) {
        reply(no(QStringLiteral("Another change is still being made.")));
        return;
    }
    m_waiting = reply;
    if (m_runner->make(proposal).isEmpty()) {
        m_waiting = {};
        reply(no(QStringLiteral("It wasn't made, since it couldn't be made safely here.")));
    }
}

void Hands::putBack(const QString &id, const Reply &reply)
{
    if (m_waiting || m_runner->busy()) {
        reply(no(QStringLiteral("Another change is still being made.")));
        return;
    }
    m_waiting = reply;
    QString why;
    if (!m_runner->undo(id, &why)) {
        m_waiting = {};
        reply(no(why));
    }
}

} // namespace splitrock::hands
