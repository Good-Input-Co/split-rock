// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/ProtectorWatch.h"

#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace splitrock::core {

namespace {

const QString Service = QStringLiteral("io.github.carlsonjm.splitrock.Register");
const QString Path = QStringLiteral("/Register");
const QString Interface = QStringLiteral("io.github.carlsonjm.splitrock.Register1");

} // namespace

ProtectorWatch::ProtectorWatch(QDBusConnection bus, std::function<void(const QVariantMap &)> alert, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
    , m_alert(std::move(alert))
{
}

void ProtectorWatch::start()
{
    if (!m_bus.isConnected())
        return;
    m_bus.connect(Service, Path, Interface, QStringLiteral("Alert"), this, SLOT(onAlert(QString)));
    m_watcher = new QDBusServiceWatcher(Service, m_bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(m_watcher, &QDBusServiceWatcher::serviceRegistered, this, &ProtectorWatch::hello);
    if (m_bus.interface() && m_bus.interface()->isServiceRegistered(Service).value())
        hello();
}

void ProtectorWatch::hello()
{
    // Asks to be told, then reads what is already open: an alert raised
    // before sign-in is said once Core is there to say it.
    m_bus.asyncCall(QDBusMessage::createMethodCall(Service, Path, Interface, QStringLiteral("Watch")));
    auto *pending = new QDBusPendingCallWatcher(
        m_bus.asyncCall(QDBusMessage::createMethodCall(Service, Path, Interface, QStringLiteral("Alerts"))), this);
    connect(pending, &QDBusPendingCallWatcher::finished, this, [this, pending] {
        pending->deleteLater();
        const QDBusPendingReply<QString> reply = *pending;
        if (reply.isError())
            return;
        const QJsonArray open = QJsonDocument::fromJson(reply.value().toUtf8()).array();
        // Oldest first, so the newest ends on the island.
        for (qsizetype i = open.size() - 1; i >= 0; --i)
            m_alert(open.at(i).toObject().toVariantMap());
    });
}

void ProtectorWatch::onAlert(const QString &json)
{
    const QJsonObject alert = QJsonDocument::fromJson(json.toUtf8()).object();
    if (!alert.isEmpty())
        m_alert(alert.toVariantMap());
}

} // namespace splitrock::core
