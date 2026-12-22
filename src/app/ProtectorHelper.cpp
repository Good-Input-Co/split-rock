// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/ProtectorHelper.h"

#include "app/Admin.h"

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
        if (exitCode != 0) {
            m_problem = exitCode == 126 || exitCode == 127
                ? QStringLiteral("The password prompt was closed, so nothing was changed.")
                : exitCode == -2 || exitCode == 125 ? QStringLiteral("Protector isn't running, so nothing was changed.")
                : output.contains(QLatin1String("refused: "))
                ? QStringLiteral("That didn't go through: %1.").arg(output.section(QStringLiteral("refused: "), 1).section(QLatin1Char('\n'), 0, 0).trimmed())
                : QStringLiteral("%1 didn't finish; nothing more was changed.").arg(doing);
        }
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
        if (open.value(QStringLiteral("rule")).toString() == QLatin1String("malware")
            && !open.value(QStringLiteral("item")).toString().isEmpty()) {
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

} // namespace splitrock
