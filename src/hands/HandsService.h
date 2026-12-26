// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDBusConnection>
#include <QDBusContext>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

namespace splitrock::hands {

class Hands;

// The hands on the session bus, for the broker's Tools
// (data/capabilities/hands.json). An experiment, and not installed.
class HandsService : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.carlsonjm.SplitRock.Hands")

public:
    static constexpr char Service[] = "io.github.carlsonjm.splitrock.Hands";
    static constexpr char Path[] = "/Hands";

    explicit HandsService(Hands *hands, QObject *parent = nullptr);
    bool publish(QDBusConnection bus);

public Q_SLOTS:
    Q_SCRIPTABLE QVariantMap Look(const QString &area) const;
    Q_SCRIPTABLE QVariantMap Files(const QString &folder) const;
    Q_SCRIPTABLE QVariantList Changes() const;
    Q_SCRIPTABLE QVariantMap LogLines(const QString &name) const;
    Q_SCRIPTABLE QVariantMap SettingsFile(const QString &path) const;
    Q_SCRIPTABLE QVariantMap WouldChange(const QString &area, const QString &name, const QString &value) const;
    Q_SCRIPTABLE QVariantMap WouldMove(const QString &from, const QString &match, const QString &to) const;
    Q_SCRIPTABLE QVariantMap Change(const QString &area, const QString &name, const QString &value);
    Q_SCRIPTABLE QVariantMap Move(const QString &from, const QString &match, const QString &to, const QString &seen);
    Q_SCRIPTABLE QVariantMap PutBack(const QString &id);

private:
    // The reply to the call being answered, sent once the change is made.
    std::function<void(const QVariantMap &)> answerLater();

    Hands *m_hands;
};

} // namespace splitrock::hands
