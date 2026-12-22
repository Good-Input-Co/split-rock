// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "register/Quarantine.h"
#include "register/Record.h"
#include "register/Senses.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QStringList>

#include <functional>

class QFileSystemWatcher;
class QTimer;

namespace splitrock::reg {

// Protector 1: inputOS's answer to Windows Defender, as rules and lists with
// no model anywhere (docs/REGISTER.md § Protector).
//
// It lives inside the register, so only the register can change it. Its
// senses watch for a harmful download, something new set to start by itself,
// a program reading saved passwords or keys that has no business there, and a
// new account. A download that matches known malware is set aside at once,
// and can be put back; everything else is an alert the person decides on.
// Protector never deletes anything by itself, and nothing it sees ever leaves
// the computer. A model, when one comes, may raise an alert, never clear one.
// Whether the open file holds exactly size bytes with that SHA-256, read from
// its start. Never more than size + 1 bytes are read, whatever happens to the
// file meanwhile.
bool sameContents(int fd, qint64 size, const QString &sha256);

class Protector : public QObject
{
    Q_OBJECT

public:
    struct Options {
        // Protector's own folder: its settings, what it already knows, its
        // open alerts and what it set aside.
        QString folder;
        QString passwd = QStringLiteral("/etc/passwd");
        // The root its system folders are read under; "" for the computer.
        QString systemRoot;
        // The malware scanner, reading the file on its standard input; found
        // when empty: clamdscan where ClamAV's daemon runs, clamscan otherwise.
        QStringList scanner;
        QStringList auditctl{QStringLiteral("auditctl")};
        QString auditLog = QStringLiteral("/var/log/audit/audit.log");
        // The audit watches on accounts, administrator rights and what
        // starts by itself, loaded once when the audit system is there.
        QString auditRules;
        QStringList lynis{QStringLiteral("lynis")};
        // Where system tightening's two files ship, inactive until linked
        // from /etc: sysctl.conf and modprobe.conf.
        QString tightening;
        // Runs a short command and gives what it printed, with its exit code;
        // for reading the firewall, remote login and the audit system.
        std::function<int(const QStringList &command, QString *output)> quick;
        // How long a download must sit still before it is checked, and how
        // often the slower senses look again, in milliseconds.
        int settle = 3000;
        int poll = 10 * 60 * 1000;
        // How often a home with no Downloads folder yet is looked at again:
        // a fresh install makes it at the first sign-in, after the register
        // starts.
        int findDownloads = 30 * 1000;
        int auditPoll = 3000;
        // The hourly copies of the homes (docs/REGISTER.md § Bringing a file
        // back): where snapper keeps them, the folder they copy, and the
        // program that brings one file back, as the person.
        QString copied = QStringLiteral("/home");
        QString snapshots = copied + QStringLiteral("/.snapshots");
        QStringList bring;
        // How long bringing one file back may take before it is ended.
        int bringLimitMs = 120000;
        // Upkeep (docs/REGISTER.md § Upkeep): the package manager's lock,
        // the processes, the drive whose errors are counted, and how often
        // it looks, the first time a few minutes after the system starts.
        QString pacmanLock = QStringLiteral("/var/lib/pacman/db.lck");
        QString proc = QStringLiteral("/proc");
        // Who a package manager's process must belong to.
        uint procOwner = 0;
        QString drive = QStringLiteral("/");
        int upkeepPoll = 60 * 60 * 1000;
        int upkeepFirst = 5 * 60 * 1000;
        // How long the hourly copies may go without a new one, once the
        // register has run that long, before it says they stopped.
        qint64 copiesLateSecs = 3 * 3600;
    };

    Protector(Record *record, Options options, QObject *parent = nullptr);

    // Reads what it knows and starts every sense that is switched on.
    void start();

    // One of Protector's own jobs (register/Jobs.h), for the caller uid;
    // each line of what it says goes to line, and done ends it.
    void run(const QString &job, const QStringList &arguments, uint uid, std::function<void(const QString &)> line,
             std::function<void(int)> done);

    // What the caller may see of Protector: its senses, the switches,
    // what it set aside of theirs, and the last weekly check.
    QJsonObject state(uint uid) const;
    // A change has run: the switches are read afresh at the next state().
    void switchesChanged();
    // The caller's open alerts, newest first.
    QJsonArray alerts(uint uid) const;

    // The senses' looks, run on their own timers; called directly by tests.
    void lookAtStartup();
    void lookAtAccounts();
    void lookAtDownloads();
    // Only the homes whose Downloads folder isn't watched yet.
    void findDownloads();
    void lookAtDownloadsOf(bool onlyNew);
    void readAudit();
    void watchSecrets();
    void lookAtUpkeep();
    // A change through the register finished: what it may have fixed is
    // looked at again.
    void afterChange(const QString &job);
    // Checks one file, as a download is checked: queued, and checked one at
    // a time, since each check can take a gigabyte of memory.
    void check(const QString &path, uint uid);
    // How many files wait to be checked; past MaxQueue more are only noted.
    int queued() const { return int(m_queue.size()); }
    static constexpr int MaxQueue = 500;

Q_SIGNALS:
    void alerted(const QJsonObject &alert);
    // An open alert was closed: kept, stopped, seen, or its file put back
    // or deleted. Core takes its island down.
    void closed(const QString &alertId, int owner);
    // A download was checked, found clean or not.
    void checked(const QString &path, bool harmful);

private:
    struct Seen {
        qint64 size = -1;
        QDateTime modified;
    };

