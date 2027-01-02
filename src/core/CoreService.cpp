// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/CoreService.h"

#include "core/Core.h"

#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusServiceWatcher>

#include <initializer_list>
#include <utility>

namespace splitrock::core {

namespace {

using Say = std::function<QString(const QString &)>;

void sayEach(QVariantMap &map, std::initializer_list<QLatin1String> keys, const Say &say)
{
    for (const QLatin1String key : keys) {
        if (const auto it = map.find(key); it != map.end())
            *it = say(it->toString());
    }
}

} // namespace

CoreService::CoreService(Core *core, QObject *parent)
    : QObject(parent)
    , m_core(core)
{
    qDBusRegisterMetaType<QList<QVariantMap>>();
    connect(m_core, &Core::factChanged, this, [this](const QVariantMap &fact) { Q_EMIT FactChanged(saidFact(fact)); });
    connect(m_core, &Core::layoutsChanged, this, &CoreService::LayoutsChanged);
    connect(m_core, &Core::actionsChanged, this, &CoreService::ActionsChanged);
    connect(m_core, &Core::layoutOpened, this, &CoreService::LayoutOpened);
    connect(m_core, &Core::awakeChanged, this, &CoreService::AwakeChanged);
    connect(m_core, &Core::looking, this, &CoreService::Looking);
    connect(m_core, &Core::historyChanged, this, &CoreService::HistoryChanged);
    connect(m_core, &Core::changeEnded, this, [this](const QStringList &ids, bool ok, const QString &text, const QString &undo) {
        Q_EMIT ChangeEnded(ids, ok, said(text), undo);
    });
    connect(m_core, &Core::sendingChanged, this, [this](bool on, const QString &what) { Q_EMIT SendingChanged(on, said(what)); });
}

void CoreService::setSay(std::function<QString(const QString &)> say)
{
    m_say = std::move(say);
}

QString CoreService::said(const QString &text) const
{
    // Core writes a line or two. Anything this long came from a settings file,
    // and would hold Core up while it is looked through.
    constexpr qsizetype Longest = 2000;
    return m_say && !text.isEmpty() && text.size() <= Longest ? m_say(text) : text;
}

QVariantMap CoreService::saidFact(QVariantMap fact) const
{
    if (!m_say)
        return fact;
    const Say say = [this](const QString &text) { return said(text); };
    sayEach(fact, {QLatin1String("title"), QLatin1String("line"), QLatin1String("detail"), QLatin1String("actionText"), QLatin1String("dismissText")},
            say);
    if (const auto it = fact.find(QStringLiteral("choices")); it != fact.end()) {
        QList<QVariantMap> choices = it->value<QList<QVariantMap>>();
        for (QVariantMap &choice : choices)
            sayEach(choice, {QLatin1String("text")}, say);
        *it = QVariant::fromValue(choices);
    }
    return fact;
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
    QList<QVariantMap> list = m_core->facts();
    for (QVariantMap &fact : list)
        fact = saidFact(fact);
    return list;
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
    QList<QVariantMap> list = m_core->offeredActions();
    for (QVariantMap &action : list)
        sayEach(action, {QLatin1String("title"), QLatin1String("sub")}, [this](const QString &text) { return said(text); });
    return list;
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
    QList<QVariantMap> list = m_core->sees();
    for (QVariantMap &one : list)
        sayEach(one, {QLatin1String("title"), QLatin1String("value"), QLatin1String("what"), QLatin1String("when")},
                [this](const QString &text) { return said(text); });
    return list;
}

QList<QVariantMap> CoreService::Looks() const
{
    QList<QVariantMap> list = m_core->looks();
    for (QVariantMap &one : list)
        sayEach(one, {QLatin1String("title"), QLatin1String("found")}, [this](const QString &text) { return said(text); });
    return list;
}

QList<QVariantMap> CoreService::History()
{
    QList<QVariantMap> list = m_core->history();
    if (!m_say)
        return list;
    const Say say = [this](const QString &text) { return said(text); };
    // The parts of an update are names and versions, and `exact` is the change
    // as its file has it: both stay as they are.
    for (QVariantMap &change : list) {
        sayEach(change, {QLatin1String("day"), QLatin1String("title"), QLatin1String("detail"), QLatin1String("actionLabel"), QLatin1String("way")},
                say);
        QList<QVariantMap> settings = change.value(QStringLiteral("settings")).value<QList<QVariantMap>>();
        for (QVariantMap &setting : settings)
            sayEach(setting, {QLatin1String("title"), QLatin1String("name"), QLatin1String("was"), QLatin1String("now")}, say);
        change.insert(QStringLiteral("settings"), QVariant::fromValue(settings));
    }
    return list;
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
    return {{QStringLiteral("on"), m_core->sending()}, {QStringLiteral("what"), said(m_core->sendingWhat())}};
}

} // namespace splitrock::core
