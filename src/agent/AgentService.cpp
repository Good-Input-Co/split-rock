// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/AgentService.h"

#include "agent/Agent.h"

#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QFileInfo>

namespace splitrock::agent {

AgentService::AgentService(Agent *agent, const QString &window, QObject *parent)
    : QObject(parent)
    , m_agent(agent)
    , m_window(QFileInfo(window).canonicalFilePath())
{
    m_watch.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(&m_watch, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &name) {
        m_watch.removeWatchedService(name);
        m_agent->gone(name);
        m_callers.removeIf([&name](const auto &it) { return it.value() == name; });
    });
    connect(m_agent, &Agent::starting, this, [this](uint id) { send("Starting", id, {}); });
    connect(m_agent, &Agent::looked, this, [this](uint id, const QString &what) { send("Looked", id, {what}); });
    connect(m_agent, &Agent::planned, this, [this](uint id, const QVariantMap &plan) { send("Planned", id, {plan}); });
    connect(m_agent, &Agent::making, this, [this](uint id, int step) { send("Making", id, {step}); });
    connect(m_agent, &Agent::made, this, [this](uint id, int step, const QVariantMap &result) { send("Made", id, {step, result}); });
    connect(m_agent, &Agent::ended, this, [this](uint id, const QVariantMap &result) { send("Ended", id, {result}); });
    connect(m_agent, &Agent::putBackEnded, this, [this](uint id, const QVariantMap &result) { send("PutBackEnded", id, {result}); });
}

bool AgentService::publish(QDBusConnection bus)
{
    m_bus = bus;
    m_watch.setConnection(bus);
    return bus.registerObject(QLatin1String(Path), this, QDBusConnection::ExportScriptableContents);
}

QString AgentService::caller() const
{
    return calledFromDBus() ? message().service() : QString();
}

QString AgentService::through(const QString &caller) const
{
    const QDBusReply<uint> pid = m_bus.interface()->servicePid(caller);
    const QString program = pid.isValid() ? QFileInfo(QStringLiteral("/proc/%1/exe").arg(pid.value())).canonicalFilePath() : QString();
    if (!program.isEmpty() && program == m_window)
        return {};
    return program.isEmpty() ? QStringLiteral("another program") : QFileInfo(program).fileName().left(60);
}

void AgentService::send(const char *signal, uint id, const QVariantList &arguments)
{
    // To the one that asked alone: the plan's token, and what a job found, are
    // not every program's to hear.
    const QString to = m_callers.value(id);
    if (to.isEmpty())
        return;
    QDBusMessage message = QDBusMessage::createTargetedSignal(to, QLatin1String(Path), QStringLiteral("io.github.carlsonjm.SplitRock.Agent"),
                                                              QLatin1String(signal));
    message.setArguments(QVariantList{id} + arguments);
    m_bus.send(message);
}

uint AgentService::Start(const QString &words)
{
    const QString by = caller();
    const uint id = m_agent->start(words, by, through(by));
    if (id != 0) {
        m_callers.insert(id, by);
        if (!m_watch.watchedServices().contains(by))
            m_watch.addWatchedService(by);
    }
    return id;
}

bool AgentService::Yes(uint id, const QString &plan)
{
    return m_agent->yes(id, plan, caller());
}

bool AgentService::No(uint id, const QString &plan)
{
    return m_agent->no(id, plan, caller());
}

bool AgentService::Stop(uint id)
{
    return m_agent->stop(id, caller());
}

bool AgentService::PutBack(uint id)
{
    return m_agent->putBack(id, caller());
}

} // namespace splitrock::agent