    void load();
    void save() const;
    bool on(const QString &sense) const;
    QJsonObject raise(QJsonObject alert);
    void close(const QString &alertId);
    // Closes the alerts about a file set aside, once it is put back or
    // deleted: their words no longer hold.
    void closeAbout(const QString &itemId);
    QJsonObject findAlert(const QString &id) const;
public:
    // The words for one of Protector's own jobs, naming what it acts on for
    // that person ("Delete eicar.com for good"), for the password prompt and
    // the record; empty when the job's own title says it.
    // done gives the words for after: "Deleted eicar.com for good".
    QString describe(const QString &job, const QStringList &arguments, uint uid, bool done) const;
    // Whose the file a described job names is: its row in the record is
    // that person's alone. -1 when describe() names nothing.
    int describedFor(const QString &job, const QStringList &arguments, uint uid) const;
private:
    bool visible(const QJsonObject &entry, uint uid) const;
    QStringList scanner() const;
    void scanned(const QString &path, uint uid, int exitCode, const QString &output, quint64 device, quint64 inode);
    void checkNext();
    void weeklyCheck(std::function<void(int)> done);
    int quick(const QStringList &command, QString *output = nullptr) const;
    // On inputOS, system tightening starts on the first time, unless the
    // person already chose; elsewhere it waits to be switched on.
    void tightenAsTheSystemSays();
    QList<Home> homes() const;

    Record *m_record;
    Options m_options;
    Quarantine m_quarantine;
    QJsonObject m_settings;
    // Startup entries by path, and their contents' hashes.
    QHash<QString, QString> m_startup;
    bool m_startupKnown = false;
    QMap<QString, uint> m_accounts;
    bool m_accountsKnown = false;
    QJsonArray m_alerts;
    QJsonObject m_weekly;
    // Downloads: each watched folder's files and how they looked.
    QFileSystemWatcher *m_watcher = nullptr;
    QHash<QString, uint> m_folders;
    QHash<QString, Seen> m_seen;
    // Whether the first look since start is done: only then is what a folder
    // already holds old. A folder that appears later is new, and so is all
    // in it.
    bool m_downloadsLooked = false;
    QTimer *m_findDownloads = nullptr;
    // Downloads the person put back, by path, with their contents' hash:
    // that very file isn't checked again; anything else at that path is.
    struct PutBack {
        QString path;
        qint64 size = -1;
        QString sha256;
    };
    // Oldest first.
    QList<PutBack> m_putBack;
    QSet<QString> m_waiting;
    QList<QPair<QString, uint>> m_queue;
    bool m_overflowNoted = false;
    struct Burst {
        QDateTime since;
        int count = 0;
    };
    QHash<QString, Burst> m_bursts;
public:
    static constexpr int MaxPerHour = 20;
    // As an hour passing, for the hourly allowance; tests use it.
    void forgetBursts() { m_bursts.clear(); }
    // Counts one more of a kind this hour, and gives how many so far.
    int counted(const QString &key);
private:
    bool m_scanning = false;
    qint64 m_checkedToday = 0;
    QDate m_checkedOn;
    // Secrets: what is watched, how far the audit log was read, and what
    // was already said today.
    QSet<QString> m_secretWatches;
    bool m_rulesLoaded = false;
    // Files brought back from the hourly copies this hour, by account.
    QHash<uint, QList<QDateTime>> m_brought;
    // Whose file is being brought back now: one at a time each.
    QSet<uint> m_bringing;
    bool m_secretRulesCleared = false;
    QString m_preload;
    QString m_secretsWhy;
    qint64 m_auditAt = -1;
    QHash<QString, QDate> m_said;
    QTimer *m_poll = nullptr;
    QTimer *m_audit = nullptr;
    bool m_checking = false;
    // The firewall, remote login and tightening switches, as last read.
    QJsonObject readSwitches() const;
    static constexpr qint64 SwitchesFor = 30000;
    mutable QJsonObject m_switches;
    mutable QElapsedTimer m_switchesRead;
    // Upkeep: each open warning's alert by what it is about ("service:x",
    // "copies", "drive:/dev/x", "update-cut"); those the person said Got it
    // to, until they clear; and each drive's errors already said.
    QJsonObject m_upkeepOpen;
    QSet<QString> m_upkeepKept;
    QJsonObject m_driveSaid;
    QTimer *m_upkeep = nullptr;
    QElapsedTimer m_running;
};

} // namespace splitrock::reg
