// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/Attention.h"
#include "core/Automations.h"
#include "core/Devices.h"
#include "core/Health.h"
#include "core/Layouts.h"
#include "core/SavedThings.h"
#include "core/Storage.h"
#include "core/Trial.h"
#include "core/Backups.h"
#include "core/Updates.h"
#include "core/WorkspaceMemory.h"

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QVariantMap>

#include <functional>
#include <optional>

namespace splitrock::core {

// What `split-rock --look changes` prints, as the list History answers: id,
// at, day, kind, title, detail, exact, action, actionLabel and way for each.
// Nothing when it isn't that.
std::optional<QList<QVariantMap>> readHistoryLook(const QByteArray &printed);
// How a put back or an Undo ended: what to say when it didn't work, and the
// change's name in History, for its Undo; empty when nothing was changed.
struct ChangeEnd {
    bool ok = false;
    QString said;
    QString id;
};
// Reads what `split-rock --put-back` or `--undo-change` printed.
ChangeEnd readChangeEnd(const QByteArray &printed);

// Core, the front desk (docs/CORE.md): it looks at the computer on a schedule,
// writes what it saw in a logbook the person can read, and tells the desktop's
// surfaces when a fact deserves attention. It never calls a language model and
// never changes the computer: the most it does is open a card, where the
// person decides.
//
// Everything it keeps is a plain file in its folder:
//   logbook.txt    what it saw and said, and what the person did, by day
//   storage.tsv    its looks at the drive: time, size and free, in kilobytes
//   attention.ini  what it has said, so it never says it twice, and its
//                  last looks for updates and at the computer's health
// Each is cut back to the last 90 days.
class Core : public QObject
{
    Q_OBJECT

public:
    struct Hooks {
        // The drive, looked at now.
        std::function<Sample(const QDateTime &now)> look;
        std::function<QDateTime()> now = [] { return QDateTime::currentDateTimeUtc(); };
        // Whether Do Not Disturb is on.
        std::function<bool()> doNotDisturb = [] { return false; };
        // An ordinary notification, for the ticker, from one topic; tapping
        // it answers that topic with "open".
        std::function<void(const QString &topic, const QString &summary, const QString &body)> notify;
        // Opens an upkeep card by its name, such as "space", with what the
        // person typed for the cards that take it.
        std::function<void(const QString &card, const QString &query)> openCard;
        // Opens Health check to turn off this entry, and only this one.
        std::function<void(const QString &entry)> turnOff;
        // Things an install saved to a USB drive, not brought over yet.
        std::function<SavedThings()> savedThings = [] { return SavedThings(); };
        // Whether the desktop is being set up, or welcoming the person.
        std::function<Welcome()> welcome = [] { return Welcome::None; };
        // Whether KDE's settings page by that name, such as kcm_bluetooth,
        // is installed, and opening it.
        std::function<bool(const QString &page)> hasSettings = [](const QString &) { return true; };
        std::function<void(const QString &page)> openSettings;
        // Opens the notifications that came in, where the desktop keeps them:
        // on the display named, or wherever they are kept when it is empty.
        std::function<void(const QString &screen)> openNotifications;
        // Workspace Memory: asks Cards to bring back the session it offers,
        // after the person's yes or their Always; Core hears how it went
        // through broughtBack(). And tells Cards the person said not now.
        std::function<void()> bringBack;
        std::function<void()> dismissSavedSession;
        // Launches apps by their desktop file ids, as an automation the
        // person accepted does at sign-in.
        std::function<void(const QStringList &desktopIds)> openApps;
        // Opens another window of each, as New window in its menu does.
        std::function<void(const QStringList &desktopIds)> openNewWindows;
        // This sign-in, so an automation runs once in it however often Core
        // starts.
        std::function<QString()> signIn = [] { return qEnvironmentVariable("XDG_SESSION_ID"); };
        // Saved layouts: what Cards reads of the desk now, nothing without
        // Cards; and arranging a layout's groups, where armed hears what
        // Cards accepted and done how the run went.
        std::function<void(std::function<void(std::optional<CurrentDesk>)> answered)> currentLayout;
        std::function<void(const QList<LayoutGroup> &groups, std::function<void(const LayoutPlan &)> armed,
                           std::function<void(const LayoutRun &)> done)>
            arrangeLayout;
        // Whether this computer lacks an app store: Discover, Flatpak or
        // Flathub (core/AppStore.h).
        std::function<bool()> appStoreMissing = [] { return false; };
        // Whether Protector is set up on this computer: its register is
        // switched on to start with the system, or is running now. The
        // Helpers row lists Protector only then (docs/REGISTER.md).
        std::function<bool()> protectorHere = [] { return true; };
        // Whether this computer has the program that writes a problem report.
        std::function<bool()> reportHere;
        // Whether something came over from another system and is still here.
        std::function<bool()> thingsCameOver;
        // Whether the person starts afresh here, as on inputOS, where Shuffle
        // came with the system and not onto one they already used.
        std::function<bool()> startsAfresh = [] { return true; };
        // Whether this computer takes restore points.
        std::function<bool()> takesPoints = [] { return true; };
        // The running kernel, when an update removed its modules so new
        // devices such as USB drives can't start until a restart; empty
        // otherwise. And Plasma's own question about restarting.
        std::function<QString()> restartNeeded = [] { return QString(); };
        std::function<void()> promptRestart;
        // When an update changed the desktop itself (KWin, Plasma or
        // Shuffle's parts) since this sign-in, so it runs its old parts until
        // the person signs out: a mark for this sign-in, its KWin's start;
        // empty otherwise. And Plasma's own question about signing out.
        std::function<QString()> signOutNeeded = [] { return QString(); };
        std::function<void()> promptSignOut;
        // Shuffle's trial, where inputOS keeps one, read for today (core/Trial.h).
        std::function<TrialLook(const QDate &today)> trial;
        // The backup to another drive, as its program left word of it
        // (core/Backups.h).
        std::function<BackupLook()> backup;
        // Not now on its last cards: the switch to plain Plasma waits a week
        // more (inputOS's keyportal put-off). Answers whether it does.
        std::function<void(std::function<void(bool)>)> putOffSwitch;
        // Opens a web page in the person's browser, such as where to buy Shuffle.
        std::function<void(const QString &url)> openUrl;
        // Whether Shuffle is the desktop, for the notice's words.
        std::function<bool()> shuffle = [] { return false; };
        // Reads what changed on this computer lately, as the What changed
        // Helper lists it; nothing when it couldn't be read.
        std::function<void(std::function<void(const std::optional<QList<QVariantMap>> &)> answered)> readHistory;
        // A desktop's own set-up begins, or is over: what it writes is no
        // change of the person's (settings/SettingsHistory.h). False when it
        // is a change all the same, since too many were begun today.
        std::function<bool(bool begins)> desktopSetUp;
        // Puts settings back as they were, by their names in the history, or
        // undoes a change made here, by its record's name.
        std::function<void(const QStringList &ids, std::function<void(const ChangeEnd &)> ended)> putBack;
        std::function<void(const QString &record, std::function<void(const ChangeEnd &)> ended)> undoChange;
        // What the app menu calls an app, by its desktop file id.
        std::function<QString(const QString &desktopId)> appName = [](const QString &id) { return core::appName(id); };
    };

