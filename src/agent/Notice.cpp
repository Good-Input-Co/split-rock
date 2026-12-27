// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/Notice.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QProcess>
#include <QVariantMap>

#include <utility>

namespace splitrock::agent {

namespace {

const QString Notifications = QStringLiteral("org.freedesktop.Notifications");
const QString NotificationsPath = QStringLiteral("/org/freedesktop/Notifications");

} // namespace

Notice::Notice(const QDBusConnection &bus, const QString &program, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
    , m_program(program)
{
    m_bus.connect(Notifications, NotificationsPath, Notifications, QStringLiteral("ActionInvoked"), this, SLOT(invoked(uint, QString)));
}

QString Notice::inWords(const QString &what)
{
    if (what == QLatin1String("plan"))
        return QStringLiteral("Core has a plan for you to look at");
    if (what == QLatin1String("done"))
        return QStringLiteral("Core has done what you asked");
    if (what == QLatin1String("partly_done"))
        return QStringLiteral("Core has done part of what you asked");
    if (what == QLatin1String("answered"))
        return QStringLiteral("Core has an answer for you");
    if (what == QLatin1String("set_down"))
        return QStringLiteral("Core was stopped partway. You can pick it up again");
    return QStringLiteral("Core couldn't do what you asked");
}

void Notice::tell(const QString &what)
{
    QDBusMessage call = QDBusMessage::createMethodCall(Notifications, NotificationsPath, Notifications, QStringLiteral("Notify"));
    const QVariantMap hints{{QStringLiteral("desktop-entry"), QStringLiteral("io.github.carlsonjm.SplitRock")}, {QStringLiteral("urgency"), QVariant::fromValue<uchar>(1)}};
    const QString open = QStringLiteral("Open Ask Core");
    call.setArguments({QStringLiteral("Ask Core"), m_last, QStringLiteral("dialog-messages"), inWords(what), QString(),
                       QStringList{QStringLiteral("default"), open, QStringLiteral("open"), open}, hints, -1});
    auto *sent = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 5000), this);
    connect(sent, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *sent) {
        sent->deleteLater();
        if (const QDBusPendingReply<uint> id = *sent; id.isValid())
            m_last = id.value();
    });
}

void Notice::takeBack()
{
    if (m_last == 0)
        return;
    QDBusMessage call = QDBusMessage::createMethodCall(Notifications, NotificationsPath, Notifications, QStringLiteral("CloseNotification"));
    call.setArguments({std::exchange(m_last, 0)});
    m_bus.asyncCall(call, 5000);
}

void Notice::invoked(uint id, const QString &action)
{
    if (id != 0 && id == m_last && (action == QLatin1String("default") || action == QLatin1String("open")))
        QProcess::startDetached(m_program, {QStringLiteral("--ask")});
}

} // namespace splitrock::agent
