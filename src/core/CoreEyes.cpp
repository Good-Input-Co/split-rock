// SPDX-License-Identifier: GPL-2.0-or-later
//
// Core seen from outside (docs/CORE.md § What Core sees): when it looks, what
// it saw today, all it can see, what changed on the computer lately, and the
// one switch that closes its eyes.
#include "core/Core.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>

#include <algorithm>
#include <utility>

namespace splitrock::core {

namespace {

const QString Codex = QStringLiteral("codex");
constexpr int LooksKept = 40;

QString counted(int count, const QString &one, const QString &many)
{
    return QStringLiteral("%1 %2").arg(count).arg(count == 1 ? one : many);
}

// What a look is called when it is written down.
QString titleOf(const QString &topic)
{
    static const QHash<QString, QString> titles{
        {QStringLiteral("storage"), QStringLiteral("Space")},
        {QStringLiteral("updates"), QStringLiteral("Updates")},
        {QStringLiteral("downloads"), QStringLiteral("Downloads and Desktop")},
        {QStringLiteral("devices"), QStringLiteral("Devices")},
        {QStringLiteral("settings"), QStringLiteral("Desktop settings")},
        {QStringLiteral("health"), QStringLiteral("Health check")},
        {QStringLiteral("protector"), QStringLiteral("Protector")},
        {Codex, QStringLiteral("Codex")},
    };
    return titles.value(topic, topic);
}

} // namespace

std::optional<QList<QVariantMap>> readHistoryLook(const QByteArray &printed)
{
    const QJsonObject look = QJsonDocument::fromJson(printed).object();
    if (look.value(QStringLiteral("look")).toString() != QLatin1String("changes")
        || look.value(QStringLiteral("version")).toInt() != 1)
        return std::nullopt;
    QList<QVariantMap> list;
    for (const QJsonValue &value : look.value(QStringLiteral("found")).toObject().value(QStringLiteral("items")).toArray()) {
        const QJsonObject item = value.toObject();
        QVariantMap change;
        for (const char *key : {"id", "at", "day", "kind", "title", "detail", "action", "actionLabel", "way"})
            change.insert(QLatin1String(key), item.value(QLatin1String(key)).toString());
        // What changed says the time at the end of its line; here it is in `at`.
        static const QRegularExpression time(QStringLiteral(" · \\d{1,2}:\\d\\d( ?[ap]m)?(?= · |$)"),
                                             QRegularExpression::CaseInsensitiveOption);
        change.insert(QStringLiteral("detail"), change.value(QStringLiteral("detail")).toString().remove(time));
        QStringList exact;
        for (const QJsonValue &line : item.value(QStringLiteral("exact")).toArray())
            exact.append(line.toString());
        change.insert(QStringLiteral("exact"), exact);
        change.insert(QStringLiteral("password"), item.value(QStringLiteral("password")).toBool());
        QStringList parts;
        for (const QJsonValue &part : item.value(QStringLiteral("parts")).toArray())
            parts.append(part.toString());
        change.insert(QStringLiteral("parts"), parts);
        QList<QVariantMap> settings;
        for (const QJsonValue &setting : item.value(QStringLiteral("settings")).toArray()) {
            const QJsonObject one = setting.toObject();
            QVariantMap said{{QStringLiteral("putBack"), one.value(QStringLiteral("putBack")).toBool()},
                             {QStringLiteral("back"), one.value(QStringLiteral("back")).toBool()}};
            for (const char *key : {"id", "title", "name", "was", "now", "show", "wasValue", "nowValue"})
                said.insert(QLatin1String(key), one.value(QLatin1String(key)).toString());
            settings.append(said);
        }
        change.insert(QStringLiteral("settings"), QVariant::fromValue(settings));
        if (!change.value(QStringLiteral("id")).toString().isEmpty())
            list.append(change);
    }
    return list;
}

ChangeEnd readChangeEnd(const QByteArray &printed)
{
    const QJsonObject end = QJsonDocument::fromJson(printed).object();
    if (end.value(QStringLiteral("version")).toInt() != 1)
        return {false, QStringLiteral("It couldn't be done from here."), {}};
    return {end.value(QStringLiteral("ok")).toBool(), end.value(QStringLiteral("said")).toString(), end.value(QStringLiteral("id")).toString()};
}

bool Core::awake() const
{
    return QSettings(m_settings, QSettings::IniFormat).value(QStringLiteral("Enabled"), true).toBool();
}

void Core::setAwake(bool on)
{
    if (awake() == on)
        return;
    setSetting(QStringLiteral("Enabled"), on);
    write(on ? QStringLiteral("Core  You opened its eyes; it looks again.")
             : QStringLiteral("Core  You closed its eyes; it stops looking until you open them."));
    noticeAwake();
}

void Core::noticeAwake()
{
    const bool on = awake();
    if (on == m_awake)
        return;
    m_awake = on;
    if (!on) {
        for (const QString &topic : std::exchange(m_looking, {}))
            Q_EMIT looking(topic, false);
        // What stands on the island goes with it. Protector's stays: it has
        // its own switch, in the register.
        for (const QVariantMap &shown : std::as_const(m_shown)) {
            QVariantMap gone = shown;
            if (gone.value(QStringLiteral("topic")).toString() == QLatin1String("protector"))
                continue;
            gone.insert(QStringLiteral("attention"), QStringLiteral("none"));
            Q_EMIT factChanged(gone);
        }
        Q_EMIT awakeChanged(false);
        return;
    }
    Q_EMIT awakeChanged(true);
    for (const QVariantMap &fact : facts())
        Q_EMIT factChanged(fact);
    check();
}

void Core::beginLook(const QString &topic)
{
    if (!awake() || m_looking.contains(topic))
        return;
    m_looking.append(topic);
    Q_EMIT looking(topic, true);
}

void Core::endLook(const QString &topic, const QString &found)
{
    if (!m_looking.removeOne(topic))
        return;
    noteLook(topic, found);
    Q_EMIT looking(topic, false);
}

void Core::noteLook(const QString &topic, const QString &found)
{
    const QDateTime now = m_hooks.now();
    m_lookedAt.insert(topic, now);
    if (found.isEmpty())
        return;
    // The same thing found again moves its line up instead of adding one.
    for (qsizetype i = 0; i < m_looks.size(); ++i) {
        if (m_looks.at(i).topic == topic && m_looks.at(i).found == found) {
            m_looks.removeAt(i);
            break;
        }
    }
    m_looks.prepend({topic, found, now});
    if (m_looks.size() > LooksKept)
        m_looks.resize(LooksKept);
}

QList<QVariantMap> Core::looks() const
{
    const QDate today = m_hooks.now().toLocalTime().date();
    QList<QVariantMap> list;
    for (const Seen &look : m_looks) {
        if (look.at.toLocalTime().date() != today)
            continue;
        list.append({{QStringLiteral("topic"), look.topic},
                     {QStringLiteral("title"), titleOf(look.topic)},
                     {QStringLiteral("found"), look.found},
                     {QStringLiteral("at"), look.at.toUTC().toString(Qt::ISODate)}});
    }
    return list;
}

void Core::seeSettings(int changed, int kept)
{
    m_settingsKept = kept;
    endLook(QStringLiteral("settings"),
            changed > 0 ? counted(changed, QStringLiteral("setting changed"), QStringLiteral("settings changed")) : QString());
}

QList<QVariantMap> Core::sees() const
{
    const bool on = awake();
    QList<QVariantMap> list;
    const auto add = [&](const QString &id, bool watched, const QString &value, const QString &what, const QString &when) {
        const QDateTime at = m_lookedAt.value(id);
        list.append({{QStringLiteral("id"), id},
                     {QStringLiteral("title"), titleOf(id)},
                     {QStringLiteral("on"), watched},
                     {QStringLiteral("value"), !watched ? QStringLiteral("Not looking")
                                                        : value.isEmpty() ? QStringLiteral("Not looked yet") : value},
                     {QStringLiteral("what"), what},
                     {QStringLiteral("when"), when},
                     {QStringLiteral("looking"), m_looking.contains(id)},
                     {QStringLiteral("at"), at.isValid() ? at.toUTC().toString(Qt::ISODate) : QString()}});
    };
    add(QStringLiteral("storage"), enabled(QStringLiteral("storage")),
        m_storage.known ? QStringLiteral("%1 free").arg(sizeText(m_storage.freeKb)) : QString(),
        m_storage.known ? QStringLiteral("How full it is, out of %1. Not what fills it.").arg(sizeText(m_storage.totalKb))
                        : QStringLiteral("How full it is. Not what fills it."),
        QStringLiteral("Every 30 minutes"));
    add(QStringLiteral("updates"), watchesUpdates(), m_updates.known ? m_updates.line : QString(),
        QStringLiteral("How many wait, for the computer and your apps."), QStringLiteral("Every 3 hours"));
    list.last().insert(QStringLiteral("detail"), watchesUpdates() && m_updates.known ? m_updates.detail : QString());
    add(QStringLiteral("health"), enabled(QStringLiteral("health")), m_health.known ? m_health.line : QString(),
        QStringLiteral("Services that stopped, the battery, and the rest of what Health check lists."), QStringLiteral("Once a week, and when you open this"));
    add(QStringLiteral("downloads"), watchesTidy() || watchesDownloads(),
        m_tidyKb < 0 ? QString() : sizeText(m_tidyKb),
        QStringLiteral("Their size. It reads names only to spot Windows installers."), QStringLiteral("When files arrive, and every 30 minutes"));
    int devices = 0;
    const QStringList bluetooth = m_devicesHere.value(deviceKindName(DeviceKind::Bluetooth));
    for (auto it = m_devicesHere.cbegin(); it != m_devicesHere.cend(); ++it) {
        for (const QString &id : it.value()) {
            // A game controller on Bluetooth is listed as both, and its
            // Bluetooth address ends the controller's id.
            const bool twice = it.key() == deviceKindName(DeviceKind::Controller)
                && std::any_of(bluetooth.cbegin(), bluetooth.cend(),
                               [&id](const QString &address) { return id.endsWith(address, Qt::CaseInsensitive); });
            devices += twice ? 0 : 1;
        }
    }
    add(QStringLiteral("devices"), watchesDevices(),
        m_devicesHere.isEmpty() ? QString() : QStringLiteral("%1 connected").arg(devices),
        QStringLiteral("The names of printers, drives, controllers, screens and paired Bluetooth."),
        QStringLiteral("When you connect one"));
    list.last().insert(QStringLiteral("detail"), !watchesDevices() || m_bluetoothSaved == 0
                           ? QString()
                           : counted(m_bluetoothSaved, QStringLiteral("saved Bluetooth device"), QStringLiteral("saved Bluetooth devices")));
    add(QStringLiteral("settings"), on,
        m_settingsKept < 0 ? QString()
                           : counted(m_settingsKept, QStringLiteral("change kept"), QStringLiteral("changes kept")),
        QStringLiteral("The value before and after. It can’t tell which app did it."), QStringLiteral("When one changes"));
    list.append({{QStringLiteral("id"), QStringLiteral("focus")},
                 {QStringLiteral("title"), QStringLiteral("Notifications")},
                 {QStringLiteral("on"), watchesFocus()},
                 {QStringLiteral("value"), watchesFocus() ? QStringLiteral("Only how many") : QStringLiteral("Not looking")},
                 {QStringLiteral("what"), QStringLiteral("How many wait during Do Not Disturb. Never what they say.")},
                 {QStringLiteral("when"), QStringLiteral("During Do Not Disturb")},
                 {QStringLiteral("looking"), false},
                 {QStringLiteral("at"), QString()}});
    // Protector is the register's, with its own switch, so closing Core's
    // eyes leaves it on guard. Only where it is set up.
    if (m_protectorHere) {
        add(QStringLiteral("protector"), true, QStringLiteral("On guard"),
            QStringLiteral("New downloads, what starts by itself, and who opens saved passwords."), QStringLiteral("Always"));
    }
    return list;
}

QList<QVariantMap> Core::history()
{
    // Asked for by a person looking at it, so an old list is read again.
    if (!m_historyAt.isValid() || m_historyAt.secsTo(m_hooks.now()) >= HistoryFreshSeconds)
        refreshHistory();
    return m_history;
}

void Core::historyMoved()
{
    if (awake())
        refreshHistory();
}

void Core::refreshHistory()
{
    if (!m_hooks.readHistory)
        return;
    if (m_historyReading) {
        // Something changed while it was read: once more when it is done.
        m_historyAgain = true;
        return;
    }
    m_historyReading = true;
    m_hooks.readHistory([this](const std::optional<QList<QVariantMap>> &read) {
        m_historyReading = false;
        if (read) {
            m_historyAt = m_hooks.now();
            if (*read != m_history) {
                m_history = *read;
                Q_EMIT historyChanged();
            }
        }
        if (std::exchange(m_historyAgain, false))
            refreshHistory();
    });
}

bool Core::openChange(const QString &id)
{
    for (const QVariantMap &change : std::as_const(m_history)) {
        if (change.value(QStringLiteral("id")).toString() != id)
            continue;
        write(QStringLiteral("History  You opened %1.").arg(change.value(QStringLiteral("title")).toString()));
        if (m_hooks.openCard)
            m_hooks.openCard(QStringLiteral("changes"), id);
        return true;
    }
    return false;
}

void Core::desktopSetUp(bool begins)
{
    const bool quiet = m_hooks.desktopSetUp && m_hooks.desktopSetUp(begins);
    if (begins)
        write(quiet ? QStringLiteral("History  The desktop is being set up; what that writes is not kept as a change.")
                    : QStringLiteral("History  Something said a desktop is being set up; changes are kept all the same."));
    else if (quiet)
        write(QStringLiteral("History  The desktop is set up."));
}

bool Core::putBack(const QStringList &ids)
{
    if (m_changing || !m_hooks.putBack || ids.isEmpty())
        return false;
    QStringList titles;
    for (const QString &id : ids) {
        QString title;
        for (const QVariantMap &change : std::as_const(m_history)) {
            if (change.value(QStringLiteral("id")).toString() == id && change.value(QStringLiteral("action")).toString() == QLatin1String("putback"))
                title = change.value(QStringLiteral("title")).toString();
            for (const QVariantMap &setting : change.value(QStringLiteral("settings")).value<QList<QVariantMap>>()) {
                if (setting.value(QStringLiteral("id")).toString() == id && setting.value(QStringLiteral("putBack")).toBool())
                    title = setting.value(QStringLiteral("title")).toString();
            }
        }
        if (title.isEmpty())
            return false;
        titles.append(title);
    }
    m_changing = true;
    write(QStringLiteral("History  You put back %1.").arg(titles.join(QStringLiteral("; "))));
    m_hooks.putBack(ids, [this, ids](const ChangeEnd &end) {
        m_changing = false;
        m_madeHere = end.id;
        if (!end.ok)
            write(QStringLiteral("History  It wasn't put back: %1").arg(end.said));
        Q_EMIT changeEnded(ids, end.ok, end.said, end.id);
        refreshHistory();
    });
    return true;
}

bool Core::undoChange(const QString &id)
{
    const bool listed = std::any_of(m_history.cbegin(), m_history.cend(), [&id](const QVariantMap &change) {
        return change.value(QStringLiteral("id")).toString() == id && change.value(QStringLiteral("action")).toString() == QLatin1String("undo")
            && !change.value(QStringLiteral("password")).toBool();
    });
    static const QString own = QStringLiteral("own-");
    if (m_changing || !m_hooks.undoChange || !id.startsWith(own) || (!listed && id != m_madeHere))
        return false;
    m_changing = true;
    write(QStringLiteral("History  You undid %1.").arg(id));
    m_hooks.undoChange(id.mid(own.size()), [this, id](const ChangeEnd &end) {
        m_changing = false;
        if (end.ok && id == m_madeHere)
            m_madeHere.clear();
        Q_EMIT changeEnded({id}, end.ok, end.said, {});
        refreshHistory();
    });
    return true;
}

void Core::setSending(bool on, const QString &what)
{
    if (on == m_sending && (!on || what == m_sendingWhat))
        return;
    if (!on)
        noteLook(Codex, m_sendingWhat);
    m_sending = on;
    m_sendingWhat = on ? what : QString();
    Q_EMIT sendingChanged(m_sending, m_sendingWhat);
}

} // namespace splitrock::core
