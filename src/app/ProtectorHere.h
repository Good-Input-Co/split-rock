// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusReply>
#include <QFileInfo>

namespace splitrock {

// Whether Protector is set up on this computer: its register starts with it or
// is running. Shuffle installs the register without switching it on; inputOS
// switches it on. Search and the menu of every Helper both go by this.
inline bool protectorSetUp()
{
    for (const QString &wants : {QStringLiteral("/etc/systemd/system"), QStringLiteral("/usr/lib/systemd/system")}) {
        if (QFileInfo::exists(wants + QStringLiteral("/multi-user.target.wants/split-rock-register.service")))
            return true;
    }
    QDBusConnectionInterface *system = QDBusConnection::systemBus().interface();
    return system && system->isServiceRegistered(QStringLiteral("io.github.carlsonjm.splitrock.Register")).value();
}

} // namespace splitrock
