// SPDX-License-Identifier: GPL-2.0-or-later
#include "register/Senses.h"

#include "register/Quarantine.h"

#include <algorithm>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QProcess>
#include <QSet>
#include <QRegularExpression>

#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

namespace splitrock::reg {

namespace {

// A file in a person's home, read without following a link anywhere on its
// way: the register reads as the administrator, and a link could point it at
// any file on the computer. At most 256 KB.
QByteArray readPlain(const QString &path)
{
    const int fd = Quarantine::openPlain(path);
    if (fd < 0)
        return {};
    QByteArray bytes;
    char buffer[16384];
    ssize_t got;
    while ((got = ::read(fd, buffer, sizeof buffer)) > 0 && bytes.size() < 256 * 1024)
        bytes.append(buffer, got);
    ::close(fd);
    return bytes;
}

QString sha256(const QByteArray &bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

// The value of `key=` in a desktop file's [Desktop Entry] or a unit's
// [Service] (or any group when group is empty).
QString value(const QByteArray &bytes, const QString &key, const QString &group = {})
{
    QString current;
    for (const QByteArray &raw : bytes.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            current = line;
            continue;
        }
        if (!group.isEmpty() && current != group)
            continue;
        const qsizetype eq = line.indexOf(QLatin1Char('='));
        if (eq > 0 && line.left(eq).trimmed() == key)
            return line.mid(eq + 1).trimmed();
    }
    return {};
}

QStringList files(const QString &folder, const QStringList &patterns)
{
    QStringList found;
    const QDir dir(folder);
    for (const QString &name : dir.entryList(patterns, QDir::Files | QDir::System | QDir::Hidden, QDir::Name))
        found.append(dir.filePath(name));
    return found;
}

QStringList folders(const QString &folder)
{
    QStringList found;
    const QDir dir(folder);
    for (const QString &name : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name))
        found.append(dir.filePath(name));
    return found;
}

QString decodeAudit(const QString &raw)
{
    if (raw.startsWith(QLatin1Char('"')) && raw.endsWith(QLatin1Char('"')) && raw.size() >= 2)
        return raw.mid(1, raw.size() - 2);
    // A value with a space or other odd letter is written as hex.
    static const QRegularExpression hex(QStringLiteral("^[0-9A-F]+$"));
    if (raw.size() % 2 == 0 && hex.match(raw).hasMatch())
        return QString::fromUtf8(QByteArray::fromHex(raw.toLatin1()));
    return raw;
}

QHash<QString, QString> auditFields(const QString &line)
{
    QHash<QString, QString> fields;
    static const QRegularExpression field(QStringLiteral(R"x((\w+)=("[^"]*"|\S+))x"));
    auto it = field.globalMatch(line);
    while (it.hasNext()) {
        const auto m = it.next();
        if (fields.contains(m.captured(1)))
            continue;
        // Only names are ever written in hex; a number never is.
        static const QStringList named{QStringLiteral("name"), QStringLiteral("exe"), QStringLiteral("cwd"),
                                       QStringLiteral("comm"), QStringLiteral("key")};
        const QString raw = m.captured(2);
        fields.insert(m.captured(1), named.contains(m.captured(1)) ? decodeAudit(raw) : raw);
    }
    return fields;
}

// A read watch also fires on calls that look at a file's name, link or
// labels without opening it: the kernel's read class is open plus these.
// `ls -l` and `stat` ask for labels, so they are not reads of the contents.
bool looksWithoutOpening(const QHash<QString, QString> &fields)
{
    // Newer kernels add the stat calls and file_getattr to the class.
    static const QStringList names{
        QStringLiteral("readlink"),     QStringLiteral("readlinkat"), QStringLiteral("quotactl"),
        QStringLiteral("quotactl_fd"),  QStringLiteral("getxattr"),   QStringLiteral("lgetxattr"),
        QStringLiteral("fgetxattr"),    QStringLiteral("listxattr"),  QStringLiteral("llistxattr"),
        QStringLiteral("flistxattr"),   QStringLiteral("getxattrat"), QStringLiteral("listxattrat"),
        QStringLiteral("file_getattr"), QStringLiteral("stat"),       QStringLiteral("lstat"),
        QStringLiteral("fstat"),        QStringLiteral("newfstatat"), QStringLiteral("statx")};
    // The log names the call when auditd writes it enriched, as Arch's does.
    const QString named = fields.value(QStringLiteral("SYSCALL"));
    if (!named.isEmpty())
        return names.contains(named);
    const int number = fields.value(QStringLiteral("syscall")).toInt();
    const QString arch = fields.value(QStringLiteral("arch"));
    if (arch == QLatin1String("c000003e")) // x86-64
        return QList<int>{89, 267, 179, 443, 191, 192, 193, 194, 195, 196, 464, 465, 468, 4, 5, 6, 262, 332}.contains(number);
    if (arch == QLatin1String("c00000b7")) // 64-bit Arm
        return QList<int>{78, 60, 443, 8, 9, 10, 11, 12, 13, 464, 465, 468, 79, 80, 291}.contains(number);
    return false;
}

} // namespace

QList<Home> readHomes(const QString &passwd)
{
    QList<Home> homes;
    QFile file(passwd);
    if (!file.open(QIODevice::ReadOnly))
        return homes;
    for (const QByteArray &raw : file.readAll().split('\n')) {
        const QStringList parts = QString::fromUtf8(raw).split(QLatin1Char(':'));
        if (parts.size() < 7)
            continue;
        const uint uid = parts.at(2).toUInt();
        const QString shell = parts.at(6);
        if (uid < 1000 || uid >= 60000 || shell.endsWith(QLatin1String("nologin")) || shell.endsWith(QLatin1String("/false")))
            continue;
        if (!parts.at(5).startsWith(QLatin1Char('/')) || !QFileInfo(parts.at(5)).isDir())
            continue;
        homes.append(Home{uid, parts.at(3).toUInt(), parts.at(0), QDir::cleanPath(parts.at(5))});
    }
    return homes;
}

QMap<QString, uint> readAccounts(const QString &passwd)
{
    QMap<QString, uint> accounts;
    QFile file(passwd);
    if (!file.open(QIODevice::ReadOnly))
        return accounts;
    for (const QByteArray &raw : file.readAll().split('\n')) {
        const QStringList parts = QString::fromUtf8(raw).split(QLatin1Char(':'));
        if (parts.size() >= 3 && !parts.at(0).isEmpty())
            accounts.insert(parts.at(0), parts.at(2).toUInt());
    }
    return accounts;
}

QString downloadsOf(const Home &home)
{
    const QByteArray dirs = readPlain(home.home + QStringLiteral("/.config/user-dirs.dirs"));
    for (const QByteArray &raw : dirs.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (!line.startsWith(QLatin1String("XDG_DOWNLOAD_DIR=")))
            continue;
        QString path = line.mid(17);
        if (path.startsWith(QLatin1Char('"')) && path.endsWith(QLatin1Char('"')) && path.size() >= 2)
            path = path.mid(1, path.size() - 2);
        path.replace(QStringLiteral("$HOME"), home.home);
        path = QDir::cleanPath(path);
        // Only a folder inside the home: the register never watches a
        // folder the person doesn't own.
        if (path.startsWith(home.home + QLatin1Char('/')))
            return path;
    }
    return home.home + QStringLiteral("/Downloads");
}

QString programOf(const QString &command)
{
    static const QRegularExpression words(QStringLiteral(R"x("([^"]*)"|'([^']*)'|(\S+))x"));
    QStringList parts;
    auto it = words.globalMatch(command);
    while (it.hasNext()) {
        const auto m = it.next();
        parts.append(!m.captured(1).isNull() ? m.captured(1) : !m.captured(2).isNull() ? m.captured(2) : m.captured(3));
    }
    // A unit's ExecStart may start with its own marks (-, @, +, !).
    while (!parts.isEmpty()) {
        QString first = parts.first();
        while (!first.isEmpty() && QStringLiteral("-@+!:").contains(first.at(0)))
            first.remove(0, 1);
        if (first == QLatin1String("env") || first == QLatin1String("/usr/bin/env") || first.contains(QLatin1Char('='))
            || first.isEmpty()) {
            parts.removeFirst();
            continue;
        }
        return first;
    }
    return {};
}

bool installedProgram(const QString &program)
{
    if (program.isEmpty())
        return false;
    const QString name = QFileInfo(program).fileName();
    if (name == QLatin1String("flatpak"))
        return true;
    // A shell or an interpreter runs whatever it is handed, so it says
    // nothing about what will start: unknown, as a program in a home is.
    static const QRegularExpression runner(QStringLiteral(
        R"x(^(sh|bash|dash|zsh|fish|ksh|csh|tcsh|busybox|python[0-9.]*|perl[0-9.]*|ruby[0-9.]*|node|nodejs|deno|bun|lua[0-9.]*|php[0-9.]*|wine|wine64|java|osascript|pwsh|env|nohup|setsid|xdg-open|curl|wget|nc|ncat|socat)$)x"));
    if (runner.match(name).hasMatch())
        return false;
    // A bare name counts only if the system really has it.
    if (!program.startsWith(QLatin1Char('/')))
        return QFileInfo::exists(QStringLiteral("/usr/bin/") + program);
    const QString full = QDir::cleanPath(program);
    return full.startsWith(QLatin1String("/usr/")) || full.startsWith(QLatin1String("/opt/")) || full.startsWith(QLatin1String("/app/"))
        || full.startsWith(QLatin1String("/var/lib/flatpak/"));
}

QString ourPackageOf(const QString &path, const QString &systemRoot, const QString &fileSha256)
{
    const QString root = QDir::cleanPath(systemRoot.isEmpty() ? QStringLiteral("/") : systemRoot);
    const QString prefix = root == QLatin1String("/") ? QStringLiteral("/") : root + QLatin1Char('/');
    const QString full = QDir::cleanPath(path);
    if (!full.startsWith(prefix))
        return {};
    const QString rel = full.mid(prefix.size());
    // Only the system's autostart folder: a service link is judged by where
    // it points (startupEntries), and nothing in a home is a package's.
    if (!rel.startsWith(QLatin1String("etc/xdg/autostart/")) || rel.contains(QLatin1Char('\n')))
        return {};
    QFile list(prefix + QStringLiteral("usr/share/inputos/offered"));
    if (!list.open(QIODevice::ReadOnly))
        return {};
    QSet<QString> ours;
    for (const QByteArray &raw : list.readAll().split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (!line.isEmpty() && !line.startsWith(QLatin1Char('#')))
            ours.insert(line);
    }
    const QString local = prefix + QStringLiteral("var/lib/pacman/local");
    const QString want = fileSha256;
    for (const QString &record : QDir(local).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        // NAME-VERSION-RELEASE: the name is all before the last two dashes.
        const int b = record.lastIndexOf(QLatin1Char('-'));
        const int a = b > 0 ? record.lastIndexOf(QLatin1Char('-'), b - 1) : -1;
        if (a <= 0 || !ours.contains(record.left(a)))
            continue;
        QFile files(local + QLatin1Char('/') + record + QStringLiteral("/files"));
        if (!files.open(QIODevice::ReadOnly) || !files.readAll().split('\n').contains(rel.toUtf8()))
            continue;
        // Its own record says what the file holds: unchanged, or not ours.
        QProcess unzip;
        unzip.start(QStringLiteral("gzip"), {QStringLiteral("-dc"), QStringLiteral("--"),
                                             local + QLatin1Char('/') + record + QStringLiteral("/mtree")});
        if (!unzip.waitForFinished(10000) || unzip.exitCode() != 0)
            return {};
        QString escaped;
        for (const QChar c : rel)
            escaped += (c.unicode() <= 32 || c == QLatin1Char('\\') || c == QLatin1Char('#'))
                           ? QStringLiteral("\\%1").arg(uint(c.unicode()), 3, 8, QLatin1Char('0'))
                           : QString(c);
        const QByteArray start = "./" + escaped.toUtf8() + ' ';
        for (const QByteArray &line : unzip.readAllStandardOutput().split('\n')) {
            if (!line.startsWith(start))
                continue;
            const int at = line.indexOf(" sha256digest=");
            return at >= 0 && line.mid(at + 14, 64) == want.toLatin1() ? record.left(a) : QString();
        }
        return {};
    }
    return {};
}

QList<StartupEntry> startupEntries(const QList<Home> &homes, const QString &systemRoot)
{
    QList<StartupEntry> found;
    const auto desktop = [&found](const QString &path, const QString &where, int uid) {
        const QByteArray bytes = readPlain(path);
        if (bytes.isEmpty())
            return;
        const QString group = QStringLiteral("[Desktop Entry]");
        if (value(bytes, QStringLiteral("Hidden"), group) == QLatin1String("true")
            || value(bytes, QStringLiteral("X-GNOME-Autostart-enabled"), group) == QLatin1String("false"))
            return;
        StartupEntry entry;
        entry.path = path;
        entry.where = where;
        entry.uid = uid;
        entry.name = value(bytes, QStringLiteral("Name"), group);
        if (entry.name.isEmpty())
            entry.name = QFileInfo(path).completeBaseName();
        entry.command = value(bytes, QStringLiteral("Exec"), group);
        entry.sha256 = sha256(bytes);
        found.append(entry);
    };
    const auto wanted = [&found](const QString &units, const QString &where, int uid) {
        // What is set to start: each link in a .wants folder. The entry is
        // the link itself, which is what Stop sets aside; its unit is read
        // only when it lies in the same units folder, never from anywhere a
        // link may point, so a link can't make the register read or touch
        // another file.
        const QString root = QDir::cleanPath(units) + QLatin1Char('/');
        for (const QString &wants : folders(units)) {
            if (!wants.endsWith(QLatin1String(".wants")))
                continue;
            for (const QString &link : files(wants, {QStringLiteral("*.service"), QStringLiteral("*.timer"),
                                                     QStringLiteral("*.path"), QStringLiteral("*.socket")})) {
                const QFileInfo info(link);
                const QString target = info.isSymLink() ? QDir::cleanPath(info.symLinkTarget()) : link;
                // A unit a package put under /usr/lib is the package's own.
                if (target.startsWith(QLatin1String("/usr/")))
                    continue;
                const bool inside = target == link || (target.startsWith(root) && !target.contains(QStringLiteral("/../")));
                const QByteArray bytes = inside ? readPlain(target) : QByteArray();
                StartupEntry entry;
                entry.path = link;
                entry.where = where;
                entry.uid = uid;
                entry.name = value(bytes, QStringLiteral("Description"), QStringLiteral("[Unit]"));
                if (entry.name.isEmpty())
                    entry.name = info.fileName();
                entry.command = value(bytes, QStringLiteral("ExecStart"));
                entry.sha256 = sha256(target.toUtf8() + '\n' + bytes);
                found.append(entry);
            }
        }
    };

    for (const Home &home : homes) {
        const int uid = int(home.uid);
        for (const QString &path : files(home.home + QStringLiteral("/.config/autostart"), {QStringLiteral("*.desktop")}))
            desktop(path, QStringLiteral("user"), uid);
        for (const QString &path : files(home.home + QStringLiteral("/.config/plasma-workspace/env"), {QStringLiteral("*.sh")})) {
            const QByteArray bytes = readPlain(path);
            found.append(StartupEntry{path, QStringLiteral("user"), uid, QFileInfo(path).fileName(),
                                      QStringLiteral("/bin/sh ") + path, sha256(bytes),
                                      onlySetsVariables(bytes) || bytes == bringSignInScript()});
        }
        wanted(home.home + QStringLiteral("/.config/systemd/user"), QStringLiteral("user"), uid);
    }
    const QString etc = systemRoot + QStringLiteral("/etc");
    for (const QString &path : files(etc + QStringLiteral("/xdg/autostart"), {QStringLiteral("*.desktop")}))
        desktop(path, QStringLiteral("system"), -1);
    wanted(etc + QStringLiteral("/systemd/system"), QStringLiteral("system"), -1);
    wanted(etc + QStringLiteral("/systemd/user"), QStringLiteral("system"), -1);
    return found;
}

QList<SecretFile> secretFiles(const Home &home)
{
    QList<SecretFile> found;
    const QString h = home.home;
    const auto add = [&found](const QStringList &paths, const QString &family) {
        for (const QString &path : paths)
            found.append(SecretFile{path, family});
    };
    const QStringList firefoxFiles{QStringLiteral("logins.json"), QStringLiteral("key4.db"), QStringLiteral("cookies.sqlite")};
    for (const QString &root : {h + QStringLiteral("/.mozilla/firefox"),
                                h + QStringLiteral("/.var/app/org.mozilla.firefox/.mozilla/firefox"),
                                h + QStringLiteral("/.librewolf"), h + QStringLiteral("/.zen"),
                                h + QStringLiteral("/.thunderbird")}) {
        for (const QString &profile : folders(root))
            add(files(profile, firefoxFiles), QStringLiteral("browser"));
    }
    // Output Browser keeps its own Firefox profile.
    for (const QString &kit : folders(h + QStringLiteral("/.local/share"))) {
        if (!QFileInfo(kit).fileName().startsWith(QLatin1String("output-browser")))
            continue;
        for (const QString &profile : folders(kit))
            add(files(profile, firefoxFiles), QStringLiteral("browser"));
    }
    const QStringList chromiums{QStringLiteral("google-chrome"), QStringLiteral("chromium"),
                                QStringLiteral("BraveSoftware/Brave-Browser"), QStringLiteral("microsoft-edge"),
                                QStringLiteral("vivaldi")};
    QStringList chromeRoots;
    for (const QString &name : chromiums)
        chromeRoots << h + QStringLiteral("/.config/") + name;
    for (const QString &app : {QStringLiteral("com.google.Chrome"), QStringLiteral("org.chromium.Chromium"),
                               QStringLiteral("com.brave.Browser"), QStringLiteral("com.microsoft.Edge")}) {
        for (const QString &name : chromiums)
            chromeRoots << h + QStringLiteral("/.var/app/") + app + QStringLiteral("/config/") + name;
    }
    for (const QString &root : chromeRoots) {
        for (const QString &profile : folders(root)) {
            add(files(profile, {QStringLiteral("Login Data"), QStringLiteral("Cookies")}), QStringLiteral("browser"));
            add(files(profile + QStringLiteral("/Network"), {QStringLiteral("Cookies")}), QStringLiteral("browser"));
        }
    }
    for (const QString &key : files(h + QStringLiteral("/.ssh"), {QStringLiteral("id_*"), QStringLiteral("*.pem")})) {
        if (!key.endsWith(QLatin1String(".pub")))
            found.append(SecretFile{key, QStringLiteral("keys")});
    }
    add(files(h + QStringLiteral("/.gnupg/private-keys-v1.d"), {QStringLiteral("*.key")}), QStringLiteral("keys"));
    add(files(h + QStringLiteral("/.local/share/keyrings"), {QStringLiteral("*.keyring")}), QStringLiteral("keyring"));
    add(files(h + QStringLiteral("/.local/share/kwalletd"), {QStringLiteral("*.kwl"), QStringLiteral("*.salt")}),
        QStringLiteral("keyring"));
    return found;
}

bool isSecretPath(const QString &relative)
{
    // The same places secretFiles looks, as shapes of names: what is there
    // today doesn't matter.
    for (const QLatin1String folder : {QLatin1String(".ssh/"), QLatin1String(".gnupg/"),
                                       QLatin1String(".local/share/kwalletd/"), QLatin1String(".local/share/keyrings/")}) {
        if (relative.startsWith(folder))
            return true;
    }
    const QString name = relative.section(QLatin1Char('/'), -1);
    // A database's journal and write-ahead files hold what it holds.
    const auto named = [&name](std::initializer_list<QLatin1String> names) {
        return std::any_of(names.begin(), names.end(), [&name](QLatin1String one) {
            return name == one || name.startsWith(one + QLatin1Char('-'));
        });
    };
    const bool firefoxFile = named({QLatin1String("logins.json"), QLatin1String("logins-backup.json"),
                                    QLatin1String("key4.db"), QLatin1String("key3.db"), QLatin1String("cookies.sqlite")});
    if (firefoxFile) {
        for (const QLatin1String root : {QLatin1String(".mozilla/"), QLatin1String(".var/app/org.mozilla.firefox/"),
                                         QLatin1String(".librewolf/"), QLatin1String(".zen/"), QLatin1String(".thunderbird/"),
                                         QLatin1String(".local/share/output-browser")}) {
            if (relative.startsWith(root))
                return true;
        }
    }
    const bool chromiumFile = named({QLatin1String("Login Data"), QLatin1String("Login Data For Account"),
                                     QLatin1String("Cookies")});
    if (chromiumFile) {
        static const QStringList chromiums{QStringLiteral("google-chrome"), QStringLiteral("chromium"),
                                           QStringLiteral("BraveSoftware/Brave-Browser"), QStringLiteral("microsoft-edge"),
                                           QStringLiteral("vivaldi")};
        for (const QString &one : chromiums) {
            if (relative.startsWith(QStringLiteral(".config/") + one + QLatin1Char('/')))
                return true;
        }
        if (relative.startsWith(QLatin1String(".var/app/")))
            return std::any_of(chromiums.cbegin(), chromiums.cend(), [&relative](const QString &one) {
                return relative.contains(QStringLiteral("/config/") + one + QLatin1Char('/'));
            });
    }
    return false;
}

bool isInstaller(const QString &name)
{
    const QString lower = name.toLower();
    static const QStringList endings{QStringLiteral(".sh"), QStringLiteral(".run"), QStringLiteral(".appimage"),
                                     QStringLiteral(".deb"), QStringLiteral(".rpm"), QStringLiteral(".pkg.tar.zst"),
                                     QStringLiteral(".pkg.tar.xz"), QStringLiteral(".pkg.tar.gz")};
    return std::any_of(endings.cbegin(), endings.cend(), [&lower](const QString &end) {
        return lower.endsWith(end) && lower.size() > end.size();
    });
}

QString familyOf(const QString &path)
{
    if (path.contains(QLatin1String("/.ssh/")) || path.contains(QLatin1String("/.gnupg/")))
        return QStringLiteral("keys");
    if (path.contains(QLatin1String("/keyrings/")) || path.contains(QLatin1String("/kwalletd/")))
        return QStringLiteral("keyring");
    return QStringLiteral("browser");
}

QByteArray bringSignInScript()
{
    return "# Split Rock: puts what was brought over in place, once.\n"
           "if [ -x '" SPLIT_ROCK_BRING "' ]; then /usr/bin/timeout -k 10 20 '" SPLIT_ROCK_BRING
           "' apply >/dev/null 2>&1 || true; fi\n";
}

bool onlySetsVariables(const QByteArray &script)
{
    // Allowed, never forbidden: only the shapes below, word for word, and
    // only the names on this list, each of which picks among things the
    // system already has and can't point anywhere.
    // Each name with the values it may take: some do harm by value alone
    // (QT_QPA_PLATFORM=vnc draws to the network, =offscreen draws nowhere).
    static const QHash<QString, QStringList> names{
        {QStringLiteral("QT_QUICK_CONTROLS_STYLE"),
         {QStringLiteral("co.goodinput.shuffle.quick"), QStringLiteral("Basic"), QStringLiteral("Fusion"),
          QStringLiteral("Material"), QStringLiteral("Universal"), QStringLiteral("Imagine"),
          QStringLiteral("org.kde.desktop"), QStringLiteral("org.kde.breeze")}},
        {QStringLiteral("PLASMA_INTEGRATION_USE_PORTAL"), {QStringLiteral("0"), QStringLiteral("1")}},
        {QStringLiteral("GTK_USE_PORTAL"), {QStringLiteral("0"), QStringLiteral("1")}},
        {QStringLiteral("MOZ_ENABLE_WAYLAND"), {QStringLiteral("0"), QStringLiteral("1")}},
        {QStringLiteral("QT_QPA_PLATFORM"), {QStringLiteral("wayland"), QStringLiteral("xcb")}},
        {QStringLiteral("GDK_BACKEND"), {QStringLiteral("wayland"), QStringLiteral("x11")}}};
    // A loop's name is one of these, used only inside a test.
    static const QStringList loopNames{QStringLiteral("folder"), QStringLiteral("dir")};
    static const QRegularExpression assignment(
        QStringLiteral(R"x(^(?:export[ \t]+)?([A-Z_][A-Z0-9_]*)=(?:"([A-Za-z0-9_.-]*)"|([A-Za-z0-9_.-]*))$)x"));
    static const QRegularExpression unset(QStringLiteral(R"x(^if \[ -[zn] "\$\{([A-Z_][A-Z0-9_]*):-\}" \]; then$)x"));
    static const QRegularExpression found(QStringLiteral(R"x(^if \[ -[fde] "\$([a-z]+)/[A-Za-z0-9_.-]+(/[A-Za-z0-9_.-]+)*" \]; then$)x"));
    static const QRegularExpression loop(QStringLiteral(R"x(^for ([a-z]+) in( [A-Za-z0-9_./-]+)+; do$)x"));
    if (script.size() > 16 * 1024)
        return false;
    // Printable letters, tabs and line ends only: nothing the shell reads
    // differently from this check.
    for (const char c : script) {
        const auto u = static_cast<unsigned char>(c);
        if (!(u == '\t' || u == '\n' || (u >= 0x20 && u < 0x7f)))
            return false;
    }
    int ifs = 0;
    QStringList loops;
    for (QString line : QString::fromLatin1(script).split(QLatin1Char('\n'))) {
        while (!line.isEmpty() && (line.front() == QLatin1Char(' ') || line.front() == QLatin1Char('\t')))
            line.remove(0, 1);
        while (!line.isEmpty() && (line.back() == QLatin1Char(' ') || line.back() == QLatin1Char('\t')))
            line.chop(1);
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (const auto m = assignment.match(line); m.hasMatch()) {
            const QString value = m.captured(2).isNull() ? m.captured(3) : m.captured(2);
            if (!names.value(m.captured(1)).contains(value))
                return false;
            continue;
        }
        if (const auto m = unset.match(line); m.hasMatch()) {
            if (!names.contains(m.captured(1)))
                return false;
            ++ifs;
            continue;
        }
        if (const auto m = found.match(line); m.hasMatch()) {
            if (!loops.contains(m.captured(1)))
                return false;
            ++ifs;
            continue;
        }
        if (const auto m = loop.match(line); m.hasMatch()) {
            if (!loopNames.contains(m.captured(1)))
                return false;
            loops.append(m.captured(1));
            continue;
        }
        if (line == QLatin1String("fi")) {
            if (--ifs < 0)
                return false;
            continue;
        }
        if (line == QLatin1String("done")) {
            if (loops.isEmpty())
                return false;
            loops.removeLast();
            continue;
        }
        if (line == QLatin1String("break") && !loops.isEmpty())
            continue;
        return false;
    }
    return ifs == 0 && loops.isEmpty();
}

namespace {
// The path is the file itself, with no link on the way.
bool plainFile(const QString &path, struct stat *st)
{
    if (QDir::cleanPath(path) != path || QFileInfo(path).canonicalFilePath() != path)
        return false;
    return ::lstat(QFile::encodeName(path).constData(), st) == 0 && S_ISREG(st->st_mode);
}
}

bool onlyItsOwnerWrites(const QString &program, uint uid)
{
    // An access list can let others write past the mode bits: none at all.
    const auto listed = [](const QString &path) {
        return ::lgetxattr(QFile::encodeName(path).constData(), "system.posix_acl_access", nullptr, 0) >= 0;
    };
    // A second name for the program is fine: it is the same file, with the same
    // owner and mode, and Output's installer gives its engine two.
    struct stat st {};
    if (!plainFile(program, &st) || st.st_uid != uid || (st.st_mode & (S_IWGRP | S_IWOTH)) || listed(program))
        return false;
    // And every folder on the way, which could otherwise swap it.
    for (QString folder = QFileInfo(program).path();; folder = QFileInfo(folder).path()) {
        struct stat fs {};
        if (::lstat(QFile::encodeName(folder).constData(), &fs) != 0 || !S_ISDIR(fs.st_mode)
            || (fs.st_uid != uid && fs.st_uid != 0) || (fs.st_mode & (S_IWGRP | S_IWOTH)) || listed(folder))
            return false;
        if (folder == QLatin1String("/"))
            return true;
    }
}

bool ownKitRead(const QString &exe, const QString &path, const QString &inode)
{
    // Output Browser runs its own Firefox from its folder in the person's
    // home and keeps its profile beside it, so its engine opening that
    // profile is the browser reading its own sign-ins. Only that engine, in
    // Output's own folder, reading a file that is itself in that folder (no
    // link, no second name), all the person's, and no one else can change
    // the engine or the folders it sits in.
    static const QRegularExpression kit(QStringLiteral(R"(^(/.+/\.local/share/output-browser-gecko)/)"));
    const auto m = kit.match(path);
    if (!m.hasMatch())
        return false;
    const QString folder = m.captured(1);
    if (exe != folder + QStringLiteral("/firefox/output-browser-gecko"))
        return false;
    // And it is still the file the kernel saw opened, not one put in its
    // place since, and has no second name, which could be another browser's.
    struct stat fs {};
    if (inode.isEmpty() || !plainFile(path, &fs) || fs.st_nlink != 1 || QString::number(quint64(fs.st_ino)) != inode)
        return false;
    return onlyItsOwnerWrites(exe, fs.st_uid);
}

bool allowedReader(const QString &family, const QString &exe, const QStringList &alsoAllowed)
{
    if (!exe.startsWith(QLatin1Char('/')) || !installedProgram(exe))
        return false;
    if (alsoAllowed.contains(exe))
        return true;
    const QString name = QFileInfo(exe).fileName();
    const auto starts = [&name](const QStringList &prefixes) {
        for (const QString &prefix : prefixes) {
            if (name == prefix || name.startsWith(prefix + QLatin1Char('-')) || name.startsWith(prefix + QLatin1Char('_')))
                return true;
        }
        return false;
    };
    // The person's file managers and backups, which copy whole folders.
    if (starts({QStringLiteral("dolphin"), QStringLiteral("kioworker"), QStringLiteral("kioslave5"),
                QStringLiteral("krusader"), QStringLiteral("nautilus"), QStringLiteral("restic"),
                QStringLiteral("rsync"), QStringLiteral("borg"), QStringLiteral("kopia"), QStringLiteral("btrfs"),
                QStringLiteral("snapper"), QStringLiteral("clamd"), QStringLiteral("clamscan"),
                QStringLiteral("split-rock-register")}))
        return true;
    if (family == QLatin1String("browser"))
        return starts({QStringLiteral("firefox"), QStringLiteral("librewolf"), QStringLiteral("zen"),
                       QStringLiteral("floorp"), QStringLiteral("waterfox"), QStringLiteral("output"),
                       QStringLiteral("chrome"), QStringLiteral("google-chrome"), QStringLiteral("chromium"),
                       QStringLiteral("brave"), QStringLiteral("msedge"), QStringLiteral("microsoft-edge"),
                       QStringLiteral("vivaldi"), QStringLiteral("thunderbird")});
    if (family == QLatin1String("keys"))
        return starts({QStringLiteral("ssh"), QStringLiteral("ssh-add"), QStringLiteral("ssh-agent"),
                       QStringLiteral("ssh-keygen"), QStringLiteral("scp"), QStringLiteral("sftp"),
                       QStringLiteral("sshfs"), QStringLiteral("gpg"), QStringLiteral("gpg-agent"),
                       QStringLiteral("gpgsm")});
    if (family == QLatin1String("keyring")) {
        // The sign-in screen opens the wallet with the password just typed:
        // its helpers, where the system keeps them, never by name alone.
        const QString folder = QFileInfo(exe).path();
        const bool systemFolder = folder == QLatin1String("/usr/lib") || folder == QLatin1String("/usr/libexec")
            || folder == QLatin1String("/usr/bin") || folder.startsWith(QLatin1String("/usr/lib/"));
        if (systemFolder
            && (name == QLatin1String("plasmalogin-helper") || name == QLatin1String("sddm-helper")
                || name == QLatin1String("pam_kwallet_init") || name == QLatin1String("gdm-session-worker")))
            return true;
        return starts({QStringLiteral("kwalletd6"), QStringLiteral("kwalletd5"), QStringLiteral("ksecretd"),
                       QStringLiteral("gnome-keyring-daemon")});
    }
    return false;
}

QList<AuditRead> parseAudit(const QByteArray &log, const QString &key)
{
    struct Event {
        QString exe;
        uint uid = 0;
        QString pid;
        bool keyed = false;
        QString cwd;
        QList<QPair<QString, QString>> names;
    };
    QHash<QString, Event> events;
    QStringList order;
    static const QRegularExpression serial(QStringLiteral(R"(msg=audit\([0-9.]+:(\d+)\))"));
    for (const QByteArray &raw : log.split('\n')) {
        const QString line = QString::fromUtf8(raw);
        const auto m = serial.match(line);
        if (!m.hasMatch())
            continue;
        const QString id = m.captured(1);
        if (!events.contains(id))
            order.append(id);
        Event &event = events[id];
        const auto fields = auditFields(line);
        const QString type = fields.value(QStringLiteral("type"));
        if (type == QLatin1String("SYSCALL")) {
            event.exe = fields.value(QStringLiteral("exe"));
            event.uid = fields.value(QStringLiteral("uid")).toUInt();
            event.pid = fields.value(QStringLiteral("pid"));
            event.keyed = fields.value(QStringLiteral("key")) == key && !looksWithoutOpening(fields);
        } else if (type == QLatin1String("CWD")) {
            event.cwd = fields.value(QStringLiteral("cwd"));
        } else if (type == QLatin1String("PATH")) {
            const QString name = fields.value(QStringLiteral("name"));
            if (!name.isEmpty() && name != QLatin1String("(null)"))
                event.names.append({name, fields.value(QStringLiteral("inode"))});
        }
    }
    QList<AuditRead> reads;
    for (const QString &id : order) {
        const Event &event = events.value(id);
        if (!event.keyed)
            continue;
        for (const auto &[name, inode] : event.names) {
            const QString path = name.startsWith(QLatin1Char('/')) ? name : QDir::cleanPath(event.cwd + QLatin1Char('/') + name);
            if (QFileInfo(path).isDir())
                continue;
            reads.append(AuditRead{id, event.exe, path, event.uid, inode, name, event.pid});
        }
    }
    return reads;
}

QJsonObject CheckReport::toJson() const
{
    return QJsonObject{{QStringLiteral("read"), read},
                       {QStringLiteral("index"), index},
                       {QStringLiteral("warnings"), QJsonArray::fromStringList(warnings)},
                       {QStringLiteral("suggestions"), suggestions.size()}};
}

CheckReport readCheckReport(const QString &file)
{
    CheckReport report;
    QFile in(file);
    if (!in.open(QIODevice::ReadOnly))
        return report;
    report.read = true;
    for (const QByteArray &raw : in.readAll().split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.startsWith(QLatin1String("hardening_index=")))
            report.index = line.mid(16).toInt();
        else if (line.startsWith(QLatin1String("warning[]=")))
            report.warnings.append(line.mid(10).section(QLatin1Char('|'), 1, 1));
        else if (line.startsWith(QLatin1String("suggestion[]=")))
            report.suggestions.append(line.mid(13).section(QLatin1Char('|'), 1, 1));
    }
    return report;
}

} // namespace splitrock::reg
