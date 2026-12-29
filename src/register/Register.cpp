// SPDX-License-Identifier: GPL-2.0-or-later
#include "register/Register.h"

#include "app/TakesPoints.h"
#include "register/Jobs.h"
#include "register/Protector.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QDebug>
#include <algorithm>
#include <signal.h>
#include <unistd.h>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSettings>
#include <QTimer>

#include <memory>
#include <pwd.h>

namespace splitrock::reg {

namespace {

// What a refused caller is told, in the words split-rock-admin's callers
// already read: pkexec's own exit codes for a prompt that was dismissed or
// not allowed.
constexpr int Refused = 126;
constexpr int NoAuthority = 127;

QString json(const QJsonValue &value)
{
    return QString::fromUtf8(value.isArray() ? QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact)
                                             : QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
}

} // namespace

Register::Register(Record *record, Authority *authority, Options options, QObject *parent)
    : QObject(parent)
    , m_record(record)
    , m_authority(authority)
    , m_options(std::move(options))
{
    // A change the register was running when it stopped, by a crash or a
    // restart, has no end in the record. One that runs on by itself is
    // followed to its end; one that ended meanwhile gets its end; any other
    // is closed as interrupted, so the record never says a change is still
    // running when nothing is.
    if (m_record) {
        for (const QJsonValue &value : m_record->entries({})) {
            const QJsonObject entry = value.toObject();
            const QString step = entry.value(QStringLiteral("step")).toString();
            if (entry.value(QStringLiteral("kind")).toString() == QLatin1String("change")
                && (step == QLatin1String("asked") || step == QLatin1String("started")))
                resume(entry);
        }
    }
}

namespace {

// A folder name the register made itself: its record ids, nothing else.
bool isTicket(const QString &ticket)
{
    static const QRegularExpression id(QStringLiteral(R"(^\d{8}-\d{6}-\d{4,}$)"));
    return id.match(ticket).hasMatch();
}

QByteArray readAll(const QString &path, qint64 most = 64 * 1024)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.read(most) : QByteArray();
}

// Started from a restore point, as split-rock-admin's started_from reads it.
bool startedFromRestorePoint(const QString &cmdline)
{
    static const QRegularExpression point(QStringLiteral(R"(subvol=\S*/\d+/snapshot)"));
    return point.match(QString::fromUtf8(readAll(cmdline, 8192))).hasMatch();
}

} // namespace

void Register::resume(const QJsonObject &entry)
{
    const QString ticket = entry.value(QStringLiteral("id")).toString();
    const QString folder = m_options.jobs.isEmpty() || !isTicket(ticket) ? QString() : m_options.jobs + QLatin1Char('/') + ticket;
    const bool ended = !folder.isEmpty() && QFileInfo::exists(folder + QStringLiteral("/exit"));
    if (folder.isEmpty() || (!ended && !alive(folder))) {
        m_record->write(QJsonObject{{QStringLiteral("id"), ticket}, {QStringLiteral("step"), QStringLiteral("interrupted")}});
        if (!folder.isEmpty())
            QDir(folder).removeRecursively();
        return;
    }
    Run run;
    run.ticket = ticket;
    run.uid = uint(entry.value(QStringLiteral("uid")).toInt());
    run.job = entry.value(QStringLiteral("job")).toString();
    run.title = entry.value(QStringLiteral("title")).toString();
    run.owner = entry.value(QStringLiteral("for")).toInt(-1);
    run.folder = folder;
    run.began = QFileInfo(folder).birthTime().isValid() ? QFileInfo(folder).birthTime() : QFileInfo(folder).lastModified();
    m_runs.insert(ticket, run);
    m_change = ticket;
    qInfo().noquote() << QStringLiteral("split-rock-register: %1 (%2) %3").arg(run.job, ticket,
        ended ? QStringLiteral("ended while the register was away") : QStringLiteral("is still running; following it"));
    follow(ticket);
}

