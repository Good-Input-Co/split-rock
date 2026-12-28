// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusServiceWatcher>
#include <QObject>
#include <QVariantMap>

namespace splitrock::agent {

class Agent;

// Core's jobs on the session bus, in Ask's program and under its name
// (docs/AGENT.md § On the bus). Every answer goes to the one that asked, and
// is taken only from it: the caller's own address on the bus is the job's
// owner, and another program's yes is no yes.
class AgentService : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.carlsonjm.SplitRock.Agent")

public:
    static constexpr uint Version = 0;
    static constexpr char Path[] = "/Agent";

    // window is Split Rock's own program, whose words are the person's. What
    // any other program asks says so in What changed.
    explicit AgentService(Agent *agent, const QString &window, QObject *parent = nullptr);
    bool publish(QDBusConnection bus);

public Q_SLOTS:
    Q_SCRIPTABLE uint ProtocolVersion() const { return Version; }
    // Starts a job on the person's words. 0 while another is under way.
    Q_SCRIPTABLE uint Start(const QString &words);
    // The same, in the conversation this window has had here.
    Q_SCRIPTABLE uint Say(const QString &words);
    // The person's answer to the plan with that token.
    Q_SCRIPTABLE bool Yes(uint id, const QString &plan);
    Q_SCRIPTABLE bool No(uint id, const QString &plan);
    Q_SCRIPTABLE bool Stop(uint id);
    // Puts back everything that job changed.
    Q_SCRIPTABLE bool PutBack(uint id);
    // The window closes, and its program stays. A job asked in Ask Core's own
    // window goes on, and any other stops.
    Q_SCRIPTABLE bool Leave(uint id);
    // For Ask Core's own window alone: the job it left, or that was cut off
    // (Agent::open).
    Q_SCRIPTABLE QVariantMap Open();

Q_SIGNALS:
    Q_SCRIPTABLE void Starting(uint id);
    Q_SCRIPTABLE void Looked(uint id, const QString &what);
    Q_SCRIPTABLE void Planned(uint id, const QVariantMap &plan);
    Q_SCRIPTABLE void Making(uint id, int step);
    Q_SCRIPTABLE void Made(uint id, int step, const QVariantMap &result);
    Q_SCRIPTABLE void Ended(uint id, const QVariantMap &result);
    Q_SCRIPTABLE void PutBackEnded(uint id, const QVariantMap &result);

private:
    QString caller() const;
    QString through(const QString &caller) const;
    void watch(uint id, const QString &by);
    void send(const char *signal, uint id, const QVariantList &arguments);

    Agent *m_agent;
    QString m_window;
    QDBusConnection m_bus{QString()};
    QDBusServiceWatcher m_watch;
    QHash<uint, QString> m_callers;
};

} // namespace splitrock::agent
