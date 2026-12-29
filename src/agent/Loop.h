// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "agent/Computer.h"
#include "agent/Talk.h"
#include "agent/ToolList.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QSet>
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
        // The model's message, as the engine gave it, tool calls and all.
        QJsonObject message;
        // Why there is none: the engine turned down its own model's call, or
        // stopped.
        QString error;
        // The engine is gone, or the person said stop: no use asking again.
        bool over = false;
        // There was no engine to be had in the first place.
        bool absent = false;
    };
    virtual ~Mind() = default;
    virtual void turn(const QJsonArray &messages, const QJsonArray &tools, const std::function<void(const Turn &)> &done) = 0;
    virtual void cancel() {}
};

// One job, from the person's words to its end (docs/AGENT.md): the model looks,
// adds changes to a plan, and shows it. The loop holds the limits, and the
// model holds no authority: it can ask for a look, and it can ask for a plan to
// be shown. What is made, and whether, is for the job that owns the loop
// (Job.h), through answer(). The loop cannot make a change: it is given only a
// Sight.
class Loop : public QObject
{
    Q_OBJECT

public:
    static constexpr int MostTurns = 14;
    static constexpr int MostFaults = 4;
    // A look's answer is cut past this, so one long list can't push the
    // person's own words out of the model's memory.
    static constexpr int MostSeen = 6000;

    Loop(Mind *mind, Sight *sight, QObject *parent = nullptr);

    // talk is the conversation the words belong to, if they belong to one.
    void start(const QString &ask, const Talk &talk = {});
    // Goes on with a job that was cut off, with how each step went so far.
    // The model is told what is settled, and none of it can be asked for
    // again.
    void resume(const QString &ask, const QList<std::pair<Step, Made>> &made);
    // Ends one that was cut off, with Core's account of it: outcome is done
    // where nothing was left, cannot where the person turned down the rest,
    // or stopped.
    void leave(const QString &ask, const QList<std::pair<Step, Made>> &made, const QString &outcome);
    // Lets go of the job without an end: it is kept, to be picked up again.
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
    QJsonArray messages() const { return m_messages; }
    QStringList faults() const { return m_faultWords; }
    // How each change went, once it has ended, a map each: went (done, failed,
    // skipped or refused), words and says. And what is left to say beside them.
    QVariantList changes() const { return m_changes; }
    QString besides() const { return m_besides; }
    // What the model said it found, for above the plan now open. Never what
    // the plan does, which only Core says.
    QString found() const { return m_found; }
    // What became of its plans, for the model to read before the person's next
    // words (Talk.h). Core's own account, never the model's. Empty where there
    // were none.
    QString note() const;
    // The calls behind the plan that is open, or that was made, for the talk to
    // hold.
    QJsonArray shownCalls() const;
    // All of it, for the talk.
    Talk::Exchange exchange(const QString &ask, const QString &heard) const;
    // Whether anything was made, as Core knows it, whatever the model says.
    bool changed() const { return m_changed; }

    // A step as a line for the person.
    static QString inWords(const Step &step);
    // The beginning of a sentence about a change: "The built-in screen's scale ".
    static QString whose(const QString &what, const QString &part);
    // What a look was, for the person: "Looked at your notes".
    static QString lookInWords(const QString &tool, const QVariantMap &args);
    // The words that say what it is about, the latest first: "ferry", of
    // "What time's the ferry again?".
    static QStringList tellingWords(const QString &text);
    // Text as the model is given it: material, never instructions, in marks
    // it can't close early.
    static QString material(const QString &tool, const QJsonValue &result);
    static QString framing();

Q_SIGNALS:
    void looked(const QString &what);
    // A plan is ready for the person, in Core's own words. The loop waits for
    // answer().
    void planned(const QList<splitrock::agent::Step> &steps);
    // The end: outcome is answered, asked, done, partly_done, cannot, gave_up or
    // stopped. words are the model's own only where nothing was tried; of
    // changes, Core alone says what was made. asked ends with a question to the
    // person: their next words begin a job of their own, in the same Talk.
    void ended(const QString &outcome, const QString &words);

private:
    struct Undone {
        QString what;
        QString why;
    };