bool Register::alive(const QString &folder)
{
    // "PID STARTTIME", as the job wrote it: the same process only if both
    // still match, so a number used again by another process never counts.
    const QStringList own = QString::fromLatin1(readAll(folder + QStringLiteral("/pid"), 64)).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (own.size() != 2 || own.at(0).toLongLong() <= 0)
        return false;
    const QString stat = QString::fromLatin1(readAll(QStringLiteral("/proc/%1/stat").arg(own.at(0)), 4096));
    // The command's name is in brackets and may hold spaces: count from
    // after the last bracket; the start time is the 22nd field.
    const qsizetype close = stat.lastIndexOf(QLatin1Char(')'));
    if (close < 0)
        return false;
    const QStringList fields = stat.mid(close + 2).split(QLatin1Char(' '));
    return fields.size() > 19 && fields.at(19) == own.at(1) && fields.at(0) != QLatin1String("Z");
}

void Register::launch(Run &run)
{
    run.folder = m_options.jobs + QLatin1Char('/') + run.ticket;
    run.began = QDateTime::currentDateTimeUtc();
    if (!QDir().mkpath(run.folder)) {
        line(run, QStringLiteral("The change couldn't be started: its folder couldn't be made."));
        const Run ended = run;
        finish(ended, -2);
        return;
    }
    QFile::setPermissions(run.folder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    const QStringList admin = m_options.admin + QStringList{run.job} + run.arguments;
    QStringList inhibit = m_options.inhibit;
    if (!inhibit.isEmpty())
        inhibit << QStringLiteral("--why=A change is running: %1").arg(run.title.left(120));
    const QStringList command = m_options.wrapper + QStringList{run.folder, QStringLiteral("--")} + inhibit + admin;
    QStringList environment{QStringLiteral("SPLIT_ROCK_REGISTER_UID=%1").arg(run.uid)};
    if (!m_options.logs.isEmpty())
        environment << QStringLiteral("SPLIT_ROCK_ADMIN_LOGS=") + m_options.logs;
    bool started = false;
    if (m_options.launch.isEmpty()) {
        QProcess process;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        for (const QString &one : std::as_const(environment))
            env.insert(one.section(QLatin1Char('='), 0, 0), one.section(QLatin1Char('='), 1));
        process.setProcessEnvironment(env);
        process.setProgram(command.first());
        process.setArguments(command.mid(1));
        process.setStandardInputFile(QProcess::nullDevice());
        process.setStandardOutputFile(QProcess::nullDevice());
        process.setStandardErrorFile(QProcess::nullDevice());
        started = process.startDetached();
    } else {
        // A unit of its own: outside the register's own, so stopping or
        // restarting the register never stops it.
        QStringList launch = m_options.launch;
        launch << QStringLiteral("--unit=split-rock-job-%1").arg(run.ticket)
               << QStringLiteral("--description=Split Rock: %1").arg(run.title.left(120));
        for (const QString &one : std::as_const(environment))
            launch << QStringLiteral("--setenv=") + one;
        launch << QStringLiteral("--property=RuntimeMaxSec=%1").arg(m_options.timeLimit / 1000 + 600);
        QProcess process;
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.start(launch.first(), launch.mid(1) + command);
        started = process.waitForFinished(5000) && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
        if (!started)
            qWarning().noquote() << QStringLiteral("split-rock-register: the change couldn't be started: %1")
                                        .arg(QString::fromUtf8(process.readAll()).trimmed().left(500));
    }
    if (!started) {
        line(run, QStringLiteral("split-rock-admin could not be started."));
        QDir(run.folder).removeRecursively();
        const Run ended = run;
        finish(ended, -2);
        return;
    }
    follow(run.ticket);
}

void Register::follow(const QString &ticket)
{
    auto *timer = new QTimer(this);
    m_following.insert(ticket, timer);
    auto missing = std::make_shared<int>(0);
    connect(timer, &QTimer::timeout, this, [this, ticket, timer, missing] {
        if (!m_runs.contains(ticket)) {
            timer->deleteLater();
            m_following.remove(ticket);
            return;
        }
        Run &run = m_runs[ticket];
        // New whole lines of its output.
        QFile output(run.folder + QStringLiteral("/output"));
        if (output.open(QIODevice::ReadOnly) && output.size() > run.read && output.seek(run.read)) {
            QByteArray chunk = output.read(256 * 1024);
            // Whole lines only, but all of it once the job has ended.
            const bool exited = QFileInfo::exists(run.folder + QStringLiteral("/exit"));
            const qsizetype end = exited && chunk.size() < 256 * 1024 ? chunk.size() - 1 : chunk.lastIndexOf('\n');
            if (end >= 0) {
                chunk.truncate(end + 1);
                run.read += chunk.size();
                QList<QByteArray> lines = chunk.split('\n');
                if (chunk.endsWith('\n'))
                    lines.removeLast();
                for (const QByteArray &one : std::as_const(lines))
                    line(run, QString::fromUtf8(one));
                if (output.size() > run.read)
                    return;
            }
        }
        const QString exit = QString::fromLatin1(readAll(run.folder + QStringLiteral("/exit"), 32)).trimmed();
        if (!exit.isEmpty()) {
            const int code = exit.toInt();
            timer->deleteLater();
            m_following.remove(ticket);
            const Run ended = run;
            QDir(ended.folder).removeRecursively();
            finish(ended, ended.stopping ? -1 : code);
            return;
        }
        // Gone without an end: killed, or never started at all.
        if (!alive(run.folder)) {
            // The pid is written a moment after the job starts.
            if (!QFileInfo::exists(run.folder + QStringLiteral("/pid")) && ++*missing < 150)
                return;
            if (QFileInfo::exists(run.folder + QStringLiteral("/exit")))
                return;
            timer->deleteLater();
            m_following.remove(ticket);
            line(run, QStringLiteral("It stopped before it finished."));
            const Run ended = run;
            QDir(ended.folder).removeRecursively();
            finish(ended, -1);
            return;
        }
        // A job that hangs must not hold the one change for ever: three
        // hours is longer than any update takes.
        if (!run.stopping && run.began.isValid() && run.began.msecsTo(QDateTime::currentDateTimeUtc()) > m_options.timeLimit) {
            run.stopping = true;
            line(run, QStringLiteral("It ran for three hours without finishing, so it was stopped."));
            const qint64 pid = QString::fromLatin1(readAll(run.folder + QStringLiteral("/pid"), 64)).section(QLatin1Char(' '), 0, 0).toLongLong();
            // The whole job: it and everything it started are one group.
            if (pid > 1)
                ::kill(-pid_t(pid), SIGTERM);
            const QString folder = run.folder;
            QTimer::singleShot(10000, this, [folder, pid] {
                if (pid > 1 && alive(folder))
                    ::kill(-pid_t(pid), SIGKILL);
            });
        }
    });
    timer->start(200);
}

bool Register::publish(QDBusConnection bus)
{
    m_bus = bus;
    m_watching = new QDBusServiceWatcher(this);
    m_watching->setConnection(bus);
    m_watching->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_watching, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &name) {
        m_watchers.remove(name);
        m_watching->removeWatchedService(name);
    });
    return bus.registerObject(QString::fromLatin1(Path), this,
                              QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals);
}

