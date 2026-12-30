// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "agent/Kept.h"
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
//
// A job of the person's own is also written down as it goes (Kept.h), so that
// it outlives the window and this program. Each step is written down as begun
// before it is, and what is about to run just before it does. One that was cut
// off is settled by looking at what is there, never by making it again, and
// whatever is left is a new plan with a token of its own.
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
    // talk is the conversation the words belong to.
    bool start(uint id, const QString &ask, const QString &through = {}, const Talk &talk = {});
    // The person answered the waiting plan by saying something else. The plan
    // is let go with its token, nothing in it is made, and their words begin a
    // job of their own, in the conversation loop().talk() has. False where no
    // plan waits that can be let go.
    bool setAside(uint id);
    // The changes that job made that can still be put back.
    QStringList changesOf(uint id) const { return m_changes.value(id); }
    // Words to an open plan that are only an answer to it: leaving it is a no,
    // and agreeing shows the plan again, since the yes is the tap. False where
    // they are something else, for the model to hear.
    bool heard(uint id, const QString &words);
    // Where the person's own jobs are written down; none are without it.
    void keepIn(const KeptJobs *kept) { m_store = kept; }
    // Writes the job down while the engine is still being started for it, and
    // forgets it again.
    void prepare(uint id, const QString &ask, const QString &through);
    void forget();
    // Whether that job outlives its window.
    bool keeps(uint id) const { return m_keeping && id != 0 && id == m_keptFor; }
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

    // The window that asked is gone. A job that is kept goes on: what the
    // person said yes to is made, and a plan waits for them, written down.
    // Any other stops.
    void leave(uint id);
    // A window is there for it again.
    void back() { m_left = false; }
    // Picks up a kept job. What was cut off is settled, and what is left is
    // worked out afresh and shown as a plan: planned follows, with cutOff,
    // how each settled step went as before, and steps, empty when nothing is
    // left but to see whether that was all. Its yes goes on, its no ends it.
    bool pickUp(uint id, const Kept &kept);
    // One that ended with no window there: only its way back is taken up.
    void recall(uint id, const Kept &kept);
    // The words of a job picked up before it had planned anything, for the
    // yes to its empty plan: it only has to be started afresh. Empty for any
    // other, and nothing happens.
    QString startOver(uint id, const QString &plan);
    // The engine didn't come up for a job that was prepared.
    void neverBegan(uint id);
    // The job as it stands, for a window: words, looks, steps and before.
    QVariantMap snapshot() const;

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
    // A kept job has something for the person, and no window is there: a plan,
    // or how it ended (ended's outcome).
    void waiting(const QString &what);

private:
    using Settled = QList<std::pair<Step, Made>>;
    void show(const QList<Step> &steps);
    void makeNext();
    void putNextBack(uint id, int left, const QStringList &kept, const QStringList &problems);
    // Whether a step counts on one that wasn't made: files moved on from
    // where an earlier step was to put them.
    static bool countsOn(const Step &step, const Step &before);
    // A step as the window has it.
    static QVariantMap row(const KeptStep &step);
    void save();
    void checkNext(qsizetype at);
    void showLeft();
    void present(const QString &says = {});
    void letGo();
    bool leftSome() const { return m_kept.steps.size() > m_from; }
    Settled settled() const;
    // Lets the job go from here; it stays written down. why is said to a
    // window that is there.
    void setDown(const QString &why);

    Sight *m_sight;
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

    const KeptJobs *m_store = nullptr;
    // The job as it is written down, if it is, and which it is for.
    Kept m_kept;
    uint m_keptFor = 0;
    bool m_keeping = false;
    // Where the plan under way begins among its steps.
    qsizetype m_from = 0;
    bool m_left = false;
    // Picked up, and the model hasn't been asked anything since.
    bool m_pickedUp = false;
    bool m_checking = false;
    // Raised as a job is let go, so an answer that comes in late is too.
    int m_round = 0;
};

} // namespace splitrock::agent