    // folder: where its files are kept. settings: the person's settings file,
    // where each topic can be switched off.
    Core(const QString &folder, const QString &settings, Hooks hooks, QObject *parent = nullptr);

    // Looks at the drive now, and speaks if a fact got worse.
    void check();
    // A look for updates, taken outside because it waits on the network; it
    // speaks if the fact got worse. A failed look leaves the last fact standing.
    void seeUpdates(const UpdatesLook &look);
    // The person's settings changed: every fact is judged again by them now,
    // the drive with a fresh look and updates from their last.
    void reconsider();
    // Whether the Updates topic is switched on, so the program knows to look.
    bool watchesUpdates() const;
    // A look at the computer's health, taken outside because it runs the
    // Health check's look; it speaks if a new problem appeared. A failed
    // look leaves the last fact standing. byPerson: the person is reading
    // this look in the Health check, so nothing more is said of it.
    void seeHealth(const HealthLook &look, bool byPerson = false);
    // The Health check looked by itself: its look, as --health-facts prints
    // it, stands in for Core's own and starts the week again.
    void healthLooked(const QString &facts);
    // The person opened what Core sees. Where the last look is older than
    // HealthReadMinutes it asks for another (healthWanted), read as it comes.
    void readHealth();
    // Somebody looked for updates, or installed them: Core looks too
    // (updatesWanted), so what it says is never behind.
    void updatesLooked();
    // The person tapped "Turn it off" beside something toLookAt lists: its
    // `entry`. False for any other. Search's typed words never come here.
    bool turnOff(const QString &entry);
    // Everything the last look found to look at, for a surface to list.
    QList<QVariantMap> toLookAt() const;
    // Whether the Health topic is switched on and its weekly look is due.
    bool healthDue() const;