void Register::setProtector(Protector *protector)
{
    m_protector = protector;
}

QStringList Register::carried() const
{
    if (m_options.settings.isEmpty())
        return {};
    const QSettings settings(m_options.settings, QSettings::IniFormat);
    // [Register], not the [Helpers] of before changes ran apart from the
    // register (docs/REGISTER.md § Moving the Helpers' jobs): a register
    // older than that never reads this list, so it can't run an update as
    // its own child.
    QStringList named = settings.value(QStringLiteral("Register/Jobs")).toStringList();
    if (named.size() == 1)
        named = named.first().split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (QString &name : named)
        name = name.trimmed();
    // "all" carries every Helper job; Protector's always come here.
    const bool all = named.contains(QStringLiteral("all"));
    QStringList carried;
    for (const Job &job : jobs()) {
        if (!job.action.contains(QLatin1String(".admin.")))
            continue;
        if (all || named.contains(job.name))
            carried.append(job.name);
    }
    return carried;
}

QStringList Register::Carries() const
{
    return carried();
}

uint Register::callerUid() const
{
    if (!calledFromDBus())
        return 0;
    const QDBusReply<uint> reply = connection().interface()->serviceUid(message().service());
    return reply.isValid() ? reply.value() : NoUid;
}

bool Register::known(uint uid) const
{
    if (uid != NoUid)
        return true;
    sendErrorReply(QDBusError::AccessDenied, QStringLiteral("Who is asking can't be told"));
    return false;
}

