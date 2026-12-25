// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QObject>
#include <QStringList>

#include <functional>

namespace splitrock {

// How a second start of Split Rock hands its arguments to the one running and
// ends: a second Helper asked for opens in the same window. Internal to Split
// Rock.
class Entry : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.carlsonjm.SplitRock.Application")

public:
    static constexpr char Service[] = "io.github.carlsonjm.splitrock";
    static constexpr char Path[] = "/Application";
    static constexpr char Interface[] = "io.github.carlsonjm.SplitRock.Application";

    // What became of a start handed to the Split Rock running.
    enum class Handed {
        Taken, // It opened what was asked.
        NoOne, // None is running, or it ended before answering: open it here.
        Silent, // One is running and does not answer.
    };
    static Handed handOver(const QDBusConnection &bus, const QStringList &arguments, int timeout = 5000)
    {
        if (!bus.isConnected() || !bus.interface()->isServiceRegistered(QLatin1String(Service)))
            return Handed::NoOne;
        QDBusMessage request = QDBusMessage::createMethodCall(QLatin1String(Service), QLatin1String(Path),
                                                              QLatin1String(Interface), QStringLiteral("CommandLine"));
        request.setArguments({arguments});
        if (bus.call(request, QDBus::Block, timeout).type() == QDBusMessage::ReplyMessage)
            return Handed::Taken;
        return bus.interface()->isServiceRegistered(QLatin1String(Service)) ? Handed::Silent : Handed::NoOne;
    }

    // Makes this the Split Rock that later starts hand their arguments to.
    // False when another already is.
    static bool claim(const QDBusConnection &bus)
    {
        const auto claimed = bus.interface()->registerService(QLatin1String(Service),
                                                              QDBusConnectionInterface::DontQueueService,
                                                              QDBusConnectionInterface::DontAllowReplacement);
        return !claimed.isValid() || claimed.value() != QDBusConnectionInterface::ServiceNotRegistered;
    }

    // Called before ending: a start from here on opens for itself, and one
    // already handed over is handled before this returns, so the caller looks
    // once more at whether it still has something open.
    static void letGo(const QDBusConnection &bus)
    {
        if (!bus.isConnected())
            return;
        bus.interface()->unregisterService(QLatin1String(Service));
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    }

    using Handle = std::function<void(const QStringList &arguments)>;
    explicit Entry(Handle handle, QObject *parent = nullptr)
        : QObject(parent)
        , m_handle(std::move(handle))
    {
    }

public Q_SLOTS:
    Q_SCRIPTABLE void CommandLine(const QStringList &arguments) { m_handle(arguments); }

private:
    Handle m_handle;
};

} // namespace splitrock