    // A Windows installer arrived in the Downloads folder: Core offers, once,
    // to find the Linux version.
    void seeInstaller(const QString &fileName);

    // Protector raised an alert (docs/REGISTER.md § Protector): Core says it
    // once, in the words Protector wrote for that rule, as an ordinary
    // notification every desktop shows, and on the island when it is serious;
    // tapping opens the Protector Helper, where the person decides. Protector
    // has no switch here: only the register can quiet it.
    void seeProtector(const QVariantMap &alert);
    // Whether the Windows programs topic is on and was not told to stop.
    bool watchesDownloads() const;
    // What the Downloads folder and the Desktop hold, in kilobytes: past
    // 5 GB Core says so once on the ticker, and again only 5 GB later.
    void seeTidy(qint64 kb);
    bool watchesTidy() const;
    static constexpr qint64 TidyStepKb = 5LL * 1024 * 1024;

    // An update replaced the running kernel: Core says once on the ticker,
    // for that kernel, that a restart finishes it; a tap asks Plasma's
    // Restart question. Short of that, an update that changed the desktop
    // itself is said once a sign-in: signing out finishes it, and a tap asks
    // Plasma's Sign Out question. Looked at with each check.
    void lookAtRestart();
    // Shuffle's trial (docs/CORE.md § Shuffle trial): 14 days, 3 days and
    // the last day before it ends, and the day it ends, are news once each,
    // on the island; Not now quiets it until the next. Looked at with each
    // check.
    void lookAtTrial();
    // The backup to another drive (docs/CORE.md § Backup): a week without one,
    // or something only the person can put right, goes to the ticker; two
    // weeks, or damage, to the island. Looked at with each check.
    void lookAtBackup();
    // The backup in the Health check's answer as it is now, not as it was at
    // the last look.
    void countBackup();
    void lookAtSignOut();

    // Every device of one kind there is now. One Core has not seen before is
    // news once, at the ticker; the first time Core looks at a kind, what is
    // already there is known without a word.
    void seeDevices(DeviceKind kind, const QList<Device> &present);
    // The file systems on the drives here now, by their own numbers: opens
    // Bring your things when the drive an install saved things to is there at
    // sign-in, or goes in later.
    void seeFilesystems(const QStringList &present);
    // Asked every few seconds while openWaits(): opens the card once nothing
    // is in its way.
    void openWaiting();
    bool openWaits() const { return m_bringWaits; }
    // The card ended by itself, as when the desktop restarted under it,
    // before the person was done: it opens again, twice at most.
    void savedCardFell();
    // Whether something saved still waits for its drive.
    bool awaitsSavedThings() const;
    // Whether the Devices topic is switched on.
    bool watchesDevices() const;