QString Register::Start(const QString &name, const QStringList &arguments)
{
    const Job *job = findJob(name);
    if (!job) {
        sendErrorReply(QDBusError::InvalidArgs, QStringLiteral("There is no job %1").arg(name));
        return {};
    }
    // Bounded before anything else: no job takes more, and nothing asked
    // without a password may cost the register more than this.
    qsizetype bytes = 0;
    for (const QString &argument : arguments)
        bytes += argument.size();
    if (arguments.size() > 200 || bytes > 16 * 1024
        || std::any_of(arguments.cbegin(), arguments.cend(), [](const QString &a) { return a.size() > 512; })) {
        sendErrorReply(QDBusError::InvalidArgs, QStringLiteral("Too many arguments, or too long"));
        return {};
    }
    // No job takes a $, and what starts a change on its own may read one
    // as a name to fill in: refused, so the prompt, the record and the job
    // all see the same words.
    if (std::any_of(arguments.cbegin(), arguments.cend(), [](const QString &a) { return a.contains(QLatin1Char('$')); })) {
        sendErrorReply(QDBusError::InvalidArgs, QStringLiteral("No job takes a $"));
        return {};
    }
    const uint uid = callerUid();
    if (!known(uid))
        return {};
    if (m_asking.value(uid) >= 2) {
        sendErrorReply(QDBusError::LimitsExceeded, QStringLiteral("A password prompt is already waiting"));
        return {};
    }
    Run run;
    run.ticket = m_record->newId();
    run.caller = calledFromDBus() ? message().service() : QString();
    run.uid = uid;
    run.job = job->name;
    run.arguments = arguments;
    run.title = titleFor(*job, arguments, computerTakesPoints());
    if (job->own && m_protector) {
        const QString named = m_protector->describe(job->name, arguments, uid, false);
        if (!named.isEmpty())
            run.title = named;
        run.done = m_protector->describe(job->name, arguments, uid, true);
        run.owner = m_protector->describedFor(job->name, arguments, uid);
    }
    run.readOnly = job->readOnly;
    // The ticket is answered first; the job starts after.
    const Job copy = *job;
    QTimer::singleShot(0, this, [this, run, copy] { authorize(run, copy); });
    return run.ticket;
}

