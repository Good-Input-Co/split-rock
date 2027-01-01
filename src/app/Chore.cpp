// SPDX-License-Identifier: GPL-2.0-or-later
#include <QLocale>
#include "app/Chore.h"

#include "app/Admin.h"
#include "app/Product.h"
#include "app/TakesPoints.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>

#include <memory>

#include <errno.h>
#include <signal.h>
#include <unistd.h>

namespace splitrock {

namespace {

const QString Shell = QStringLiteral("/bin/sh");

} // namespace

Chore::Chore(QObject *parent)
    : QObject(parent)
    , m_admin{adminHelper()}
{
}

Chore::~Chore()
{
    // What runs as the administrator keeps going without Split Rock: it
    // writes to its own log, and its process is out of Split Rock's reach.
    stopRunning();
}

bool Chore::busy() const
{
    return repairing();
}

void Chore::setStage(const QString &stage)
{
    if (m_stage == stage)
        return;
    m_stage = stage;
    // A change carrying on is said only where the card says the change
    // ended; any other stage starts afresh.
    if (stage != QLatin1String("failed"))
        m_carryingOn = false;
    // Going on without a restore point was said of one change: it holds
    // while that change is made, and no further.
    static const QStringList making{QStringLiteral("rechecking"), QStringLiteral("updating"), QStringLiteral("installing"),
                                    QStringLiteral("removing"), QStringLiteral("adding"), QStringLiteral("clearing")};
    if (!making.contains(stage))
        m_without = false;
    if (making.contains(stage) || stage.isEmpty()) {
        m_points.clear();
        m_pointsNote.clear();
    }
    Q_EMIT changed();
}

void Chore::setNow(const QString &now)
{
    m_now = now;
    Q_EMIT progressChanged();
}

void Chore::setProgress(int done, int total)
{
    m_done = done;
    m_total = total;
    Q_EMIT progressChanged();
}

void Chore::clearProgress()
{
    m_done = 0;
    m_total = 0;
    m_now.clear();
    m_log.clear();
    Q_EMIT progressChanged();
}

void Chore::appendLog(const QString &line)
{
    m_log += line + QLatin1Char('\n');
    // The fold holds the end of it.
    if (m_log.size() > 20000) {
        // From a whole line on: half an address isn't known for one.
        const qsizetype next = m_log.indexOf(QLatin1Char('\n'), m_log.size() - 16000);
        m_log = m_log.mid(next + 1);
    }
}

QString Chore::logToShare() const
{
    return toShare(m_log, QDir::homePath(), updateKey(QStringLiteral("/etc/pacman.d/shuffle-source")));
}

QString Chore::updateKey(const QString &source)
{
    QFile file(source);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    static const QRegularExpression server(QStringLiteral(R"(^Server *= *[^\s:]+://[^/\s]*/([A-Za-z0-9-]{8,64})/)"),
                                           QRegularExpression::MultilineOption);
    return server.match(QString::fromUtf8(file.readAll())).captured(1);
}

QString Chore::toShare(QString text, const QString &home, const QString &key)
{
    if (!key.isEmpty())
        text.replace(key, QStringLiteral("[key]"), Qt::CaseInsensitive);
    // Shuffle's updates come from an address that holds the person's key and
    // their PC's number, and any other server's may hold a password.
    static const QRegularExpression address(QStringLiteral(R"(\b([a-z][a-z0-9+.-]*://)(?:[^\s/'"<>]*@)?([^\s/'"<>?#@]+)[^\s'"<>]*)"),
                                            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression numbered(QStringLiteral(R"([^\s'"<>]*\bpc-[0-9a-f]{8,}[^\s'"<>]*)"),
                                             QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression homes(QStringLiteral(R"(/home/[^\s/'":]+)"));
    text.replace(address, QStringLiteral("\\1\\2/[left out]"));
    text.replace(numbered, QStringLiteral("[address left out]"));
    if (home.size() > 1) {
        text.replace(QRegularExpression(QRegularExpression::escape(home) + QStringLiteral(R"((?![\w.-]))")), QStringLiteral("~"));
        // "root" is on every computer, and says nothing about the person.
        const QString name = home.section(QLatin1Char('/'), -1);
        if (name.size() > 1 && name != QLatin1String("root"))
            text.replace(QRegularExpression(QStringLiteral(R"((?<![\w-])%1(?![\w-]))").arg(QRegularExpression::escape(name))),
                         QStringLiteral("[name]"));
    }
    text.replace(homes, QStringLiteral("/home/[name]"));
    return text;
}

void Chore::close()
{
    if (!canClose())
        return;
    // Whatever still runs only looks. All it started ends with it: a look for
    // updates left going would hold the list from the next one.
    stopRunning(true);
    setStage(QString());
}

bool Chore::onlyLooking() const
{
    return stage() == QLatin1String("looking") && !repairing();
}

bool Chore::takesPoints() const
{
    return m_takesPoints ? *m_takesPoints : computerTakesPoints();
}

void Chore::setPoints(const QString &points)
{
    m_points = points;
    if (points.isEmpty() || points == QLatin1String("repairing"))
        m_pointsNote.clear();
    Q_EMIT changed();
}

void Chore::repairPoints()
{
    if (busy() || m_points.isEmpty())
        return;
    const QString id = QStringLiteral("points-%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    QString unrecorded;
    if (!writeDown(id, QStringLiteral("Repaired restore points"), QString(), &unrecorded)) {
        m_pointsNote = QStringLiteral("Nothing was changed: it couldn't be written in the notebook first. %1").arg(unrecorded);
        setPoints(QStringLiteral("unrepaired"));
        return;
    }
    setNow(QStringLiteral("Waiting for your password"));
    setPoints(QStringLiteral("repairing"));
    // Never stopped by a timer: the password prompt waits for the person.
    run(asAdmin(QStringLiteral("restore-repair")), -1,
        [this, id](int exitCode, const QString &output) {
            setNow(QString());
            m_pointsNote = exitCode == 0 ? QStringLiteral("Restore points work again.")
                : exitCode == 126 || exitCode == 127
                ? QStringLiteral("The password prompt was closed, so nothing was repaired.")
                : output.contains(QLatin1String("still can't be taken (full)"))
                ? QStringLiteral("The drive is too full for a restore point. Free up some space, then try again.")
                : output.contains(QLatin1String("still can't be taken (readonly)"))
                ? QStringLiteral("The computer was started from a restore point, which can't be changed. Restart it as usual, then try again.")
                : QStringLiteral("They couldn't be repaired, and nothing else was changed.");
            setPoints(exitCode == 0 ? QStringLiteral("repaired") : QStringLiteral("unrepaired"));
            report(id, exitCode == 0,
                   exitCode == 0 ? QStringLiteral("Repaired restore points") : QStringLiteral("Repairing restore points didn't finish"),
                   QStringLiteral("%1 repaired restore points, as the person asked. %2\nThe end of the output:\n%3")
                       .arg(productName(), m_pointsNote, output.right(2000)));
        },
        [this](const QString &line) { appendLog(line); });
}

void Chore::carryOnWithout()
{
    if (busy() || m_points.isEmpty())
        return;
    m_without = true;
    again();
}

void Chore::tryAgain()
{
    if (busy() || m_points != QLatin1String("repaired"))
        return;
    m_without = false;
    again();
}

void Chore::stopRunning(bool all)
{
    ++m_runs;
    if (!m_process)
        return;
    m_process->disconnect(this);
    // Each program is started as the head of a group of its own.
    if (all && m_process->processId() > 0)
        ::kill(-pid_t(m_process->processId()), SIGTERM);
    m_process->kill();
    // One behind the password prompt is the administrator's, which can't be
    // stopped from here: it is left to end by itself rather than waited for.
    if (m_process->processId() > 0 && ::kill(pid_t(m_process->processId()), 0) != 0 && errno == EPERM) {
        connect(m_process, &QProcess::finished, m_process, &QObject::deleteLater);
        m_process->setParent(nullptr);
    } else {
        m_process->waitForFinished(1000);
        m_process->deleteLater();
    }
    m_process = nullptr;
}

void Chore::restart()
{
    // The person pressed Restart now: no second question (0.2.test4). The
    // desktop still asks each app to close, and one with unsaved work asks
    // the person itself.
    QProcess::startDetached(QStringLiteral("qdbus6"), {QStringLiteral("org.kde.Shutdown"),
                                                       QStringLiteral("/Shutdown"),
                                                       QStringLiteral("org.kde.Shutdown.logoutAndReboot")});
}

void Chore::openLink(const QString &link)
{
    const QUrl url(link);
    if (url.scheme() == QLatin1String("https"))
        QProcess::startDetached(QStringLiteral("xdg-open"), {url.toString()});
}

QStringList Chore::asPerson(const QString &script, const QStringList &arguments) const
{
    return QStringList{Shell, QStringLiteral("-c"), script, productName()} + arguments;
}

QStringList Chore::asAdmin(const QString &job, const QStringList &arguments) const
{
    QString why;
    // A job the register carries goes there; every other job, and every job
    // where the register isn't running, keeps the password prompt
    // (docs/REGISTER.md § Moving the Helpers' jobs). Tests that run without a
    // prompt use the register only when they gave one.
    const bool asked = m_askRegister && !m_elevate.isEmpty();
    const QStringList carries = asked ? registerCarries() : m_carries;
    if (carries.contains(job)) {
        const QStringList client = asked ? QStringList{registerProgram()} : m_register;
        const QStringList program = registerJob(client, job, arguments, &why);
        if (!program.isEmpty())
            return program;
        qWarning().noquote() << QStringLiteral("%1: won't use the register: %2").arg(productName(), why);
    }
    const QStringList program = adminJob(m_elevate, m_admin, job, arguments, m_logs, &why);
    if (program.isEmpty())
        qWarning().noquote() << QStringLiteral("%1: won't ask for the administrator: %2").arg(productName(), why);
    return program;
}

bool Chore::writeDown(const QString &id, const QString &title, const QString &undo, QString *error)
{
    return !m_writeDown || m_writeDown(id, title, undo, error);
}

void Chore::report(const QString &id, bool ok, const QString &shown, const QString &text)
{
    if (m_report)
        m_report(id, ok, shown, text);
}

Chore::Step Chore::pacmanStep(const QString &line, int done, int total)
{
    static const QRegularExpression packages(QStringLiteral(R"(^Packages? \((\d+)\))"));
    static const QRegularExpression working(
        QStringLiteral(R"(^(upgrading|installing|reinstalling|downgrading|removing) (\S+?)\.\.\.)"));
    Step step;
    const QString trimmed = line.trimmed();
    QRegularExpressionMatch m = packages.match(trimmed);
    if (m.hasMatch()) {
        step.total = m.captured(1).toInt();
        step.now = QStringLiteral("Getting ready: %1 packages").arg(step.total);
        return step;
    }
    m = working.match(trimmed);
    if (m.hasMatch()) {
        step.counts = true;
        step.name = m.captured(2);
        const QString verb = m.captured(1) == QLatin1String("removing") ? QStringLiteral("Removing")
                                                                          : QStringLiteral("Installing");
        step.now = total > 0 ? QStringLiteral("%1 %2 of %3: %4").arg(verb).arg(done + 1).arg(total).arg(m.captured(2))
                             : QStringLiteral("%1 %2").arg(verb, m.captured(2));
        return step;
    }
    if (trimmed.startsWith(QLatin1String(":: Synchronizing package databases")))
        step.now = QStringLiteral("Checking what's new");
    else if (trimmed.startsWith(QLatin1String(":: Retrieving packages")))
        step.now = QStringLiteral("Downloading");
    else if (trimmed.startsWith(QLatin1String("checking keyring")) || trimmed.startsWith(QLatin1String("checking package integrity")))
        step.now = QStringLiteral("Checking it's genuine");
    else if (trimmed.startsWith(QLatin1String("checking for file conflicts")) || trimmed.startsWith(QLatin1String("checking available disk space")))
        step.now = QStringLiteral("Checking there's room");
    else if (trimmed.startsWith(QLatin1String(":: Running post-transaction hooks")))
        step.now = QStringLiteral("Finishing up");
    return step;
}

bool Chore::suitePart(const QString &name)
{
    static const QRegularExpression suite(QStringLiteral("^(kadunce|tettegouche|temperance|gooseberry|shuffle([-.].*)?)$"));
    return suite.match(name).hasMatch();
}

QString Chore::heldForName(const QString &holder, bool shuffle)
{
    return shuffle && suitePart(holder) ? QStringLiteral("Shuffle") : holder;
}

QString Chore::whyFailed(const QString &output, int exitCode, const QString &what)
{
    // The register's line tells a closed window from a refusal only where the
    // password agent says it was closed. KDE's agent (Shuffle's too) can't:
    // polkit-qt answers every ending, Cancel included, as a failure, so
    // polkit never marks it dismissed (0.2.test5 U1). A refusal then reads
    // true either way.
    static const QRegularExpression locked(QStringLiteral("Not allowed: this account is locked until (\\d+)\\."));
    if (const QRegularExpressionMatch m = locked.match(output); exitCode == 126 && m.hasMatch()) {
        const QDateTime until = QDateTime::fromSecsSinceEpoch(m.captured(1).toLongLong());
        const QString at = QLocale().toString(until.time(), QLocale::ShortFormat);
        return until.date() == QDate::currentDate()
            ? QStringLiteral("Too many wrong passwords: this account is locked until %1, so nothing was changed. Try again then.").arg(at)
            : QStringLiteral("Too many wrong passwords: this account is locked until %1 on %2, so nothing was changed. Try again then.")
                  .arg(at, QLocale().toString(until.date(), QLocale::ShortFormat));
    }
    if (exitCode == 126 && output.contains(QLatin1String("Not allowed: this account is locked until an administrator unlocks it.")))
        return QStringLiteral("Too many wrong passwords: this account is locked until an administrator unlocks it, so nothing was changed.");
    if (exitCode == 126 && output.contains(QLatin1String("Not allowed: the password wasn't right.")))
        return QStringLiteral("The password window closed without the right password, so nothing was changed.");
    // pkexec's own: the prompt was dismissed, or not allowed.
    if (exitCode == 126 || exitCode == 127)
        return QStringLiteral("The password prompt was closed, so nothing was changed.");
    if (exitCode == -2)
        return QStringLiteral("%1 couldn't start: this computer has no password prompt for it.").arg(what);
    // The register runs a change on its own: when the card stops waiting,
    // or the register restarts, the change carries on.
    if (exitCode == 124)
        return QStringLiteral("%1 is still running. It carries on by itself, and What changed shows when it's done.").arg(what);
    const QString text = output.toLower();
    // The source rule: what it needs, by name and source.
    static const QRegularExpression outside(QStringLiteral("only inputOS's own shelf and Flathub install from here, and this needs ([^\\n]*)"));
    const QRegularExpressionMatch source = outside.match(output);
    if (source.hasMatch())
        return QStringLiteral("Only inputOS's own shelf and Flathub install from here, and this needs %1, so nothing was "
                              "installed.")
            .arg(source.captured(1).trimmed().left(300));
    if (text.contains(QLatin1String("refused: started from a restore point")))
        return QStringLiteral("The computer was started from a restore point, so nothing was changed. Keep it from Restore points, "
                              "or restart as usual, then try again.");
    // A restore point was asked for and couldn't be taken.
    if (text.contains(QLatin1String("refused: no restore point (full)")))
        return QStringLiteral("The drive is too full for a restore point, so nothing was changed. Free up some space, or carry on "
                              "without one: then this can't be gone back from.");
    if (text.contains(QLatin1String("refused: no restore point (readonly)")))
        return QStringLiteral("The computer was started from a restore point, which can't be changed. Restart it as usual, then try again.");
    if (text.contains(QLatin1String("refused: no restore point")))
        return QStringLiteral("One is taken before each change, so it can be gone back from. This one couldn't be, so nothing "
                              "was changed. Carry on without one and this change can't be gone back from.");
    // The install job tried the app to one side and it couldn't open here.
    if (text.contains(QLatin1String("refused: update first:")))
        return QStringLiteral("It needs newer parts of the system than this computer has and wouldn't open, so it wasn't "
                              "installed. Update this computer, then try again.");
    if (text.contains(QLatin1String("refused: no room to check")))
        return QStringLiteral("There wasn't enough free space to check that it opens here, so nothing was installed. "
                              "Free up some space, then try again.");
    if (text.contains(QLatin1String("refused: couldn't check ")))
        return QStringLiteral("It couldn't be checked that it opens on this computer, so nothing was installed. Update this "
                              "computer, then try again.");
    static const QRegularExpression held(QStringLiteral("refused: held back by ([^\\s:]+):"));
    if (const QRegularExpressionMatch m = held.match(output); m.hasMatch())
        return QStringLiteral("It needs newer parts of the system than this computer has and wouldn't open, so it wasn't "
                              "installed. Those parts are waiting for %1's matching build: it can install once Update "
                              "brings them. If Flathub has it, that one can install now.")
            .arg(heldForName(m.captured(1), true));
    if (text.contains(QLatin1String("another change is running")))
        return QStringLiteral("Another change is still running, so nothing was changed. Try again when it has finished; "
                              "What changed shows when it's done.");
    if (text.contains(QLatin1String("unable to lock database")))
        return QStringLiteral("Something else was installing, so nothing was changed. Try again when it has finished. "
                              "If nothing is, open Update: it can put right one that was cut off.");
    // The download's own trouble, before a lost connection: both end with
    // the same line.
    if (text.contains(QLatin1String("failure writing output to destination"))
        || (text.contains(QLatin1String("failed to retrieve some files")) && text.contains(QLatin1String("no space left on device"))))
        return QStringLiteral("The disk filled up during the download, so nothing was changed. Free up some space and try again.");
    if (text.contains(QLatin1String("failed to retrieve some files")) && text.contains(QLatin1String("returned error: 404")))
        return QStringLiteral("This computer's list of apps is older than the one online, so nothing was changed. "
                              "Update this computer, then try again.");
    if (text.contains(QLatin1String("could not resolve host")) || text.contains(QLatin1String("failed to retrieve some files"))
        || text.contains(QLatin1String("failed to synchronize")))
        return QStringLiteral("Nothing could be downloaded. Check the internet connection and try again; "
                              "nothing was changed.");
    if (text.contains(QLatin1String("not enough free disk space")))
        return QStringLiteral("There wasn't enough free space, so nothing was changed.");
    // Before the check of signatures: pacman ends both with the same words.
    if (text.contains(QLatin1String("could not fully load metadata")))
        return QStringLiteral("An earlier update was cut off and left part of the system half changed, so nothing was changed "
                              "now. Open Update for what to do.");
    // Keys first: pacman calls a package corrupted for them too, and only an
    // "is invalid" signature means the file isn't the one that was signed.
    static const QRegularExpression keys(QStringLiteral(
        "unknown trust|marginal trust|never be trusted|missing required signature|signature from .* is expired|key \".*\" (?:is (?:unknown|disabled)|could not be)"));
    if (keys.match(text).hasMatch())
        return QStringLiteral("Some packages couldn't be checked as genuine, so nothing was installed. This is usually "
                              "the security keys being out of date.");
    // A power cut leaves its downloads empty or short. pacman has just
    // deleted each one it names, so the next try downloads it again.
    if (text.contains(QLatin1String("invalid or corrupted package")) || text.contains(QLatin1String("signature from")))
        return QStringLiteral("A download didn't match its maker's signature, so nothing was installed. Usually it was cut short. "
                              "The bad copy has been cleared away: try again. If it happens again, try later: the server may be "
                              "at fault.");
    if (text.contains(QLatin1String("conflicting files")))
        return QStringLiteral("Two packages wanted the same file, so nothing was installed.");
    if (text.contains(QLatin1String("breaks dependency")))
        return QStringLiteral("Other apps on this computer need it, so nothing was removed.");
    if (text.contains(QLatin1String("unable to satisfy dependency")) || text.contains(QLatin1String("could not satisfy dependencies"))
        || text.contains(QLatin1String("conflicting dependencies")))
        return QStringLiteral("Something installed on this computer is in the way, often an app from outside "
                              "the official shelf. Nothing was installed.");
    if (text.contains(QLatin1String("stopped:")))
        return QStringLiteral("%1 was stopped.").arg(what);
    return QStringLiteral("%1 didn't finish. Nothing more was changed; the system's log has what happened.").arg(what);
}

bool Chore::readOnlyJob(const QString &job)
{
    return job == QLatin1String("restore-list") || job == QLatin1String("unused") || job == QLatin1String("kept")
        || job == QLatin1String("package-versions") || job == QLatin1String("package-changed") || job == QLatin1String("servers-look");
}

QString Chore::size(qint64 kb)
{
    if (kb >= 1024 * 1024)
        return QStringLiteral("%1 GB").arg(kb / 1024.0 / 1024.0, 0, 'f', kb >= 10 * 1024 * 1024 ? 0 : 1);
    if (kb >= 1024)
        return QStringLiteral("%1 MB").arg(qRound(kb / 1024.0));
    return QStringLiteral("%1 KB").arg(std::max<qint64>(kb, 0));
}

QString Chore::returnsScript()
{
    return QStringLiteral(R"SH(echo "@@ returns"
# inputOS keeps an update open until all of it is on the drive (update-guard).
# One that was cut off sends every start to the restore point from before it,
# until that one is kept. Nothing is said while an update runs, or while
# inputOS still looks over what the cut left.
if [ -r /var/lib/inputos/update-open ] && ! pgrep -x 'pacman|paru|yay|pamac' >/dev/null 2>&1; then
    cut=
    case "$(awk 'NR == 1 { print $2 }' /var/lib/inputos/cut-off-update 2>/dev/null)" in
        restore) cut=yes ;;
        checking) ;;
        *) for d in /var/lib/pacman/local/*/; do [ ! -d "$d" ] || [ -f "$d/desc" ] || cut=yes; done ;;
    esac
    grep -q 'subvol=[^ ]*/[0-9][0-9]*/snapshot' /proc/cmdline 2>/dev/null && cut=yes
    [ -z "$cut" ] || sed -n 's/.*"pre": *\([1-9][0-9]*\)[,}].*/\1/p' /var/lib/inputos/update-open 2>/dev/null | head -n 1
fi
)SH");
}

QMap<QString, QStringList> Chore::sections(const QString &output)
{
    QMap<QString, QStringList> found;
    QString section;
    for (const QString &raw : output.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1String("@@ "))) {
            section = line.mid(3).trimmed();
            found[section];
            continue;
        }
        if (!line.isEmpty())
            found[section].append(line);
    }
    return found;
}