    // Do Not Disturb ended, as the desktop's notifications tell it: how many
    // notifications came in meanwhile, or -1 when nothing counted them. With
    // what Core itself held back from the island, it is said once, on the
    // island; nothing is said when nothing came in. seen: it ended inside
    // the notifications themselves, where the person is already looking at
    // what came in, so there is no island. sharing: the quiet was the
    // desktop's own while the screen was shared, so the island says "While
    // you were sharing" rather than "While you were focused".
    void focusEnded(int notifications, bool seen = false, bool sharing = false);
    // The person opened the notifications: what came in is seen, and the
    // island about it goes.
    void notificationsSeen();
    bool watchesFocus() const;

    // Workspace Memory (docs/CORE.md § Workspace Memory): the session Cards
    // offers after sign-in. Core asks once, on the island, "Bring back 4
    // apps from yesterday?"; once the person chose Always, it asks Cards to
    // bring them back with no island, and the ticker says so. A session
    // already offered is not offered again.
    void seeSavedSession(const SavedSession &session);
    // Cards said how the bring-back went.
    void broughtBack(const BringBackRun &run);
    bool watchesMemory() const;
    // The person chose Always: [WorkspaceMemory] Always in the settings file.
    bool bringsBackAlways() const;
    // A session older than this is not offered.
    static constexpr int MemoryKeepDays = 14;

    // Automations (docs/CORE.md § Automations): the sets of apps Cards saw
    // opened together after sign-in. Once one has opened together
    // AutomationOfferAfter times, Core offers once, on the island, to open
    // them at each sign-in; never more than one offer at a time, and none
    // during Do Not Disturb, which leaves it for the next look.
    void seeOpenTogether(const QList<OpenSet> &sets);
    // Opens the apps of each automation switched on, once a sign-in, but
    // those already open or coming back. False when there was none to open.
    bool runAutomations(const QStringList &skip = {});
    bool watchesAutomations() const;
    QList<Automation> automations() const;

    // Saved layouts (docs/CORE.md § Layouts): named desks the person saved
    // from Search, kept in the settings file as [Layout 1] and on. Opening
    // one asks Cards to arrange it and launches what Cards names; it is
    // refused while a layout or a bring-back is under way.
    QList<Layout> layouts() const;
    // Each layout for the bus: id, name, groups (apps, names, stack) and
    // atSignIn.
    QList<QVariantMap> layoutsForBus() const;
    // The desk as Cards reads it now, with each group's app names added;
    // available is false without Cards.
    void currentLayout(std::function<void(const QVariantMap &)> answered);
    // Saves under that name, replacing a layout of the same name; its id,
    // or empty for an empty name or no groups.
    QString saveLayout(const QString &name, const QString &groupsJson, bool atSignIn);
    // False at once for an unknown id or while a run is under way; otherwise
    // answered hears whether Cards accepted it, and layoutOpened follows
    // when the run is over.
    bool openLayout(const QString &id, std::function<void(bool accepted)> answered = {});
    bool removeLayout(const QString &id);
    bool setLayoutAtSignIn(const QString &id, bool on);
    // Opens each layout switched to open at sign-in, one after another, once
    // a sign-in, and only once the Workspace Memory question is settled.
    // False when it already ran in this sign-in.
    bool openLayoutsAtSignIn();
    // Nothing of Workspace Memory is still to come: no bring-back under way
    // and no question standing on the island.
    bool memorySettled() const;

    // How readily Core speaks, the person's Notice setting, from 0 (Less) to
    // 100 (More), 50 by default; the words "quiet" and "eager" read as 0 and
    // 100. The limits each topic holds follow it.
    int notice() const;
    StorageLimits storageLimits() const;
    UpdatesLimits updatesLimits() const;

