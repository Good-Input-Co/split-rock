// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/Agent.h"

#include "ask/Ask.h"
#include "ask/LocalModel.h"
#include "desk/Gate.h"
#include "desk/Model.h"

#include <utility>

namespace splitrock::agent {

namespace {

// Ask's own two slots are its sorting and its answers.
constexpr int JobSlot = 2;
constexpr int MostWords = 900;
constexpr int TurnLimit = 600000;

} // namespace

LocalMind::LocalMind() = default;
LocalMind::~LocalMind() = default;

void LocalMind::use(std::unique_ptr<desk::Model> model)
{
    m_model = std::move(model);
    if (const auto waits = std::exchange(m_waits, {}))
        waits(m_model != nullptr);
}

void LocalMind::sleep(const std::function<void()> &wake)
{
    m_model.reset();
    m_wake = wake;
}

void LocalMind::none()
{
    if (const auto waits = std::exchange(m_waits, {}))
        waits(false);
}

void LocalMind::turn(const QJsonArray &messages, const QJsonArray &tools, const std::function<void(const Turn &)> &done)
{
    if (!m_model) {
        const Turn never{{}, QStringLiteral("There is no model."), true, true};
        if (!m_wake) {
            done(never);
            return;
        }
        m_waits = [this, messages, tools, done, never](bool there) { there ? turn(messages, tools, done) : done(never); };
        // Asked for once.
        std::exchange(m_wake, {})();
        return;
    }
    m_model->turn(messages, tools, JobSlot, MostWords, [done](const QJsonObject &message, const QString &error, bool answered) {
        done({message, error, !error.isEmpty() && !answered});
    }, TurnLimit);
}

void LocalMind::cancel()
{
    none();
    if (m_model)
        m_model->cancel();
}

Agent::Agent(ask::Ask *ask, LocalModel *model, Sight *sight, Hands *hands, QObject *parent)
    : QObject(parent)
    , m_ask(ask)
    , m_model(model)
    , m_job(&m_mind, sight, hands)
{
    connect(&m_job, &Job::looked, this, &Agent::looked);
    connect(&m_job, &Job::planned, this, &Agent::planned);
    connect(&m_job, &Job::making, this, &Agent::making);
    connect(&m_job, &Job::made, this, &Agent::made);
    connect(&m_job, &Job::ended, this, [this](uint id, const QVariantMap &result) {
        if (m_through.isEmpty() && mine(id, m_talksWith))
            m_talk.add({m_words, result.value(QStringLiteral("text")).toString(), m_job.loop().note(), m_job.loop().shownCalls(), m_job.loop().changed()});
        Q_EMIT ended(id, result);
    });
    connect(&m_job, &Job::putBackEnded, this, [this](uint id, const QVariantMap &result) {
        if (mine(id, m_talksWith))
            m_talk.afterwards(result.value(QStringLiteral("ok")).toBool() ? QStringLiteral("Then the person tapped Put back, and Core put those changes back as they were.")
                                                                          : QStringLiteral("Then the person tapped Put back, and not all of it went back."));
        Q_EMIT putBackEnded(id, result);
    });
    connect(&m_job, &Job::waiting, this, &Agent::waiting);
    ask::Engine *engine = m_ask->engine();
    connect(engine, &ask::Engine::up, this, [this] {
        if (const uint id = std::exchange(m_waiting, 0))
            begin(id);
        else if (m_mind.waits())
            m_mind.use(std::make_unique<desk::Model>(m_ask->engine()->url(), m_ask->engine()->key()));
    });
    connect(engine, &ask::Engine::down, this, [this](const QString &why) {
        // A turn under way ends by itself as its connection does.
        if (const uint id = std::exchange(m_waiting, 0)) {
            m_job.neverBegan(id);
            finish(id, QStringLiteral("cannot"), why + QStringLiteral(" Nothing was changed."));
        } else {
            m_mind.none();
        }
    });
    connect(m_model, &LocalModel::changed, this, [this] {
        // The model was removed in the middle of a job.
        if (m_job.current() != 0 && m_model->state() == QLatin1String("missing") && m_ask->engine()->model() == m_model->path())
            m_job.stop(m_job.current());
    });
}

void Agent::finish(uint id, const QString &outcome, const QString &text, QVariantMap more)
{
    more.insert(QStringLiteral("outcome"), outcome);
    more.insert(QStringLiteral("text"), text);
    more.insert(QStringLiteral("changed"), false);
    more.insert(QStringLiteral("canPutBack"), false);
    Q_EMIT ended(id, more);
}

uint Agent::start(const QString &words, const QString &by, const QString &through)
{
    if (busy() || by.isEmpty())
        return 0;
    // What another program asks is no part of the person's conversation.
    if (through.isEmpty()) {
        m_talk.clear();
        m_talksWith = by;
    }
    return take(words, by, through);
}

uint Agent::say(const QString &words, const QString &by, const QString &through)
{
    if (by.isEmpty() || by != m_talksWith || !through.isEmpty())
        return start(words, by, through);
    if (const uint id = m_job.current(); mine(id, by)) {
        if (m_job.heard(id, words))
            return id;
        if (const std::optional<Talk::Exchange> aside = m_job.setAside(id))
            m_talk.add(*aside);
    }
    return busy() ? 0 : take(words, by, through);
}

uint Agent::take(const QString &words, const QString &by, const QString &through)
{
    const uint id = ++m_next;
    m_by.insert(id, by);
    m_words = words.trimmed().left(2000);
    m_through = through;
    attempt(id);
    return id;
}

void Agent::attempt(uint id)
{
    m_waiting = id;
    // Said once the caller has the number.
    QMetaObject::invokeMethod(this, [this, id] {
        if (m_waiting != id)
            return;
        const auto end = [this, id](const QString &outcome, const QString &text, const QVariantMap &more = {}) {
            m_waiting = 0;
            finish(id, outcome, text, more);
        };
        if (!m_ask->enabled()) {
            end(QStringLiteral("cannot"), QStringLiteral("Asking is switched off in Settings."), {{QStringLiteral("off"), true}});
            return;
        }
        if (m_words.isEmpty()) {
            end(QStringLiteral("answered"), {});
            return;
        }
        // What is plainly harm never reaches the model.
        if (desk::Gate::harmful(m_words)) {
            const QString kind = desk::Gate::check(m_words).value_or(QString());
            end(QStringLiteral("cannot"), desk::Gate::answer(kind));
            return;
        }
        if (!m_ask->served() && !m_model->isReady())
            m_model->survey();
        if (!m_ask->served() && !m_model->isReady()) {
            const QString state = m_model->state();
            if (m_model->tooSmall()) {
                end(QStringLiteral("cannot"), m_model->why(), {{QStringLiteral("tooSmall"), true}});
            } else if (!m_ask->hasEngine()) {
                end(QStringLiteral("cannot"), QStringLiteral("The engine that runs a model on this computer, llama.cpp, isn't installed."),
                    {{QStringLiteral("needsEngine"), true}});
            } else if (state == QLatin1String("downloading") || state == QLatin1String("verifying")) {
                end(QStringLiteral("cannot"), QStringLiteral("The model is still being downloaded. Ask again once it's here."),
                    {{QStringLiteral("needsModel"), true}});
            } else {
                // Asked first, always: nothing is downloaded from here.
                end(QStringLiteral("cannot"),
                    QStringLiteral("To do this, Core needs %1, an open model that runs on this computer. It's a one-time download of %2. "
                                   "Nothing you ask leaves this computer, and you can remove it again in Settings.")
                        .arg(m_model->name(), m_model->size()),
                    {{QStringLiteral("needsModel"), true}});
            }
            return;
        }
        if (!m_ask->startEngine(m_model->path())) {
            end(QStringLiteral("cannot"), QStringLiteral("Ask is still answering a question. Try again in a moment."));
            return;
        }
        if (m_ask->engine()->isUp()) {
            m_waiting = 0;
            begin(id);
        } else if (m_waiting == id) {
            // The words are kept from here on: loading a large model takes a
            // while, and the window may be gone by the end of it.
            m_job.prepare(id, m_words, m_through);
            Q_EMIT starting(id);
        }
    }, Qt::QueuedConnection);
}

void Agent::begin(uint id)
{
    m_mind.use(std::make_unique<desk::Model>(m_ask->engine()->url(), m_ask->engine()->key()));
    m_job.start(id, m_words, m_through, m_through.isEmpty() ? m_talk : Talk());
}

bool Agent::yes(uint id, const QString &plan, const QString &by)
{
    if (!mine(id, by))
        return false;
    // Cut off before there was anything to say yes to: the person's words are
    // taken up from the start, under the same number.
    if (const QString words = m_job.startOver(id, plan); !words.isEmpty()) {
        m_words = words;
        m_through.clear();
        attempt(id);
        return true;
    }
    return m_job.yes(id, plan);
}

bool Agent::no(uint id, const QString &plan, const QString &by)
{
    return mine(id, by) && m_job.no(id, plan);
}

bool Agent::stop(uint id, const QString &by)
{
    if (!mine(id, by))
        return false;
    if (m_waiting == id) {
        m_waiting = 0;
        m_job.forget();
        finish(id, QStringLiteral("stopped"), QStringLiteral("Stopped. Nothing was changed."));
        return true;
    }
    if (m_job.current() != id)
        return false;
    m_job.stop(id);
    return true;
}

bool Agent::putBack(uint id, const QString &by)
{
    return mine(id, by) && m_job.putBack(id);
}

bool Agent::leave(uint id, const QString &by)
{
    if (!mine(id, by))
        return false;
    if (m_job.keeps(id))
        m_job.leave(id);
    else
        stop(id, by);
    m_by.remove(id);
    return true;
}

void Agent::gone(const QString &by)
{
    for (const uint id : {m_waiting, m_job.current()})
        leave(id, by);
    m_by.removeIf([&by](const auto &it) { return it.value() == by; });
    if (by == m_talksWith) {
        m_talk.clear();
        m_talksWith.clear();
    }
}

void Agent::keepIn(const KeptJobs *kept)
{
    m_kept = kept;
    m_job.keepIn(kept);
}

QVariantMap Agent::open(const QString &by)
{
    if (!m_kept || by.isEmpty() || !m_ask->enabled())
        return {};
    if (const uint id = m_waiting != 0 ? m_waiting : m_job.current()) {
        // One under way that nobody watches is theirs again. One somebody
        // does, or that another program asked for, isn't.
        if (!m_job.keeps(id) || (m_by.contains(id) && m_by.value(id) != by))
            return {};
        m_by.insert(id, by);
        m_job.back();
        QVariantMap job = m_job.snapshot();
        job.insert(QStringLiteral("id"), id);
        Q_EMIT opened();
        return job;
    }
    const QList<Kept> jobs = m_job.busy() ? QList<Kept>() : m_kept->all();
    if (jobs.isEmpty())
        return {};
    const Kept &job = jobs.first();
    const uint id = ++m_next;
    m_by.insert(id, by);
    Q_EMIT opened();
    QVariantMap shown{{QStringLiteral("id"), id}, {QStringLiteral("words"), job.words}, {QStringLiteral("looks"), job.looks}};
    if (job.state == QLatin1String("ended")) {
        // Told now, so it isn't kept any more. What it changed is in What
        // changed.
        m_job.recall(id, job);
        m_kept->drop(job.key);
        shown.insert(QStringLiteral("state"), QStringLiteral("ended"));
        shown.insert(QStringLiteral("result"), job.result);
        return shown;
    }
    m_mind.sleep([this] { wake(); });
    m_job.pickUp(id, job);
    shown.insert(QStringLiteral("state"), QStringLiteral("checking"));
    return shown;
}

void Agent::wake()
{
    // Once the job has been picked up and what was left of it made.
    QMetaObject::invokeMethod(this, [this] {
        if (!m_mind.waits())
            return;
        if (!m_ask->served() && !m_model->isReady())
            m_model->survey();
        if (!m_ask->enabled() || (!m_ask->served() && !m_model->isReady()) || !m_ask->startEngine(m_model->path())) {
            m_mind.none();
            return;
        }
        if (m_ask->engine()->isUp())
            m_mind.use(std::make_unique<desk::Model>(m_ask->engine()->url(), m_ask->engine()->key()));
        else
            Q_EMIT starting(m_job.current());
    }, Qt::QueuedConnection);
}

} // namespace splitrock::agent
