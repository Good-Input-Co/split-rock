// SPDX-License-Identifier: GPL-2.0-or-later
#include "hands/HandsService.h"

#include "hands/Hands.h"

#include <QDBusMessage>

namespace splitrock::hands {

HandsService::HandsService(Hands *hands, QObject *parent)
    : QObject(parent)
    , m_hands(hands)
{
}

bool HandsService::publish(QDBusConnection bus)
{
    return bus.registerObject(QLatin1String(Path), this, QDBusConnection::ExportScriptableContents);
}

std::function<void(const QVariantMap &)> HandsService::answerLater()
{
    setDelayedReply(true);
    return [bus = connection(), asked = message()](const QVariantMap &result) {
        bus.send(asked.createReply(QVariant(result)));
    };
}

QVariantMap HandsService::Look(const QString &area) const
{
    return m_hands->look(area);
}

QVariantMap HandsService::Files(const QString &folder) const
{
    return m_hands->files(folder);
}

QVariantList HandsService::Changes() const
{
    return m_hands->changes();
}

QVariantMap HandsService::LogLines(const QString &name) const
{
    return m_hands->logLines(name);
}

QVariantMap HandsService::SettingsFile(const QString &path) const
{
    return m_hands->settingsFile(path);
}

QVariantMap HandsService::WouldChange(const QString &area, const QString &name, const QString &value) const
{
    return m_hands->wouldChange(area, name, value);
}

QVariantMap HandsService::WouldMove(const QString &from, const QString &match, const QString &to) const
{
    return m_hands->wouldMove(from, match, to);
}

QVariantMap HandsService::Change(const QString &area, const QString &name, const QString &value)
{
    m_hands->change(area, name, value, answerLater());
    return {};
}

QVariantMap HandsService::Move(const QString &from, const QString &match, const QString &to, const QString &seen)
{
    m_hands->move(from, match, to, seen, answerLater());
    return {};
}

QVariantMap HandsService::PutBack(const QString &id)
{
    m_hands->putBack(id, answerLater());
    return {};
}

} // namespace splitrock::hands
