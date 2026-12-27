// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "agent/Loop.h"

#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

namespace splitrock::agent {

// The person's side of a job (docs/AGENT.md § The yes). It owns the loop and
// the hands, and stands between them: the loop can only have a plan shown, and
// the hands make only the plan the person said yes to, by the token that was
// shown with it, once. One job at a time.
class Job : public QObject
{
    Q_OBJECT

public:
    // How long a plan waits for its answer.
    static constexpr int PlanMinutes = 30;

    Job(Mind *mind, Sight *sight, Hands *hands, QObject *parent = nullptr);

    // Starts on the person's words, under a number of the caller's own. False
    // while another job is under way.
    // through is the program that asked, where it isn't Ask Core's own window.
    bool start(uint id, const QString &ask, const QString &through = {});
    // The yes or no to the plan with that token. False, and nothing happens,
    // for any other, or for one already answered.
    bool yes(uint id, const QString &plan);
    bool no(uint id, const QString &plan);
    // Stops asking the model. A step being made is finished, and none after
    // it is begun.
    void stop(uint id);
    // Puts back what a finished job changed, the last change first. False when
    // it changed nothing that can be, or while something is being made.
    bool putBack(uint id);

    uint current() const { return m_current; }
    bool busy() const { return m_current != 0 || m_puttingBack; }
    // How long a plan waits, for tests.
    void setPlanLimit(int milliseconds) { m_limit.setInterval(milliseconds); }
    const Loop &loop() const { return m_loop; }

Q_SIGNALS:
    void looked(uint id, const QString &what);
    // plan: token, and steps, each a map with words and kind: change, which
    // can be put back from here, back for one that goes back, note, open for
    // apps, or window for a Helper the person finishes in.
    void planned(uint id, const QVariantMap &plan);
    // A step of the plan is being made, counted from 0.
    void making(uint id, int step);
    // step: went (done, failed or skipped) and says.
    void made(uint id, int step, const QVariantMap &result);
    // outcome and text (Loop.h), changes and besides, the same text apart
    // for a window that lists them, and canPutBack.
    void ended(uint id, const QVariantMap &result);
    // How putting back went: ok, and text.
    void putBackEnded(uint id, const QVariantMap &result);

private:
    void show(const QList<Step> &steps);
    void makeNext();
    void putNextBack(uint id, int left, const QStringList &kept, const QStringList &problems);
    // Whether a step counts on one that wasn't made: files moved on from
    // where an earlier step was to put them.
    static bool countsOn(const Step &step, const Step &before);

    Hands *m_hands;
    Loop m_loop;
    QTimer m_limit;
    uint m_current = 0;
    QString m_ask;
    QString m_through;
    QString m_token;
    QList<Step> m_plan;
    QList<Made> m_made;
    bool m_making = false;
    bool m_stopping = false;
    bool m_puttingBack = false;
    // The changes each job made that can be put back, oldest first.
    QHash<uint, QStringList> m_changes;
};

} // namespace splitrock::agent
