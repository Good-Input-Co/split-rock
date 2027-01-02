// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/Backups.h"

#include "core/Notice.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace splitrock::core {

BackupLimits backupLimits(int notice)
{
    return {noticeMark(notice, 14, 7, 3), noticeMark(notice, 30, 14, 7)};
}

QString backupNote()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/split-rock/backup/backup.json");
}

BackupLook readBackup(const QString &noteFile)
{
    BackupLook look;
    QFile file(noteFile);
    if (!file.open(QIODevice::ReadOnly))
        return look;
    const QJsonObject note = QJsonDocument::fromJson(file.readAll()).object();
    const auto time = [](const QJsonValue &at) { return QDateTime::fromString(at.toString(), Qt::ISODate); };
    look.last = time(note.value(QStringLiteral("last")).toObject().value(QStringLiteral("time")));
    look.made = time(note.value(QStringLiteral("made")));
    look.known = !note.value(QStringLiteral("id")).toString().isEmpty() && (look.last.isValid() || look.made.isValid());
    look.drive = note.value(QStringLiteral("label")).toString().simplified();
    look.failed = note.value(QStringLiteral("failed")).toString();
    look.damaged = !note.value(QStringLiteral("sound")).toBool(true) || look.failed == QLatin1String("damaged");
    return look;
}

BackupFact judge(const BackupLook &look, const QDateTime &now, const BackupLimits &limits)
{
    BackupFact fact;
    if (!look.known)
        return fact;
    fact.known = true;
    const bool first = !look.last.isValid();
    // By the calendar where the person is, as "yesterday" is meant. A clock
    // set back reads as today.
    fact.days = int(qMax<qint64>(0, (first ? look.made : look.last).toLocalTime().date().daysTo(now.toLocalTime().date())));
    fact.damaged = look.damaged;
    const QString drive = look.drive.isEmpty() ? QStringLiteral("the backup drive") : look.drive;

    // What only the person can put right is news the day it happens. A drive
    // pulled out, or a backup stopped by hand, puts itself right, and a reason
    // nobody knows gets a second day's try.
    const bool full = look.failed == QLatin1String("full");
    const bool readOnly = look.failed == QLatin1String("read-only");
    const bool shut = look.failed == QLatin1String("password");
    const bool locked = look.failed == QLatin1String("no-password");
    const bool missing = look.failed == QLatin1String("no-restic");
    // A disk inside the computer isn't opened without an administrator.
    const bool closed = look.failed == QLatin1String("closed") && fact.days >= 2;
    const bool broke = look.failed == QLatin1String("failed") && fact.days >= 2;
    const bool waits = full || readOnly || shut || locked || missing || broke || closed;
    fact.step = fact.days >= 2 * limits.island ? 3
              : fact.damaged || fact.days >= limits.island ? 2
              : waits || fact.days >= limits.ticker ? 1 : 0;
    fact.level = fact.step >= 2 ? Level::Island : fact.step == 1 ? Level::Ticker : Level::Quiet;

    const QString since = first ? QStringLiteral("The first one hasn't finished")
                        : fact.days == 1 ? QStringLiteral("1 day since the last one")
                                         : QStringLiteral("%1 days since the last one").arg(fact.days);
    if (fact.step == 0) {
        fact.line = first ? since
                  : fact.days == 0 ? QStringLiteral("Backed up today")
                  : fact.days == 1 ? QStringLiteral("Backed up yesterday")
                                   : QStringLiteral("Backed up %1 days ago").arg(fact.days);
        fact.detail = QStringLiteral("To %1").arg(drive);
        fact.words = first ? QStringLiteral("The first backup to %1 hasn't finished yet.").arg(drive)
                           : QStringLiteral("%1, to %2.").arg(fact.line, drive);
        return fact;
    }
    if (fact.damaged) {
        fact.line = QStringLiteral("Part of it is damaged");
        fact.detail = QStringLiteral("Your files on this computer are fine");
    } else if (full) {
        fact.line = QStringLiteral("The drive is full");
        fact.detail = QStringLiteral("The last backup didn't fit on %1").arg(drive);
    } else if (readOnly) {
        fact.line = QStringLiteral("The drive can't be written to");
        fact.detail = QStringLiteral("%1 can only be read").arg(drive.at(0).toUpper() + drive.mid(1));
    } else if (shut) {
        fact.line = QStringLiteral("It no longer opens");
        fact.detail = QStringLiteral("This computer's key doesn't fit the backup on %1").arg(drive);
    } else if (locked) {
        fact.line = QStringLiteral("Your password no longer opens it");
        fact.detail = QStringLiteral("Change it in Backup, and it does again");
    } else if (missing) {
        fact.line = QStringLiteral("It can't run");
        fact.detail = QStringLiteral("The part that makes backups, restic, isn't installed");
    } else if (closed) {
        fact.line = since;
        fact.detail = QStringLiteral("Open %1 in Files and it catches up by itself").arg(drive);
    } else {
        fact.line = since;
        fact.detail = broke ? QStringLiteral("The last try stopped partway")
                            : QStringLiteral("Plug in %1 and it catches up by itself").arg(drive);
    }
    fact.words = QStringLiteral("%1. %2.").arg(fact.line, fact.detail);
    return fact;
}

} // namespace splitrock::core