void Chore::run(const QStringList &program, int timeLimit, std::function<void(int, const QString &)> done,
                std::function<void(const QString &)> eachLine, AtTimeLimit atLimit)
{
    // Nothing to start, as when the administrator's program can't be
    // trusted: told as a program that couldn't start would be, once the
    // caller has set the card's stage.
    if (program.isEmpty()) {
        QTimer::singleShot(0, this, [this, done, mine = ++m_runs] {
            if (mine == m_runs)
                done(-2, QStringLiteral("Nothing could be started."));
        });
        return;
    }
    auto *process = new QProcess(this);
    m_process = process;
    process->setProcessChannelMode(QProcess::MergedChannels);
    process->setProgram(program.first());
    process->setArguments(program.mid(1));
    process->setChildProcessModifier([] { ::setpgid(0, 0); });
    auto output = std::make_shared<QString>();
    auto partial = std::make_shared<QString>();
    connect(process, &QProcess::readyRead, this, [process, output, partial, eachLine] {
        const QString chunk = QString::fromUtf8(process->readAll());
        *output += chunk;
        *partial += chunk;
        qsizetype end;
        while ((end = partial->indexOf(QLatin1Char('\n'))) >= 0) {
            const QString line = partial->left(end);
            partial->remove(0, end + 1);
            if (eachLine)
                eachLine(line);
        }
    });
    // A change the register runs isn't stopped with the card: only the wait
    // for it is.
    const bool viaRegister = program.size() > 2 && program.first().contains(QLatin1String("split-rock-register"))
        && program.contains(QStringLiteral("call")) && !Chore::readOnlyJob(program.value(program.indexOf(QStringLiteral("call")) + 1));
    connect(process, &QProcess::finished, this, [this, process, output, done, viaRegister](int exitCode, QProcess::ExitStatus status) {
        *output += QString::fromUtf8(process->readAll());
        const bool timedOut = process->property("timedOut").toBool();
        if (timedOut && viaRegister)
            *output += QStringLiteral("\nStill running: it carries on by itself.");
        else if (timedOut) {
            // A look stopped halfway through a line leaves part of one, such
            // as the start of a longer file name: it's no line at all.
            if (output->startsWith(QLatin1String("@@ ")))
                output->truncate(output->lastIndexOf(QLatin1Char('\n')) + 1);
            *output += QStringLiteral("\nStopped: it was still running when its time was up.");
        }
        if (m_process == process)
            m_process = nullptr;
        process->deleteLater();
        const int code = timedOut && viaRegister ? 124 : status == QProcess::NormalExit ? exitCode : -1;
        if (viaRegister)
            m_carryingOn = code == 124;
        // Only a change's own card has its stage at "failed" afterwards.
        if (code != 0 && output->contains(QLatin1String("refused: no restore point (")))
            m_points = output->contains(QLatin1String("refused: no restore point (full)")) ? QStringLiteral("full")
                                                                                       : QStringLiteral("failed");
        done(code, output->trimmed());
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, done](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        if (m_process == process)
            m_process = nullptr;
        process->deleteLater();
        done(-2, QStringLiteral("%1 could not be started.").arg(process->program()));
    });
    if (timeLimit > 0) {
        auto *limit = new QTimer(process);
        limit->setSingleShot(true);
        connect(limit, &QTimer::timeout, process, [process, atLimit] {
            process->setProperty("timedOut", true);
            // The whole group it started (setpgid above): a look's pipeline
            // went on running beside the next look otherwise (0.2.test4 W1).
            // Never for one that fetches: stopped dead, a fetch leaves its
            // lock behind and, on a slow line, would never finish.
            if (const qint64 pid = process->processId(); atLimit == AtTimeLimit::WholeGroup && pid > 0)
                ::kill(-pid_t(pid), SIGKILL);
            process->kill();
        });
        connect(process, &QProcess::started, limit, [limit, timeLimit] { limit->start(timeLimit); });
    }
    process->start();
    process->closeWriteChannel();
}

} // namespace splitrock
