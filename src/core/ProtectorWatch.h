// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QVariantMap>

#include <functional>

class QDBusServiceWatcher;

namespace splitrock::core {

// Listens to the register on the system bus for Protector's alerts meant for
// this person (docs/REGISTER.md § Protector), and hands each to Core: the
// open ones when Core starts or the register comes back, and each new one as
// it is raised. Without the register it does nothing.
class ProtectorWatch : public QObject
{
    Q_OBJECT

public:
    ProtectorWatch(QDBusConnection bus, std::function<void(const QVariantMap &)> alert, QObject *parent = nullptr);
    void start();

private Q_SLOTS:
    void onAlert(const QString &json);

private:
    void hello();

    QDBusConnection m_bus;
    std::function<void(const QVariantMap &)> m_alert;
    QDBusServiceWatcher *m_watcher = nullptr;
};

} // namespace splitrock::core
