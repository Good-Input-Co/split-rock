// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "agent/Job.h"

#include <QHash>
#include <QObject>
#include <QVariantMap>

#include <memory>

namespace splitrock {
class LocalModel;
}
namespace splitrock::ask {
class Ask;
}
namespace splitrock::desk {
class Model;
}

namespace splitrock::agent {

// The model on this computer, through the engine Ask runs.
class LocalMind : public Mind
{
public:
    LocalMind();
    ~LocalMind() override;
    // The engine that is up, or none.
    void use(std::unique_ptr<desk::Model> model);
    // Lets go of the engine. The next turn asks wake for one, and waits for
    // use() or none().
    void sleep(const std::function<void()> &wake);
    void none();
    bool waits() const { return m_waits != nullptr; }
    void turn(const QJsonArray &messages, const QByteArray &schema, const std::function<void(const Turn &)> &done) override;
    void cancel() override;

private:
    std::unique_ptr<desk::Model> m_model;
    std::function<void()> m_wake;
    // The turn that waits for an engine, given whether there is one.
    std::function<void(bool there)> m_waits;
};

// Core's jobs, as the desktop asks for them (docs/AGENT.md): the safety check,
// the model this computer needs, and then the job. It lives in Ask's program,
// beside the one engine; Core itself never calls a model.
class Agent : public QObject
{
    Q_OBJECT

public:
    Agent(ask::Ask *ask, LocalModel *model, Sight *sight, Hands *hands, QObject *parent = nullptr);

    // Starts a job on the person's words and gives its number, or 0 while
    // another is under way. by is who asked, and only they can answer it.
    // through is the program that asked, where it isn't Ask Core's own window.
    // It begins a conversation of its own.
    uint start(const QString &words, const QString &by, const QString &through = {});
    // The same, going on with the conversation by has had here, if any. A plan
    // of theirs that waits is let go: they answered it with these words.
    uint say(const QString &words, const QString &by, const QString &through = {});
    bool yes(uint id, const QString &plan, const QString &by);
    bool no(uint id, const QString &plan, const QString &by);
    bool stop(uint id, const QString &by);
    bool putBack(uint id, const QString &by);
    // Whoever asked is gone. A job that is kept goes on without them, and any
    // other stops: a plan they never answered is a no.
    void gone(const QString &by);
    // The same for one job, for a window that closes in a program that stays.
    bool leave(uint id, const QString &by);

    // Where the person's own jobs are kept; none are without it.
    void keepIn(const KeptJobs *kept);
    // The job the person's own window left, or that was cut off, for a window
    // that is there now, by whom it can then be answered: id, words, looks and
    // state (starting, looking, making, checking or ended), with before and
    // steps, or result. Empty where there is none. After checking, planned
    // follows with what is left (Job::pickUp).
    QVariantMap open(const QString &by);

    // Whether something here still holds the program open.
    bool busy() const { return m_waiting != 0 || m_job.busy(); }
    const Job &job() const { return m_job; }

Q_SIGNALS:
    // The model is being loaded for the job.
    void starting(uint id);
    void looked(uint id, const QString &what);
    void planned(uint id, const QVariantMap &plan);
    void making(uint id, int step);
    void made(uint id, int step, const QVariantMap &result);
    // As Job::ended, with needsModel or needsEngine when there is no model yet
    // to do it with.
    void ended(uint id, const QVariantMap &result);
    void putBackEnded(uint id, const QVariantMap &result);
    // As Job::waiting: something for the person, and no window to tell.
    void waiting(const QString &what);
    // A window has a job again.
    void opened();

private:
    uint take(const QString &words, const QString &by, const QString &through);
    void attempt(uint id);
    void wake();
    void begin(uint id);
    void finish(uint id, const QString &outcome, const QString &text, QVariantMap more = {});
    bool mine(uint id, const QString &by) const { return id != 0 && !by.isEmpty() && m_by.value(id) == by; }

    ask::Ask *m_ask;
    // The conversation in Ask Core's own window, and whose window it is.
    Talk m_talk;
    QString m_talksWith;
    // The changes the Put back under way is for.
    QStringList m_puttingBack;
    LocalModel *m_model;
    LocalMind m_mind;
    Job m_job;
    const KeptJobs *m_kept = nullptr;
    uint m_next = 0;
    // The job that waits for the engine, and its words.
    uint m_waiting = 0;
    QString m_words;
    QString m_through;
    QHash<uint, QString> m_by;
};

} // namespace splitrock::agent
