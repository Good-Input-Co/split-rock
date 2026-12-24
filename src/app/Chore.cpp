// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/Chore.h"

#include "app/Admin.h"
#include "app/Product.h"

#include <QDebug>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>

#include <memory>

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
    return false;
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
    if (m_log.size() > 20000)
        m_log = m_log.right(16000);
}

void Chore::close()
{
    if (busy())
        return;
    stopRunning();
    setStage(QString());
}

void Chore::stopRunning()
{
    if (!m_process)
        return;
    m_process->disconnect(this);
    m_process->kill();
    m_process->waitForFinished(1000);
    m_process->deleteLater();
    m_process = nullptr;
}

void Chore::restart()
{
    // The desktop's own prompt, which counts down and can be cancelled.
    QProcess::startDetached(QStringLiteral("qdbus6"), {QStringLiteral("org.kde.LogoutPrompt"),
                                                       QStringLiteral("/LogoutPrompt"),
                                                       QStringLiteral("promptReboot")});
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
    return job == QLatin1String("restore-list") || job == QLatin1String("unused") || job == QLatin1String("kept");
}

QString Chore::size(qint64 kb)
{
    if (kb >= 1024 * 1024)
        return QStringLiteral("%1 GB").arg(kb / 1024.0 / 1024.0, 0, 'f', kb >= 10 * 1024 * 1024 ? 0 : 1);
    if (kb >= 1024)
        return QStringLiteral("%1 MB").arg(qRound(kb / 1024.0));
    return QStringLiteral("%1 KB").arg(std::max<qint64>(kb, 0));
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
                std::function<void(const QString &)> eachLine)
{
    // Nothing to start, as when the administrator's program can't be
    // trusted: told as a program that couldn't start would be, once the
    // caller has set the card's stage.
    if (program.isEmpty()) {
        QTimer::singleShot(0, this, [done] { done(-2, QStringLiteral("Nothing could be started.")); });
        return;
    }
    auto *process = new QProcess(this);
    m_process = process;
    process->setProcessChannelMode(QProcess::MergedChannels);
    process->setProgram(program.first());
    process->setArguments(program.mid(1));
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
        else if (timedOut)
            *output += QStringLiteral("\nStopped: it was still running when its time was up.");
        if (m_process == process)
            m_process = nullptr;
        process->deleteLater();
        const int code = timedOut && viaRegister ? 124 : status == QProcess::NormalExit ? exitCode : -1;
        if (viaRegister)
            m_carryingOn = code == 124;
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
        connect(limit, &QTimer::timeout, process, [process] {
            process->setProperty("timedOut", true);
            process->kill();
        });
        connect(process, &QProcess::started, limit, [limit, timeLimit] { limit->start(timeLimit); });
    }
    process->start();
    process->closeWriteChannel();
}

} // namespace splitrock
