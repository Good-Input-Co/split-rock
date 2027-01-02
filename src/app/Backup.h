// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Chore.h"

#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QVariantList>

#include <functional>

namespace splitrock {

// The Backup card: the person's files kept on another drive, and brought back
// from it, here or on a new computer (docs/BACKUP.md).
//
// split-rock-backup does the work, as the person, and answers in lines of
// JSON; this shows what it found, holds what is ticked, and runs it. The
// daily backup is the system's timer, not this card, which only shows how it
// went.
//
// The password goes from the card's field to that program and nowhere else.
// It is never written down or logged. While files are brought back on a new
// computer it is held in memory, since each step there asks for it, and
// forgotten when the card closes or goes back.
//
// Its stages: looking; none and password (setting up), starting; running;
// home, safe, away, cut, full, damaged (how the backup is); closing, making,
// checking, change, changing, ending (asked to stop for good), stopping; found, open, opening (a backup from elsewhere);
// pick, bringing, back, undoing; or failed.
class Backup : public Chore
{
    Q_OBJECT
    // The drives a backup could go on: device, title, size, detail, picked
    // and ok.
    Q_PROPERTY(QVariantList drives READ drives NOTIFY changed)
    // The drive the card is about, by its name.
    Q_PROPERTY(QString drive READ drive NOTIFY changed)
    // What goes in: name, icon, files, size, fresh (what is new since the
    // last backup) and state (done, now or empty).
    Q_PROPERTY(QVariantList parts READ parts NOTIFY changed)
    // How much there is to back up, in words; empty until it is counted.
    Q_PROPERTY(QString needed READ needed NOTIFY changed)
    // Another drive is being picked in place of the one there is.
    Q_PROPERTY(bool replacing READ replacing NOTIFY changed)

    // The last finished backup: its day ("today", "Thursday, December 24"),
    // its time, its size, and how many days ago; -1 when there is none.
    Q_PROPERTY(QString lastDay READ lastDay NOTIFY changed)
    Q_PROPERTY(QString lastTime READ lastTime NOTIFY changed)
    Q_PROPERTY(QString lastSize READ lastSize NOTIFY changed)
    Q_PROPERTY(int lastDays READ lastDays NOTIFY changed)
    // The drive is plugged in and open.
    Q_PROPERTY(bool here READ here NOTIFY changed)
    // What has just happened, for the card to say once.
    Q_PROPERTY(QString note READ note NOTIFY changed)
    Q_PROPERTY(bool noteBad READ noteBad NOTIFY changed)
    // Files the last backup couldn't read.
    Q_PROPERTY(QStringList missed READ missed NOTIFY changed)
    // When every file was last checked, in words.
    Q_PROPERTY(QString checkedWords READ checkedWords NOTIFY changed)
    // The backup's dates, the newest first: date, title, detail and day.
    Q_PROPERTY(QVariantList dates READ dates NOTIFY changed)
    // The drive's room: in words, and as shares of the whole.
    Q_PROPERTY(QString freeWords READ freeWords NOTIFY changed)
    Q_PROPERTY(QString roomWords READ roomWords NOTIFY changed)
    Q_PROPERTY(double backupShare READ backupShare NOTIFY changed)
    Q_PROPERTY(double otherShare READ otherShare NOTIFY changed)
    // What on the drive isn't the backup's.
    Q_PROPERTY(QString otherWords READ otherWords NOTIFY changed)
    // The oldest dates Make room takes out; none when there is only one.
    Q_PROPERTY(QVariantList oldest READ oldest NOTIFY changed)
    // A first backup that can't fit: how much it needs and there is.
    Q_PROPERTY(QString shortWords READ shortWords NOTIFY changed)
    // Files a check found damaged: title, detail.
    Q_PROPERTY(QVariantList lost READ lost NOTIFY changed)
    // How far one cut short had got: "98 of 212 GB"; empty when not known.
    Q_PROPERTY(QString reachedWords READ reachedWords NOTIFY changed)

    // While a job runs: 0 to 1, "43 GB of 212 GB" and "About 12 min left".
    Q_PROPERTY(double share READ share NOTIFY progressChanged)
    Q_PROPERTY(QString progressWords READ progressWords NOTIFY progressChanged)
    Q_PROPERTY(QString leftWords READ leftWords NOTIFY progressChanged)
    // It is the first backup, and it was started by the daily timer, so this
    // card can't stop it.
    Q_PROPERTY(bool first READ first NOTIFY changed)
    Q_PROPERTY(bool cameOut READ cameOut NOTIFY changed)
    Q_PROPERTY(bool elsewhere READ elsewhere NOTIFY changed)

    // A backup found on a drive: its name, "Last backed up today", and
    // whether it is another computer's.
    Q_PROPERTY(QString foundName READ foundName NOTIFY changed)
    Q_PROPERTY(QString foundDetail READ foundDetail NOTIFY changed)
    // Every backup found, the newest first, to pick one from: title, detail,
    // backup and picked.
    Q_PROPERTY(QVariantList backups READ backups NOTIFY changed)
    // This computer has a backup of its own, and that isn't what files are
    // being brought back from.
    Q_PROPERTY(bool hasOwn READ hasOwn NOTIFY changed)
    // How many times the password was wrong.
    Q_PROPERTY(int wrong READ wrong NOTIFY changed)

