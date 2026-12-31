// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Chore.h"
#include "core/Backups.h"

#include <optional>
#include <functional>

#include <QDateTime>
#include <QMap>
#include <QVariantList>

namespace splitrock {

struct BatteryReading;

// The Health check card: a look over the computer that only reads. Whether
// every service started, the space left, what the drive and the battery
// report, when it was last updated, the newest restore point, settings files
// waiting beside the person's own, apps that crashed this week, a restart an
// update waits for, the package manager's list of what is installed, and
// downloads left unopened for months, and the backup to another drive, where
// one is set up. Each is
// good, worth a look, or a problem, with the card that helps, or a description
// of the problem the person can copy to ask someone for help.
//
// Core looks the same way once a week (docs/CORE.md § Health) and speaks of
// new problems; the card itself looks each time it opens.
//
// Its stages: looking, turning (an entry of what starts at sign-in is being
// turned off) and done.
class HealthCheck : public Chore
{
    Q_OBJECT
    // Each: id, title, state (good, warn or bad), detail, action (update,
    // space, restore, restart, downloads, start-off, backup, ask or empty),
    // actionLabel and question, which for start-off is the entry to turn off,
    // mark, set where the person may say "Got it", and seen.
    Q_PROPERTY(QVariantList items READ itemList NOTIFY changed)
    // How many are worth a look or a problem.
    Q_PROPERTY(int attention READ attention NOTIFY changed)
    Q_PROPERTY(QString lastChecked READ lastChecked NOTIFY changed)
    // How turning an entry off went, until the next look the person asks for.
    Q_PROPERTY(QString said READ said NOTIFY changed)
    // Whether Core looks by itself each week: its Health topic is switched on.
    Q_PROPERTY(bool watched READ watched NOTIFY changed)

public:
    struct Item {
        QString id;
        QString title;
        QString state;
        QString detail;
        QString action;
        QString actionLabel;
        QString question;
        // What it stands on, where the person may leave it as it is ("Got
        // it"): seen, it is nothing to look at until this changes. Empty where
        // a Helper puts it right, for a drive that is failing and for a battery
        // that reports a fault.
        QString mark = {};
        // The person has seen it.
        bool seen = false;
        QVariantMap toMap() const;
        static Item fromMap(const QVariantMap &map);
    };

    explicit HealthCheck(QObject *parent = nullptr);

    bool busy() const override;
    QList<Item> items() const { return m_items; }
    QVariantList itemList() const;
    int attention() const;
    QString lastChecked() const;
    bool watched() const;

    // What to paste in a forum or send to a friend for one problem: its
    // question, then what this computer is.
    Q_INVOKABLE QString helpText(const QString &question) const;
    static QString helpText(const QString &question, const QString &computer);
    // This computer in a few lines: its maker and model, its system, its
    // Linux kernel and Plasma's version, where each is known.
    static QString aboutThisComputer();

    QString said() const { return m_said; }

    static constexpr QLatin1StringView StartOff{"start-off"};
    // Opens the card and looks.
    Q_INVOKABLE void check();
    // For a person who tapped "Turn it off" beside this entry in a list
    // elsewhere: once the look under way ends, that one is turned off, where
    // the look found it, and no other. Only that button leads here, never
    // words typed or a model's.
    void thenTurnOff(const QString &entry);
    // Turns off an entry this look found that starts a program that is gone,
    // and looks again.
    Q_INVOKABLE void turnOff(const QString &entry);
    // "Got it" beside something no Helper puts right: it stays in the list as
    // seen and counts no more, here or in Core, until it changes. Nothing on
    // the computer is touched. unsee takes that back.
    Q_INVOKABLE void see(const QString &id);
    Q_INVOKABLE void unsee(const QString &id);
    // What was seen, by item, as its mark was then.
    static QMap<QString, QString> seen();
    // Opens the person's Downloads folder in the file manager.
    Q_INVOKABLE void openDownloads();
    // Looks without opening the card, when the last look is a day old.
    void checkIfDue();
    // Looks without opening the card, now.
    void lookQuietly() { look(false); }