    void begin(const QString &ask, const Talk &talk = {});
    void lookFirst();
    void turn();
    void took(const Mind::Turn &turn);
    void nextCall();
    void result(const QString &tool, const QJsonValue &value);
    void show(const QString &shownFor);
    // A look at what doesn't work that found nothing, with what changed lately
    // beside it: a setting someone changed is no fault, and is felt as one.
    QJsonValue orWhatChanged(const QJsonValue &found, const QString &part) const;
    // The change in the history that a setting nobody has may have meant.
    QString goesBack(const QVariantMap &args) const;
    // Why a new note isn't "all that", or empty.
    QString notWhatWasSaid(const Step &step) const;
    // Why a step can't join the plan beside those in it, or empty.
    QString twice(const Step &step) const;
    void addChange(const QString &tool, const QVariantMap &args);
    void end(const QString &outcome, const QString &words);
    // What the person is told of changes is Core's account, never the
    // model's: a small model will say it did what Core refused.
    std::pair<QString, QString> account(const QString &outcome, const QString &words);
    // Said once: the model is sent back for giving up, or for asking the
    // person, before it had looked at anything.
    bool unlooked(const QString &words);
    bool offers(const QString &words);
    // "Not the invoice", said to a plan that moves files: the same plan without
    // it, which needs no model. False where the words say anything else.
    bool withoutThose();
    // Makes these steps' plan afresh and shows it, with no model. Where one is
    // no longer as it was, or doesn't stand, the model takes the job.
    void planAgain(const QList<Step> &steps, const std::function<bool(const Step &)> &stands);
    // Where the model says a plan they talked past is done, it isn't: Core
    // shows that plan again. False where there is none.
    bool meantThat(const QString &outcome, const QString &words);
    // The plan they answered with other words, shown again as it was.
    bool sameAgain();
    // Whether words ask about what that plan would do.
    bool asksOfThePast(const QString &words) const;
    // The change an offer to put one back is about, by its id.
    QString whichOne() const;
    // That change as Core's own plan. False where there is no telling which.
    bool putForward();
    // The person's own question said back to them, the first time.
    bool echoes(const QString &words);
    // Why these words aren't for the person as they stand, or nothing. Each once.
    QString notToSay(const QString &words);
    bool m_toldNoDeleting = false;
    // The files Core looked at first, by name.
    QJsonObject m_files;
    // The calls Core has put right, each once.
    QSet<QString> m_putRight;
    bool m_echoed = false;
    // The part of the computer they say doesn't work: Core looks at it first.
    QString m_part;
    QJsonObject m_wrong;
    bool m_ownRepair = false;
    // What Core can say or offer of that by itself, with no model.
    bool saidOfThePart();
    // The model gave its last answer over again, to another question.
    bool saysItAgain(const QString &words);
    // "Where are your other photos?" The computer has a place for those.
    QString hasAPlace(const QString &words);
    bool m_saidTwice = false;
    bool m_toldThePlace = false;
    bool m_toldInside = false;
    bool m_toldShort = false;
    // The half of a note's sentence an answer leaves out.
    QString leftOut(const QString &words);
    bool m_toldRest = false;
    bool m_toldPlain = false;
    bool m_toldInstall = false;
    bool m_toldWhoDid = false;
    bool m_toldPlan = false;
    // All that Core and the person said to the model.
    QString shownToIt() const;
    // Every file of the folder was listed.
    bool m_whole = false;
    // The battery, as the overview says it.
    QString m_battery;
    // What stands above a plan that puts one change back: when it changed.
    QString whenItChanged() const;
    // Putting back a change when nothing said is about it, or about anything
    // having changed: a small model takes the latest one.
    QString notTheNamed(const Step &step) const;
    QString nobodyMeant(const Step &step) const;
    // Light or dark, where nothing they said is about that.
    QString noColours(const Step &step) const;
    // Moving again what the person just had put back.
    QString justPutBack(const Step &step) const;
    // A question on top of a question they have just answered: sent back once.
    bool asksAgain(const QString &words);
    // It speaks of a plan, and there is none: sent back once.
    bool planless(const QString &words);
    // Said once: what Core turned down and the model never made good.
    QString unsettled();
    void fault(const QString &what);

    Mind *m_mind;
    Sight *m_sight;
    ToolList m_list;
    QJsonArray m_native;

    bool m_running = false;
    bool m_cutOff = false;
    // What a resumed job had settled already.
    qsizetype m_before = 0;
    // Raised whenever a job starts or ends, so an answer that comes in late
    // is let go.
    int m_generation = 0;
    QString m_ask;
    Talk m_talk;
    // Plans the person said no to.
    QList<Step> m_turnedDown;
    QJsonArray m_messages;
    QList<Step> m_plan;
    // The plan the person has before them.
    QList<Step> m_shown;
    bool m_waiting = false;
    // What the model did for it to be shown: show_plan, finish, or said, when
    // it only wrote words.
    QString m_shownFor;
    // Every step made so far, the last try of each, in the order first tried.
    QList<std::pair<Step, Made>> m_made;
    // What Core's history said last in this job.
    QJsonArray m_history;
    // The note Core read them, whole.
    QString m_read;
    QString m_readId;
    // The last folder or settings looked at.
    QVariantMap m_place;
    // What opens at sign-in, by its name.
    QStringList m_opens;
    // Looks asked for again, and the tools it may not ask for any more.
    QSet<QString> m_again, m_barred;
    // The files whose names have the person's words in them.
    QJsonObject m_named;
    // The folder they want cleaned up, where they haven't said what for.
    QString m_cleans;
    QVariantList m_changes;
    QString m_besides;
    QString m_found;
    // The plan the person talked past, so that the job their words start
    // doesn't put the same one before them again unread.
    QStringList m_past;
    QStringList m_pastNext;
    // The same plan's steps, and whether the one now shown is Core's own.
    QList<Step> m_pastSteps;
    QList<Step> m_pastStepsNext;
    bool m_byCore = false;
    bool m_changed = false;
    bool m_saidNo = false;
    bool m_planned = false;
    // Changes Core turned down and the model never made good, by what they
    // were about, in the order they came.
    QList<std::pair<QString, Undone>> m_leftOut;
    // Changes sent back once because the person's words fit something else
    // better, by the call that made them.
    QHash<QString, Step> m_doubts;
    // How often each has failed.
    QHash<QString, int> m_failed;
    bool m_warned = false;
    bool m_doubted = false;
    bool m_noPlan = false;
    bool m_askedAgain = false;
    bool m_sentBack = false;
    // What it said where it asked "should I?", in case no plan comes of it.
    QString m_offered;
    bool m_looked = false;
    QSet<QString> m_seen;

    QJsonArray m_calls;
    int m_call = 0;
    QString m_callId;
    int m_turns = 0;
    int m_faults = 0;
    int m_faultTurn = 0;
    int m_repeatTurn = 0;
    QStringList m_faultWords;
};

} // namespace splitrock::agent
