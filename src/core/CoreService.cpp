// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/CoreService.h"

#include "core/Core.h"

#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusServiceWatcher>

namespace splitrock::core {

CoreService::CoreService(Core *core, QObject *parent)
    : QObject(parent)
    , m_core(core)
{
    qDBusRegisterMetaType<QList<QVariantMap>>();
    connect(m_core, &Core::factChanged, this, &CoreService::FactChanged);
    connect(m_core, &Core::layoutsChanged, this, &CoreService::LayoutsChanged);
    connect(m_core, &Core::actionsChanged, this, &CoreService::ActionsChanged);
    connect(m_core, &Core::layoutOpened, this, &CoreService::LayoutOpened);
    connect(m_core, &Core::awakeChanged, this, &CoreService::AwakeChanged);
    connect(m_core, &Core::looking, this, &CoreService::Looking);
    connect(m_core, &Core::historyChanged, this, &CoreService::HistoryChanged);
    connect(m_core, &Core::changeEnded, this, &CoreService::ChangeEnded);
    connect(m_core, &Core::sendingChanged, this, &CoreService::SendingChanged);
}

bool CoreService::publish(QDBusConnection bus)
{
    return bus.registerObject(QLatin1String(Path), this, QDBusConnection::ExportScriptableContents);
}

uint CoreService::ProtocolVersion() const
{
    return Version;
}

QList<QVariantMap> CoreService::Facts() const
{
    return m_core->facts();
}

bool CoreService::Act(const QString &topic, const QString &action)
{
    return m_core->act(topic, action);
}

bool CoreService::ActOn(const QString &topic, const QString &action, const QString &screen)
{
    return m_core->act(topic, action, screen);
}

QList<QVariantMap> CoreService::Actions() const
{
    return m_core->offeredActions();
}

bool CoreService::OpenAction(const QString &id, const QString &query)
{
    return m_core->openAction(id, query);
}

void CoreService::FocusEnded(uint notifications)
{
    m_core->focusEnded(int(qMin(notifications, 100000u)));
}

void CoreService::FocusEndedInView(uint notifications)
{
    m_core->focusEnded(int(qMin(notifications, 100000u)), true);
}

void CoreService::SharingEnded(uint notifications)
{
    m_core->focusEnded(int(qMin(notifications, 100000u)), false, true);
}

void CoreService::SharingEndedInView(uint notifications)
{
    m_core->focusEnded(int(qMin(notifications, 100000u)), true, true);
}

void CoreService::NotificationsSeen()
{
    m_core->notificationsSeen();
}

void CoreService::HealthLooked(const QString &facts)
{
    m_core->healthLooked(facts);
}

void CoreService::UpdatesLooked()
{
    m_core->updatesLooked();
}

bool CoreService::TurnOff(const QString &entry)
{
    return m_core->turnOff(entry);
}

void CoreService::ReadHealth()
{
    m_core->readHealth();
}

QList<QVariantMap> CoreService::ToLookAt() const
{
    return m_core->toLookAt();
}

bool CoreService::RemoveApp(const QString &desktopId)
{
    return m_core->removeApp(desktopId);
}

QList<QVariantMap> CoreService::Layouts() const
{
    return m_core->layoutsForBus();
}

QVariantMap CoreService::CurrentLayout()
{
    if (!calledFromDBus()) {
        QVariantMap answer;
        m_core->currentLayout([&answer](const QVariantMap &desk) { answer = desk; });
        return answer;
    }
    // Cards answers in its own time; the caller's reply waits for it.
    setDelayedReply(true);
    const QDBusMessage call = message();
    QDBusConnection bus = connection();
    m_core->currentLayout([call, bus](const QVariantMap &desk) mutable { bus.send(call.createReply(desk)); });
    return {};
}

QString CoreService::SaveLayout(const QString &name, const QString &groupsJson, bool atSignIn)
{
    return m_core->saveLayout(name, groupsJson, atSignIn);
}

bool CoreService::OpenLayout(const QString &id)
{
    if (!calledFromDBus())
        return m_core->openLayout(id);
    const QDBusMessage call = message();
    QDBusConnection bus = connection();
    const bool asked = m_core->openLayout(id, [call, bus](bool accepted) mutable { bus.send(call.createReply(accepted)); });
    // Refused at once: the plain reply says so. Asked: the reply waits for
    // Cards.
    if (asked)
        setDelayedReply(true);
    return false;
}

bool CoreService::RemoveLayout(const QString &id)
{
    return m_core->removeLayout(id);
}

bool CoreService::SetLayoutAtSignIn(const QString &id, bool on)
{
    return m_core->setLayoutAtSignIn(id, on);
}

bool CoreService::BroughtOver() const
{
    return m_core->broughtOver();
}

bool CoreService::Awake() const
{
    return m_core->awake();
}

void CoreService::SetAwake(bool on)
{
    m_core->setAwake(on);
}

QList<QVariantMap> CoreService::Sees() const
{
    return m_core->sees();
}

QList<QVariantMap> CoreService::Looks() const
{
    return m_core->looks();
}

QList<QVariantMap> CoreService::History()
{
    return m_core->history();
}

bool CoreService::PutBack(const QStringList &ids)
{
    return m_core->putBack(ids);
}

bool CoreService::UndoChange(const QString &id)
{
    return m_core->undoChange(id);
}

void CoreService::DesktopSetUp(bool begins)
{
    m_core->desktopSetUp(begins);
}

bool CoreService::OpenChange(const QString &id)
{
    return m_core->openChange(id);
}

void CoreService::SetSending(bool on, const QString &what)
{
    const QString caller = calledFromDBus() ? message().service() : QString();
    if (!on) {
        stopSending(caller);
        return;
    }
    if (calledFromDBus()) {
        if (!m_sendersWatch) {
            m_sendersWatch = new QDBusServiceWatcher(caller, connection(), QDBusServiceWatcher::WatchForUnregistration, this);
            connect(m_sendersWatch, &QDBusServiceWatcher::serviceUnregistered, this, &CoreService::stopSending);
        } else if (!m_sendersWatch->watchedServices().contains(caller)) {
            m_sendersWatch->addWatchedService(caller);
        }
    }
    m_senders.removeIf([&caller](const auto &sender) { return sender.first == caller; });
    m_senders.append({caller, what});
    m_core->setSending(true, what);
}

void CoreService::stopSending(const QString &caller)
{
    if (m_senders.removeIf([&caller](const auto &sender) { return sender.first == caller; }) == 0)
        return;
    if (m_sendersWatch)
        m_sendersWatch->removeWatchedService(caller);
    if (m_senders.isEmpty())
        m_core->setSending(false, QString());
    else
        m_core->setSending(true, m_senders.constLast().second);
}

QVariantMap CoreService::Sending() const
{
    return {{QStringLiteral("on"), m_core->sending()}, {QStringLiteral("what"), m_core->sendingWhat()}};
}

} // namespace splitrock::core