    // Core seen from outside (docs/CORE.md § What Core sees).
    //
    // Core is awake unless the person switched it off as a whole, [General]
    // Enabled in the settings file. Closing its eyes stops every look and
    // takes its facts off the island; Protector, which the register runs,
    // carries on.
    bool awake() const;
    void setAwake(bool on);
    // The settings file was written by someone else: says so when Core was
    // switched on or off in it.
    void noticeAwake();
    // A look starting and ending: "storage", "updates", "downloads",
    // "settings" or "health". found is what it saw, for today's list; empty
    // when there was nothing to write down.
    void beginLook(const QString &topic);
    void endLook(const QString &topic, const QString &found);
    // Today's looks, the latest first: topic, title, found and at. Kept in
    // memory only; the logbook keeps what mattered.
    QList<QVariantMap> looks() const;
    // The desktop's settings were compared with Core's copies: how many
    // changed now, and how many changes are kept.
    void seeSettings(int changed, int kept);
    // Everything Core can see, one entry each, with its value now, what it
    // is and isn't, and when Core looks.
    QList<QVariantMap> sees() const;
    // What changed on this computer in the last two weeks, newest first, as
    // What changed lists it. Answers what it has; an old list is read again,
    // and historyChanged follows when it differs.
    QList<QVariantMap> history();
    // Something was installed, updated or changed: read again by itself, but
    // never with the eyes closed. Then only a person asking reads it.
    void historyMoved();
    void refreshHistory();
    static constexpr int HistoryFreshSeconds = 10;
    // Opens What changed at that change, where the person decides. False for
    // one not in the list.
    bool openChange(const QString &id);
    // The person puts settings back from where they read the history: one
    // change, one setting in it, or several at once. Only what the history
    // lists as able to go back is taken, by its name there; changeEnded
    // follows. False for anything else, and while another is under way.
    bool putBack(const QStringList &ids);
    void desktopSetUp(bool begins);
    // The same for a change made here that Undo takes back without a
    // password.
    bool undoChange(const QString &id);
    // Ask Codex says the person's words are on their way out of the
    // computer, and what goes with them; and that the answer came.
    void setSending(bool on, const QString &what);
    bool sending() const { return m_sending; }
    QString sendingWhat() const { return m_sendingWhat; }

    // Every fact Core has, for the surfaces; none for a topic switched off.
    QList<QVariantMap> facts() const;
    // The person answered a fact: "open", "not-now" or "dismiss". `screen`
    // is the name of the display it was answered on, when the surface knows
    // it: what opens, opens there.
    bool act(const QString &topic, const QString &action, const QString &screen = QString());

    // The upkeep cards Search can open by their words: id, title, sub,
    // icon, keywords and more (shown behind the Helpers row's More) each,
    // in the order the row shows them. They act only after the person's
    // yes, on the card. Add the app store leads them where the computer
    // has no app store. Protector is left out where it isn't set up. Bring
    // your things says aside where the row leaves it out (lookAtBring).
    static QList<QVariantMap> actions(bool storeMissing = false, bool protectorHere = true, bool takesPoints = true,
                                      bool reportHere = false, bool bringAside = false);
    // The cards as this computer has them now.
    QList<QVariantMap> offeredActions() const;
    // Looks again whether the computer has an app store, and says so when
    // that changed; check() does it each time.
    void lookAtAppStore();
    void lookAtProtector();
    // Bring your things is in the row only while most people may still want
    // it: on a system they start afresh on, until something came over.
    void lookAtBring();
    // Whether the person's things came over and none still wait.
    bool broughtOver() const;
    // Opens one; query is passed on only to the card that takes it, Install
    // an app. False for an action not listed.
    bool openAction(const QString &id, const QString &query);
    // Opens Install an app straight to removing the app with that desktop
    // file id, as Search's Uninstall does: the card finds the package that
    // owns it and waits for a yes. False for anything not shaped like one.
    bool removeApp(const QString &desktopId);

    QString folder() const { return m_folder; }
    static QString defaultFolder();
    static QString defaultSettings();

