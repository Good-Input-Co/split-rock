// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QStringList>

#include <functional>
#include <optional>

class QProcess;

namespace splitrock {

// One of Split Rock's own upkeep cards: updating the computer, freeing up
// space, installing an app, restore points and the health check
// (docs/DECISIONS.md, Upkeep has cards of its own).
//
// Each looks first, as the person, and changes nothing until the person taps
// the card's button. What it does then is fixed in Split Rock, never written by
// an assistant; what needs the administrator goes through the system's own
// password prompt, once for the whole job, as one of the named jobs of
// split-rock-admin, the only program Split Rock runs as the administrator
// (app/Admin.h). This is the part they share: the
// stage the card shows, the programs it runs, and the line it reports progress
// on.
class Chore : public QObject
{
    Q_OBJECT
    // Empty while the card is closed; otherwise the card's own stages.
    Q_PROPERTY(QString stage READ stage NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(int done READ done NOTIFY progressChanged)
    Q_PROPERTY(int total READ total NOTIFY progressChanged)
    Q_PROPERTY(QString now READ now NOTIFY progressChanged)
    Q_PROPERTY(QString log READ log NOTIFY progressChanged)
    // The last change ended its wait but carries on by itself in the
    // register: its card says so calmly, not as a failure.
    Q_PROPERTY(bool carryingOn READ carryingOn NOTIFY changed)
    // Whether this computer takes restore points at all, so a card promises
    // one only where there is one.
    Q_PROPERTY(bool takesPoints READ takesPoints NOTIFY changed)
    // Where the last change stopped because no restore point could be taken:
    // "failed" (or "full", the drive has no room for one), then "repairing",
    // "repaired" or "unrepaired" once the person asks for the repair. Empty
    // otherwise.
    Q_PROPERTY(QString pointsState READ pointsState NOTIFY changed)
    // What the repair came to, in words.
    Q_PROPERTY(QString pointsNote READ pointsNote NOTIFY changed)

public:
    // Called just before the job changes anything, with its title and how to
    // undo it, to write it in the notebook first. False, with why, stops it.
    using WriteDown = std::function<bool(const QString &id, const QString &title, const QString &undo, QString *error)>;
    // Called when the job finished, ok or not, with what to tell the
    // assistant.
    using Report = std::function<void(const QString &id, bool ok, const QString &shown, const QString &report)>;

    explicit Chore(QObject *parent = nullptr);
    ~Chore() override;

    QString stage() const { return m_stage; }
    int done() const { return m_done; }
    int total() const { return m_total; }
    QString now() const { return m_now; }
    QString log() const { return m_log; }
    // What was printed, fit to be shown to someone else: the person's own
    // folder and name, and all of an address after its host, are left out.
    Q_INVOKABLE QString logToShare() const;
    static QString toShare(QString text, const QString &home, const QString &key = QString());
    // The person's key in Shuffle's update address, from pacman's own list of
    // it; empty where there is none.
    static QString updateKey(const QString &source);
    bool carryingOn() const { return m_carryingOn; }
    bool takesPoints() const;
    QString pointsState() const { return m_points; }
    QString pointsNote() const { return m_pointsNote; }
    // Looking, or making a change: no other change starts.
    virtual bool busy() const;

    // Busy only looking: nothing changes, so it can stop at any moment.
    virtual bool onlyLooking() const;
    // Busy with what goes on when its card closes, and shows again with it.
    virtual bool carriesOn() const { return false; }
    // What the window's own close button asks.
    Q_INVOKABLE bool canClose() const { return !busy() || onlyLooking() || carriesOn(); }

    // Closes the card, stopping a look; never while it makes a change.
    Q_INVOKABLE virtual void close();
    // Asks the desktop's own restart prompt.
    Q_INVOKABLE void restart();
    Q_INVOKABLE void openLink(const QString &link);
    // The person's answers when no restore point could be taken: repair them,
    // make the same change without one, or, repaired, make it again.
    Q_INVOKABLE void repairPoints();
    Q_INVOKABLE void carryOnWithout();
    Q_INVOKABLE void tryAgain();

    void setWriteDown(WriteDown writeDown) { m_writeDown = std::move(writeDown); }
    void setReport(Report report) { m_report = std::move(report); }
    // Tests run with no password prompt: what needs the administrator runs as
    // the test.
    void setElevate(const QStringList &program) { m_elevate = program; }
    // The program that holds the administrator's jobs; tests give the one in
    // the source, or a stand-in.
    void setAdmin(const QStringList &program) { m_admin = program; }
    // Whether the computer takes restore points; tests say, otherwise the
    // computer is looked at.
    void setTakesPoints(bool takes) { m_takesPoints = takes; }
    // Where the administrator's jobs write their logs, without the password
    // prompt; /var/log otherwise.
    void setLogFolder(const QString &folder) { m_logs = folder; }
    // The register's client, and the jobs it carries: tests give a stand-in
    // and the list; otherwise the installed client, and the list the running
    // register gives.
    void setRegister(const QStringList &client, const QStringList &carries)
    {
        m_register = client;
        m_carries = carries;
        m_askRegister = false;
    }

    // A line of pacman's output: what the card says it is doing now, the
    // count it changes, or nothing when the line says neither.
    struct Step {
        QString now;
        // The package it is about, where the line names one.
        QString name;
        int total = -1;
        bool counts = false;
    };
    static Step pacmanStep(const QString &line, int done, int total);
    // Why a job that needed the administrator failed, in plain words, from
    // its output and exit code. what names the job, as "The update".
    static QString whyFailed(const QString &output, int exitCode, const QString &what);
    // The suite's own parts, which wait for Shuffle's own build.
    static bool suitePart(const QString &name);
    // What a hold waits for, in a person's words.
    static QString heldForName(const QString &holder, bool shuffle);
    // The administrator's jobs that only look, which change nothing.
    static bool readOnlyJob(const QString &job);
    // "1.2 GB", "340 MB", from a size in kilobytes.
    static QString size(qint64 kb);
    // An output read as "@@ name" sections, each the lines under it with the
    // blank ones left out.
    static QMap<QString, QStringList> sections(const QString &output);
    // The lines of a look that say, under "@@ returns", which restore point
    // every start goes to by itself since an update was cut off; nothing
    // where none does. inputOS only.
    static QString returnsScript();

Q_SIGNALS:
    void changed();
    void progressChanged();

protected:
    void setStage(const QString &stage);
    void setNow(const QString &now);
    void setProgress(int done, int total);
    void clearProgress();
    void appendLog(const QString &line);
    // Runs a program; timeLimit in milliseconds, or none when 0 or less.
    // exitCode is -1 when it crashed or was stopped, -2 when it couldn't
    // start, as when the program is empty.
    // At its time limit only the program itself is stopped, so a fetch it
    // started finishes by itself and clears its own lock; with
    // WholeGroup, as for a look that fetches nothing, everything it started
    // goes with it.
    enum class AtTimeLimit { ProgramOnly, WholeGroup };
    void run(const QStringList &program, int timeLimit, std::function<void(int exitCode, const QString &output)> done,
             std::function<void(const QString &line)> eachLine = {}, AtTimeLimit atLimit = AtTimeLimit::ProgramOnly);
    // A script run as the person, with its arguments.
    QStringList asPerson(const QString &script, const QStringList &arguments = {}) const;
    // One of split-rock-admin's read-only jobs, run as the person: no
    // password, and it can change nothing.
    QStringList asPersonJob(const QString &job, const QStringList &arguments = {}) const
    {
        return m_admin + QStringList{job} + arguments;
    }
    // One of split-rock-admin's named jobs, run as the administrator through
    // the system's prompt; empty when the helper can't be trusted.
    QStringList asAdmin(const QString &job, const QStringList &arguments = {}) const;
    bool writeDown(const QString &id, const QString &title, const QString &undo, QString *error);
    void report(const QString &id, bool ok, const QString &shown, const QString &report);
    // all: with everything it started, as for a look.
    void stopRunning(bool all = false);
    // Makes the change that stopped again, from the start.
    virtual void again() {}
    // 1 to take a restore point first, 0 when the person said to go on
    // without one: that holds for the one change they said it about.
    QString snap() const { return m_without ? QStringLiteral("0") : QStringLiteral("1"); }
    // Whether the change being made has a restore point to go back to.
    bool pointed() const { return takesPoints() && !m_without; }
    void setPoints(const QString &points);
    // Restore points are being repaired: busy, whatever the card's stage.
    bool repairing() const { return m_points == QLatin1String("repairing"); }

    QStringList m_elevate{QStringLiteral("pkexec")};
    QStringList m_admin;
    QString m_logs;
    QStringList m_register;
    QStringList m_carries;
    bool m_askRegister = true;

private:
    QString m_stage;
    int m_done = 0;
    int m_total = 0;
    QString m_now;
    QString m_log;
    QProcess *m_process = nullptr;
    // Counts what was started and stopped, so nothing late answers.
    int m_runs = 0;
    WriteDown m_writeDown;
    Report m_report;
    bool m_carryingOn = false;
    std::optional<bool> m_takesPoints;
    QString m_points;
    QString m_pointsNote;
    bool m_without = false;
};

} // namespace splitrock
