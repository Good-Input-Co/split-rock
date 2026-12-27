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
}

void LocalMind::turn(const QJsonArray &messages, const QJsonArray &tools, const std::function<void(const Turn &)> &done)
{
    if (!m_model) {
        done({{}, QStringLiteral("There is no model."), true});
        return;
    }
    m_model->turn(messages, tools, JobSlot, MostWords, [done](const QJsonObject &message, const QString &error, bool answered) {
        done({message, error, !error.isEmpty() && !answered});
    }, TurnLimit);
}

void LocalMind::cancel()
{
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
    connect(&m_job, &Job::ended, this, &Agent::ended);
    connect(&m_job, &Job::putBackEnded, this, &Agent::putBackEnded);
    ask::Engine *engine = m_ask->engine();
    connect(engine, &ask::Engine::up, this, [this] {
        if (const uint id = std::exchange(m_waiting, 0))
            begin(id);
    });
    connect(engine, &ask::Engine::down, this, [this](const QString &why) {
        // A turn under way ends by itself as its connection does.
        if (const uint id = std::exchange(m_waiting, 0))
            finish(id, QStringLiteral("cannot"), why + QStringLiteral(" Nothing was changed."));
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
    const uint id = ++m_next;
    m_by.insert(id, by);
    m_words = words.trimmed().left(2000);
    m_through = through;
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
            Q_EMIT starting(id);
        }
    }, Qt::QueuedConnection);
    return id;
}

void Agent::begin(uint id)
{
    m_mind.use(std::make_unique<desk::Model>(m_ask->engine()->url(), m_ask->engine()->key()));
    m_job.start(id, m_words, m_through);
}

bool Agent::yes(uint id, const QString &plan, const QString &by)
{
    return mine(id, by) && m_job.yes(id, plan);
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

void Agent::gone(const QString &by)
{
    for (const uint id : {m_waiting, m_job.current()}) {
        if (mine(id, by))
            stop(id, by);
    }
    m_by.removeIf([&by](const auto &it) { return it.value() == by; });
}

} // namespace splitrock::agent
