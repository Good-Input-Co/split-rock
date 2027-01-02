// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <functional>
#include <optional>

#include "app/Chore.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QStringList>
#include <QVariantMap>

namespace splitrock {

// The Update card: Split Rock's own routine for updating the whole computer,
// which the ordinary Do it card never runs (docs/DECISIONS.md, The Update card
// updates the computer).
//
// It looks first, as the person: what is waiting, each package with its old
// and new version and what it costs to download, the big desktop pieces among
// them, the news Arch posted since the last update, the power, the free space,
// and whether restore points are taken. Then, when the person taps Update, it
// looks once more, and only when the list is still the one the person read
// does it run the update through the
// system's own password prompt with a restore point before and after, keeps
// the computer awake, and is never stopped by a timer. It reads pacman's
// output as it goes for the progress the card shows. Afterwards it updates the
// person's Flatpak apps, and looks again for what needs the person: a restart,
// settings files left beside their own, and services that failed.
//
// When something installed holds part of the update back, as Shuffle does
// until its own build for a new Qt or KWin is out, the look says so before
// Update: what waits and for what, and what can go ahead now. It offers the
// apps on their own and, when pacman's own look agrees nothing of it touches
// what waits, the rest of the system with them (docs/DECISIONS.md, An update
// something holds back says so).
//
// Its stages: looking, ready, nothing, confirming, rechecking, updating, done
// or failed.
class SystemUpdate : public Chore
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap plan READ planMap NOTIFY changed)
    // Why a cut-off update couldn't be put right, when it couldn't.
    Q_PROPERTY(QString cutOffNote READ cutOffNote NOTIFY changed)
    Q_PROPERTY(QVariantMap result READ resultMap NOTIFY changed)
    // The system's packages that are in, by name, while it installs.
    Q_PROPERTY(QStringList arrived READ arrived NOTIFY progressChanged)
    // Updates waiting, system and apps together, from the last look; -1 when
    // not looked yet or they can't be listed on this computer.
    Q_PROPERTY(int waiting READ waiting NOTIFY waitingChanged)

