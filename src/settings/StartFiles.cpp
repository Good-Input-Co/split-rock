// SPDX-License-Identifier: GPL-2.0-or-later
#include "settings/StartFiles.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSysInfo>

namespace splitrock {

namespace {

// Less than this left on the start-up drive counts as full.
constexpr qint64 spare = 1024 * 1024;

QStringList &folders()
{
    static QStringList list{QStringLiteral("/boot"), QStringLiteral("/efi")};
    return list;
}

QString note()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/split-rock/start-files-missing");
}

// An image the computer starts from, newer than SINCE, in FOLDER or a few below it.
bool madeSince(const QString &folder, const QDateTime &since, int deeper = 3)
{
    const QFileInfoList inside = QDir(folder).entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo &item : inside) {
        if (item.isDir()) {
            if (deeper > 0 && madeSince(item.filePath(), since, deeper - 1))
                return true;
            continue;
        }
        const QString name = item.fileName();
        // EFI/Linux holds whole systems in one file. An .efi anywhere else is a
        // boot loader's or a firmware update's, and says nothing of them.
        const bool image = name.startsWith(QLatin1String("initramfs")) || name.startsWith(QLatin1String("initrd"))
            || name.startsWith(QLatin1String("booster"))
            || (name.endsWith(QLatin1String(".efi"), Qt::CaseInsensitive) && item.dir().dirName().compare(QLatin1String("Linux"), Qt::CaseInsensitive) == 0);
        if (image && item.size() > 0 && item.lastModified() > since)
            return true;
    }
    return false;
}

} // namespace

void noteStartFilesMissing()
{
    QDir().mkpath(QFileInfo(note()).path());
    QSaveFile file(note());
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QSysInfo::bootUniqueId());
        file.commit();
    }
}

void forgetStartFilesMissing()
{
    QFile::remove(note());
}

bool startFilesMissing()
{
    QFile file(note());
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QDateTime since = QFileInfo(file).lastModified();
    bool over = file.readAll() != QSysInfo::bootUniqueId();
    bool cutShort = false;
    for (const QString &folder : std::as_const(folders())) {
        if (over || !madeSince(folder, since))
            continue;
        // On a drive that is full, a new image was cut short.
        if (QStorageInfo(folder).bytesAvailable() < spare)
            cutShort = true;
        else
            over = true;
    }
    if (over)
        forgetStartFilesMissing();
    else if (cutShort)
        noteStartFilesMissing(); // Room made later doesn't make that one whole: only a newer one counts.
    return !over;
}

QString startFilesWords(bool wayBack)
{
    // mkinitcpio makes them on Arch. Some systems have another program for it.
    const QString make = QFileInfo(QStringLiteral("/usr/bin/mkinitcpio")).isExecutable()
        ? QStringLiteral("run \"sudo mkinitcpio -P\"") : QStringLiteral("install the kernel again");
    return QStringLiteral("The updates are in, but the files this computer starts from couldn't be made. Don't restart yet. "
                          "Make room on the start-up drive (/boot), then %1. Restart once that ends without an error.").arg(make)
        + (wayBack ? QStringLiteral(" Or go back to the restore point from before the update.") : QString());
}

void setStartFolders(const QStringList &list)
{
    folders() = list;
}

} // namespace splitrock