    // Bringing back: the date picked, in words, and its rows: path, title,
    // detail, size, icon, folder, ticked (0 no, 1 partly, 2 yes), open and
    // depth.
    Q_PROPERTY(QString dateWords READ dateWords NOTIFY changed)
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    // What is ticked, in words, once its size is known.
    Q_PROPERTY(QString chosenSize READ chosenSize NOTIFY changed)
    Q_PROPERTY(bool anything READ anything NOTIFY changed)
    // Onto a computer whose backup this isn't.
    Q_PROPERTY(bool newComputer READ newComputer NOTIFY changed)
    // Once back: the folders (title, detail, icon, path), the files put
    // beside one that was here, those that couldn't be read, and the folder
    // of settings of its own, if any.
    Q_PROPERTY(QVariantList places READ places NOTIFY changed)
    Q_PROPERTY(QVariantList beside READ beside NOTIFY changed)
    Q_PROPERTY(QStringList missing READ missing NOTIFY changed)
    // The folders here that couldn't be written to, so what belongs in them
    // stayed in the backup.
    Q_PROPERTY(QStringList shut READ shut NOTIFY changed)
    Q_PROPERTY(QString aside READ aside NOTIFY changed)
    Q_PROPERTY(int brought READ brought NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    // The backup files came from is this computer's from now on.
    Q_PROPERTY(bool kept READ kept NOTIFY changed)
    // Why the last step didn't happen, in words.
    Q_PROPERTY(QString why READ why NOTIFY changed)
    // A backup, or a check of every file, goes on with the card closed. How
    // far it is, in a word.
    Q_PROPERTY(bool behind READ behind NOTIFY changed)
    Q_PROPERTY(QString behindWords READ behindWords NOTIFY progressChanged)

public:
    explicit Backup(QObject *parent = nullptr);
    ~Backup() override;

    bool busy() const override;
    bool carriesOn() const override;
    void close() override;

    QVariantList drives() const;
    QString drive() const;
    QVariantList parts() const;
    QString needed() const;
    bool replacing() const { return m_replacing; }
    QString lastDay() const;
    QString lastTime() const;
    QString lastSize() const;
    int lastDays() const;
    bool here() const { return m_status.value(QStringLiteral("here")).toBool(); }
    QString note() const { return m_note; }
    bool noteBad() const { return m_noteBad; }
    QStringList missed() const;
    QString checkedWords() const;
    QVariantList dates() const;
    QString freeWords() const;
    QString roomWords() const;
    double backupShare() const;
    double otherShare() const;
    QString otherWords() const;
    QVariantList oldest() const;
    QString shortWords() const;
    QVariantList lost() const;
    QString reachedWords() const;
    double share() const { return m_total > 0 ? qBound(0.0, m_done / m_total, 1.0) : 0; }
    QString progressWords() const;
    QString leftWords() const;
    bool cameOut() const { return m_status.value(QStringLiteral("failed")).toString() == QLatin1String("unplugged"); }
    bool first() const { return !m_status.value(QStringLiteral("last")).isObject(); }
    bool elsewhere() const { return m_elsewhere; }
    QString foundName() const;
    QString foundDetail() const;
    QVariantList backups() const;
    bool hasOwn() const { return !m_status.isEmpty(); }
    int wrong() const { return m_wrong; }
    QString dateWords() const;
    QVariantList items() const;
    QString chosenSize() const;
    bool anything() const { return !m_chosen.isEmpty(); }
    bool newComputer() const { return m_newComputer; }
    QVariantList places() const;
    QVariantList beside() const;
    QStringList missing() const;
    QStringList shut() const;
    QString aside() const { return m_came.value(QStringLiteral("aside")).toString(); }
    int brought() const { return m_came.value(QStringLiteral("brought")).toInt(); }
    bool canUndo() const { return !m_came.value(QStringLiteral("id")).toString().isEmpty(); }
    bool kept() const { return m_kept; }
    QString why() const { return m_why; }
    bool behind() const { return !m_behind.isEmpty(); }
    QString behindWords() const;

    // Looks at how the backup is, and opens its drive where it is in but not
    // open.
    Q_INVOKABLE void check();
    // Setting one up: the drive picked, on to its password, and the start.
    Q_INVOKABLE void pickDrive(const QString &device);
    Q_INVOKABLE void next();
    // Whether the picked drive holds a backup to get files back from.
    Q_INVOKABLE void lookOnDrive();
    Q_INVOKABLE void start(const QString &password);
    // Back to the step before, or to how things are.
    Q_INVOKABLE void back();
    Q_INVOKABLE void backUp();
    // Stops the backup, the check or the bringing back that is under way.
    Q_INVOKABLE void stop();
    Q_INVOKABLE void unplug();
    Q_INVOKABLE void makeRoom();
    Q_INVOKABLE void checkEveryFile();
    Q_INVOKABLE void useAnother();
    Q_INVOKABLE void askNewPassword();
    Q_INVOKABLE void changePassword(const QString &password);
    // No more backups from this computer. What is on the drive stays, or is
    // deleted with it while the drive is in.
    Q_INVOKABLE void askToEnd();
    Q_INVOKABLE void end(bool withFiles);
    // A backup from elsewhere: which one, on to its password, and opening it.
    Q_INVOKABLE void pickBackup(const QString &backup);
    // The other backups on the drive this computer's own is on.
    Q_INVOKABLE void showOthers();
    Q_INVOKABLE void getThemBack();
    Q_INVOKABLE void open(const QString &password);
    Q_INVOKABLE void notThese();
    Q_INVOKABLE void pickDate(const QString &date);
    // Ticks one thing to bring back, or opens a folder to see inside.
    Q_INVOKABLE void toggle(const QString &path);
    Q_INVOKABLE void lookInside(const QString &path);
    Q_INVOKABLE void bringBack();
    Q_INVOKABLE void undo();
    // The backup files came from becomes this computer's.
    Q_INVOKABLE void keepGoing();
    Q_INVOKABLE void show(const QString &path);
    // The damaged files, a line each, to copy.
    Q_INVOKABLE QString lostText() const;

    // What runs in place of split-rock-backup: the program and its first
    // arguments.
    void setProgram(const QStringList &program) { m_program = program; }

    // "today", "yesterday", "Thursday, December 24", "December 24, 2025".
    static QString dayWords(const QDateTime &time, const QDateTime &now = QDateTime::currentDateTime());

private:
    using Answer = std::function<void(const QJsonObject &)>;
    // Runs split-rock-backup to its last line. A job is the one thing the
    // card is doing; a look beside it is dropped as soon as the card moves on.
    void ask(const QStringList &arguments, const Answer &done, const QString &secret = QString(), bool look = false);
    void moved(const QJsonObject &line);
    void moveOn(const QString &stage);
    void dropLooks();
    void fail(const QJsonObject &answer);
    void readStatus();
    void settle();
    void openPicked(bool look);
    void sayTrouble();
    void findDrives(bool quietly);
    // The backups in each of these folders, all together.
    void findBackups(const QStringList &folders, const std::function<void(const QJsonArray &)> &done);
    void offer(const QJsonArray &found);
    void lookForOthers();
    void measure();
    void loadDates();
    void lookIn(const QString &folder);
    void run();
    void letGo();
    bool endedBehind();
    void say(const QString &note, bool bad = false);
    void showItems();
    void forget();
    void addRows(const QString &folder, int depth, QVariantList *rows) const;
    int ticked(const QString &path) const;
    // Kilobytes in one thing of the date picked, or -1 while not known.
    qint64 weight(const QString &path) const;
    QStringList settingsPaths() const;
    QJsonObject last() const { return m_status.value(QStringLiteral("last")).toObject(); }
    QJsonObject pickedDrive() const;
    QString instead() const;
    // "pat on lakehouse", and "Last backed up today, 9:02 AM".
    static QString nameIn(const QJsonObject &backup);
    static QString lastOf(const QJsonObject &backup);

    QStringList m_program;
    QPointer<QProcess> m_job;
    QSet<QProcess *> m_looks;
    QFileSystemWatcher m_plugs;
    QTimer m_plugged;
    QTimer m_waiting;

    QJsonObject m_status;
    QJsonArray m_drives;
    QString m_device;
    // What there is to back up, as split-rock-backup counted it.
    QJsonObject m_measured;
    QJsonArray m_dates;
    double m_room = 0;
    // The drives this card opened, closed again after it.
    QStringList m_opened;
    bool m_triedOpening = false;
    bool m_replacing = false;
    bool m_elsewhere = false;
    // The copying or the checking itself runs. Its stage outlasts it by a
    // moment, while how it went is read.
    bool m_long = false;
    // The stage that goes on behind the closed card.
    QString m_behind;
    QString m_note;
    bool m_noteBad = false;
    QString m_why;
    QJsonObject m_short;

    double m_done = 0;
    double m_total = 0;
    QString m_at;
    QElapsedTimer m_clock;

    // The backups found, the newest first, and the one picked of them.
    QJsonArray m_backups;
    QJsonObject m_found;
    bool m_passedBy = false;
    int m_wrong = 0;
    QString m_secret;
    QString m_backup;
    QString m_date;
    bool m_newComputer = false;
    // The folders looked in so far, and what is in each; the ones open now;
    // how much is in each thing at the top; and what is ticked.
    QHash<QString, QJsonArray> m_inside;
    QSet<QString> m_open;
    QHash<QString, QJsonObject> m_weights;
    QSet<QString> m_chosen;
    QJsonObject m_came;
    bool m_kept = false;
};

} // namespace splitrock
