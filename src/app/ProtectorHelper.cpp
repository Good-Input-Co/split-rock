// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/ProtectorHelper.h"

#include "app/Admin.h"
#include "app/ProtectorHere.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace splitrock {

namespace {

QString askRegister(const QString &method)
{
    const QString service = QStringLiteral("io.github.carlsonjm.splitrock.Register");
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected() || !bus.interface() || !bus.interface()->isServiceRegistered(service).value())
        return {};
    const QDBusMessage call = QDBusMessage::createMethodCall(service, QStringLiteral("/Register"),
                                                             QStringLiteral("io.github.carlsonjm.splitrock.Register1"), method);
    const QDBusReply<QString> reply = bus.call(call, QDBus::Block, 5000);
    return reply.isValid() ? reply.value() : QString();
}

} // namespace

ProtectorHelper::ProtectorHelper(QObject *parent)
    : Chore(parent)
    , m_here(protectorSetUp)
    , m_reader(askRegister)
    , m_client{registerProgram()}
{
}

bool ProtectorHelper::busy() const
{
    return !m_doing.isEmpty();
}

void ProtectorHelper::listen()
{
    if (m_listening)
        return;
    const QString service = QStringLiteral("io.github.carlsonjm.splitrock.Register");
    const QString path = QStringLiteral("/Register");
    const QString interface = QStringLiteral("io.github.carlsonjm.splitrock.Register1");
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected() || !bus.interface() || !bus.interface()->isServiceRegistered(service).value())
        return;
    m_listening = bus.connect(service, path, interface, QStringLiteral("Alert"), this, SLOT(registerSpoke(QString)));
    if (m_listening)
        bus.asyncCall(QDBusMessage::createMethodCall(service, path, interface, QStringLiteral("Watch")));
}

void ProtectorHelper::registerSpoke(const QString &)
{
    // While a job runs, its own end reads again.
    if (busy() || stage() != QLatin1String("done"))
        return;
    const QString state = m_reader(QStringLiteral("State"));
    if (!state.isEmpty())
        read(state, m_reader(QStringLiteral("Alerts")));
}

void ProtectorHelper::check()
{
    listen();
    m_problem.clear();
    setStage(QStringLiteral("looking"));
    const QString state = m_reader(QStringLiteral("State"));
    if (state.isEmpty()) {
        m_protection.clear();
        m_alerts.clear();
        m_setAside.clear();
        setStage(QStringLiteral("missing"));
        Q_EMIT changed();
        return;
    }
    read(state, m_reader(QStringLiteral("Alerts")));
    setStage(QStringLiteral("done"));
}

void ProtectorHelper::read(const QString &state, const QString &alerts)
{
    const QJsonObject protector = QJsonDocument::fromJson(state.toUtf8()).object().value(QStringLiteral("protector")).toObject();
    m_protection = protector.toVariantMap();
    m_setAside = protector.value(QStringLiteral("setAside")).toArray().toVariantList();
    m_protection.remove(QStringLiteral("setAside"));
    m_alerts = QJsonDocument::fromJson(alerts.toUtf8()).array().toVariantList();
    Q_EMIT changed();
}

void ProtectorHelper::job(const QString &doing, const QString &name, const QStringList &arguments)
{
    if (busy())
        return;
    QString why;
    const QStringList program = registerJob(m_client, name, arguments, &why);
    m_problem.clear();
    m_doing = doing;
    Q_EMIT changed();
    run(program, 10 * 60 * 1000, [this, doing](int exitCode, const QString &output) {
        m_doing.clear();
        if (exitCode != 0)
            m_problem = problemFor(exitCode, output, doing);
        const QString state = m_reader(QStringLiteral("State"));
        if (!state.isEmpty())
            read(state, m_reader(QStringLiteral("Alerts")));
        Q_EMIT changed();
    });
}

void ProtectorHelper::keep(const QString &alert)
{
    // A warning about a file already set aside only needs to be seen: no
    // password, and nothing for What changed.
    for (const QVariant &value : std::as_const(m_alerts)) {
        const QVariantMap open = value.toMap();
        if (open.value(QStringLiteral("id")).toString() != alert)
            continue;
        if ((open.value(QStringLiteral("rule")).toString() == QLatin1String("malware")
             && !open.value(QStringLiteral("item")).toString().isEmpty())
            || open.value(QStringLiteral("rule")).toString() == QLatin1String("installer")) {
            job(QStringLiteral("Marking it as seen"), QStringLiteral("protector-seen"), {alert});
            return;
        }
        break;
    }
    job(QStringLiteral("Keeping it"), QStringLiteral("protector-keep"), {alert});
}

void ProtectorHelper::stop(const QString &alert)
{
    job(QStringLiteral("Stopping it"), QStringLiteral("startup-off"), {alert});
}

void ProtectorHelper::fix(const QString &alert)
{
    for (const QVariant &value : std::as_const(m_alerts)) {
        const QVariantMap open = value.toMap();
        if (open.value(QStringLiteral("id")).toString() != alert)
            continue;
        const QVariantMap fix = open.value(QStringLiteral("fix")).toMap();
        const QStringList arguments = fix.value(QStringLiteral("arguments")).toStringList();
        // The register checks it again, and asks for the password first.
        if (open.value(QStringLiteral("rule")).toString() == QLatin1String("upkeep")
            && fix.value(QStringLiteral("job")).toString() == QLatin1String("restore-repair") && arguments.isEmpty()) {
            job(QStringLiteral("Repairing restore points"), QStringLiteral("restore-repair"), {});
            return;
        }
        if (open.value(QStringLiteral("rule")).toString() != QLatin1String("upkeep")
            || fix.value(QStringLiteral("job")).toString() != QLatin1String("start-service") || arguments.size() != 1)
            return;
        job(QStringLiteral("Starting it again"), QStringLiteral("start-service"), arguments);
        return;
    }
}

