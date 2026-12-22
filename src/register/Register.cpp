// SPDX-License-Identifier: GPL-2.0-or-later
#include "register/Register.h"

#include "register/Jobs.h"
#include "register/Protector.h"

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
    // restart, has no end in the record: it is closed as interrupted, so the
    // record never says a change is still running when nothing is.
    if (m_record) {
        for (const QJsonValue &value : m_record->entries({})) {
            const QJsonObject entry = value.toObject();
            const QString step = entry.value(QStringLiteral("step")).toString();
            if (entry.value(QStringLiteral("kind")).toString() == QLatin1String("change")
                && (step == QLatin1String("asked") || step == QLatin1String("started")))
                m_record->write(QJsonObject{{QStringLiteral("id"), entry.value(QStringLiteral("id"))},
                                            {QStringLiteral("step"), QStringLiteral("interrupted")}});
        }
    }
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
    QStringList named = settings.value(QStringLiteral("Helpers/Jobs")).toStringList();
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
    run.title = titleFor(*job, arguments);
    run.readOnly = job->readOnly;
    // The ticket is answered first; the job starts after.
    const Job copy = *job;
    QTimer::singleShot(0, this, [this, run, copy] { authorize(run, copy); });
    return run.ticket;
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
            run.output = answer == Authority::Answer::Refused ? QStringLiteral("Not allowed: the password prompt was closed or refused.")
                                                              : QStringLiteral("No password prompt could be asked.");
            send(run.caller, QStringLiteral("Line"), {run.ticket, run.output});
            send(run.caller, QStringLiteral("Finished"), {run.ticket, answer == Authority::Answer::Refused ? Refused : NoAuthority});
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
    if (!run.readOnly) {
        if (!m_change.isEmpty()) {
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
                                                       {QStringLiteral("title"), run.title.left(300)},
                                                       {QStringLiteral("uid"), int(run.uid)},
                                                       {QStringLiteral("for"), -1}});
        if (!asked || !m_record->write(QJsonObject{{QStringLiteral("id"), run.ticket}, {QStringLiteral("step"), QStringLiteral("started")}})) {
            run.output = QStringLiteral("The record couldn't be written, so nothing was changed.");
            send(run.caller, QStringLiteral("Line"), {run.ticket, run.output});
            send(run.caller, QStringLiteral("Finished"), {run.ticket, 1});
            return;
        }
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