    // How long the logbook and the looks are kept.
    static constexpr int KeepDays = 90;

Q_SIGNALS:
    void awakeChanged(bool on);
    void looking(const QString &topic, bool begun);
    // The person is reading, and the last look at the health is old.
    void healthWanted();
    void updatesWanted();
    void historyChanged();
    // A put back or an Undo is over: what was asked, how it went, and the
    // name in the history its own Undo takes, empty where there is none.
    void changeEnded(const QStringList &ids, bool ok, const QString &said, const QString &undo);
    void sendingChanged(bool on, const QString &what);
    void factChanged(const QVariantMap &fact);
    // The upkeep cards offered changed, as when the app store came or went.
    void actionsChanged();
    // A layout was saved, removed or switched.
    void layoutsChanged();
    // A layout's run is over: how many apps went to their place, and the
    // names of those that didn't.
    void layoutOpened(const QString &id, int placed, int missed, const QStringList &missedNames);

private:
    bool actOn(const QString &topic, const QString &action);
    // The display the fact being answered was answered on, while act() runs.
    QString m_actScreen;
    bool enabled(const QString &topic) const;
    QVariantMap storageFact() const;
    QVariantMap updatesFact() const;
    QVariantMap healthFact() const;

    QVariantMap windowsFact() const;
    QVariantMap protectorFact() const;
    QVariantMap focusFact() const;
    QVariantMap memoryFact() const;
    QVariantMap automationsFact() const;
    QVariantMap trialFact() const;
    QVariantMap backupFact() const;
    // Whether Not now puts the switch off now: from the last day on, while
    // inputOS says some are left.
    bool canPutOff() const;
    bool actAutomations(const QString &action);
    bool actMemory(const QString &action);
    // Asks Cards to bring back the saved session, and keeps layouts waiting
    // until it is over.
    void startBringBack();
    // The logbook and, after Always, the ticker on how a bring-back went.
    void tellBroughtBack(const BringBackRun &run);
    // The next layout waiting to open at sign-in, when nothing is in its way.
    void nextLayoutAtSignIn();
    QList<QVariantMap> groupsWithNames(const QList<LayoutGroup> &groups) const;
    // A settings key Core writes itself, after the person's choice.
    void setSetting(const QString &key, const QVariant &value);
    // A fact that wanted the island while Do Not Disturb kept it to the
    // ticker, for Focus to name when Do Not Disturb ends.
    void hold(const QString &title, bool doNotDisturb, Level level, const Spoken &spoken);
    // Judges the drive from the looks so far, and speaks if it got worse.
    void judgeStorage(const QDateTime &now);
    // Logbook lines and the ticker for what one decision said.
    void tell(const QString &topic, const QString &title, const Spoken &spoken, const QString &line,
              const QString &detail);
    void write(const QString &line);
    void loadSamples();
    void saveSamples(bool all);
    void loadAttention();
    void saveAttention(const QString &topic) const;
    void trimLogbook();

    QString m_folder;
    QString m_settings;
    Hooks m_hooks;
    QList<Sample> m_samples;
    StorageFact m_storage;
    Attention m_attention;
    bool m_looked = false;
    // The computer had no app store when last looked.
    bool m_storeMissing = false;
    // Protector was set up on the computer when last looked.
    bool m_protectorHere = true;
    bool m_bringAside = false;
    UpdatesLook m_updatesLook;
    QDateTime m_waitingSince;
    UpdatesFact m_updates;
    Attention m_updatesAttention;
    bool m_updatesLooked = false;
    // What Downloads and the Desktop held when the ticker last said so, or
    // less since, when they were tidied.
    qint64 m_tidySpokenKb = 0;
    // The kernel the restart notice was last given for.
    QString m_restartSpoken;
    // The sign-in the sign-out notice was last given in.
    QString m_signOutSpoken;
    HealthLook m_healthLook;
    HealthFact m_health;
    Attention m_healthAttention;
    bool m_healthLooked = false;
    // The look kept from before is an older Core's, which left out some of
    // what the Health check counts: look again now, not when its week is up.
    bool m_healthOld = false;
    // The look under way was asked for by a person who is reading.
    bool m_healthRead = false;