void ProtectorHelper::putBack(const QString &item)
{
    job(QStringLiteral("Putting it back"), QStringLiteral("quarantine-restore"), {item});
}

void ProtectorHelper::remove(const QString &item)
{
    job(QStringLiteral("Deleting it"), QStringLiteral("quarantine-delete"), {item});
}

void ProtectorHelper::setSwitch(const QString &name, bool on)
{
    const QString value = on ? QStringLiteral("on") : QStringLiteral("off");
    if (name == QLatin1String("firewall"))
        job(on ? QStringLiteral("Turning the firewall on") : QStringLiteral("Turning the firewall off"), name, {value});
    else if (name == QLatin1String("remoteLogin"))
        job(on ? QStringLiteral("Turning remote login on") : QStringLiteral("Turning remote login off"),
            QStringLiteral("remote-login"), {value});
    else if (name == QLatin1String("tightening"))
        job(on ? QStringLiteral("Tightening the system") : QStringLiteral("Loosening the system"), name, {value});
    else
        job(on ? QStringLiteral("Turning it on") : QStringLiteral("Turning it off"), QStringLiteral("protector-set"), {name, value});
}

void ProtectorHelper::runCheck()
{
    job(QStringLiteral("Running the security check"), QStringLiteral("weekly-check"), {});
}

QString ProtectorHelper::problemFor(int exitCode, const QString &output, const QString &doing)
{
    if (exitCode == 126 || exitCode == 127)
        return QStringLiteral("The password prompt was closed, so nothing was changed.");
    if (exitCode == -2 || exitCode == 125)
        return QStringLiteral("Protector isn't running, so nothing was changed.");
    if (output.contains(QLatin1String("refused: ")))
        return QStringLiteral("That didn't go through: %1.")
            .arg(output.section(QStringLiteral("refused: "), 1).section(QLatin1Char('\n'), 0, 0).trimmed());
    return QStringLiteral("%1 didn't finish; nothing more was changed.").arg(doing);
}

void ProtectorHelper::look(const QString &doing, const QString &name, const QStringList &arguments,
                           std::function<void(const QJsonValue &, const QString &)> done)
{
    if (busy())
        return;
    QString why;
    const QStringList program = registerJob(m_client, name, arguments, &why);
    m_problem.clear();
    m_doing = doing;
    Q_EMIT changed();
    run(program, 10 * 60 * 1000, [this, doing, done](int exitCode, const QString &output) {
        m_doing.clear();
        QJsonValue answer;
        if (exitCode == 0) {
            for (const QString &line : output.split(QLatin1Char('\n'))) {
                const QJsonDocument json = QJsonDocument::fromJson(line.trimmed().toUtf8());
                if (json.isArray())
                    answer = json.array();
            }
        } else {
            m_problem = problemFor(exitCode, output, doing);
        }
        done(answer, exitCode == 0 ? output : QString());
        Q_EMIT changed();
    });
}

QString ProtectorHelper::copyTime() const
{
    for (const QVariant &value : m_copies) {
        const QVariantMap copy = value.toMap();
        if (copy.value(QStringLiteral("number")).toInt() == m_copy)
            return copy.value(QStringLiteral("time")).toString();
    }
    return {};
}

void ProtectorHelper::openFiles()
{
    m_filesOpen = true;
    m_copy = 0;
    m_folder.clear();
    m_entries.clear();
    m_brought.clear();
    look(QStringLiteral("Finding the hourly copies"), QStringLiteral("home-copies"), {},
         [this](const QJsonValue &answer, const QString &) { m_copies = answer.toArray().toVariantList(); });
}

void ProtectorHelper::lookIn(int copy, const QString &folder)
{
    m_brought.clear();
    look(QStringLiteral("Looking in the copy"), QStringLiteral("home-look"), {QString::number(copy), folder},
         [this, copy, folder](const QJsonValue &answer, const QString &output) {
             if (output.isEmpty())
                 return;
             m_copy = copy;
             m_folder = folder;
             m_entries = answer.toArray().toVariantList();
         });
}

void ProtectorHelper::up()
{
    if (m_copy <= 0)
        return;
    if (m_folder.isEmpty()) {
        // Out of the copy, back to the list of times.
        m_copy = 0;
        m_entries.clear();
        m_brought.clear();
        Q_EMIT changed();
        return;
    }
    lookIn(m_copy, m_folder.contains(QLatin1Char('/')) ? m_folder.section(QLatin1Char('/'), 0, -2) : QString());
}

void ProtectorHelper::bringBack(const QString &name)
{
    if (m_copy <= 0 || name.isEmpty() || name.contains(QLatin1Char('/')))
        return;
    const QString file = m_folder.isEmpty() ? name : m_folder + QLatin1Char('/') + name;
    look(QStringLiteral("Bringing it back"), QStringLiteral("home-bring"), {QString::number(m_copy), file},
         [this](const QJsonValue &, const QString &output) {
             const QString as = output.section(QStringLiteral("brought back as "), 1).section(QLatin1Char('\n'), 0, 0).trimmed();
             if (!as.isEmpty())
                 m_brought = as;
         });
}

void ProtectorHelper::closeFiles()
{
    m_filesOpen = false;
    m_copies.clear();
    m_copy = 0;
    m_folder.clear();
    m_entries.clear();
    m_brought.clear();
    Q_EMIT changed();
}

} // namespace splitrock