public:
    // One package the update installs.
    struct Package {
        QString name;
        // The version installed now; empty for a package the update brings
        // new, such as a new dependency.
        QString from;
        QString to;
        // What it costs to download, in bytes; 0 when already downloaded, -1
        // when not known.
        qint64 size = -1;
        // A big piece of the desktop, such as the kernel, KDE Plasma or
        // KWin, in a person's words; empty for the rest.
        QString piece;
        // Its version moves a step, such as Plasma 6.7 to 6.8, not only a
        // fix.
        bool step = false;
        // The name people know it by, from its launcher or a well-known
        // part's; empty for one of the system's own parts.
        QString known;
        // Its launcher's icon, where it has one.
        QString icon;
    };

    struct News {
        QString title;
        QString link;
        QDateTime posted;
    };

    // What the look found, in the card's words.
    struct Plan {
        // Updates waiting from the system's own packages; -1 when they can't
        // be listed ahead on this computer.
        int system = 0;
        // The lists of what is new couldn't be fetched, such as with no
        // network: nothing is known, which is not that nothing is waiting.
        bool unfetched = false;
        // pacman's lock was left by an update or install that was cut off:
        // nothing installs until it is cleared.
        bool cutOff = false;
        // It left a package half changed: pacman refuses to update or
        // reinstall that one, so only a restore point puts it right.
        bool halfway = false;
        // inputOS starts this restore point, from before the cut-off update,
        // at every start until it is kept; 0 where nothing does.
        int returns = 0;
        // The day the last whole update began, in words; empty when not known.
        QString lastUpdate;
        // Started from a restore point to look around: an update would change
        // the real /boot, and the rest would be gone at the next start.
        bool inside = false;
        // Community (AUR) packages with a newer recipe; never part of the
        // update, each is offered on its own.
        int community = 0;
        // Flatpak apps with an update.
        int apps = 0;
        QStringList highlights;
        QStringList packages;
        // Every package the update installs, big desktop pieces first, then
        // by name.
        QList<Package> list;
        // The Flatpak apps it updates.
        QStringList appIds;
        // What the system's packages cost to download, in bytes; -1 when not
        // known.
        qint64 download = -1;
        // Shuffle is installed, and KDE Plasma or KWin moves a step: the
        // person confirms once more, as Shuffle may not start until it has
        // its own update.
        bool desktopRisk = false;
        // The list changed between the look the person read and the look
        // just before updating.
        bool changed = false;
        bool restartLikely = false;
        bool snapshots = false;
        QList<News> news;
        // Read before updating, but no reason to wait.
        QStringList warnings;
        // Reasons the update can't start now.
        QStringList blockers;
        QString plasmaFrom;
        QString plasmaTo;

        // What something installed holds back: the packages pacman says it
        // can't update yet, and every package of the update tied to them,
        // that uses them or that they use. Empty when nothing is held.
        QList<Package> held;
        // The packages that set it off, such as qt6-base.
        QStringList heldFirst;
        // What it waits for, in a person's words: "Shuffle" for the suite's
        // own parts where Shuffle is installed, else the package holding it.
        QString heldFor;
        // The rest of the update, which can go ahead without them.
        QList<Package> rest;
        // pacman's own look found the rest installs none of what is held.
        bool restOk = false;

        bool nothing() const { return system == 0 && apps == 0; }
        // Which packages at which versions, to tell whether two looks found
        // the same update.
        QStringList fingerprint() const;
        QVariantMap toMap() const;
    };

    struct Result {
        bool ok = false;
        // What went wrong, in plain words, when it failed.
        QString why;
        int installed = 0;
        int pre = -1;
        int post = -1;
        bool restart = false;
        bool appsUpdated = false;
        QStringList settingsFiles;
        QStringList failedServices;
        // Updates left waiting, and for what, when part was held back.
        int heldBack = 0;
        QString heldFor;
        // It stopped at a wrong password: nothing changed.
        bool passwordWrong = false;
        QVariantMap toMap() const;
    };

    explicit SystemUpdate(QObject *parent = nullptr);

    Plan plan() const { return m_plan; }
    QVariantMap planMap() const { return m_plan.toMap(); }
    QStringList arrived() const { return m_arrived; }
    Result result() const { return m_result; }
    QVariantMap resultMap() const { return m_result.toMap(); }
    bool busy() const override;
    bool onlyLooking() const override;
    void close() override;

    int waiting() const { return m_waiting; }

    // Opens the card and looks at what is waiting.
    Q_INVOKABLE void check();
    // The card's own fresh look and its settling, with nothing shown and
    // nothing changed, for split-rock --look update.
    void lookOnce(std::function<void(const Plan &)> done);
    // Looks at what is waiting without opening the card, for Core's tiles.
    // Only reads, as the card's own look does.
    void peek();
    // Updates, after the person tapped Update on a ready card: asks once more
    // first when the update moves the desktop a step under Shuffle, then
    // looks again and updates only when the list is the one the person read.
    Q_INVOKABLE void start();
    // Clears the lock a cut-off update left and finishes that update, with the
    // password, after the person asked; then looks at what is waiting again.
    Q_INVOKABLE void clearCutOff();
    QString cutOffNote() const { return m_cutOffNote; }
    // The person read the desktop warning and updates anyway.
    Q_INVOKABLE void confirm();
    // After a wrong password: the password window again, at once.
    Q_INVOKABLE void passwordAgain();
    // With part of the update held back: the rest of the system and the apps,
    // when pacman's own look agreed; or the apps alone.
    Q_INVOKABLE void startRest();
    Q_INVOKABLE void startApps();

    // The packages of an update held back with those pacman named, from the
    // graph the look printed: each line a package, its dependencies and what
    // it provides, separated by "|". local is what is installed now, sync
    // what the update brings; candidates are the update's packages.
    static QStringList heldClosure(const QStringList &first, const QStringList &candidates, const QStringList &local,
                                   const QStringList &sync);

    // What the look printed, read into the card's plan. now is the time the
    // news is measured against when the last update's date is unknown.
    static Plan readLook(const QString &output, const QDateTime &now = QDateTime::currentDateTime());
    // The packages an Arch news feed lists, newest first.
    static QList<News> readNews(const QString &rss);
    // A line of pacman's output, as Chore::pacmanStep reads it.
    static Step readStep(const QString &line, int done, int total) { return pacmanStep(line, done, total); }
    // Why an update failed, in plain words, from its output and exit code.
    static QString whyFailed(const QString &output, int exitCode);
    // The packages went in, but the files the computer starts from weren't made.
    static bool startFilesFailed(const QString &output);
    // Keeps or takes away the note that they are missing, by what an update
    // said, and returns whether it said they failed.
    static bool keepStartFilesNote(const QString &output);
    // The quick look the card opens on, from the lists the last fetch left.
    static QString quickLook();
    // The card's own fresh look.
    static QString fullLook();
    // What the look after the update printed.
    static void readAfter(const QString &output, Result &result);

    // Tests run the steps with scripts of their own instead of the
    // computer's: each is a /bin/sh script; the update's runs through the
    // elevate program.
    // A test's own look has no quick look before it unless it sets one.
    void setLookScript(const QString &script)
    {
        m_lookScript = script;
        m_quickScript.clear();
    }
    void setQuickLookScript(const QString &script) { m_quickScript = script; }
    void setAppsScript(const QString &script) { m_appsScript = script; }
    void setAfterScript(const QString &script) { m_afterScript = script; }
    // pacman's look at the rest of a held update; given the held packages,
    // comma-separated, as its first argument.
    void setRestScript(const QString &script) { m_restScript = script; }

Q_SIGNALS:
    // The update and everything after it finished, or failed.
    void finished(const splitrock::SystemUpdate::Result &result, const QString &output);
    void waitingChanged();
    // The lists were fetched and read, whatever they held.
    void looked();

private:
    enum class Mode { Everything, Rest, Apps };

    // Asks pacman whether the rest of a held update can go ahead, then
    // hands the plan on.
    void settle(Plan plan, std::function<void(Plan)> then);
    // The card's stage for what a look found.
    static QString stageFor(const Plan &plan);
    void look();
    void refresh();
    void settleStage();
    void afterRecheck(const QStringList &read, Plan now);
    void recheck();
    void again() override;
    void update();
    void nextArrives(const QString &name);
    void afterSystem(int exitCode, const QString &output);
    void finish(const QString &output);
    void setWaiting(const Plan &plan);

    Plan m_plan;
    Result m_result;
    QString m_id;
    QString m_output;

    QString m_lookScript;
    QString m_quickScript;
    QString m_appsScript;
    QString m_afterScript;
    QString m_restScript;
    Mode m_mode = Mode::Everything;
    int m_waiting = -1;
    QStringList m_arrived;
    QString m_arriving;
    // Between the start of the download and the first package going in, when
    // nothing says how far it has got.
    bool m_fetching = false;
    // How many packages the update brings.
    int m_count = 0;
    bool m_peeking = false;
    // The card says an earlier update left no start-up files.
    bool m_startFilesHeld = false;
    // The fresh look after the quick one is under way; a recheck asked for
    // meanwhile is answered by it, against the list read then.
    bool m_refreshing = false;
    // When the list last passed its look before an update.
    QElapsedTimer m_checkedAt;
    std::optional<QStringList> m_recheckRead;
    QString m_cutOffNote;
};

} // namespace splitrock
