// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/Storage.h"

#include <QDateTime>
#include <QString>

namespace splitrock::core {

// Backup, Core's twelfth topic (docs/CORE.md § Backup): how long it is since
// the last backup to the other drive, and whether something about it needs the
// person. Read from the note split-rock-backup keeps (docs/BACKUP.md); the
// Health check's row reads it the same way. Nothing here starts a backup.

struct BackupLook {
    // A backup is set up on this computer.
    bool known = false;
    // The drive's name, such as "Samsung T7"; empty when it has none.
    QString drive;
    // The last one that finished; invalid before the first has.
    QDateTime last;
    // When it was set up.
    QDateTime made;
    // Why the last try ended early, by split-rock-backup's own short names;
    // empty when it didn't.
    QString failed;
    // Checking it found files that can't be read any more.
    bool damaged = false;
};

struct BackupFact {
    bool known = false;
    // Days since the last one, or since it was set up before the first.
    int days = 0;
    // How bad: 0 fine, 1 overdue or waiting for the person, 2 long overdue or
    // damaged, 3 twice that long. Each is news once.
    int step = 0;
    bool damaged = false;
    Level level = Level::Quiet;
    // "9 days since the last one"
    QString line;
    // "Plug in Samsung T7 and it catches up by itself"
    QString detail;
    // Both in a sentence or two, for the Health check.
    QString words;
};

// How many days without a backup before the ticker and the island. The daily
// backup waits for its drive, and one that lives in a drawer is no fault, so a
// week passes first.
struct BackupLimits {
    int ticker = 7;
    int island = 14;
};

// The marks for the person's Notice setting (core/Notice.h).
BackupLimits backupLimits(int notice);

BackupLook readBackup(const QString &noteFile);
// Where split-rock-backup keeps its note.
QString backupNote();

BackupFact judge(const BackupLook &look, const QDateTime &now, const BackupLimits &limits = {});

} // namespace splitrock::core
