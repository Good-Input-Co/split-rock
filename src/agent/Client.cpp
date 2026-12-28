// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/Client.h"

#include "tools/Capabilities.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>

#include <algorithm>
#include <utility>

namespace splitrock::agent {

namespace {

const QString Service = QStringLiteral("io.github.carlsonjm.splitrock.Ask");
const QString AgentPath = QStringLiteral("/Agent");
const QString AgentInterface = QStringLiteral("io.github.carlsonjm.SplitRock.Agent");
const QString AskPath = QStringLiteral("/Ask");
const QString AskInterface = QStringLiteral("io.github.carlsonjm.SplitRock.Ask");

QVariantMap plain(const QVariantMap &map)
{
    return tools::fromBus(QVariant(map)).toMap();
}

} // namespace

Client::Client(const QDBusConnection &bus, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
    , m_watch(Service, bus, QDBusServiceWatcher::WatchForUnregistration)
{
    if (!m_bus.isConnected())
        return;
    const auto hear = [this](const char *signal, const char *slot) {
        m_bus.connect(Service, AgentPath, AgentInterface, QLatin1String(signal), this, slot);
    };
    hear("Starting", SLOT(onStarting(uint)));
    hear("Looked", SLOT(onLooked(uint, QString)));
    hear("Planned", SLOT(onPlanned(uint, QVariantMap)));
    hear("Making", SLOT(onMaking(uint, int)));
    hear("Made", SLOT(onMade(uint, int, QVariantMap)));
    hear("Ended", SLOT(onEnded(uint, QVariantMap)));
    hear("PutBackEnded", SLOT(onPutBackEnded(uint, QVariantMap)));
    m_bus.connect(Service, AskPath, AskInterface, QStringLiteral("ModelChanged"), this, SLOT(onModel(QVariantMap)));
    connect(&m_watch, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        const bool under = working() || m_opening;
        m_id = 0;
        m_opening = m_finding = false;
        if (m_phase == QLatin1String("puttingBack")) {
            finish(QStringLiteral("stopped"), QStringLiteral("It stopped partway. What was made is in What changed, with a way back."));
        } else if (under) {
            // The job is written down, and nothing is begun again by itself.
            m_plan.clear();
            m_result = {{QStringLiteral("outcome"), QStringLiteral("set_down")}, {QStringLiteral("text"), QStringLiteral("It was cut off. Core can look at where it stopped, and go on from there.")}};
            setPhase(QStringLiteral("setDown"));
        } else if (m_phase == QLatin1String("downloading")) {
            setPhase(QStringLiteral("needsModel"));
        }
    });
}

bool Client::working() const
{
    static const QStringList phases{QStringLiteral("starting"), QStringLiteral("looking"), QStringLiteral("plan"), QStringLiteral("making"),
                                    QStringLiteral("puttingBack"), QStringLiteral("checking")};
    return phases.contains(m_phase);
}

void Client::setPhase(const QString &phase)
{
    m_phase = phase;
    Q_EMIT changed();
}

void Client::call(const QString &path, const QString &method, const QVariantList &arguments,
                  const std::function<void(const QVariant &, bool)> &done)
{
    QDBusMessage message = QDBusMessage::createMethodCall(Service, path, path == AgentPath ? AgentInterface : AskInterface, method);
    message.setArguments(arguments);
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(message, 30000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [done](QDBusPendingCallWatcher *finished) {
        finished->deleteLater();
        const QDBusMessage reply = finished->reply();
        if (done)
            done(tools::fromBus(reply.arguments().value(0)), reply.type() == QDBusMessage::ReplyMessage);
    });
}

void Client::clear()
{
    m_id = 0;
    m_looks.clear();
    m_steps.clear();
    m_found.clear();
    m_result.clear();
    m_plan.clear();
    m_before = 0;
    m_cutOff = m_kept = false;
}

void Client::ask(const QString &words)
{
    const bool answersPlan = m_phase == QLatin1String("plan") && !m_cutOff && !m_plan.isEmpty() && !words.trimmed().isEmpty();
    if ((working() && !answersPlan) || m_opening)
        return;
    if (m_finding) {
        m_next = words;
        return;
    }
    remember();
    m_words = words.trimmed();
    clear();
    if (m_words.isEmpty()) {
        m_earlier.clear();
        setPhase(QStringLiteral("asking"));
        return;
    }
    begin();
}

void Client::remember()
{
    if (m_words.isEmpty() || (m_phase != QLatin1String("ended") && m_phase != QLatin1String("plan")))
        return;
    QVariantList steps = m_phase == QLatin1String("plan") ? m_steps : m_result.value(QStringLiteral("changes")).toList();
    if (m_result.value(QStringLiteral("putBack")) == QLatin1String("back")) {
        for (QVariant &each : steps) {
            QVariantMap step = each.toMap();
            if (step.value(QStringLiteral("went")) == QLatin1String("done"))
                step.insert(QStringLiteral("went"), QStringLiteral("back"));
            each = step;
        }
    }
    const QString said = m_phase == QLatin1String("plan") ? m_found : m_result.value(steps.isEmpty() ? QStringLiteral("text") : QStringLiteral("besides")).toString();
    m_earlier.append(QVariantMap{{QStringLiteral("words"), m_words}, {QStringLiteral("says"), said}, {QStringLiteral("steps"), steps}});
}

void Client::begin()
{
    clear();
    m_opening = true;
    setPhase(QStringLiteral("looking"));
    call(AgentPath, m_earlier.isEmpty() ? QStringLiteral("Start") : QStringLiteral("Say"), {m_words}, [this](const QVariant &given, bool ok) {
        const uint id = ok ? given.toUInt() : 0;
        const bool wasOpening = std::exchange(m_opening, false);
        if (m_id != 0)
            return;
        if (!wasOpening) {
            // The window closed before the number was here.
            if (id != 0)
                call(AgentPath, QStringLiteral("Leave"), {id});
            return;
        }
        m_id = id;
        if (m_id != 0)
            return;
        if (!ok) {
            finish(QStringLiteral("cannot"), QStringLiteral("The part that does this isn't answering. Nothing was changed."));
            return;
        }
        // Another is under way. If it is one this window left, it is shown,
        // and the new words are kept for after it.
        m_opening = true;
        call(AgentPath, QStringLiteral("Open"), {}, [this](const QVariant &job, bool) {
            if (!std::exchange(m_opening, false))
                return;
            if (job.toMap().isEmpty()) {
                finish(QStringLiteral("cannot"), QStringLiteral("Another job is still under way. Ask again once it's finished."));
                return;
            }
            const QString words = m_words;
            adopt(job.toMap());
            Q_EMIT wordsKept(words);
        });
    });
}

void Client::open()
{
    const bool again = m_phase == QLatin1String("setDown");
    if (m_finding || m_opening || (!again && m_phase != QLatin1String("asking")))
        return;
    m_finding = true;
    if (again)
        setPhase(QStringLiteral("checking"));
    call(AgentPath, QStringLiteral("Open"), {}, [this, again](const QVariant &job, bool) {
        if (!std::exchange(m_finding, false))
            return;
        const QString next = std::exchange(m_next, {});
        if (!job.toMap().isEmpty()) {
            adopt(job.toMap());
            if (!next.isEmpty())
                Q_EMIT wordsKept(next);
        } else if (!next.isEmpty()) {
            ask(next);
        } else if (again) {
            finish(QStringLiteral("stopped"), QStringLiteral("There is nothing left of it to go on with. If anything was made, What changed has it, with a way back."));
        }
    });
}

void Client::adopt(const QVariantMap &job)
{
    clear();
    m_id = job.value(QStringLiteral("id")).toUInt();
    m_words = job.value(QStringLiteral("words")).toString();
    m_looks = job.value(QStringLiteral("looks")).toStringList();
    m_kept = true;
    const QString state = job.value(QStringLiteral("state")).toString();
    if (state == QLatin1String("ended")) {
        m_result = job.value(QStringLiteral("result")).toMap();
        ended();
        return;
    }
    const QVariantList before = job.value(QStringLiteral("before")).toList();
    m_before = int(before.size());
    m_steps = before + job.value(QStringLiteral("steps")).toList();
    setPhase(state);
}

bool Client::mine(uint id)
{
    // The first word of a job can come in with its number.
    if (m_opening && m_id == 0)
        m_id = id;
    return id != 0 && id == m_id;
}

void Client::finish(const QString &outcome, const QString &text)
{
    m_plan.clear();
    m_result = {{QStringLiteral("outcome"), outcome}, {QStringLiteral("text"), text}};
    setPhase(QStringLiteral("ended"));
}

void Client::onStarting(uint id)
{
    if (mine(id))
        setPhase(QStringLiteral("starting"));
}

void Client::onLooked(uint id, const QString &what)
{
    if (!mine(id))
        return;
    if (!m_looks.contains(what))
        m_looks.append(what);
    setPhase(QStringLiteral("looking"));
}

void Client::onPlanned(uint id, const QVariantMap &given)
{
    if (!mine(id))
        return;
    const QVariantMap plan = plain(given);
    m_plan = plan.value(QStringLiteral("token")).toString();
    const QVariantList before = plan.value(QStringLiteral("before")).toList();
    m_before = int(before.size());
    m_steps = before + plan.value(QStringLiteral("steps")).toList();
    m_found = plan.value(QStringLiteral("found")).toString();
    m_cutOff = plan.value(QStringLiteral("cutOff")).toBool();
    m_kept = plan.value(QStringLiteral("kept")).toBool();
    setPhase(QStringLiteral("plan"));
}

void Client::yes()
{
    if (m_phase != QLatin1String("plan") || m_plan.isEmpty())
        return;
    const QString plan = std::exchange(m_plan, {});
    setPhase(QStringLiteral("making"));
    call(AgentPath, QStringLiteral("Yes"), {m_id, plan}, [this](const QVariant &taken, bool ok) {
        // Too late for that plan: the job has ended, or will say so itself.
        if ((!ok || !taken.toBool()) && m_phase == QLatin1String("making"))
            finish(QStringLiteral("stopped"), QStringLiteral("That plan had run out, so nothing was changed. You can ask again."));
    });
}

void Client::no()
{
    if (m_phase != QLatin1String("plan") || m_plan.isEmpty())
        return;
    call(AgentPath, QStringLiteral("No"), {m_id, std::exchange(m_plan, {})});
    setPhase(QStringLiteral("looking"));
}

void Client::stop()
{
    if (m_id != 0 && working())
        call(AgentPath, QStringLiteral("Stop"), {m_id});
}

void Client::onMaking(uint id, int step)
{
    step += m_before;
    if (!mine(id) || step < 0 || step >= m_steps.size())
        return;
    QVariantMap now = m_steps.at(step).toMap();
    now.insert(QStringLiteral("went"), QStringLiteral("making"));
    m_steps[step] = now;
    setPhase(QStringLiteral("making"));
}

void Client::onMade(uint id, int step, const QVariantMap &given)
{
    step += m_before;
    if (!mine(id) || step < 0 || step >= m_steps.size())
        return;
    QVariantMap now = m_steps.at(step).toMap();
    now.insert(plain(given));
    m_steps[step] = now;
    // The model reads how it went next, and may look again.
    const bool last = std::all_of(m_steps.cbegin(), m_steps.cend(), [](const QVariant &s) {
        const QString went = s.toMap().value(QStringLiteral("went")).toString();
        return !went.isEmpty() && went != QLatin1String("making");
    });
    setPhase(last ? QStringLiteral("looking") : QStringLiteral("making"));
}

void Client::onEnded(uint id, const QVariantMap &given)
{
    if (!mine(id))
        return;
    m_opening = false;
    m_result = plain(given);
    ended();
}

void Client::ended()
{
    m_plan.clear();
    if (m_result.value(QStringLiteral("outcome")) == QLatin1String("set_down")) {
        setPhase(QStringLiteral("setDown"));
        return;
    }
    if (m_result.value(QStringLiteral("needsModel")).toBool()) {
        // The words are kept for once it is here.
        call(AskPath, QStringLiteral("Model"), {}, [this](const QVariant &model, bool ok) {
            if (!ok)
                return;
            onModel(model.toMap());
            const QString state = m_model.value(QStringLiteral("state")).toString();
            if (m_phase == QLatin1String("needsModel") && (state == QLatin1String("downloading") || state == QLatin1String("verifying")))
                setPhase(QStringLiteral("downloading"));
        });
        setPhase(QStringLiteral("needsModel"));
        return;
    }
    setPhase(QStringLiteral("ended"));
}

void Client::putBack()
{
    if (m_phase != QLatin1String("ended") || !m_result.value(QStringLiteral("canPutBack")).toBool())
        return;
    setPhase(QStringLiteral("puttingBack"));
    call(AgentPath, QStringLiteral("PutBack"), {m_id}, [this](const QVariant &begun, bool ok) {
        if (ok && begun.toBool())
            return;
        // Ask's program has ended since, and forgot the job. What changed
        // keeps every change, with its way back.
        m_result.insert(QStringLiteral("canPutBack"), false);
        setPhase(QStringLiteral("ended"));
        Q_EMIT openChanges();
    });
}

void Client::onPutBackEnded(uint id, const QVariantMap &given)
{
    if (!mine(id))
        return;
    const QVariantMap how = plain(given);
    const bool ok = how.value(QStringLiteral("ok")).toBool();
    m_result.insert(QStringLiteral("canPutBack"), !ok);
    m_result.insert(QStringLiteral("putBack"), ok ? QStringLiteral("back") : QStringLiteral("notAll"));
    m_result.insert(QStringLiteral("putBackSays"), how.value(QStringLiteral("text")));
    setPhase(QStringLiteral("ended"));
}

void Client::download()
{
    if (m_phase != QLatin1String("needsModel"))
        return;
    setPhase(QStringLiteral("downloading"));
    call(AskPath, QStringLiteral("DownloadModel"), {});
}

void Client::notNow()
{
    if (m_phase == QLatin1String("downloading"))
        call(AskPath, QStringLiteral("CancelDownload"), {});
    if (m_phase == QLatin1String("downloading") || m_phase == QLatin1String("needsModel"))
        setPhase(QStringLiteral("asking"));
}

void Client::onModel(const QVariantMap &given)
{
    m_model = plain(given);
    Q_EMIT modelChanged();
    if (m_phase != QLatin1String("downloading"))
        return;
    const QString state = m_model.value(QStringLiteral("state")).toString();
    if (state == QLatin1String("ready"))
        begin();
    else if (state == QLatin1String("failed") || state == QLatin1String("missing"))
        setPhase(QStringLiteral("needsModel"));
}

void Client::end()
{
    // A job goes on without the window, and so does a download, as Settings
    // shows it.
    if (m_id != 0 && working())
        call(AgentPath, QStringLiteral("Leave"), {m_id});
    m_opening = m_finding = false;
    m_next.clear();
    m_words.clear();
    // What is on the page is what it remembers: closing it ends the talk.
    m_earlier.clear();
    clear();
    setPhase(QStringLiteral("asking"));
}

} // namespace splitrock::agent
