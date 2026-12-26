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
        m_id = 0;
        m_opening = false;
        if (m_phase == QLatin1String("making") || m_phase == QLatin1String("puttingBack"))
            finish(QStringLiteral("stopped"), QStringLiteral("It stopped partway. What was made is in What changed, with a way back."));
        else if (working())
            finish(QStringLiteral("stopped"), QStringLiteral("It stopped. Nothing was changed. You can ask again."));
        else if (m_phase == QLatin1String("downloading"))
            setPhase(QStringLiteral("needsModel"));
    });
}

bool Client::working() const
{
    static const QStringList phases{QStringLiteral("starting"), QStringLiteral("looking"), QStringLiteral("plan"), QStringLiteral("making"),
                                    QStringLiteral("puttingBack")};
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

void Client::ask(const QString &words)
{
    if (working() || m_opening)
        return;
    m_words = words.trimmed();
    m_looks.clear();
    m_steps.clear();
    m_result.clear();
    m_plan.clear();
    if (m_words.isEmpty()) {
        setPhase(QStringLiteral("asking"));
        return;
    }
    begin();
}

void Client::begin()
{
    m_id = 0;
    m_looks.clear();
    m_result.clear();
    m_opening = true;
    setPhase(QStringLiteral("looking"));
    call(AgentPath, QStringLiteral("Start"), {m_words}, [this](const QVariant &id, bool ok) {
        const bool wasOpening = std::exchange(m_opening, false);
        if (m_id != 0 || !wasOpening)
            return;
        m_id = ok ? id.toUInt() : 0;
        if (m_id == 0)
            finish(QStringLiteral("cannot"), ok ? QStringLiteral("Another job is still under way. Ask again once it's finished.")
                                                : QStringLiteral("The part that does this isn't answering. Nothing was changed."));
    });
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
    m_steps = plan.value(QStringLiteral("steps")).toList();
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
    if (!mine(id) || step < 0 || step >= m_steps.size())
        return;
    QVariantMap now = m_steps.at(step).toMap();
    now.insert(QStringLiteral("went"), QStringLiteral("making"));
    m_steps[step] = now;
    setPhase(QStringLiteral("making"));
}

void Client::onMade(uint id, int step, const QVariantMap &given)
{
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
    m_plan.clear();
    m_result = plain(given);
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
    // A download goes on by itself, as Settings shows it.
    stop();
    m_id = 0;
    m_opening = false;
    m_words.clear();
    m_looks.clear();
    m_steps.clear();
    m_result.clear();
    m_plan.clear();
    setPhase(QStringLiteral("asking"));
}

} // namespace splitrock::agent