    // The installer last seen, the program it is for, and how many have come.
    QString m_installer;
    QString m_program;
    int m_installers = 0;
    // The person said not to tell them again.
    bool m_windowsNever = false;
    Attention m_windowsAttention;
    Attention m_protectorAttention;
    QVariantMap m_protectorAlert;
    QStringList m_protectorSeen;

    // Shuffle's trial as last read, and what was said about it.
    TrialLook m_trial;
    Attention m_trialAttention;

    // The backup to another drive as last read, and what was said about it.
    BackupFact m_backup;
    Attention m_backupAttention;

    // The devices of each kind Core knows, by id, and the kinds it has
    // looked at; the kind it spoke of last, which a tap on the ticker opens.
    QHash<QString, QStringList> m_devicesKnown;
    QString m_deviceSpoken;
    // The drive with saved things: whether the drives were listed yet, and
    // whether it was among them.
    bool m_filesystemsSeen = false;
    bool m_savedHere = false;
    // The card is to open once nothing is in its way: since when, whether at
    // sign-in, how many looks found the way clear, and whether the ticker
    // has said it meanwhile.
    bool m_bringWaits = false;
    bool m_bringAtSignIn = false;
    bool m_bringSaid = false;
    int m_bringClear = 0;
    int m_bringFell = 0;
    QDateTime m_bringSince;
    void waitToBring(bool atSignIn);

    // What Do Not Disturb kept from the island, and since when; what came in
    // the last time it ended, and how often Focus has spoken.
    QStringList m_held;
    QDateTime m_heldSince;
    int m_focusNotifications = 0;
    bool m_focusSharing = false;
    QStringList m_focusHeld;
    int m_focusTimes = 0;
    Attention m_focusAttention;

    // The session offered and not yet answered; when the last one Core saw
    // was saved, so it is offered once; how many it has offered; and whether
    // the bring-back under way came from Always, which the ticker reports.
    SavedSession m_session;
    bool m_sessionPending = false;
    QDateTime m_sessionSeen;
    int m_sessionOffers = 0;
    bool m_memoryAlwaysRun = false;
    Attention m_memoryAttention;

    // The set offered and not yet answered, the sets offered before (by
    // setKey), and the sign-in automations last ran in.
    OpenSet m_offer;
    bool m_offerPending = false;
    QStringList m_offered;
    QString m_automationsRanIn;
    Attention m_automationsAttention;
    // The apps automations opened this sign-in, which a layout doesn't launch
    // again.
    QStringList m_openedAtSignIn;

    // A bring-back under way; the layout being opened; the layouts waiting
    // to open at sign-in, and the sign-in they last opened in.
    bool m_bringingBack = false;
    QString m_layoutRunning;
    // The desk as Cards last read it, for a save that names no places.
    QList<LayoutGroup> m_deskRead;
    QStringList m_layoutsWaiting;
    QString m_layoutsRanIn;

    // What Core shows of itself: whether it was awake when last asked, the
    // looks under way and today's, when each kind was last looked at, and
    // the last count of what has no fact of its own (-1 before a look).
    struct Seen {
        QString topic;
        QString found;
        QDateTime at;
    };
    void noteLook(const QString &topic, const QString &found);
    bool m_awake = true;
    QStringList m_looking;
    QList<Seen> m_looks;
    QHash<QString, QDateTime> m_lookedAt;
    qint64 m_tidyKb = -1;
    int m_settingsKept = -1;
    // What is connected now, by kind, and how many Bluetooth devices are
    // saved, connected or not.
    QHash<QString, QStringList> m_devicesHere;
    int m_bluetoothSaved = 0;
    // The facts on the island now, by topic, to take off when its eyes close.
    QHash<QString, QVariantMap> m_shown;
    QList<QVariantMap> m_history;
    QDateTime m_historyAt;
    bool m_historyReading = false;
    bool m_historyAgain = false;
    // A put back or an Undo is under way.
    bool m_changing = false;
    // The last put back's name, before the history has it.
    QString m_madeHere;
    bool m_sending = false;
    QString m_sendingWhat;
};

} // namespace splitrock::core