    // A few words for one of Core's tiles saying what the check noticed,
    // or empty when the item needs nothing.
    static QString tile(const Item &item);

    // warnBelow is the free space, in GB, the person chose to be told at, or 0
    // (core/Notice.h): the Space row turns worth a look where Core first says so.
    static QList<Item> readLook(const QString &output, const QDateTime &now = QDateTime::currentDateTime(),
                                int warnBelow = 0, const QMap<QString, QString> &seen = {});

    // The Battery row for what the battery reports: good, or a problem to
    // copy for help when it is worn under BatteryWornBelow or reports a
    // fault. Nothing when it reports nothing usable.
    static std::optional<Item> batteryItem(const BatteryReading &battery);
    // The look's battery section, read in-process from the kernel's power
    // supply folder or UPower (app/Battery.h), appended to the script's
    // output before it is read.
    static QString batteryLook();

    // The look's security section: the register's last weekly security
    // check (docs/REGISTER.md § The weekly check), as "index days warnings",
    // then one warning a line. Empty when the register isn't running.
    static QString securityLook();
    static QString securitySection(const QString &state, const QDateTime &now);
    // The look's section on waiting updates: how many Core last counted, from
    // what it keeps (core/Core.h), or nothing where that is over two days old.
    static QString waitingLook(const QString &core = {}, const QDateTime &now = QDateTime::currentDateTimeUtc());

    // The look's backup section, from the note the backup keeps
    // (core/Backups.h): its state, then its words. Empty when none is set up.
    static QString backupLook(int notice);
    static QString backupSection(const core::BackupFact &fact);

    // The look itself: a script that only reads, run as the person.
    static QString defaultLookScript();
    // Whether a look's output came through to its end.
    static bool lookFinished(const QString &output);
    // What a look found, as lines of plain text: problems first, each with its
    // state, title and detail.
    static QString report(const QList<Item> &items);
    // The same, for Core: one line per item, its state (good, look or
    // problem), id, title and detail, separated by tabs.
    static QString facts(const QList<Item> &items);
    // Keeps a look as the last one, whoever made it, so the Health check and
    // Core never tell two answers.
    static void keep(const QList<Item> &items, const QDateTime &at);
    // Core's settings file on this computer.
    static QString coreSettings();

    // What turns an entry off (repair/Repairs.h), which looks at it again
    // itself; done gets whether it went, and what to say.
    using TurnOff = std::function<void(const QString &entry, const std::function<void(bool ok, const QString &said)> &done)>;
    void setTurnOff(TurnOff turnOff) { m_turnOff = std::move(turnOff); }

    void setLookScript(const QString &script) { m_lookScript = script; }
    // The battery section a look appends, in place of reading the computer's.
    void setBatteryLook(std::function<QString()> look) { m_batteryLook = std::move(look); }
    // The security section a look appends, in place of asking the register.
    void setSecurityLook(std::function<QString()> look) { m_securityLook = std::move(look); }
    // The backup section a look appends, in place of reading the note.
    void setBackupLook(std::function<QString()> look) { m_backupLook = std::move(look); }
    // Core's settings file, where its Health topic is switched off.
    void setCoreSettings(const QString &path) { m_coreSettings = path; }

Q_SIGNALS:
    // A look the person asked for has ended, as facts() writes it.
    void looked(const QString &facts);

private:
    void look(bool open);
    // The last look's output read once more, after something was seen.
    void readAgain();

    QList<Item> m_items;
    QDateTime m_checked;
    int m_lastAttention = -1;
    bool m_quiet = false;
    QString m_output;
    QString m_said;
    QString m_then;
    TurnOff m_turnOff;
    QString m_lookScript;
    std::function<QString()> m_batteryLook;
    std::function<QString()> m_securityLook;
    std::function<QString()> m_backupLook;
    QString m_coreSettings;
};

} // namespace splitrock
