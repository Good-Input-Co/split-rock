// SPDX-License-Identifier: GPL-2.0-or-later
#include "register/Quarantine.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace splitrock::reg {

namespace {

// Opens the folder holding `path`, one part at a time with no link followed,
// and gives the last part's name.
int openParent(const QString &path, QString *name, QString *why)
{
    if (!path.startsWith(QLatin1Char('/'))) {
        if (why)
            *why = QStringLiteral("not a full path");
        return -1;
    }
    const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.isEmpty() || parts.contains(QStringLiteral("..")) || parts.contains(QStringLiteral("."))) {
        if (why)
            *why = QStringLiteral("not a plain path");
        return -1;
    }
    int dir = ::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    for (int i = 0; dir >= 0 && i < parts.size() - 1; ++i) {
        const int next = ::openat(dir, parts.at(i).toLocal8Bit().constData(),
                                  O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        ::close(dir);
        dir = next;
    }
    if (dir < 0) {
        if (why)
            *why = QStringLiteral("a folder on the way is missing or is a link");
        return -1;
    }
    *name = parts.last();
    return dir;
}

bool copyAll(int from, int to)
{
    char buffer[65536];
    for (;;) {
        const ssize_t got = ::read(from, buffer, sizeof buffer);
        if (got == 0)
            return true;
        if (got < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        for (ssize_t done = 0; done < got;) {
            const ssize_t put = ::write(to, buffer + done, size_t(got - done));
            if (put < 0) {
                if (errno == EINTR)
                    continue;
                return false;
            }
            done += put;
        }
    }
}

} // namespace

QJsonObject Quarantine::Item::toJson() const
{
    return QJsonObject{{QStringLiteral("id"), id},
                       {QStringLiteral("kind"), kind},
                       {QStringLiteral("original"), original},
                       {QStringLiteral("person"), int(person)},
                       {QStringLiteral("uid"), int(uid)},
                       {QStringLiteral("gid"), int(gid)},
                       {QStringLiteral("mode"), int(mode)},
                       {QStringLiteral("sha256"), sha256},
                       {QStringLiteral("signature"), signature},
                       {QStringLiteral("link"), link},
                       {QStringLiteral("when"), when.toUTC().toString(Qt::ISODate)}};
}

Quarantine::Item Quarantine::Item::fromJson(const QJsonObject &object)
{
    Item item;
    item.id = object.value(QStringLiteral("id")).toString();
    item.kind = object.value(QStringLiteral("kind")).toString();
    item.original = object.value(QStringLiteral("original")).toString();
    item.person = uint(object.value(QStringLiteral("person")).toInt());
    item.uid = uint(object.value(QStringLiteral("uid")).toInt());
    item.gid = uint(object.value(QStringLiteral("gid")).toInt());
    item.mode = uint(object.value(QStringLiteral("mode")).toInt(0600));
    item.sha256 = object.value(QStringLiteral("sha256")).toString();
    item.signature = object.value(QStringLiteral("signature")).toString();
    item.link = object.value(QStringLiteral("link")).toString();
    item.when = QDateTime::fromString(object.value(QStringLiteral("when")).toString(), Qt::ISODate);
    return item;
}

Quarantine::Quarantine(const QString &folder)
    : m_folder(folder)
{
}

int Quarantine::openPlain(const QString &path, QString *why)
{
    QString name;
    const int dir = openParent(path, &name, why);
    if (dir < 0)
        return -1;
    const int fd = ::openat(dir, name.toLocal8Bit().constData(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    ::close(dir);
    if (fd < 0) {
        if (why)
            *why = QStringLiteral("it can't be opened, or is a link");
        return -1;
    }
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        ::close(fd);
        if (why)
            *why = QStringLiteral("it isn't an ordinary file");
        return -1;
    }
    return fd;
}

bool Quarantine::take(const QString &id, const QString &kind, const QString &path, uint person, const QString &signature,
                      Item *item, QString *why, std::optional<Same> same)
{
    const auto fail = [why](const QString &reason) {
        if (why)
            *why = reason;
        return false;
    };
    if (id.isEmpty() || id.contains(QLatin1Char('/')) || id.startsWith(QLatin1Char('.')))
        return fail(QStringLiteral("no id"));
    // Bounded, so no one can fill the register's folder by making
    // thousands of files for it to set aside.
    if (QDir(m_folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() >= MaxItems)
        return fail(QStringLiteral("too many things are set aside already; delete some in Protector"));
    QString name;
    const int dir = openParent(path, &name, why);
    if (dir < 0)
        return false;
    const QByteArray local = name.toLocal8Bit();
    struct stat lst {};
    if (kind == QLatin1String("startup") && ::fstatat(dir, local.constData(), &lst, AT_SYMLINK_NOFOLLOW) == 0
        && S_ISLNK(lst.st_mode)) {
        char target[4096];
        const ssize_t length = ::readlinkat(dir, local.constData(), target, sizeof target - 1);
        if (length <= 0) {
            ::close(dir);
            return fail(QStringLiteral("the link can't be read"));
        }
        const QString here = m_folder + QLatin1Char('/') + id;
        if (!QDir().mkpath(here)) {
            ::close(dir);
            return fail(QStringLiteral("the set-aside folder can't be made"));
        }
        QFile::setPermissions(m_folder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        QFile::setPermissions(here, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        Item made;
        made.id = id;
        made.kind = kind;
        made.original = path;
        made.person = person;
        made.uid = lst.st_uid;
        made.gid = lst.st_gid;
        made.mode = 0777;
        made.link = QString::fromLocal8Bit(target, int(length));
        made.signature = signature;
        made.when = QDateTime::currentDateTimeUtc();
        QFile meta(here + QStringLiteral("/item.json"));
        if (!meta.open(QIODevice::WriteOnly) || meta.write(QJsonDocument(made.toJson()).toJson()) <= 0) {
            ::close(dir);
            QDir(here).removeRecursively();
            return fail(QStringLiteral("its note couldn't be written"));
        }
        meta.close();
        struct stat now {};
        const bool same = ::fstatat(dir, local.constData(), &now, AT_SYMLINK_NOFOLLOW) == 0 && now.st_dev == lst.st_dev
            && now.st_ino == lst.st_ino;
        const bool removed = same && ::unlinkat(dir, local.constData(), 0) == 0;
        ::close(dir);
        if (!removed) {
            QDir(here).removeRecursively();
            return fail(QStringLiteral("it changed while it was being set aside, so it was left where it was"));
        }
        if (item)
            *item = made;
        return true;
    }
    const int from = ::openat(dir, local.constData(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (from < 0) {
        ::close(dir);
        return fail(QStringLiteral("it can't be opened, or is a link"));
    }
    struct stat st {};
    if (::fstat(from, &st) != 0 || !S_ISREG(st.st_mode)) {
        ::close(from);
        ::close(dir);
        return fail(QStringLiteral("it isn't an ordinary file"));
    }
    if (same && (quint64(st.st_dev) != same->device || quint64(st.st_ino) != same->inode)) {
        ::close(from);
        ::close(dir);
        return fail(QStringLiteral("it isn't the file that was checked"));
    }

    const QString here = m_folder + QLatin1Char('/') + id;
    if (!QDir().mkpath(here)) {
        ::close(from);
        ::close(dir);
        return fail(QStringLiteral("the set-aside folder can't be made"));
    }
    QFile::setPermissions(m_folder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QFile::setPermissions(here, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    // Kept with no permission for anyone, so nothing can run or read it
    // until it is put back.
    const QByteArray kept = (here + QStringLiteral("/file")).toLocal8Bit();
    const int to = ::open(kept.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0000);
    if (to < 0 || !copyAll(from, to) || ::fsync(to) != 0) {
        if (to >= 0)
            ::close(to);
        ::unlink(kept.constData());
        ::close(from);
        ::close(dir);
        return fail(QStringLiteral("it couldn't be copied aside"));
    }
    ::close(to);

    QFile copy(QString::fromLocal8Bit(kept));
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (::chmod(kept.constData(), 0400) == 0 && copy.open(QIODevice::ReadOnly))
        hash.addData(&copy);
    copy.close();
    ::chmod(kept.constData(), 0000);

    Item made;
    made.id = id;
    made.kind = kind;
    made.original = path;
    made.person = person;
    made.uid = st.st_uid;
    made.gid = st.st_gid;
    made.mode = st.st_mode & 07777;
    made.sha256 = QString::fromLatin1(hash.result().toHex());
    made.signature = signature;
    made.when = QDateTime::currentDateTimeUtc();
    QFile meta(here + QStringLiteral("/item.json"));
    if (!meta.open(QIODevice::WriteOnly) || meta.write(QJsonDocument(made.toJson()).toJson()) <= 0) {
        ::close(from);
        ::close(dir);
        QDir(here).removeRecursively();
        return fail(QStringLiteral("its note couldn't be written"));
    }
    meta.close();

    // Removed only while the name still names the file that was copied.
    struct stat now {};
    const bool still = ::fstatat(dir, local.constData(), &now, AT_SYMLINK_NOFOLLOW) == 0 && now.st_dev == st.st_dev
        && now.st_ino == st.st_ino;
    const bool removed = still && ::unlinkat(dir, local.constData(), 0) == 0;
    ::close(from);
    ::close(dir);
    if (!removed) {
        QDir(here).removeRecursively();
        return fail(QStringLiteral("it changed while it was being set aside, so it was left where it was"));
    }
    if (item)
        *item = made;
    return true;
}

QList<Quarantine::Item> Quarantine::items() const
{
    QList<Item> found;
    const QDir folder(m_folder);
    for (const QString &id : folder.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        QFile meta(folder.filePath(id + QStringLiteral("/item.json")));
        if (!meta.open(QIODevice::ReadOnly))
            continue;
        Item item = Item::fromJson(QJsonDocument::fromJson(meta.readAll()).object());
        if (item.id == id)
            found.append(item);
    }
    return found;
}

bool Quarantine::has(const QString &id) const
{
    return !id.isEmpty() && !id.contains(QLatin1Char('/')) && !id.startsWith(QLatin1Char('.')) && QFileInfo::exists(m_folder + QLatin1Char('/') + id + QStringLiteral("/item.json"));
}

bool Quarantine::restore(const QString &id, QString *where, QString *why, qint64 *size)
{
    const auto fail = [why](const QString &reason) {
        if (why)
            *why = reason;
        return false;
    };
    if (!has(id))
        return fail(QStringLiteral("there is no such item"));
    const QString here = m_folder + QLatin1Char('/') + id;
    QFile meta(here + QStringLiteral("/item.json"));
    if (!meta.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("its note can't be read"));
    const Item item = Item::fromJson(QJsonDocument::fromJson(meta.readAll()).object());
    meta.close();

    QString name;
    const int dir = openParent(item.original, &name, why);
    if (dir < 0)
        return false;
    struct stat folder {};
    // Only into a folder its owner owns, as it was taken from.
    if (::fstat(dir, &folder) != 0 || (folder.st_uid != item.person && folder.st_uid != item.uid && folder.st_uid != 0)) {
        ::close(dir);
        return fail(QStringLiteral("the folder it came from now belongs to someone else"));
    }
    if (!item.link.isEmpty()) {
        // A link goes back as the same link, under its own name: a unit's
        // name is what systemd knows it by.
        const QByteArray local = name.toLocal8Bit();
        const bool made = ::symlinkat(item.link.toLocal8Bit().constData(), dir, local.constData()) == 0;
        if (made)
            ::fchownat(dir, local.constData(), item.uid, item.gid, AT_SYMLINK_NOFOLLOW);
        ::close(dir);
        if (!made)
            return fail(errno == EEXIST ? QStringLiteral("something else now has its name") : QStringLiteral("it can't be linked back"));
        QDir(here).removeRecursively();
        if (where)
            *where = item.original;
        return true;
    }
    const QByteArray kept = (here + QStringLiteral("/file")).toLocal8Bit();
    ::chmod(kept.constData(), 0400);
    const int from = ::open(kept.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (from < 0) {
        ::chmod(kept.constData(), 0000);
        ::close(dir);
        return fail(QStringLiteral("the kept copy can't be read"));
    }
    if (size) {
        struct stat copy {};
        *size = ::fstat(from, &copy) == 0 ? qint64(copy.st_size) : -1;
    }
    QString target = name;
    int to = -1;
    for (int n = 1; n < 100 && to < 0; ++n) {
        to = ::openat(dir, target.toLocal8Bit().constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (to < 0 && errno == EEXIST) {
            const QFileInfo parts(name);
            const QString suffix = parts.completeSuffix();
            target = parts.baseName() + QStringLiteral(" (put back %1)").arg(n) + (suffix.isEmpty() ? QString() : QLatin1Char('.') + suffix);
            continue;
        }
        if (to < 0)
            break;
    }
    if (to < 0) {
        ::close(from);
        ::chmod(kept.constData(), 0000);
        ::close(dir);
        return fail(QStringLiteral("it can't be written back"));
    }
    const bool copied = copyAll(from, to) && ::fchown(to, item.uid, item.gid) == 0 && ::fchmod(to, item.mode) == 0;
    ::close(to);
    ::close(from);
    if (!copied) {
        ::unlinkat(dir, target.toLocal8Bit().constData(), 0);
        ::chmod(kept.constData(), 0000);
        ::close(dir);
        return fail(QStringLiteral("it couldn't be written back whole"));
    }
    ::close(dir);
    QDir(here).removeRecursively();
    if (where)
        *where = QFileInfo(item.original).path() + QLatin1Char('/') + target;
    return true;
}

bool Quarantine::remove(const QString &id, QString *why)
{
    if (!has(id)) {
        if (why)
            *why = QStringLiteral("there is no such item");
        return false;
    }
    return QDir(m_folder + QLatin1Char('/') + id).removeRecursively();
}

} // namespace splitrock::reg
