// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "register/Authority.h"
#include "register/Record.h"

#include <QDBusConnection>
#include <QDBusContext>
#include <QDate>
#include <QHash>
#include <QJsonObject>
#include <QDateTime>
#include <QObject>
#include <QSet>
#include <QStringList>

class QDBusServiceWatcher;

class QTimer;

namespace splitrock::reg {

class Protector;
struct Job;

// The register: the one program that changes the system for Split Rock, as a
// system service that runs before anyone signs in (docs/REGISTER.md).
//
// It runs only its own named jobs (Jobs.h), each after polkit allowed the
// caller that job's action, so the password prompt is still the system's own
// and says what the job is for. Every change is written in the record before
// it starts and when it ends. One change runs at a time; a job that only
// reads runs beside it. Protector's jobs come here too, so only the register
// can change Protector (tamper protection).
class Register : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.carlsonjm.splitrock.Register1")

public:
    static constexpr char Service[] = "io.github.carlsonjm.splitrock.Register";
    static constexpr char Path[] = "/Register";
    static constexpr char Interface[] = "io.github.carlsonjm.splitrock.Register1";
    static constexpr uint Version = 1;

    struct Options {
        // split-rock-admin, and what runs it, such as the stand-in in tests.
        QStringList admin;
        // Where split-rock-admin writes its logs; its own default when empty.
        QString logs;
        // The register's settings: which Helper jobs it carries, so far.
        QString settings;
        // How long a job may run before it is stopped, in milliseconds.
        int timeLimit = 3 * 60 * 60 * 1000;
        // Where each running change keeps its output and, once it ends, its
        // exit code: a change runs on its own, outside the register, so a
        // restart of the register never stops it (docs/REGISTER.md § A change
        // outlives the register).
        QString jobs;
        // What runs a change on its own: this program's "job" mode, started
        // by systemd as a unit of its own on a real computer, or directly in
        // a test.
        QStringList wrapper;
        QStringList launch;
        // What holds off shutdown and sleep while a change runs; none when empty.
        QStringList inhibit;
        // The kernel's command line, which says whether the computer was
        // started from a restore point.
        QString cmdline = QStringLiteral("/proc/cmdline");
    };

    Register(Record *record, Authority *authority, Options options, QObject *parent = nullptr);

    bool publish(QDBusConnection bus);
    void setProtector(Protector *protector);

    // Which Helper jobs the Helpers send here, the rest still going through
    // the password prompt to split-rock-admin directly: each moves once it
    // passed on a real computer (docs/REGISTER.md § Moving the Helpers' jobs).
    QStringList carried() const;

public Q_SLOTS:
    Q_SCRIPTABLE uint ProtocolVersion() const { return Version; }
    // Starts a job by name for the caller; answers its ticket at once. Its
    // output comes as Line, and its end as Finished, to the caller alone.
    Q_SCRIPTABLE QString Start(const QString &job, const QStringList &arguments);
    Q_SCRIPTABLE QStringList Carries() const;
    // The record of the last `days` days that the caller may read, as JSON:
    // their own entries and the whole computer's.
    Q_SCRIPTABLE QString Entries(int days) const;
    // Protector's state as the caller may see it, as JSON.
    Q_SCRIPTABLE QString State() const;
    // Protector's open alerts for the caller, as JSON.
    Q_SCRIPTABLE QString Alerts() const;
    // The caller wants Protector's alerts as they happen, as Alert.
    Q_SCRIPTABLE void Watch();

Q_SIGNALS:
    Q_SCRIPTABLE void Line(const QString &ticket, const QString &line);
    Q_SCRIPTABLE void Finished(const QString &ticket, int exitCode);
    Q_SCRIPTABLE void Alert(const QString &alert);

public:
    // Sends an alert to every watcher who may see it; Protector calls it.
    void sendAlert(const QJsonObject &alert);

private:
    struct Run {
        QString ticket;
        QString caller;
        uint uid = 0;
        QString job;
        QStringList arguments;
        QString title;
        // What the record and What changed call it, when it isn't the
        // prompt's words: "Deleted eicar.com for good".
        QString done;
        // Whose the row is in the record: everyone's (-1), or, when it names
        // one person's file, theirs.
        int owner = -1;
        bool readOnly = false;
        QString output;
        int pre = -1;
        int post = -1;
        // A change running on its own: its folder, how far its output has
        // been read, and when it began.
        QString folder;
        qint64 read = 0;
        QDateTime began;
        bool stopping = false;
    };

    void authorize(Run run, const Job &job);
    void begin(Run run, const Job &job);
    // Writes a note's one line, with no job run and no change held up.
    void note(const Run &run, const Job &job);
    void line(Run &run, const QString &text);
    void finish(const Run &run, int exitCode);
    // Runs a change on its own and follows it; a change found running at
    // start is followed the same way.
    void launch(Run &run);
    void follow(const QString &ticket);
    // Whether the change's own process still runs.
    static bool alive(const QString &folder);
public:
    // When pam_faillock lets this account try again (seconds since the
    // epoch), from `faillock --user` and faillock.conf; 0 when it isn't
    // locked, -1 when only an administrator can lift the lock.
    static qint64 lockedUntil(const QString &tally, const QString &conf, qint64 now);
private:
    // A change the register was running when it stopped: followed on if it
    // still runs, ended with its code if it ended, or else interrupted.
    void resume(const QJsonObject &entry);
    void send(const QString &destination, const QString &signal, const QVariantList &arguments);
    // The caller's account; NoUid when it can't be told, which is refused.
    static constexpr uint NoUid = uint(-1);
    uint callerUid() const;
    // Refuses the call, as a bus error, when the caller can't be told.
    bool known(uint uid) const;
    // Asks waiting for the password prompt, by account: at most a few at a
    // time, so no one can queue prompts or fill anything without a password.
    QHash<uint, int> m_asking;
    // Read-only jobs running at once, by account.
    static constexpr int MaxLooks = 2;

    // Notes written today, by account. A note asks for no password, so only
    // so many a day may cost the record a line.
    static constexpr int NotesADay = 20;
    QDate m_notesDay;
    QHash<uint, int> m_notes;

    Record *m_record;
    Authority *m_authority;
    Options m_options;
    Protector *m_protector = nullptr;
    QDBusConnection m_bus{QString()};
    QDBusServiceWatcher *m_watching = nullptr;
    QHash<QString, uint> m_watchers;
    QHash<QString, Run> m_runs;
    QHash<QString, QTimer *> m_following;
    QString m_change;
};

} // namespace splitrock::reg
