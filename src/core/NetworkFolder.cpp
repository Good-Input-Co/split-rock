// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/NetworkFolder.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>

#include <unistd.h>

#include <array>

namespace splitrock::core {

namespace {

// What is mounted at each folder; of two at one folder, the later covers the other.
QHash<QString, QString> kinds(const QByteArray &mounts)
{
    QHash<QString, QString> found;
    for (const QByteArray &line : mounts.split('\n')) {
        const qsizetype middle = line.indexOf(" - ");
        const QByteArrayList before = line.left(middle).split(' ');
        if (middle < 0 || before.size() < 5)
            continue;
        // A space, a tab, a new line and a backslash are written as \040.
        QByteArray where;
        const QByteArray &written = before.at(4);
        for (qsizetype i = 0; i < written.size(); ++i) {
            bool octal = false;
            const int letter = written.at(i) == '\\' ? written.mid(i + 1, 3).toInt(&octal, 8) : 0;
            where += octal ? char(letter) : written.at(i);
            i += octal ? 3 : 0;
        }
        found.insert(QFile::decodeName(where), QString::fromLatin1(line.mid(middle + 3).split(' ').value(0)));
    }
    return found;
}

bool overNetwork(const QString &kind)
{
    static const QSet<QString> away{QStringLiteral("nfs"), QStringLiteral("nfs4"), QStringLiteral("cifs"), QStringLiteral("smb3"), QStringLiteral("smbfs"),
                                    QStringLiteral("afs"), QStringLiteral("9p"), QStringLiteral("ceph"), QStringLiteral("davfs"), QStringLiteral("lustre"),
                                    QStringLiteral("coda"), QStringLiteral("ncpfs"),
                                    // Opens what it stands for when touched, which is mostly a share.
                                    QStringLiteral("autofs")};
    // Programs that show one folder as another on the same computer. Any
    // other program's may be a share, as sshfs and rclone are.
    static const QSet<QString> here{QStringLiteral("fuse.gocryptfs"), QStringLiteral("fuse.encfs"), QStringLiteral("fuse.cryfs"),
                                    QStringLiteral("fuse.securefs"), QStringLiteral("fuse.bindfs"), QStringLiteral("fuse.mergerfs"),
                                    QStringLiteral("fuse.ntfs-3g"), QStringLiteral("fuse.exfat")};
    return away.contains(kind) || (kind.startsWith(QLatin1String("fuse.")) && !here.contains(kind));
}

} // namespace

bool onNetwork(const QString &folder, const QByteArray &mounts)
{
    const QHash<QString, QString> all = kinds(mounts);
    // One step at a time: each folder on the way is looked up in the list
    // before anything asks the drive about it, and a link is followed by hand.
    QStringList steps = QDir::cleanPath(QDir(folder).absolutePath()).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QString at;
    for (int links = 0; !steps.isEmpty();) {
        const QString step = steps.takeFirst();
        if (step == QLatin1String("..")) {
            at = at.section(QLatin1Char('/'), 0, -2);
            continue;
        }
        if (step == QLatin1String("."))
            continue;
        const QString next = at + QLatin1Char('/') + step;
        if (const auto kind = all.constFind(next); kind != all.cend()) {
            if (overNetwork(*kind))
                return true;
            at = next;
            continue;
        }
        std::array<char, 4096> target;
        const ssize_t length = ::readlink(QFile::encodeName(next).constData(), target.data(), target.size());
        if (length <= 0) {
            at = next;
            continue;
        }
        if (++links > 40)
            return false;
        const QString leads = QFile::decodeName(QByteArray(target.data(), length));
        if (leads.startsWith(QLatin1Char('/')))
            at.clear();
        steps = leads.split(QLatin1Char('/'), Qt::SkipEmptyParts) + steps;
    }
    return false;
}

bool onNetwork(const QString &folder)
{
    QFile mounts(QStringLiteral("/proc/self/mountinfo"));
    return mounts.open(QIODevice::ReadOnly) && onNetwork(folder, mounts.readAll());
}

} // namespace splitrock::core
