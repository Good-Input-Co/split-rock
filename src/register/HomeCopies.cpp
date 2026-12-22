// SPDX-License-Identifier: GPL-2.0-or-later
#include "register/HomeCopies.h"

#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QLocale>
#include <QTimeZone>
#include <QXmlStreamReader>

#include <algorithm>
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <grp.h>
#include <sys/stat.h>
#include <unistd.h>

namespace splitrock::reg {

namespace {

constexpr int MostEntries = 2000;
// Names looked at in one folder, shown or not: a folder of millions of links
// is never read whole on the register's loop.
constexpr int MostExamined = 20000;

// Closes a descriptor when it goes out of reach.
struct Fd {
    int fd = -1;
    explicit Fd(int f = -1)
        : fd(f)
    {
    }
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
    Fd(Fd &&other) noexcept
        : fd(other.fd)
    {
        other.fd = -1;
    }
    Fd &operator=(Fd &&other) noexcept
    {
        if (this != &other) {
            reset();
            fd = other.fd;
            other.fd = -1;
        }
        return *this;
    }
    ~Fd() { reset(); }
    void reset()
    {
        if (fd >= 0)
            ::close(fd);
        fd = -1;
    }
    bool ok() const { return fd >= 0; }
};

QStringList partsOf(const QString &path)
{
    return path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
}

// Opens each folder in turn below START, following no link; every one from
// the home down must belong to the person.
Fd openFolders(int start, const QStringList &parts, uint uid, int ownedFrom, QString *why)
{
    Fd here(::dup(start));
    for (int i = 0; i < parts.size(); ++i) {
        const QByteArray name = QFile::encodeName(parts.at(i));
        Fd next(::openat(here.fd, name.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
        if (!next.ok()) {
            if (why)
                *why = errno == ENOENT ? QStringLiteral("That folder isn't in this copy.")
                                       : QStringLiteral("That folder can't be opened.");
            return Fd();
        }
        struct stat st {};
        if (::fstat(next.fd, &st) != 0 || (i >= ownedFrom && st.st_uid != uid)) {
            if (why)
                *why = QStringLiteral("That folder isn't yours.");
            return Fd();
        }
        here = std::move(next);
    }
    return here;
}

QString copyRoot(const QString &snapshots, int number)
{
    return QStringLiteral("%1/%2/snapshot").arg(snapshots).arg(number);
}

QDateTime readTime(const QString &info)
{
    QFile file(info);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 64 * 1024)
        return {};
    QXmlStreamReader xml(&file);
    while (xml.readNextStartElement()) {
        if (xml.name() == QLatin1String("snapshot"))
            continue;
        if (xml.name() == QLatin1String("date")) {
            // snapper writes it in UTC: 2026-12-22 10:00:01.
            QDateTime time = QDateTime::fromString(xml.readElementText().trimmed(), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
            time.setTimeZone(QTimeZone::utc());
            return time;
        }
        xml.skipCurrentElement();
    }
    return {};
}

} // namespace

bool isHomePath(const QString &path)
{
    if (path.size() > 4096 || path.startsWith(QLatin1Char('/')) || path.contains(QChar(0)))
        return false;
    if (path.isEmpty())
        return true;
    for (const QString &part : path.split(QLatin1Char('/'))) {
        if (part.isEmpty() || part == QLatin1String(".") || part == QLatin1String(".."))
            return false;
    }
    return true;
}

QList<HomeCopy> homeCopies(const QString &snapshots, const QString &home)
{
    QList<HomeCopy> copies;
    if (!isHomePath(home) || home.isEmpty())
        return copies;
    const QDir dir(snapshots);
    for (const QString &entry : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool number = false;
        const int n = entry.toInt(&number);
        if (!number || n <= 0 || entry != QString::number(n))
            continue;
        if (!QFileInfo(copyRoot(snapshots, n) + QLatin1Char('/') + home).isDir())
            continue;
        const QDateTime time = readTime(dir.filePath(entry + QStringLiteral("/info.xml")));
        if (!time.isValid())
            continue;
        copies.append({n, time});
    }
    std::sort(copies.begin(), copies.end(), [](const HomeCopy &a, const HomeCopy &b) {
        return a.time != b.time ? a.time > b.time : a.number > b.number;
    });
    return copies;
}

QJsonArray lookInCopy(const QString &snapshots, int number, const QString &home, const QString &folder, uint uid,
                      QString *why)
{
    QJsonArray entries;
    if (number <= 0 || home.isEmpty() || !isHomePath(home) || !isHomePath(folder)) {
        if (why)
            *why = QStringLiteral("That isn't a folder in your home.");
        return entries;
    }
    Fd root(::open(QFile::encodeName(copyRoot(snapshots, number)).constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    if (!root.ok()) {
        if (why)
            *why = QStringLiteral("That copy is gone.");
        return entries;
    }
    const QStringList homeParts = partsOf(home);
    Fd here = openFolders(root.fd, homeParts + partsOf(folder), uid, int(homeParts.size()) - 1, why);
    if (!here.ok())
        return entries;
    DIR *list = ::fdopendir(::dup(here.fd));
    if (!list) {
        if (why)
            *why = QStringLiteral("That folder can't be read.");
        return entries;
    }
    QList<QJsonObject> found;
    int examined = 0;
    while (dirent *entry = ::readdir(list)) {
        if (++examined > MostExamined)
            break;
        const QByteArray raw(entry->d_name);
        if (raw == "." || raw == "..")
            continue;
        struct stat st {};
        if (::fstatat(here.fd, entry->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0 || st.st_uid != uid)
            continue;
        const bool isFolder = S_ISDIR(st.st_mode);
        if (!isFolder && !S_ISREG(st.st_mode))
            continue;
        found.append(QJsonObject{{QStringLiteral("name"), QFile::decodeName(raw)},
                                 {QStringLiteral("folder"), isFolder},
                                 {QStringLiteral("size"), isFolder ? 0 : double(st.st_size)},
                                 {QStringLiteral("time"), QDateTime::fromSecsSinceEpoch(st.st_mtime, QTimeZone::utc())
                                                              .toString(Qt::ISODate)}});
        if (found.size() >= MostEntries)
            break;
    }
    ::closedir(list);
    std::sort(found.begin(), found.end(), [](const QJsonObject &a, const QJsonObject &b) {
        const bool fa = a.value(QStringLiteral("folder")).toBool(), fb = b.value(QStringLiteral("folder")).toBool();
        if (fa != fb)
            return fa;
        return QString::compare(a.value(QStringLiteral("name")).toString(), b.value(QStringLiteral("name")).toString(),
                                Qt::CaseInsensitive)
            < 0;
    });
    for (const QJsonObject &one : std::as_const(found))
        entries.append(one);
    return entries;
}

int bringBack(const QString &snapshots, int number, const QString &home, const QString &homePath, const QString &file,
              uint uid, uint gid, QString *wrote, QString *why)
{
    const auto refuse = [why](const QString &text) {
        if (why)
            *why = text;
        return 2;
    };
    if (number <= 0 || home.isEmpty() || !isHomePath(home) || file.isEmpty() || !isHomePath(file)
        || !homePath.startsWith(QLatin1Char('/')))
        return refuse(QStringLiteral("That isn't a file in your home."));
    const QStringList parts = partsOf(file);
    const QStringList folders = parts.mid(0, parts.size() - 1);
    const QString name = parts.last();

    // Read as the administrator: the copy, the file, and that both are the
    // person's.
    Fd root(::open(QFile::encodeName(copyRoot(snapshots, number)).constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    if (!root.ok())
        return refuse(QStringLiteral("That copy is gone."));
    const QStringList homeParts = partsOf(home);
    QString whyNot;
    Fd from = openFolders(root.fd, homeParts + folders, uid, int(homeParts.size()) - 1, &whyNot);
    if (!from.ok())
        return refuse(whyNot);
    Fd source(::openat(from.fd, QFile::encodeName(name).constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK));
    struct stat st {};
    if (!source.ok() || ::fstat(source.fd, &st) != 0 || !S_ISREG(st.st_mode))
        return refuse(QStringLiteral("That file isn't in this copy."));
    if (st.st_uid != uid)
        return refuse(QStringLiteral("That file isn't yours."));
    const QDateTime copied = readTime(QStringLiteral("%1/%2/info.xml").arg(snapshots).arg(number));
    // Only the open file goes on: nothing opened as the administrator is
    // held once the person's own rights take over.
    from = Fd();
    root = Fd();

    // Then become the person, for good, before anything is written.
    if (::geteuid() == 0) {
        if (uid == 0 || ::setgroups(0, nullptr) != 0 || ::setgid(gid) != 0 || ::setuid(uid) != 0 || ::getuid() != uid
            || ::geteuid() != uid)
            return refuse(QStringLiteral("It couldn't be written as you."));
    } else if (::geteuid() != uid) {
        return refuse(QStringLiteral("It couldn't be written as you."));
    }
    Fd here(::open(QFile::encodeName(homePath).constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    struct stat hs {};
    if (!here.ok() || ::fstat(here.fd, &hs) != 0 || hs.st_uid != uid)
        return refuse(QStringLiteral("Your home can't be opened."));
    for (const QString &folder : folders) {
        const QByteArray part = QFile::encodeName(folder);
        Fd next(::openat(here.fd, part.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
        if (!next.ok() && errno == ENOENT && ::mkdirat(here.fd, part.constData(), 0700) == 0)
            next = Fd(::openat(here.fd, part.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
        if (!next.ok())
            return refuse(QStringLiteral("The folder %1 can't be opened.").arg(folder));
        here = std::move(next);
    }
    // Its own name if nothing has it now; else named for when it was copied.
    const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
    const QString stem = dot > 0 ? name.left(dot) : name;
    const QString ext = dot > 0 ? name.mid(dot) : QString();
    const QString when = copied.isValid() ? QLocale::c().toString(copied.toLocalTime(), QStringLiteral("d MMM HH:mm"))
                                          : QStringLiteral("before");
    Fd out;
    QString chosen;
    for (int n = 0; n < 100 && !out.ok(); ++n) {
        chosen = n == 0 ? name
               : n == 1 ? QStringLiteral("%1 (copy from %2)%3").arg(stem, when, ext)
                        : QStringLiteral("%1 (copy from %2, %3)%4").arg(stem, when).arg(n).arg(ext);
        out = Fd(::openat(here.fd, QFile::encodeName(chosen).constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC,
                          0600));
        if (!out.ok() && errno != EEXIST)
            return refuse(QStringLiteral("It couldn't be written there."));
    }
    if (!out.ok())
        return refuse(QStringLiteral("There are too many copies of it there already."));
    char buffer[1 << 16];
    for (;;) {
        const ssize_t got = ::read(source.fd, buffer, sizeof buffer);
        if (got < 0 && errno == EINTR)
            continue;
        if (got < 0) {
            ::unlinkat(here.fd, QFile::encodeName(chosen).constData(), 0);
            return refuse(QStringLiteral("The copy couldn't be read."));
        }
        if (got == 0)
            break;
        for (ssize_t done = 0; done < got;) {
            const ssize_t put = ::write(out.fd, buffer + done, size_t(got - done));
            if (put < 0 && errno == EINTR)
                continue;
            if (put <= 0) {
                ::unlinkat(here.fd, QFile::encodeName(chosen).constData(), 0);
                return refuse(QStringLiteral("There wasn't room to bring it back."));
            }
            done += put;
        }
    }
    ::fchmod(out.fd, st.st_mode & 0777);
    const struct timespec times[2] = {st.st_atim, st.st_mtim};
    ::futimens(out.fd, times);
    if (::fsync(out.fd) != 0) {
        ::unlinkat(here.fd, QFile::encodeName(chosen).constData(), 0);
        return refuse(QStringLiteral("It couldn't be written there."));
    }
    if (wrote)
        *wrote = homePath + QLatin1Char('/') + (folders.isEmpty() ? QString() : folders.join(QLatin1Char('/')) + QLatin1Char('/'))
            + chosen;
    return 0;
}

} // namespace splitrock::reg