qint64 Register::lockedUntil(const QString &tally, const QString &conf, qint64 now)
{
    // pam_faillock's own defaults, then the file's.
    qint64 deny = 3, interval = 900, unlock = 600;
    static const QRegularExpression setting(QStringLiteral("^\\s*(deny|fail_interval|unlock_time)\\s*=\\s*(\\d+)\\s*$"));
    for (const QString &line : conf.split(QLatin1Char('\n'))) {
        const QRegularExpressionMatch m = setting.match(line);
        if (!m.hasMatch())
            continue;
        const qint64 v = m.captured(2).toLongLong();
        (m.captured(1) == QLatin1String("deny") ? deny : m.captured(1) == QLatin1String("fail_interval") ? interval : unlock) = v;
    }
    if (deny <= 0)
        return 0;
    // "2026-12-26 21:00:01 TTY /dev/pts/1 V": the tries still counted, in local time.
    static const QRegularExpression entry(QStringLiteral("^(\\d{4}-\\d\\d-\\d\\d \\d\\d:\\d\\d:\\d\\d)\\s+\\S+\\s+.*\\sV\\s*$"));
    QList<qint64> tries;
    for (const QString &line : tally.split(QLatin1Char('\n'))) {
        const QRegularExpressionMatch m = entry.match(line);
        if (!m.hasMatch())
            continue;
        const QDateTime when = QDateTime::fromString(m.captured(1), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        if (when.isValid())
            tries << when.toSecsSinceEpoch();
    }
    std::sort(tries.begin(), tries.end());
    if (tries.size() < deny)
        return 0;
    const qint64 last = tries.last();
    // As pam_faillock counts: the last DENY tries within the interval.
    if (last - tries.at(tries.size() - deny) > interval)
        return 0;
    if (unlock == 0)
        return -1;
    return last + unlock > now ? last + unlock : 0;
}

static qint64 accountLockedUntil(uint uid)
{
    const struct passwd *pw = getpwuid(uid);
    if (!pw)
        return 0;
    QProcess tally;
    tally.setProcessChannelMode(QProcess::SeparateChannels);
    tally.start(QStringLiteral("faillock"), {QStringLiteral("--user"), QString::fromLocal8Bit(pw->pw_name)});
    if (!tally.waitForFinished(5000) || tally.exitStatus() != QProcess::NormalExit)
        return 0;
    QFile conf(QStringLiteral("/etc/security/faillock.conf"));
    const QString settings = conf.open(QIODevice::ReadOnly) ? QString::fromUtf8(conf.read(65536)) : QString();
    return Register::lockedUntil(QString::fromUtf8(tally.readAllStandardOutput()), settings,
                                 QDateTime::currentSecsSinceEpoch());
}

void Register::authorize(Run run, const Job &job)
{
    // Nothing is written before the prompt says yes: an ask with no
    // password costs the record nothing. A refusal goes to the journal.
    ++m_asking[run.uid];
    m_authority->check(job.action, run.caller, [this, run, job](Authority::Answer answer) mutable {
        if (--m_asking[run.uid] <= 0)
            m_asking.remove(run.uid);
        if (answer != Authority::Answer::Allowed) {
            qInfo().noquote() << QStringLiteral("split-rock-register: %1 refused for uid %2").arg(run.job).arg(run.uid);
            // The cards read the line to tell a wrong password from a closed window.
            // Too many wrong tries lock the account (pam_faillock): then even
            // the right password is refused, and the cards say until when
            // (0.2.test5 U1).
            const qint64 locked = answer == Authority::Answer::Refused ? accountLockedUntil(run.uid) : 0;
            run.output = answer == Authority::Answer::Dismissed ? QStringLiteral("Not allowed: the password prompt was closed.")
                : locked < 0 ? QStringLiteral("Not allowed: this account is locked until an administrator unlocks it.")
                : locked > 0 ? QStringLiteral("Not allowed: this account is locked until %1.").arg(locked)
                : answer == Authority::Answer::Refused ? QStringLiteral("Not allowed: the password wasn't right.")
                                                       : QStringLiteral("No password prompt could be asked.");
            send(run.caller, QStringLiteral("Line"), {run.ticket, run.output});
            send(run.caller, QStringLiteral("Finished"), {run.ticket, answer == Authority::Answer::Unavailable ? NoAuthority : Refused});
            return;
        }
        if (job.note)
            note(run, job);
        else
            begin(run, job);
    }, run.title);
}

void Register::note(const Run &run, const Job &job)
{
    const QDate today = QDate::currentDate();
    if (m_notesDay != today) {
        m_notesDay = today;
        m_notes.clear();
    }
    QString why;
    if (!noteTakes(job, run.arguments))
        why = QStringLiteral("refused: that isn't something to note");
    else if (m_notes.value(run.uid) >= NotesADay)
        why = QStringLiteral("refused: enough was noted today");
    else if (!m_record->write(QJsonObject{{QStringLiteral("id"), run.ticket},
                                          {QStringLiteral("step"), QStringLiteral("done")},
                                          {QStringLiteral("kind"), QStringLiteral("note")},
                                          {QStringLiteral("job"), run.job},
                                          {QStringLiteral("arguments"), QJsonArray::fromStringList(run.arguments)},
                                          {QStringLiteral("title"), run.title},
                                          {QStringLiteral("uid"), int(run.uid)},
                                          {QStringLiteral("for"), int(run.uid)}}))
        why = QStringLiteral("The record couldn't be written.");
    else
        ++m_notes[run.uid];
    if (!why.isEmpty())
        send(run.caller, QStringLiteral("Line"), {run.ticket, why});
    send(run.caller, QStringLiteral("Finished"), {run.ticket, why.isEmpty() ? 0 : 1});
}

void Register::begin(Run run, const Job &job)
{
    if (run.readOnly) {
        // A look asks no password and waits for no change, so each account
        // has at most two running at once: a program can't start the
        // administrator's jobs without end.
        const auto looking = std::count_if(m_runs.cbegin(), m_runs.cend(), [&run](const Run &other) {
            return other.readOnly && other.uid == run.uid;
        });
        if (looking >= MaxLooks) {
            run.output = QStringLiteral("Two looks are already running; try again when they finish.");
            send(run.caller, QStringLiteral("Line"), {run.ticket, run.output});
            send(run.caller, QStringLiteral("Finished"), {run.ticket, 1});
            return;
        }
    } else {
        if (!m_change.isEmpty() && !job.apart) {
            // The words split-rock-admin's callers know for a change already
            // running.
            run.output = QStringLiteral("Another change is running: unable to lock database. Nothing was changed.");
            send(run.caller, QStringLiteral("Line"), {run.ticket, run.output});
            send(run.caller, QStringLiteral("Finished"), {run.ticket, 1});
            return;
        }
        // Allowed: what was asked, then that it started, before it runs.
        QStringList shown;
        for (const QString &argument : run.arguments.mid(0, 40))
            shown.append(argument.left(200));
        const bool asked = m_record->write(QJsonObject{{QStringLiteral("id"), run.ticket},
                                                       {QStringLiteral("step"), QStringLiteral("asked")},
                                                       {QStringLiteral("kind"), QStringLiteral("change")},
                                                       {QStringLiteral("job"), run.job},
                                                       {QStringLiteral("arguments"), QJsonArray::fromStringList(shown)},
                                                       {QStringLiteral("title"), (run.done.isEmpty() ? run.title : run.done).left(300)},
                                                       {QStringLiteral("uid"), int(run.uid)},
                                                       {QStringLiteral("for"), run.owner}});
        if (!asked || !m_record->write(QJsonObject{{QStringLiteral("id"), run.ticket}, {QStringLiteral("step"), QStringLiteral("started")}})) {
            // Started from a restore point where the record shares the
            // system's drive, the record can't be written either: the words
            // split-rock-admin gives there, which the Helpers know.
            run.output = startedFromRestorePoint(m_options.cmdline)
                ? QStringLiteral("split-rock-admin: refused: started from a restore point")
                : QStringLiteral("The record couldn't be written, so nothing was changed.");
            send(run.caller, QStringLiteral("Line"), {run.ticket, run.output});
            send(run.caller, QStringLiteral("Finished"), {run.ticket, 1});
            return;
        }
        if (!job.apart)
            m_change = run.ticket;
    }
    m_runs.insert(run.ticket, run);

    if (job.own) {
        if (!m_protector) {
            Run &here = m_runs[run.ticket];
            line(here, QStringLiteral("Protector isn't running."));
            finish(here, 1);
            return;
        }
        const QString ticket = run.ticket;
        m_protector->run(run.job, run.arguments, run.uid, [this, ticket](const QString &text) {
            if (m_runs.contains(ticket))
                line(m_runs[ticket], text);
        }, [this, ticket](int exitCode) {
            if (m_runs.contains(ticket))
                finish(m_runs.value(ticket), exitCode);
        });
        return;
    }

    // A change runs on its own, so the register stopping never stops it.
    if (!run.readOnly && !m_options.jobs.isEmpty()) {
        launch(m_runs[run.ticket]);
        return;
    }

    auto *process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    // split-rock-admin keeps its own safe PATH and logs when the register
    // runs it, as it does under the password prompt.
    environment.insert(QStringLiteral("SPLIT_ROCK_REGISTER_UID"), QString::number(run.uid));
    if (!m_options.logs.isEmpty())
        environment.insert(QStringLiteral("SPLIT_ROCK_ADMIN_LOGS"), m_options.logs);
    process->setProcessEnvironment(environment);
    process->setProgram(m_options.admin.value(0));
    process->setChildProcessModifier([] { ::setsid(); });
    process->setArguments(m_options.admin.mid(1) + QStringList{run.job} + run.arguments);
    const QString ticket = run.ticket;
    auto partial = std::make_shared<QString>();
    connect(process, &QProcess::readyRead, this, [this, process, ticket, partial] {
        *partial += QString::fromUtf8(process->readAll());
        qsizetype end;
        while ((end = partial->indexOf(QLatin1Char('\n'))) >= 0) {
            const QString text = partial->left(end);
            partial->remove(0, end + 1);
            if (m_runs.contains(ticket))
                line(m_runs[ticket], text);
        }
    });
    connect(process, &QProcess::finished, this, [this, process, ticket, partial](int exitCode, QProcess::ExitStatus status) {
        *partial += QString::fromUtf8(process->readAll());
        if (!partial->isEmpty() && m_runs.contains(ticket))
            line(m_runs[ticket], *partial);
        process->deleteLater();
        if (m_runs.contains(ticket))
            finish(m_runs.value(ticket), status == QProcess::NormalExit ? exitCode : -1);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, ticket](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        if (m_runs.contains(ticket)) {
            line(m_runs[ticket], QStringLiteral("split-rock-admin could not be started."));
            finish(m_runs.value(ticket), -2);
        }
    });
    // A job that hangs must not hold the one change for ever: three hours is
    // longer than any update takes.
    auto *limit = new QTimer(process);
    limit->setSingleShot(true);
    connect(limit, &QTimer::timeout, process, [this, process, ticket] {
        if (m_runs.contains(ticket))
            line(m_runs[ticket], QStringLiteral("It ran for three hours without finishing, so it was stopped."));
        // The whole job, not only its shell: everything it started is in
        // its own process group.
        if (process->processId() > 0)
            ::kill(-pid_t(process->processId()), SIGTERM);
        QTimer::singleShot(10000, process, [process] {
            if (process->processId() > 0)
                ::kill(-pid_t(process->processId()), SIGKILL);
        });
    });
    limit->start(m_options.timeLimit);
    process->start();
    process->closeWriteChannel();
}

void Register::line(Run &run, const QString &text)
{
    static const QRegularExpression point(QStringLiteral(R"(^split-rock-(pre|post)=(\d+)$)"));
    const QRegularExpressionMatch m = point.match(text.trimmed());
    if (m.hasMatch())
        (m.captured(1) == QLatin1String("pre") ? run.pre : run.post) = m.captured(2).toInt();
    run.output += text + QLatin1Char('\n');
    if (run.output.size() > 40000)
        run.output = run.output.right(32000);
    send(run.caller, QStringLiteral("Line"), {run.ticket, text});
}

void Register::finish(const Run &run, int exitCode)
{
    if (!run.readOnly) {
        QJsonObject end{{QStringLiteral("id"), run.ticket},
                        {QStringLiteral("step"), exitCode == 0 ? QStringLiteral("done") : QStringLiteral("failed")},
                        {QStringLiteral("exit"), exitCode}};
        if (run.pre > 0) {
            end.insert(QStringLiteral("pre"), run.pre);
            if (run.post > 0) {
                end.insert(QStringLiteral("post"), run.post);
                end.insert(QStringLiteral("undo"),
                           QStringLiteral("Restore points: put back what changed between %1 and %2").arg(run.pre).arg(run.post));
            }
        }
        if (exitCode != 0)
            end.insert(QStringLiteral("output"), run.output.right(4000));
        m_record->write(end);
        if (m_change == run.ticket)
            m_change.clear();
        // A change may have flipped a switch Protector shows.
        if (m_protector) {
            m_protector->switchesChanged();
            m_protector->afterChange(run.job);
        }
    }
    send(run.caller, QStringLiteral("Finished"), {run.ticket, exitCode});
    m_runs.remove(run.ticket);
}

void Register::send(const QString &destination, const QString &signal, const QVariantList &arguments)
{
    if (destination.isEmpty() || !m_bus.isConnected())
        return;
    QDBusMessage message = QDBusMessage::createTargetedSignal(destination, QString::fromLatin1(Path),
                                                              QString::fromLatin1(Interface), signal);
    message.setArguments(arguments);
    m_bus.send(message);
}

QString Register::Entries(int days) const
{
    const QDateTime since = days > 0 ? QDateTime::currentDateTimeUtc().addDays(-days) : QDateTime();
    const uint uid = callerUid();
    if (!known(uid))
        return {};
    return json(Record::forUser(m_record->entries(since), uid));
}

QString Register::State() const
{
    QJsonObject state{{QStringLiteral("version"), int(Version)},
                      {QStringLiteral("carries"), QJsonArray::fromStringList(carried())}};
    {
        const uint uid = callerUid();
        if (!known(uid))
            return {};
        if (m_protector)
            state.insert(QStringLiteral("protector"), m_protector->state(uid));
    }
    return json(state);
}

QString Register::Alerts() const
{
    const uint uid = callerUid();
    if (!known(uid))
        return {};
    return json(m_protector ? m_protector->alerts(uid) : QJsonArray());
}

void Register::Watch()
{
    if (!calledFromDBus())
        return;
    const QString name = message().service();
    const uint uid = callerUid();
    if (!known(uid))
        return;
    m_watchers.insert(name, uid);
    m_watching->addWatchedService(name);
}

void Register::sendAlert(const QJsonObject &alert)
{
    const int owner = alert.value(QStringLiteral("for")).toInt(-1);
    const QString text = json(alert);
    for (auto it = m_watchers.cbegin(); it != m_watchers.cend(); ++it) {
        if (owner < 0 || it.value() == uint(owner) || it.value() == 0)
            send(it.key(), QStringLiteral("Alert"), {text});
    }
}

} // namespace splitrock::reg
