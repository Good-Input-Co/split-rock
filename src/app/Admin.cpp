// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/Admin.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDir>
#include <QFileInfo>

namespace splitrock {

QString adminHelper()
{
    return QStringLiteral(SPLIT_ROCK_ADMIN_HELPER);
}

bool adminTrusted(const QString &program, QString *why)
{
    const auto fail = [why](const QString &reason) {
        if (why)
            *why = reason;
        return false;
    };
    const QFileInfo named(program);
    if (!named.isAbsolute())
        return fail(QStringLiteral("%1 is not a full path").arg(program));
    const QString real = named.canonicalFilePath();
    if (real.isEmpty() || !QFileInfo(real).isFile() || !QFileInfo(real).isExecutable())
        return fail(QStringLiteral("%1 is not installed").arg(program));
    constexpr QFileDevice::Permissions othersWrite = QFileDevice::WriteGroup | QFileDevice::WriteOther;
    for (QString path = real;; path = QFileInfo(path).path()) {
        const QFileInfo at(path);
        if (at.ownerId() != 0 || (at.permissions() & othersWrite))
            return fail(QStringLiteral("%1 can be changed by someone other than the administrator").arg(path));
        if (at.isRoot() || path == QLatin1String("/"))
            break;
    }
    return true;
}

QStringList adminJob(const QStringList &elevate, const QStringList &helper, const QString &job,
                     const QStringList &arguments, const QString &logs, QString *why)
{
    if (helper.isEmpty())
        return {};
    if (!elevate.isEmpty())
        return adminTrusted(helper.first(), why) ? elevate + helper + QStringList{job} + arguments : QStringList{};
    QStringList program{QStringLiteral("env")};
    if (!logs.isEmpty())
        program << QStringLiteral("SPLIT_ROCK_ADMIN_LOGS=") + logs;
    return program + helper + QStringList{job} + arguments;
}

QString registerProgram()
{
    return QStringLiteral(SPLIT_ROCK_REGISTER_PROGRAM);
}

bool registerRunning()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    return bus.isConnected() && bus.interface()
        && bus.interface()->isServiceRegistered(QStringLiteral("io.github.carlsonjm.splitrock.Register")).value();
}

QStringList registerCarries()
{
    const QString service = QStringLiteral("io.github.carlsonjm.splitrock.Register");
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected() || !bus.interface() || !bus.interface()->isServiceRegistered(service).value())
        return {};
    const QDBusMessage call = QDBusMessage::createMethodCall(service, QStringLiteral("/Register"),
                                                             QStringLiteral("io.github.carlsonjm.splitrock.Register1"),
                                                             QStringLiteral("Carries"));
    const QDBusReply<QStringList> reply = bus.call(call, QDBus::Block, 1500);
    return reply.isValid() ? reply.value() : QStringList();
}

QString registerRead(const QString &method, const QVariantList &arguments)
{
    const QString service = QStringLiteral("io.github.carlsonjm.splitrock.Register");
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected() || !bus.interface() || !bus.interface()->isServiceRegistered(service).value())
        return {};
    QDBusMessage call = QDBusMessage::createMethodCall(service, QStringLiteral("/Register"),
                                                       QStringLiteral("io.github.carlsonjm.splitrock.Register1"), method);
    call.setArguments(arguments);
    const QDBusReply<QString> reply = bus.call(call, QDBus::Block, 1500);
    return reply.isValid() ? reply.value() : QString();
}

QStringList registerJob(const QStringList &client, const QString &job, const QStringList &arguments, QString *why)
{
    if (client.isEmpty())
        return {};
    // In a test the client is a stand-in run as the test; the real one must
    // be the administrator's, as split-rock-admin must.
    if (client.size() == 1 && !adminTrusted(client.first(), why))
        return {};
    return client + QStringList{QStringLiteral("call"), job} + arguments;
}

} // namespace splitrock
