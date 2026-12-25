// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QFile>
#include <QStandardPaths>
#include <QStorageInfo>

namespace splitrock {

// Whether this computer takes restore points at all: snapper, set up for the
// system, on a btrfs drive. The same look split-rock-admin takes before a
// change, so one is promised only where one is taken.
inline bool computerTakesPoints()
{
    return !QStandardPaths::findExecutable(QStringLiteral("snapper")).isEmpty()
        && QFile::exists(QStringLiteral("/etc/snapper/configs/root")) && QStorageInfo::root().fileSystemType() == "btrfs";
}

} // namespace splitrock
