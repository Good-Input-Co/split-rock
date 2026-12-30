// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "agent/Computer.h"
#include "agent/Talk.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVariantMap>

#include <functional>
#include <utility>

namespace splitrock::agent {

// The model, one turn at a time.
class Mind
{
public:
    struct Turn {
        // The model's answer, as it wrote it, held to the schema.
        QString text;
        // Why there is none: the engine turned the question down, or stopped.
        QString error;
        // The engine is gone, or the person said stop: no use asking again.
        bool over = false;
    };
    virtual ~Mind() = default;
    // schema is JSON as text: the order its fields stand in is the order the
    // model writes them.
    virtual void turn(const QJsonArray &messages, const QByteArray &schema, const std::function<void(const Turn &)> &done) = 0;
    virtual void cancel() {}
};

// One job, from the person's words to its end (docs/AGENT.md). Core looks,
// writes down what is so as sentences and what it can do as lines ready for a
// plan (Sheet.h), and the model picks from those by number. What the person
// hears of the computer is Core's sentence, never the model's: the model's own
// words are only ever a judgment, a question or small talk, and are checked.
//
// The model holds no authority. What is made, and whether, is for the job that
// owns the loop (Job.h), through answer(). The loop cannot make a change: it is
// given only a Sight.
class Loop : public QObject
{
    Q_OBJECT

public:
    static constexpr int MostTurns = 6;
    // Past this many letters the model's side of the talk is begun afresh,
    // with the last of what was said: it holds about eight thousand tokens.
    static constexpr int MostHeld = 21000;

    Loop(Mind *mind, Sight *sight, QObject *parent = nullptr);

    // talk is the conversation the words belong to, if they belong to one.
    void start(const QString &ask, const Talk &talk = {});
    // Ends a job that was cut off, with Core's account of how each step went:
    // outcome is done where nothing was left, cannot where the person turned
    // down the rest, or stopped.
    void leave(const QString &ask, const QList<std::pair<Step, Made>> &made, const QString &outcome);
    // Lets go of the job without an end: it is kept, to be picked up again, or
    // the person answered its plan with other words.
    void setDown(bool talkedPast = false);
    // The person stopped it, or the engine went. Nothing more is asked or
    // said; what was made stays, and ended says so.
    void stop();
    // The person's answer to the plan shown last: made has how each step went
    // after a yes, one for each step, and is empty after a no.
    void answer(bool yes, const QList<Made> &made);

    bool running() const { return m_running; }
    // Whether it ended because the engine went, not because it was over.
    bool cutOff() const { return m_cutOff; }
    int turns() const { return m_turns; }
    // The conversation with this job in it.
    const Talk &talk() const { return m_talk; }
    // What Core turned down, for a trial.
    QStringList faults() const { return m_faults; }
    // How each change went, once it has ended, a map each: went (done, failed,
    // skipped or unsure), words and says. And what is left to say beside them.
    QVariantList changes() const { return m_changes; }
    QString besides() const { return m_besides; }
    // Core's sentence above the plan now open.
    QString found() const { return m_found; }
    // Whether anything was made, as Core knows it.
    bool changed() const { return m_changed; }

    // A step as a line for the person.
    static QString inWords(const Step &step);
    // The beginning of a sentence about a change: "The built-in screen's scale ".
    static QString whose(const QString &what, const QString &part);
    // What a look was, for the person: "Looked at your notes".
    static QString lookInWords(const QString &tool, const QVariantMap &args);
    static QString framing();

Q_SIGNALS:
    void looked(const QString &what);
    // A plan is ready for the person, in Core's own words. The loop waits for
    // answer().
    void planned(const QList<splitrock::agent::Step> &steps);
    // The end: outcome is answered, asked, done, partly_done, cannot, gave_up or
    // stopped. asked ends with a question to the person: their next words begin
    // a job of their own, in the same Talk.
    void ended(const QString &outcome, const QString &words);

private:
    using Look = std::pair<QString, QVariantMap>;
    static QString keyOf(const Look &look);

    void begin(const QString &ask, const Talk &talk);
    // Looks at each in turn, and at what they lead to.
    void gather(QList<Look> looks, const std::function<void()> &then);
    QList<Look> firstLooks() const;
    Sheet sheet(bool base = false) const;
    // "Put it back", with nothing said of what: what was done here, or a
    // question. False where the talk was of something else that can go back.
    // The fact with that number, by its key, where it still stands.
    QString factOf(const QJsonValue &number) const;
    void cannot(const QString &limit, const QJsonObject &step);
    // Core's own answer, set down as if the model had given it.
    void answered(const QJsonObject &step);
    // They want nothing more: Core says so, and asks no model.
    bool leftIt();
    // The parts of the computer they speak of: "sound", "printing".
    QStringList partsNow() const;
    QStringList filesOf(const QString &words) const;
    // Something is off, and they can't say what: what changed, and a question.
    bool whichOfThese();
    // A plain sum is Core's to work out.
    bool workedOut();
    // "Are you sure?" of a fact that still stands.
    bool surely();
    bool putBackHere();
    // One turn of the model, after says.
    void ask(const QString &says);
    void took(const Mind::Turn &turn);
    void lookFurther(const QString &at, const QString &words, bool again);
    void plan(const QJsonObject &step);
    void work(const QList<Step> &steps, qsizetype next);
    void show(const QList<Step> &steps);
    // The files behind "them", where the last answer named some.
    // Where they gave a name nothing here has, and this step is of another
    // app: the question to ask instead. Else empty.
    QString notNamed(const Step &step) const;
    // The folder that "there" is, by what was last said of one, or empty.
    QString thereIs() const;
    QList<Step> movesOf(const QJsonArray &moves) const;
    // "Get the invoices out", where the model's pattern takes more than those:
    // the same move with only what they named.
    Step asNamed(const Step &step, const QStringList &takes) const;
    void say(const QString &outcome, const QStringList &facts, const QString &own);
    std::pair<QString, QString> account(const QString &outcome, const QString &words);
    void end(const QString &outcome, const QString &words);

    Mind *m_mind;
    Sight *m_sight;
    bool m_running = false;
    bool m_cutOff = false;
    bool m_waiting = false;
    bool m_changed = false;
    bool m_saidNo = false;
    bool m_lookedAgain = false;
    // What it answered with before it was sent back for repeating itself.
    QStringList m_first;
    // Raised whenever a job starts or ends, so an answer that comes in late
    // is let go.
    int m_generation = 0;
    int m_turns = 0;
    QString m_ask;
    Talk m_talk;
    Sheet m_sheet;
    // The steps being worked out, then the plan the person has before them.
    QList<Step> m_steps;
    QList<std::pair<Step, Made>> m_made;
    QVariantList m_changes;
    QString m_besides;
    QString m_found;
    QStringList m_faults;
};

} // namespace splitrock::agent
