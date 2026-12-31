// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace splitrock::reg {

// What Protector's senses read, as plain functions over files, so each rule
// can be tested on its own (docs/REGISTER.md § Protector). None of them
// changes anything.

// A person's account on this computer.
struct Home {
    uint uid = 0;
    uint gid = 0;
    QString name;
    QString home;
};

// The people with a home and a shell to sign in with, from a passwd file.
QList<Home> readHomes(const QString &passwd);
// Every account's name and number, from a passwd file.
QMap<QString, uint> readAccounts(const QString &passwd);
// A person's Downloads folder, from their user-dirs.dirs where it names one
// inside their home, ~/Downloads otherwise.
QString downloadsOf(const Home &home);

// Something set to start by itself: at sign-in, or with the computer.
struct StartupEntry {
    // Its file, which is how it is known.
    QString path;
    // "user" or "system".
    QString where;
    // Whose sign-in it starts with; -1 for the whole computer.
    int uid = -1;
    QString name;
    // The program it runs, as its file says.
    QString command;
    QString sha256;
    // A sign-in script that only sets harmless variables
    // (onlySetsVariables), or split-rock-bring's own: known without a word.
    bool quiet = false;
};

// Whether a sign-in environment script only sets a few known, harmless
// variables to plain words, in exactly the shapes Shuffle's own scripts use:
// assignments, a test whether one is unset, a loop over folders whose name
// is only used in a test that a file is there. Anything else, any other
// name, or any other character, is not.
bool onlySetsVariables(const QByteArray &script);

// The sign-in script split-rock-bring leaves behind once, word for word, to
// put a desktop setup in place. It runs only the installed program, and that
// starts nothing else. A script that differs in one letter isn't it.
QByteArray bringSignInScript();

// Every entry set to start by itself: each person's autostart folder,
// systemd user units and Plasma's sign-in scripts, and the system's own
// autostart folder and the services set to start with the computer under
// systemRoot's /etc. Entries switched off in their own file are left out.
QList<StartupEntry> startupEntries(const QList<Home> &homes, const QString &systemRoot);
// On inputOS, the package that put a system autostart file there, when it is
// one inputOS installs itself (the stick's list, usr/share/inputos/offered
// under systemRoot) and the file is still exactly as the package has it
// (fileSha256, as startupEntries has it, against pacman's record). Empty otherwise, and always where there is
// no list, so nothing is quieted on another system.
QString ourPackageOf(const QString &path, const QString &systemRoot, const QString &fileSha256);
// The program an entry's command runs, its first word without env and
// quoting.
QString programOf(const QString &command);
// Whether a program is one a package or the app store installed: under /usr
// or /opt, or run through flatpak.
bool installedProgram(const QString &program);

// A file a stealer reaches for, and what it is.
struct SecretFile {
    QString path;
    // "browser", "ssh" or "keyring".
    QString family;
};

// The files of one person's that Protector watches being read: saved browser
// passwords and cookies, SSH keys, and the desktop's password keepers.
QList<SecretFile> secretFiles(const Home &home);
// Whether a path below a home, as "a/b/c", is where secretFiles would find
// one, by its folder and name alone, whether or not it is there now.
bool isSecretPath(const QString &relative);
// Whether a download's name is an installer or a script for Linux, which
// runs with no app store having looked at it: .sh, .run, .AppImage, .deb,
// .rpm and pacman's own packages.
bool isInstaller(const QString &name);
// Which family a watched path belongs to, from its place in the home.
QString familyOf(const QString &path);
// Whether a program may read a family's files: the browsers their own, the
// SSH tools the keys, the password keepers theirs, and file managers and
// backups any. Only a program installed by a package or the app store
// counts, so a copy named "firefox" in a home folder does not.
bool allowedReader(const QString &family, const QString &exe, const QStringList &alsoAllowed = {});
// Output Browser's own engine, in its folder in a home, reading the profile
// kept in that same folder (and owned by the same person), and the file there
// now is the one the kernel saw (inode, as the audit log gave it).
bool ownKitRead(const QString &exe, const QString &path, const QString &inode);
// The program is a plain file of that person's, and no one else can change it
// or any folder it sits in.
bool onlyItsOwnerWrites(const QString &program, uint uid);

// One read of a watched file, from the kernel's audit log.
struct AuditRead {
    QString serial;
    QString exe;
    QString path;
    uint uid = 0;
    // The file's inode as the kernel saw it, which names it even when the
    // path was given relative to an open folder.
    QString inode;
    // The name as the audit log gave it: absolute, or relative to a folder.
    QString name;
    // The process that made the call.
    QString pid;
    // A move or a second name, not a read (Protector's moved watch).
    bool moved = false;
};

// The reads in a stretch of the audit log tagged with `key`: each event's
// program from its SYSCALL line and the file from its PATH line.
QList<AuditRead> parseAudit(const QByteArray &log, const QString &key);

// The weekly security self-check's report: its score and what it warns of.
struct CheckReport {
    bool read = false;
    int index = -1;
    QStringList warnings;
    QStringList suggestions;
    QJsonObject toJson() const;
};

// Lynis's report file, as `key=value` lines.
CheckReport readCheckReport(const QString &file);

} // namespace splitrock::reg
