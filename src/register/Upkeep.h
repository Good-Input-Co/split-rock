// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDateTime>
#include <QList>
#include <QMap>
#include <QString>

namespace splitrock::reg {

// The register's upkeep watch (docs/REGISTER.md § Upkeep): what it reads of
// the system, as plain parts that tests feed by hand. Protector looks once
// an hour, before anyone signs in as well as after, and says only what the
// person's own session can't see for itself or can't fix without the
// administrator.

struct FailedService {
    QString unit;
    QString description;
};

// The services `systemctl --failed --no-legend --plain --type=service` lists,
// each a unit name a job may take.
QList<FailedService> failedServices(const QString &systemctlOutput);

// The errors `btrfs device stats` counts, all kinds together, by device.
QMap<QString, qint64> driveErrors(const QString &statsOutput);

// Whether a package manager runs as the administrator (ROOT_OWNER, which
// tests change): pacman, its helpers or PackageKit, by the names under PROC.
bool packageManagerRunning(const QString &proc, uint rootOwner = 0);

// The newest of the hourly copies under SNAPSHOTS, or none.
QDateTime newestCopy(const QString &snapshots);

} // namespace splitrock::reg
