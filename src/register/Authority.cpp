// SPDX-License-Identifier: GPL-2.0-or-later
#include "register/Authority.h"

#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>

namespace splitrock::reg {

QDBusArgument &operator<<(QDBusArgument &argument, const PolkitSubject &subject)
{
    argument.beginStructure();
    argument << subject.kind << subject.details;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PolkitSubject &subject)
{
    argument.beginStructure();
    argument >> subject.kind >> subject.details;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const PolkitResult &result)
{
    argument.beginStructure();
    argument << result.authorized << result.challenge << result.details;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PolkitResult &result)
{
    argument.beginStructure();
    argument >> result.authorized >> result.challenge >> result.details;
    argument.endStructure();
    return argument;
}

void registerPolkitTypes()
{
    qDBusRegisterMetaType<PolkitSubject>();
    qDBusRegisterMetaType<PolkitResult>();
    qDBusRegisterMetaType<QMap<QString, QString>>();
}

Authority::Authority(QDBusConnection bus, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
{
    registerPolkitTypes();
}

void Authority::check(const QString &action, const QString &caller, std::function<void(Answer)> answered,
                      const QString &what)
{
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.PolicyKit1"),
                                                       QStringLiteral("/org/freedesktop/PolicyKit1/Authority"),
                                                       QStringLiteral("org.freedesktop.PolicyKit1.Authority"),
                                                       QStringLiteral("CheckAuthorization"));
    PolkitSubject subject{QStringLiteral("system-bus-name"), {{QStringLiteral("name"), caller}}};
    // 1: AllowUserInteraction, so polkit asks for the password where the
    // action says to, in the caller's own session.
    // The prompt names what it is for: polkit takes this message from a
    // service running as the administrator, as the register does.
    QMap<QString, QString> details;
    if (!what.isEmpty())
        details.insert(QStringLiteral("polkit.message"),
                       QStringLiteral("Your password is needed to: %1").arg(what.left(200)));
    call << QVariant::fromValue(subject) << action << QVariant::fromValue(details) << uint(1)
         << QString();
    // A person may take a while over the password.
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 30 * 60 * 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, answered] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
            answered(Answer::Unavailable);
            return;
        }
        PolkitResult result;
        reply.arguments().first().value<QDBusArgument>() >> result;
        // polkit marks an ask the person closed (its agent answered Cancelled).
        answered(result.authorized ? Answer::Allowed
                 : result.details.value(QStringLiteral("polkit.dismissed")) == QLatin1String("true") ? Answer::Dismissed
                                                                                                    : Answer::Refused);
    });
}

} // namespace splitrock::reg
