// SPDX-License-Identifier: GPL-2.0-or-later
#include "register/Upkeep.h"

#include <QDir>
#include <algorithm>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTimeZone>
#include <QXmlStreamReader>

namespace splitrock::reg {

QList<FailedService> failedServices(const QString &systemctlOutput)
{
    static const QRegularExpression unit(QStringLiteral(R"x(^[A-Za-z0-9:_.@\\][A-Za-z0-9:_.@\\-]{0,200}\.service$)x"));
    QList<FailedService> found;
    for (const QString &raw : systemctlOutput.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        // UNIT LOAD ACTIVE SUB DESCRIPTION, with a leading mark on some
        // systemd versions.
        QStringList words = raw.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (!words.isEmpty() && (words.first() == QStringLiteral("\u25CF") || words.first() == QLatin1String("*")))
            words.removeFirst();
        if (words.size() < 4 || !unit.match(words.first()).hasMatch() || words.at(2) != QLatin1String("failed"))
            continue;
        if (std::any_of(found.cbegin(), found.cend(), [&words](const FailedService &one) { return one.unit == words.first(); }))
            continue;
        // A change the register ran is its own unit, and is never offered
        // to be run again as a service.
        if (words.first().startsWith(QLatin1String("split-rock-job-")))
            continue;
        QString description = words.mid(4).join(QLatin1Char(' ')).left(120);
        if (description.isEmpty())
            description = words.first();
        found.append({words.first(), description});
    }
    return found;
}

QMap<QString, qint64> driveErrors(const QString &statsOutput)
{
    // [/dev/nvme0n1p2].write_io_errs    0
    static const QRegularExpression line(QStringLiteral("^\\[(/dev/[A-Za-z0-9_./:-]{1,200})\\]\\.([a-z_]+)\\s+(\\d{1,18})$"));
    QMap<QString, qint64> errors;
    for (const QString &raw : statsOutput.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QRegularExpressionMatch match = line.match(raw.trimmed());
        if (!match.hasMatch() || !match.captured(2).endsWith(QLatin1String("_errs")))
            continue;
        errors[match.captured(1)] += match.captured(3).toLongLong();
    }
    return errors;
}

bool packageManagerRunning(const QString &proc, uint rootOwner)
{
    static const QStringList names{QStringLiteral("pacman"), QStringLiteral("paru"), QStringLiteral("yay"),
                                   QStringLiteral("pamac"), QStringLiteral("pamac-daemon"), QStringLiteral("packagekitd")};
    const QDir dir(proc);
    for (const QString &entry : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (entry.isEmpty() || !entry.at(0).isDigit())
            continue;
        // Only the administrator's: any program can call itself pacman.
        if (QFileInfo(dir.filePath(entry)).ownerId() != rootOwner)
            continue;
        QFile comm(dir.filePath(entry + QStringLiteral("/comm")));
        if (comm.open(QIODevice::ReadOnly) && names.contains(QString::fromUtf8(comm.read(64)).trimmed()))
            return true;
    }
    return false;
}

QDateTime newestCopy(const QString &snapshots)
{
    QDateTime newest;
    const QDir dir(snapshots);
    for (const QString &entry : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool number = false;
        if (entry.toInt(&number) <= 0 || !number)
            continue;
        QFile info(dir.filePath(entry + QStringLiteral("/info.xml")));
        if (!info.open(QIODevice::ReadOnly) || info.size() > 64 * 1024)
            continue;
        QXmlStreamReader xml(&info);
        while (xml.readNextStartElement()) {
            if (xml.name() == QLatin1String("snapshot"))
                continue;
            if (xml.name() != QLatin1String("date")) {
                xml.skipCurrentElement();
                continue;
            }
            // snapper writes it in UTC.
            QDateTime time = QDateTime::fromString(xml.readElementText().trimmed(), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
            time.setTimeZone(QTimeZone::utc());
            if (time.isValid() && (!newest.isValid() || time > newest))
                newest = time;
            break;
        }
    }
    return newest;
}

} // namespace splitrock::reg
