// SPDX-License-Identifier: GPL-2.0-or-later
//
// Core, the front desk: what it makes of its looks at the drive, when it
// speaks and where, the files it keeps, and its bus interface. Every look and
// every clock here is the test's own; nothing looks at this computer's drive,
// and files are made only inside the test's own home.
#include "core/Attention.h"
#include "core/Automations.h"
#include "core/Core.h"
#include "core/CoreService.h"
#include "core/Devices.h"
#include "core/Health.h"
#include "core/Layouts.h"
#include "core/NetworkFolder.h"
#include "core/Storage.h"
#include "core/Updates.h"
#include "core/Windows.h"
#include "core/WorkspaceMemory.h"
#include "settings/SettingsFile.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QLockFile>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QFile>
#include <QStandardPaths>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>
#include <QUuid>

#include <unistd.h>

using namespace splitrock::core;

namespace {

constexpr qint64 Gb = 1024 * 1024;
const QDateTime Start = QDateTime(QDate(2026, 10, 15), QTime(9, 0), QTimeZone::utc());

// A 200 GB drive, this full: the largest that counts as its own size.
Sample at(const QDateTime &when, double percent)
{
    return {when, 200 * Gb, qint64(200 * Gb * (100.0 - percent) / 100.0)};
}

QString read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

// Core with a drive and a clock the test moves.
struct Desk {
    bool protectorHere = true;
    QTemporaryDir dir;
    QDateTime now = Start;
    double percent = 50;
    bool doNotDisturb = false;
    QStringList ticker;
    QStringList topics;
    QStringList opened;
    QStringList settingsOpened;
    int notificationsOpened = 0;
    QString notificationsScreen;
    int bringBacks = 0;
    int dismissed = 0;
    QList<QStringList> appsOpened;
    QList<QStringList> newWindows;
    QString signIn = QStringLiteral("1");
    QStringList settingsInstalled{QStringLiteral("kcm_printer_manager"), QStringLiteral("kcm_device_automounter"),
                                  QStringLiteral("kcm_bluetooth")};
    // Saved layouts: what Cards reads of the desk, what it accepts, each
    // arrangement asked for, and the run under way, which the test ends.
    std::optional<CurrentDesk> cards;
    LayoutPlan plan{true, {}, {}, {}};
    QList<QList<LayoutGroup>> arranged;
    std::function<void(const LayoutRun &)> runDone;
    // Anything the test wires differently, such as Cards on the bus.
    std::function<void(Core::Hooks &)> wire;
    // The running kernel whose modules an update removed, and restart
    // questions asked.
    QString kernelGone;
    int restartsAsked = 0;
    // An update changed the desktop since this sign-in; sign-out questions
    // asked; Shuffle is the desktop.
    bool desktopChanged = false;
    int signOutsAsked = 0;
    bool shuffle = false;
    // Shuffle's trial as inputOS keeps it, and pages opened in the browser.
    TrialLook trial;
    // The backup to another drive, as its program left word of it.
    BackupLook backup;
    // Not now on its last cards: how often it was asked, and whether inputOS
    // keeps Shuffle longer.
    int putOffs = 0;
    bool putsOff = true;
    QStringList urlsOpened;
    SavedThings savedThings;
    Welcome welcome = Welcome::None;
    QStringList turnedOff;
    std::unique_ptr<Core> core;

    Desk() { make(); }

    void make()
    {
        Core::Hooks hooks;
        hooks.look = [this](const QDateTime &when) { return at(when, percent); };
        hooks.now = [this] { return now; };
        hooks.doNotDisturb = [this] { return doNotDisturb; };
        hooks.notify = [this](const QString &topic, const QString &summary, const QString &body) {
            ticker.append(summary + QStringLiteral(" | ") + body);
            topics.append(topic);
        };
        hooks.turnOff = [this](const QString &entry) { turnedOff.append(entry); };
        hooks.openCard = [this](const QString &card, const QString &query) {
            opened.append(query.isEmpty() ? card : card + QStringLiteral(": ") + query);
        };
        hooks.hasSettings = [this](const QString &page) { return settingsInstalled.contains(page); };
        hooks.openSettings = [this](const QString &page) { settingsOpened.append(page); };
        hooks.openNotifications = [this](const QString &screen) {
            ++notificationsOpened;
            notificationsScreen = screen;
        };
        hooks.bringBack = [this] { ++bringBacks; };
        hooks.dismissSavedSession = [this] { ++dismissed; };
        hooks.openApps = [this](const QStringList &ids) { appsOpened.append(ids); };
        hooks.openNewWindows = [this](const QStringList &ids) { newWindows.append(ids); };
        hooks.signIn = [this] { return signIn; };
        hooks.restartNeeded = [this] { return kernelGone; };
        hooks.protectorHere = [this] { return protectorHere; };
        hooks.promptRestart = [this] { ++restartsAsked; };
        hooks.signOutNeeded = [this] { return desktopChanged ? signIn : QString(); };
        hooks.promptSignOut = [this] { ++signOutsAsked; };
        hooks.shuffle = [this] { return shuffle; };
        hooks.trial = [this](const QDate &) { return trial; };
        hooks.backup = [this] { return backup; };
        hooks.putOffSwitch = [this](std::function<void(bool)> done) {
            ++putOffs;
            if (putsOff) {
                trial.state = QStringLiteral("trial");
                trial.ends = trial.ends.addDays(7);
                trial.daysLeft = int(now.date().daysTo(trial.ends));
                --trial.putOffLeft;
            }
            done(putsOff);
        };
        hooks.openUrl = [this](const QString &url) { urlsOpened.append(url); };
        hooks.savedThings = [this] { return savedThings; };
        hooks.welcome = [this] { return welcome; };
        hooks.appName = [](const QString &id) {
            return id == QLatin1String("org.mozilla.firefox") ? QStringLiteral("Firefox") : appName(id);
        };
        hooks.currentLayout = [this](std::function<void(std::optional<CurrentDesk>)> answered) { answered(cards); };
        hooks.arrangeLayout = [this](const QList<LayoutGroup> &groups, std::function<void(const LayoutPlan &)> armed,
                                     std::function<void(const LayoutRun &)> done) {
            arranged.append(groups);
            if (!plan.accepted) {
                LayoutRun refused;
                refused.reason = plan.reason;
                refused.finished = true;
                done(refused);
                return;
            }
            runDone = std::move(done);
            armed(plan);
        };
        if (wire)
            wire(hooks);
        core = std::make_unique<Core>(dir.filePath(QStringLiteral("core")), dir.filePath(QStringLiteral("corerc")), hooks);
    }

    // Cards says the run under way is over.
    void endRun(int placed, const QStringList &missedApps = {})
    {
        LayoutRun run;
        run.accepted = true;
        run.finished = true;
        run.launch = plan.launch;
        run.alreadyOpen = plan.alreadyOpen;
        run.placed = placed;
        run.missed = int(missedApps.size());
        run.missedApps = missedApps;
        const auto done = std::move(runDone);
        runDone = nullptr;
        done(run);
    }

    void look(double full, int minutesLater = 30)
    {
        now = now.addSecs(minutesLater * 60);
        percent = full;
        core->check();
    }

    // A look for updates: this many waiting, the last full update this many
    // days ago (none when negative).
    void updates(int waiting, int daysSince, int minutesLater = 30)
    {
        now = now.addSecs(minutesLater * 60);
        UpdatesLook seen;
        seen.at = now;
        seen.known = true;
        seen.waiting = waiting;
        if (daysSince >= 0)
            seen.lastUpdate = now.addDays(-daysSince);
        core->seeUpdates(seen);
    }

    // A look at the computer's health, with these problems by id, a day later
    // unless said otherwise.
    void health(const QStringList &problems, int minutesLater = 60 * 24)
    {
        now = now.addSecs(minutesLater * 60);
        QString printed = QStringLiteral("good\tbattery\tBattery\tHolds 86%\n");
        for (const QString &id : problems)
            printed += QStringLiteral("problem\t%1\t%2\tIt went wrong.\n").arg(id, id.left(1).toUpper() + id.mid(1));
        core->seeHealth(readHealthFacts(printed, now));
    }

    void setWarnBelow(int gb)
    {
        QSettings settings(dir.filePath(QStringLiteral("corerc")), QSettings::IniFormat);
        settings.setValue(QStringLiteral("Storage/WarnBelow"), gb);
    }

    void setNotice(const QString &notice)
    {
        QSettings settings(dir.filePath(QStringLiteral("corerc")), QSettings::IniFormat);
        settings.setValue(QStringLiteral("Notice"), notice);
    }

    QVariantMap fact() const { return core->facts().value(0); }
    QVariantMap fact(const QString &topic) const
    {
        for (const QVariantMap &fact : core->facts()) {
            if (fact.value(QStringLiteral("topic")).toString() == topic)
                return fact;
        }
        return {};
    }
    QString logbook() const { return read(dir.filePath(QStringLiteral("core/logbook.txt"))); }
};

} // namespace

namespace {

// A session Cards offers, saved this many hours before the test's clock.
SavedSession session(const QDateTime &now, int hoursAgo, const QStringList &apps)
{
    SavedSession s;
    s.available = true;
    s.count = int(apps.size());
    s.apps = apps;
    s.when = now.addSecs(-hoursAgo * 3600);
    return s;
}

OpenSet together(const QStringList &apps, int count, const QDateTime &lastSeen)
{
    OpenSet set;
    set.apps = apps;
    set.apps.sort();
    set.count = count;
    set.lastSeen = lastSeen;
    return set;
}

const QStringList ThreeApps{QStringLiteral("org.mozilla.firefox"), QStringLiteral("org.kde.notes"), QStringLiteral("mail")};

const QStringList FourApps{QStringLiteral("org.mozilla.firefox"), QStringLiteral("org.kde.kate"),
                           QStringLiteral("spotify"), QStringLiteral("org.kde.dolphin")};

} // namespace

// Kadunce's Workspace Memory calls, as the contract gives them, on a
// connection of their own on the test's bus.
class StandInKadunce : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "co.goodinput.Kadunce")

public:
    int version = 1;
    QVariantMap saved;
    QVariantMap plan;
    QVariantList together;
    QStringList calls;
    QString token;

    void finish(int placed, int missed)
    {
        QDBusMessage signal = QDBusMessage::createSignal(QStringLiteral("/Kadunce"), QStringLiteral("co.goodinput.Kadunce"),
                                                         QStringLiteral("bringBackFinished"));
        signal.setArguments({token, placed, missed});
        QDBusConnection(QStringLiteral("kadunce")).send(signal);
    }

public Q_SLOTS:
    int workspaceMemoryProtocolVersion()
    {
        calls.append(QStringLiteral("version"));
        return version;
    }
    QVariantMap savedSession()
    {
        calls.append(QStringLiteral("savedSession"));
        return saved;
    }
    QVariantMap bringBack(const QString &t)
    {
        calls.append(QStringLiteral("bringBack"));
        token = t;
        return plan;
    }
    void cancelBringBack(const QString &) { calls.append(QStringLiteral("cancelBringBack")); }
    void dismissSavedSession() { calls.append(QStringLiteral("dismissSavedSession")); }
    QVariantList openTogether()
    {
        calls.append(QStringLiteral("openTogether"));
        return together;
    }

    // Kadunce's layout calls, as the saved layouts contract gives them.
public:
    QVariantMap desk;
    QVariantMap layoutPlan;
    QList<QVariantMap> arrangedGroups;
    QString layoutToken;

    void placed(const QString &appId, bool went)
    {
        QDBusMessage signal = QDBusMessage::createSignal(QStringLiteral("/Kadunce"), QStringLiteral("co.goodinput.Kadunce"),
                                                         QStringLiteral("layoutAppPlaced"));
        signal.setArguments({layoutToken, appId, went});
        QDBusConnection(QStringLiteral("kadunce")).send(signal);
    }
    void layoutDone(int placedCount, int missed)
    {
        QDBusMessage signal = QDBusMessage::createSignal(QStringLiteral("/Kadunce"), QStringLiteral("co.goodinput.Kadunce"),
                                                         QStringLiteral("layoutFinished"));
        signal.setArguments({layoutToken, placedCount, missed});
        QDBusConnection(QStringLiteral("kadunce")).send(signal);
    }

public Q_SLOTS:
    int layoutProtocolVersion()
    {
        calls.append(QStringLiteral("layoutVersion"));
        return version;
    }
    QVariantMap currentLayout()
    {
        calls.append(QStringLiteral("currentLayout"));
        return desk;
    }
    QVariantMap arrangeLayout(const QString &t, const QList<QVariantMap> &groups)
    {
        calls.append(QStringLiteral("arrangeLayout"));
        layoutToken = t;
        arrangedGroups = groups;
        return layoutPlan;
    }
    void cancelLayout(const QString &) { calls.append(QStringLiteral("cancelLayout")); }
};

class TestCore : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // What Core shows of itself (docs/CORE.md § What Core sees).
    void theEyes()
    {
        qRegisterMetaType<QVariantMap>();
        Desk d;
        QSignalSpy looking(d.core.get(), &Core::looking);
        d.look(50);
        // A look begins, ends, and is written down once with what it found.
        QCOMPARE(looking.size(), 2);
        QCOMPARE(looking.at(0), QVariantList({QStringLiteral("storage"), true}));
        QCOMPARE(looking.at(1), QVariantList({QStringLiteral("storage"), false}));
        QCOMPARE(d.core->looks().size(), 1);
        QCOMPARE(d.core->looks().constFirst().value(QStringLiteral("found")), d.core->sees().constFirst().value(QStringLiteral("value")));
        QCOMPARE(d.core->looks().constFirst().value(QStringLiteral("title")).toString(), QStringLiteral("Space"));
        // Found the same again: its line moves up, and there is still one.
        d.look(50);
        QCOMPARE(d.core->looks().size(), 1);
        // An end with no beginning says nothing: the settings judge the last
        // look for updates again, and that is no look.
        looking.clear();
        d.updates(3, 1);
        QCOMPARE(looking.size(), 0);
        d.core->beginLook(QStringLiteral("updates"));
        d.updates(3, 1);
        QCOMPARE(looking.size(), 2);
        QCOMPARE(d.core->looks().size(), 2);
        d.core->beginLook(QStringLiteral("settings"));
        d.core->seeSettings(0, 4);
        QCOMPARE(d.core->looks().size(), 2); // Nothing changed is not worth a line.
        // Yesterday's looks are not today's.
        d.now = d.now.addDays(1);
        QVERIFY(d.core->looks().isEmpty());
    }

    void whatCoreSees()
    {
        Desk d;
        d.look(50);
        d.updates(14, 1);
        d.core->seeTidy(3 * Gb);
        d.core->seeDevices(DeviceKind::Drive, {{DeviceKind::Drive, QStringLiteral("a"), QStringLiteral("Backup")}});
        d.core->beginLook(QStringLiteral("settings"));
        d.core->seeSettings(1, 4);
        const auto value = [&d](const char *id, const char *key = "value") {
            for (const QVariantMap &seen : d.core->sees()) {
                if (seen.value(QStringLiteral("id")).toString() == QLatin1String(id))
                    return seen.value(QLatin1String(key)).toString();
            }
            return QStringLiteral("missing");
        };
        QCOMPARE(value("storage"), QStringLiteral("100 GB free"));
        QCOMPARE(value("updates"), QStringLiteral("14 waiting"));
        QCOMPARE(value("downloads"), QStringLiteral("3.0 GB"));
        QCOMPARE(value("devices"), QStringLiteral("1 connected"));
        QCOMPARE(value("settings"), QStringLiteral("4 changes kept"));
        QCOMPARE(value("health"), QStringLiteral("Not looked yet"));
        QCOMPARE(value("protector"), QStringLiteral("On guard"));

        // Its eyes closed: nothing is looked at but by Protector.
        QSignalSpy awake(d.core.get(), &Core::awakeChanged);
        d.core->setAwake(false);
        QCOMPARE(awake.size(), 1);
        QCOMPARE(value("storage"), QStringLiteral("Not looking"));
        QCOMPARE(value("settings"), QStringLiteral("Not looking"));
        QCOMPARE(value("protector"), QStringLiteral("On guard"));
        QSignalSpy looking(d.core.get(), &Core::looking);
        d.look(60);
        QCOMPARE(looking.size(), 0);
        // Written once: the settings file's own watcher finds nothing new.
        d.core->reconsider();
        QCOMPARE(awake.size(), 1);
        // Open again: it looks at once.
        d.core->setAwake(true);
        QCOMPARE(awake.size(), 2);
        QCOMPARE(looking.size(), 2);
        QCOMPARE(value("storage"), QStringLiteral("80 GB free"));

        // Without Protector on the computer there is no word of it.
        d.protectorHere = false;
        d.core->check();
        QCOMPARE(value("protector"), QStringLiteral("missing"));
    }

    // Closing its eyes takes its own islands down, and leaves Protector's.
    void closedEyesLeaveTheIsland()
    {
        Desk d;
        d.look(95);
        d.core->seeProtector({{QStringLiteral("id"), QStringLiteral("1")}, {QStringLiteral("rule"), QStringLiteral("malware")},
                              {QStringLiteral("level"), QStringLiteral("island")}, {QStringLiteral("title"), QStringLiteral("Set aside")},
                              {QStringLiteral("body"), QStringLiteral("a.exe")}});
        QCOMPARE(d.core->facts().size(), 2);
        QSignalSpy facts(d.core.get(), &Core::factChanged);
        d.core->setAwake(false);
        QCOMPARE(facts.size(), 1);
        const QVariantMap gone = facts.constFirst().constFirst().toMap();
        QCOMPARE(gone.value(QStringLiteral("topic")).toString(), QStringLiteral("storage"));
        QCOMPARE(gone.value(QStringLiteral("attention")).toString(), QStringLiteral("none"));
        QCOMPARE(d.core->facts().size(), 1);
        d.core->setAwake(true);
        QCOMPARE(d.core->facts().size(), 2);
    }

    void history()
    {
        const QByteArray printed = R"({"look":"changes","version":1,"found":{"whole":true,"items":[
            {"id":"set-1","at":"2026-10-14T21:40:00Z","day":"Yesterday","kind":"settings","title":"Built-in screen: scale 175% to 200%",
             "detail":"Displays · 9:40 pm · Back as it was","action":"putback","actionLabel":"Put back","way":"The value from before is kept.",
             "exact":["kwinoutputconfig.json [eDP-1] scale: 1.75 to 2"],"password":false,
             "parts":["Mesa\t1\t2"],"settings":[{"id":"set-1#eDP-1/scale","title":"Scale","was":"175%","now":"200%","putBack":true},
                                               {"id":"set-1#eDP-1/hdr","title":"HDR","was":"Off","now":"On","putBack":false}]},
            {"title":"No id"}]}})";
        const auto list = readHistoryLook(printed);
        QVERIFY(list);
        QCOMPARE(list->size(), 1);
        QCOMPARE(list->constFirst().value(QStringLiteral("exact")).toStringList().size(), 1);
        // The time is said once, in "at".
        QCOMPARE(list->constFirst().value(QStringLiteral("detail")).toString(), QStringLiteral("Displays · Back as it was"));
        QVERIFY(!readHistoryLook("not json"));
        QVERIFY(!readHistoryLook(R"({"look":"space","version":1,"found":{}})"));

        Desk d;
        int reads = 0;
        std::function<void(const std::optional<QList<QVariantMap>> &)> answer;
        QStringList put;
        QStringList undone;
        std::function<void(const ChangeEnd &)> over;
        d.wire = [&](Core::Hooks &hooks) {
            hooks.putBack = [&](const QStringList &ids, std::function<void(const ChangeEnd &)> ended) {
                put += ids;
                over = std::move(ended);
            };
            hooks.undoChange = [&](const QString &record, std::function<void(const ChangeEnd &)> ended) {
                undone.append(record);
                over = std::move(ended);
            };
            hooks.readHistory = [&](std::function<void(const std::optional<QList<QVariantMap>> &)> answered) {
                ++reads;
                answer = std::move(answered);
            };
        };
        d.make();
        QSignalSpy changed(d.core.get(), &Core::historyChanged);
        QVERIFY(d.core->history().isEmpty());
        // Asked again while it is read: read once more after, never two at once.
        QVERIFY(d.core->history().isEmpty());
        QCOMPARE(reads, 1);
        std::exchange(answer, nullptr)(list);
        QCOMPARE(reads, 2);
        std::exchange(answer, nullptr)(list);
        QCOMPARE(reads, 2);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(d.core->history(), *list);
        QCOMPARE(reads, 2);
        // An old list is read again, and one that couldn't be read keeps it.
        d.now = d.now.addSecs(Core::HistoryFreshSeconds);
        QCOMPARE(d.core->history(), *list);
        QCOMPARE(reads, 3);
        std::exchange(answer, nullptr)(std::nullopt);
        QCOMPARE(d.core->history(), *list);
        QCOMPARE(reads, 4);
        std::exchange(answer, nullptr)(list);

        // With the eyes closed only a person asking reads it.
        d.core->setAwake(false);
        d.core->historyMoved();
        QCOMPARE(reads, 4);
        d.now = d.now.addSecs(Core::HistoryFreshSeconds);
        QCOMPARE(d.core->history(), *list);
        QCOMPARE(reads, 5);
        std::exchange(answer, nullptr)(list);
        d.core->setAwake(true);
        d.core->historyMoved();
        QCOMPARE(reads, 6);
        std::exchange(answer, nullptr)(list);

        // A change opens What changed at it, and nothing else does.
        QVERIFY(d.core->openChange(QStringLiteral("set-1")));
        QCOMPARE(d.opened, QStringList{QStringLiteral("changes: set-1")});
        QVERIFY(!d.core->openChange(QStringLiteral("set-2; rm")));
        QCOMPARE(d.opened.size(), 1);

        // Put back takes only what the history lists as able to go back, one
        // at a time, and Undo only what was made here.
        QCOMPARE(d.core->history().constFirst().value(QStringLiteral("parts")).toStringList().size(), 1);
        QSignalSpy ended(d.core.get(), &Core::changeEnded);
        QVERIFY(!d.core->putBack({}));
        QVERIFY(!d.core->putBack({QStringLiteral("set-1"), QStringLiteral("set-2; rm")}));
        QVERIFY(!d.core->putBack({QStringLiteral("set-1#eDP-1/hdr")}));
        QVERIFY(!d.core->undoChange(QStringLiteral("own-c1")));
        QVERIFY(put.isEmpty());
        QVERIFY(d.core->putBack({QStringLiteral("set-1#eDP-1/scale")}));
        QVERIFY(!d.core->putBack({QStringLiteral("set-1")}));
        QCOMPARE(put, QStringList{QStringLiteral("set-1#eDP-1/scale")});
        std::exchange(over, nullptr)({true, {}, QStringLiteral("own-c1")});
        QCOMPARE(ended.size(), 1);
        QCOMPARE(ended.constFirst().at(3).toString(), QStringLiteral("own-c1"));
        // The history is read again, and Undo works before it is in.
        QCOMPARE(reads, 7);
        QVERIFY(!d.core->undoChange(QStringLiteral("own-c2")));
        QVERIFY(d.core->undoChange(QStringLiteral("own-c1")));
        QCOMPARE(undone, QStringList{QStringLiteral("c1")});
        std::exchange(over, nullptr)({true, {}, {}});
        QCOMPARE(ended.size(), 2);
        QVERIFY(!d.core->undoChange(QStringLiteral("own-c1")));

        const ChangeEnd end = readChangeEnd(R"({"version":1,"ok":true,"said":"","id":"own-c1"})");
        QVERIFY(end.ok && end.id == QLatin1String("own-c1"));
        QVERIFY(!readChangeEnd("killed").ok && !readChangeEnd("killed").said.isEmpty());
    }

    // The corner shows what Core says in the person's language; Core's own
    // list, what a setting is kept as and the exact change stay as they are.
    void saysItInThePersonsLanguage()
    {
        const QByteArray printed = R"({"look":"changes","version":1,"found":{"items":[
            {"id":"set-1","at":"2026-12-26T10:00:00Z","kind":"settings","title":"Colors changed","detail":"Displays","action":"putback",
             "actionLabel":"Put back","exact":["kdeglobals [General] ColorScheme"],"parts":["Mesa\t1\t2"],
             "settings":[{"id":"set-1#a","title":"Colors changed","name":"Colors","was":"On","now":"Off","wasValue":"true","nowValue":"false"}]}]}})";
        // A value of any length can stand in a settings file.
        const QByteArray endless(2001, 'x');
        const auto list = readHistoryLook(QByteArray(printed).replace("\"Off\"", '"' + endless + '"'));
        QVERIFY(list);
        Desk d;
        d.wire = [&](Core::Hooks &hooks) {
            hooks.readHistory = [&](std::function<void(const std::optional<QList<QVariantMap>> &)> answered) { answered(list); };
        };
        d.make();
        CoreService service(d.core.get());
        service.History();
        QCOMPARE(service.History(), *list);
        const auto marked = [](const QString &text) { return QStringLiteral("<%1>").arg(text); };
        service.setSay(marked);
        const QVariantMap change = service.History().constFirst();
        QCOMPARE(change.value(QStringLiteral("title")).toString(), QStringLiteral("<Colors changed>"));
        QCOMPARE(change.value(QStringLiteral("detail")).toString(), QStringLiteral("<Displays>"));
        for (const char *key : {"id", "at", "kind", "action", "exact", "parts"})
            QCOMPARE(change.value(QLatin1String(key)), list->constFirst().value(QLatin1String(key)));
        const QVariantMap setting = change.value(QStringLiteral("settings")).value<QList<QVariantMap>>().constFirst();
        QCOMPARE(setting.value(QStringLiteral("name")).toString(), QStringLiteral("<Colors>"));
        QCOMPARE(setting.value(QStringLiteral("was")).toString(), QStringLiteral("<On>"));
        QCOMPARE(setting.value(QStringLiteral("now")).toString(), QString::fromLatin1(endless));
        QCOMPARE(setting.value(QStringLiteral("wasValue")).toString(), QStringLiteral("true"));
        QCOMPARE(setting.value(QStringLiteral("id")).toString(), QStringLiteral("set-1#a"));
        QCOMPARE(d.core->history(), *list);
        QCOMPARE(service.Sees().constFirst().value(QStringLiteral("title")).toString(), QStringLiteral("<Space>"));
        QCOMPARE(service.Sees().constFirst().value(QStringLiteral("id")).toString(), QStringLiteral("storage"));
        QCOMPARE(service.Actions().constFirst().value(QStringLiteral("title")).toString(), QStringLiteral("<Check for updates>"));
        QCOMPARE(service.Actions().constFirst().value(QStringLiteral("keywords")), d.core->offeredActions().constFirst().value(QStringLiteral("keywords")));
        d.look(92);
        const QVariantMap fact = service.Facts().constFirst();
        QCOMPARE(fact.value(QStringLiteral("line")).toString(), QStringLiteral("<92% full>"));
        QCOMPARE(fact.value(QStringLiteral("topic")).toString(), QStringLiteral("storage"));
        QCOMPARE(fact.value(QStringLiteral("percent")).toInt(), 92);
        // What isn't said stays empty.
        QCOMPARE(service.Sending().value(QStringLiteral("what")).toString(), QString());
    }

    // The person's words on their way to Codex, until the answer is in or
    // the program sending them ends.
    void sending()
    {
        Desk d;
        CoreService service(d.core.get());
        QDBusConnection bus = QDBusConnection::sessionBus();
        QVERIFY(service.publish(bus));
        QSignalSpy changed(&service, &CoreService::SendingChanged);
        QDBusConnection other = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("codex"));
        QDBusMessage say = QDBusMessage::createMethodCall(bus.baseService(), QLatin1String(CoreService::Path),
                                                          QStringLiteral("io.github.carlsonjm.SplitRock.Core"),
                                                          QStringLiteral("SetSending"));
        say.setArguments({true, QStringLiteral("Your question")});
        QVERIFY(other.send(say));
        QTRY_COMPARE(changed.size(), 1);
        QVERIFY(service.Sending().value(QStringLiteral("on")).toBool());
        QCOMPARE(service.Sending().value(QStringLiteral("what")).toString(), QStringLiteral("Your question"));
        // Another program can't take the sign down.
        QDBusMessage quiet = QDBusMessage::createMethodCall(bus.baseService(), QLatin1String(CoreService::Path),
                                                            QStringLiteral("io.github.carlsonjm.SplitRock.Core"),
                                                            QStringLiteral("SetSending"));
        quiet.setArguments({false, QString()});
        QDBusConnection stranger = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("stranger"));
        QVERIFY(stranger.isConnected());
        QSignalSpy answered(new QDBusPendingCallWatcher(stranger.asyncCall(quiet), &service), &QDBusPendingCallWatcher::finished);
        QTRY_COMPARE(answered.size(), 1);
        QVERIFY(service.Sending().value(QStringLiteral("on")).toBool());
        stranger = QDBusConnection(QString());
        QDBusConnection::disconnectFromBus(QStringLiteral("stranger"));
        other = QDBusConnection(QString());
        QDBusConnection::disconnectFromBus(QStringLiteral("codex"));
        QTRY_COMPARE(changed.size(), 2);
        QVERIFY(!service.Sending().value(QStringLiteral("on")).toBool());
        QCOMPARE(d.core->looks().constFirst().value(QStringLiteral("title")).toString(), QStringLiteral("Codex"));
        bus.unregisterObject(QLatin1String(CoreService::Path));
    }

    // Core's look and the Check for updates Helper fetch the package lists
    // into one folder, which outlives a restart.
    // A Protector alert is a notification under Protector's own name and the
    // island; once it is dealt with in Protector, the island comes down.
    void aProtectorAlertIsToldAndTakenDownWhenDealtWith()
    {
        Desk d;
        d.core->seeProtector({{QStringLiteral("id"), QStringLiteral("a1")}, {QStringLiteral("rule"), QStringLiteral("malware")},
                              {QStringLiteral("level"), QStringLiteral("island")},
                              {QStringLiteral("title"), QStringLiteral("Protector set a harmful download aside")},
                              {QStringLiteral("body"), QStringLiteral("eicar.com")}});
        QCOMPARE(d.topics.last(), QStringLiteral("protector"));
        QCOMPARE(d.ticker.last(), QStringLiteral("Protector set a harmful download aside | eicar.com"));
        const auto shown = [&d] {
            for (const QVariantMap &fact : d.core->facts()) {
                if (fact.value(QStringLiteral("topic")).toString() == QLatin1String("protector"))
                    return true;
            }
            return false;
        };
        QVERIFY(shown());
        // Another alert's closing changes nothing.
        d.core->seeProtector({{QStringLiteral("closed"), QStringLiteral("other")}});
        QVERIFY(shown());
        d.core->seeProtector({{QStringLiteral("closed"), QStringLiteral("a1")}});
        QVERIFY(!shown());
        // Tapping the island opens Protector.
        d.core->seeProtector({{QStringLiteral("id"), QStringLiteral("a2")}, {QStringLiteral("rule"), QStringLiteral("malware")},
                              {QStringLiteral("level"), QStringLiteral("island")}, {QStringLiteral("title"), QStringLiteral("Again")}});
        QVERIFY(d.core->act(QStringLiteral("protector"), QStringLiteral("open")));
        QCOMPARE(d.opened.last(), QStringLiteral("protector"));
    }

    void updatesShareOneListsFolder()
    {
        QCOMPARE(updatesListsFolder(),
                 QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/split-rock/checkup-db"));
        QFile script(QStringLiteral(PROJECT_DIR "/src/app/SystemUpdate.cpp"));
        QVERIFY(script.open(QIODevice::ReadOnly));
        QVERIFY(script.readAll().contains(R"(CHECKUPDATES_DB="${XDG_CACHE_HOME:-$HOME/.cache}/split-rock/checkup-db")"));
    }

    void theDriveIsJudgedByHowFullAndHowFast()
    {
        StorageFact fact = judge({at(Start, 70)});
        QVERIFY(fact.known);
        QCOMPARE(fact.percent, 70);
        QCOMPARE(fact.level, Level::Quiet);
        QCOMPARE(fact.line, QStringLiteral("70% full"));
        QCOMPARE(fact.detail, QStringLiteral("60 GB free"));
        QVERIFY(!fact.trendKnown);

        QCOMPARE(judge({at(Start, 74)}).level, Level::Quiet);
        QCOMPARE(judge({at(Start, 75)}).level, Level::Ticker);
        QCOMPARE(judge({at(Start, 86)}).level, Level::Ticker);
        QCOMPARE(judge({at(Start, 91)}).level, Level::Island);

        // 82% and filling 4 GB a day: full in 9 days, which is fast.
        const StorageFact fast = judge({at(Start, 80), at(Start.addDays(1), 82)});
        QVERIFY(fast.trendKnown);
        QCOMPARE(fast.growthKbPerDay, 4 * Gb);
        QCOMPARE(fast.daysToFull, 9);
        QCOMPARE(fast.level, Level::Island);
        QCOMPARE(fast.detail, QStringLiteral("36 GB free · filling about 4.0 GB a day"));

        // A larger drive speaks by what is free, never by the percentage: 72 GB
        // of 298 GB is room enough, and so is 200 GB of 2 TB.
        const auto size = [](qint64 totalGb, qint64 freeGb, int warnBelow = 0) {
            StorageLimits limits;
            limits.warnBelow = warnBelow;
            return judge({Sample{Start, totalGb * Gb, freeGb * Gb}}, limits).level;
        };
        QCOMPARE(size(298, 72), Level::Quiet);
        QCOMPARE(size(298, 51), Level::Quiet);
        QCOMPARE(size(298, 50), Level::Ticker);
        QCOMPARE(size(2000, 200), Level::Quiet);
        QCOMPARE(size(2000, 50), Level::Ticker);
        QCOMPARE(size(2000, 20), Level::Island);
        QCOMPARE(judge({Sample{Start, 298 * Gb, 72 * Gb}}).line, QStringLiteral("75% full"));
        // A smaller one speaks with a quarter left, not all its life.
        QCOMPARE(size(64, 40), Level::Quiet);
        QCOMPARE(size(64, 16), Level::Ticker);
        // What the person chose holds on any drive.
        QCOMPARE(size(298, 72, 100), Level::Ticker);
        QCOMPARE(size(298, 40, 20), Level::Quiet);
        QCOMPARE(size(298, 20, 20), Level::Ticker);
        QCOMPARE(size(298, 8, 20), Level::Island);
        QCOMPARE(size(64, 40, 50), Level::Ticker);
        // Filling fast says nothing either while there is room.
        QCOMPARE(judge({Sample{Start, 298 * Gb, 92 * Gb}, Sample{Start.addDays(1), 298 * Gb, 72 * Gb}}).level, Level::Quiet);

        // Less than half a day of looks says nothing about the trend.
        QVERIFY(!judge({at(Start, 80), at(Start.addSecs(3600), 82)}).trendKnown);
        // Shrinking is not filling.
        QCOMPARE(judge({at(Start, 80), at(Start.addDays(1), 70)}).daysToFull, -1);
        // A drive that can't be read is not a fact.
        QVERIFY(!judge({Sample{Start, 0, 0}}).known);
    }

    void itSpeaksOnceAtEachLevelAndOnlyWhenWorse()
    {
        Desk d;
        d.look(70);
        QVERIFY(d.ticker.isEmpty());

        d.look(76);
        QCOMPARE(d.ticker.size(), 1);
        QCOMPARE(d.ticker.first(), QStringLiteral("Storage · 76% full | 48 GB free"));
        // Time passing says nothing new.
        d.look(76, 600);
        d.look(78);
        QCOMPARE(d.ticker.size(), 1);
        // Worse by the step: once more.
        d.look(79);
        QCOMPARE(d.ticker.size(), 2);

        // The island, once; not again the same day, even worse.
        d.look(91);
        QCOMPARE(d.fact().value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        QCOMPARE(d.ticker.size(), 2);
        QVERIFY(d.core->act(QStringLiteral("storage"), QStringLiteral("not-now")));
        QCOMPARE(d.fact().value(QStringLiteral("attention")).toString(), QStringLiteral("none"));
        d.look(94);
        QCOMPARE(d.fact().value(QStringLiteral("attention")).toString(), QStringLiteral("none"));
        // Past the day's allowance the ticker carries it instead.
        QCOMPARE(d.ticker.size(), 3);

        // Freed: it settles, and the next fill speaks again.
        d.look(60);
        QVERIFY(d.logbook().contains(QStringLiteral("Settled at 60% full")));
        d.look(76, 60 * 24 * 8);
        QCOMPARE(d.ticker.size(), 4);
    }

    // Storage's island allowance is its own, kept with its own record.
    void theAllowanceBelongsToTheTopic()
    {
        Desk d;
        d.look(91);
        const QString saved = read(d.dir.filePath(QStringLiteral("core/attention.ini")));
        QVERIFY(saved.contains(QStringLiteral("[Storage]")));
        QVERIFY(saved.contains(QStringLiteral("IslandsToday=1")));
        QVERIFY(!saved.contains(QStringLiteral("[Islands]")));
    }

    void notNowQuietsItUntilItWorsens()
    {
        Desk d;
        d.look(91);
        QCOMPARE(d.fact().value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        QVERIFY(d.core->act(QStringLiteral("storage"), QStringLiteral("not-now")));
        QVERIFY(d.logbook().contains(QStringLiteral("You said not now; quiet until it is fuller.")));
        d.look(93, 60 * 25);
        QVERIFY(d.ticker.isEmpty());
        d.look(94);
        QCOMPARE(d.fact().value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        QVERIFY(!d.core->act(QStringLiteral("storage"), QStringLiteral("delete-everything")));
        QVERIFY(!d.core->act(QStringLiteral("weather"), QStringLiteral("open")));
    }

    void openingTheIslandOpensFreeUpSpace()
    {
        Desk d;
        QSignalSpy changed(d.core.get(), &Core::factChanged);
        d.look(92);
        QCOMPARE(changed.size(), 1);
        QVERIFY(d.core->act(QStringLiteral("storage"), QStringLiteral("open")));
        QCOMPARE(d.opened, QStringList{QStringLiteral("space")});
        QCOMPARE(changed.size(), 2);
        QCOMPARE(changed.last().first().toMap().value(QStringLiteral("attention")).toString(), QStringLiteral("none"));
        QVERIFY(d.logbook().contains(QStringLiteral("You opened Free up space.")));
    }

    void doNotDisturbLeavesOnlyTheTicker()
    {
        Desk d;
        d.doNotDisturb = true;
        d.look(92);
        QCOMPARE(d.fact().value(QStringLiteral("attention")).toString(), QStringLiteral("none"));
        QCOMPARE(d.ticker.size(), 1);
    }

    void anIslandNobodyTouchesClosesAfterADay()
    {
        Desk d;
        d.look(92);
        d.look(92, 60 * 25);
        QCOMPARE(d.fact().value(QStringLiteral("attention")).toString(), QStringLiteral("none"));
        QVERIFY(d.logbook().contains(QStringLiteral("went unanswered for a day")));
    }

    void whatItKeepsIsReadableAndSurvivesARestart()
    {
        Desk d;
        d.look(70);
        d.look(91);
        const QString tsv = read(d.dir.filePath(QStringLiteral("core/storage.tsv")));
        QCOMPARE(tsv.count(QLatin1Char('\n')), 2);
        QVERIFY(tsv.startsWith(QStringLiteral("2026-10-15T09:30:00Z\t209715200\t")));
        QVERIFY(d.logbook().contains(QStringLiteral("Storage  Showed the island: 91% full, 18 GB free.")));
        // The first look after a start is written down even when Core says nothing.
        QCOMPARE(d.logbook().count(QStringLiteral("First look since starting: 70% full")), 1);

        // A new start remembers the fact and what was said, so it says nothing twice.
        d.make();
        QCOMPARE(d.fact().value(QStringLiteral("percent")).toInt(), 91);
        QCOMPARE(d.fact().value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        d.look(91);
        QVERIFY(d.ticker.isEmpty());
        QCOMPARE(d.logbook().count(QStringLiteral("First look since starting")), 2);
    }

    void itKeepsNinetyDays()
    {
        Desk d;
        d.look(50);
        d.core->act(QStringLiteral("storage"), QStringLiteral("not-now"));
        d.now = d.now.addDays(Core::KeepDays + 1);
        d.look(51);
        d.make();
        const QString tsv = read(d.dir.filePath(QStringLiteral("core/storage.tsv")));
        QCOMPARE(tsv.count(QLatin1Char('\n')), 1);
        QVERIFY(!d.logbook().contains(QStringLiteral("not now")));
    }

    void aTopicSwitchedOffIsSilentAndAbsent()
    {
        Desk d;
        {
            QSettings settings(d.dir.filePath(QStringLiteral("corerc")), QSettings::IniFormat);
            settings.setValue(QStringLiteral("Storage/Enabled"), false);
        }
        d.look(95);
        QVERIFY(d.core->facts().isEmpty());
        QVERIFY(d.ticker.isEmpty());
        QVERIFY(!d.core->act(QStringLiteral("storage"), QStringLiteral("open")));
        QVERIFY(!QFile::exists(d.dir.filePath(QStringLiteral("core/storage.tsv"))));
    }

    // Shuffle's Settings writes the switch for all of Core and the Pings
    // slider into a [General] group, as KConfig does.
    void theGeneralGroupSettingsWritesIsRead()
    {
        Desk d;
        {
            QFile file(d.dir.filePath(QStringLiteral("corerc")));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("[General]\nEnabled=false\n");
        }
        d.look(95);
        QVERIFY(d.core->facts().isEmpty());
        QVERIFY(d.ticker.isEmpty());
    }

    void searchOpensEachUpkeepCard()
    {
        Desk d;
        QStringList ids;
        for (const QVariantMap &action : Core::actions()) {
            ids.append(action.value(QStringLiteral("id")).toString());
            QVERIFY(!action.value(QStringLiteral("title")).toString().isEmpty());
            QVERIFY(!action.value(QStringLiteral("keywords")).toStringList().isEmpty());
        }
        // The Helpers row's order, as the product owner set it; Search's row
        // holds what fits and keeps the rest behind More.
        // The everyday ones first, then the now and then.
        QCOMPARE(ids, (QStringList{QStringLiteral("update"), QStringLiteral("install"), QStringLiteral("apps"),
                                   QStringLiteral("space"), QStringLiteral("tidy"), QStringLiteral("health"),
                                   QStringLiteral("protector"), QStringLiteral("fix"), QStringLiteral("changes"), QStringLiteral("restore"),
                                   QStringLiteral("backup"), QStringLiteral("bring"), QStringLiteral("pc")}));
        for (const QVariantMap &action : Core::actions())
            QVERIFY(!action.value(QStringLiteral("more")).toBool());
        // Without an app store, Add the app store comes just before Install
        // an app.
        // Update promises a restore point only where one is taken.
        const auto updates = [](bool takes) { return Core::actions(false, true, takes).first().value(QStringLiteral("sub")).toString(); };
        QCOMPARE(updates(true), QStringLiteral("Everything, with a restore point first"));
        QCOMPARE(updates(false), QStringLiteral("The system and your apps"));
        const QList<QVariantMap> missing = Core::actions(true);
        QCOMPARE(missing.at(1).value(QStringLiteral("id")).toString(), QStringLiteral("appstore"));
        QCOMPARE(missing.at(2).value(QStringLiteral("id")).toString(), QStringLiteral("install"));
        // Where Protector isn't set up, the row leaves it out.
        QStringList without;
        for (const QVariantMap &action : Core::actions(false, false))
            without.append(action.value(QStringLiteral("id")).toString());
        QVERIFY(!without.contains(QStringLiteral("protector")));
        QCOMPARE(without.size(), ids.size() - 1);
        // Report a problem only where the program that writes one is.
        QStringList reports;
        for (const QVariantMap &action : Core::actions(false, true, true, true))
            reports.append(action.value(QStringLiteral("id")).toString());
        QCOMPARE(reports.indexOf(QStringLiteral("report")), reports.indexOf(QStringLiteral("backup")) + 1);
        QCOMPARE(reports.size(), ids.size() + 1);
        QVERIFY(!d.core->openAction(QStringLiteral("report"), QString()));
        // As this computer has it: gone from the row and not opened by its
        // words, back once the register is switched on.
        d.protectorHere = false;
        d.core->lookAtProtector();
        bool listed = false;
        for (const QVariantMap &action : d.core->offeredActions())
            listed = listed || action.value(QStringLiteral("id")).toString() == QLatin1String("protector");
        QVERIFY(!listed);
        QVERIFY(!d.core->openAction(QStringLiteral("protector"), QStringLiteral("antivirus")));
        d.protectorHere = true;
        d.core->lookAtProtector();
        for (const QVariantMap &action : d.core->offeredActions())
            listed = listed || action.value(QStringLiteral("id")).toString() == QLatin1String("protector");
        QVERIFY(listed);
        QVERIFY(d.core->openAction(QStringLiteral("health"), QStringLiteral("health")));
        // Only Install an app and Fix a problem take what was typed.
        QVERIFY(d.core->openAction(QStringLiteral("fix"), QStringLiteral("no sound")));
        QVERIFY(d.core->openAction(QStringLiteral("install"), QStringLiteral(" install pdf editor ")));
        QVERIFY(d.core->openAction(QStringLiteral("apps"), QStringLiteral("uninstall")));
        // A Windows installer's name asks for its program.
        QVERIFY(d.core->openAction(QStringLiteral("install"), QStringLiteral("ZoomInstaller.exe")));
        QVERIFY(!d.core->openAction(QStringLiteral("format-the-disk"), QString()));
        // Search's Uninstall names the app by its desktop file id alone.
        QVERIFY(d.core->removeApp(QStringLiteral("org.videolan.vlc.desktop")));
        QVERIFY(!d.core->removeApp(QStringLiteral("../vlc.desktop")));
        QVERIFY(!d.core->removeApp(QStringLiteral("vlc; rm -rf ~")));
        QCOMPARE(d.opened, (QStringList{QStringLiteral("health"), QStringLiteral("fix: no sound"), QStringLiteral("install: install pdf editor"),
                                        QStringLiteral("apps"), QStringLiteral("install: Zoom"),
                                        QStringLiteral("uninstall: org.videolan.vlc.desktop")}));
        QVERIFY(d.logbook().contains(QStringLiteral("Search  You opened Health check.")));
        QVERIFY(d.logbook().contains(QStringLiteral("Search  You asked to remove org.videolan.vlc.")));
    }

    void updatesAreJudgedByDaysBehind()
    {
        UpdatesLook look;
        look.at = Start;
        QVERIFY(!judge(look, QDateTime()).known);

        look.known = true;
        look.waiting = 12;
        look.lastUpdate = Start.addDays(-9);
        UpdatesFact fact = judge(look, QDateTime());
        QVERIFY(fact.known);
        QCOMPARE(fact.daysBehind, 9);
        QCOMPARE(fact.level, Level::Ticker);
        QCOMPARE(fact.line, QStringLiteral("12 waiting"));
        QCOMPARE(fact.detail, QStringLiteral("Last updated 9 days ago"));

        look.lastUpdate = Start.addDays(-6);
        QCOMPARE(judge(look, QDateTime()).level, Level::Quiet);
        look.lastUpdate = Start.addDays(-21);
        QCOMPARE(judge(look, QDateTime()).level, Level::Island);

        // Nothing waiting is quiet however long ago the last update was.
        look.waiting = 0;
        fact = judge(look, QDateTime());
        QCOMPARE(fact.level, Level::Quiet);
        QCOMPARE(fact.line, QStringLiteral("Up to date"));
        QCOMPARE(fact.daysBehind, 0);

        // No record of updates: counted from when Core first saw them waiting.
        look.waiting = 3;
        look.lastUpdate = QDateTime();
        fact = judge(look, Start.addDays(-8));
        QCOMPARE(fact.level, Level::Ticker);
        QCOMPARE(fact.detail, QStringLiteral("Waiting for 8 days"));

        // Notice moves the marks.
        look.lastUpdate = Start.addDays(-4);
        QCOMPARE(judge(look, QDateTime(), UpdatesLimits{3, 10}).level, Level::Ticker);
        QCOMPARE(judge(look, QDateTime(), UpdatesLimits{21, 45}).level, Level::Quiet);
    }

    void updatesAreLookedForByTheClock()
    {
        QVERIFY(updatesDue(QDateTime(), false, false, Start, 3));
        // An answer stands three hours, or one where the computer slept.
        QVERIFY(!updatesDue(Start, true, false, Start.addSecs(3 * 3600 - 1), 3));
        QVERIFY(updatesDue(Start, true, false, Start.addSecs(3 * 3600), 3));
        QVERIFY(!updatesDue(Start, true, true, Start.addSecs(3599), 3));
        QVERIFY(updatesDue(Start, true, true, Start.addSecs(3600), 3));
        // No network: again in ten minutes.
        QVERIFY(!updatesDue(Start, false, true, Start.addSecs(599), 3));
        QVERIFY(updatesDue(Start, false, false, Start.addSecs(600), 3));
        // A clock set back.
        QVERIFY(updatesDue(Start, true, false, Start.addSecs(-60), 3));
    }

    void theHelpersLookIsCoresToo()
    {
        Desk d;
        QSignalSpy wanted(d.core.get(), &Core::updatesWanted);
        d.core->updatesLooked();
        QCOMPARE(wanted.size(), 1);
        // And one update waiting is told at once, however fresh the last one.
        d.updates(1, 0);
        QCOMPARE(d.fact(QStringLiteral("updates")).value(QStringLiteral("waiting")).toInt(), 1);
        QVERIFY(d.ticker.isEmpty());
    }

    void theCheckersAreReadPlainly()
    {
        QCOMPARE(countLines(QStringLiteral("linux 6.17.1-1 -> 6.17.2-1\nmesa 25.2.4-1 -> 25.2.5-1\n\n")), 2);
        QCOMPARE(countLines(QString()), 0);
        const QString log = QStringLiteral(
            "[2026-10-01T10:00:00-0500] [PACMAN] Running 'pacman -Syu'\n"
            "[2026-10-01T10:00:01-0500] [PACMAN] starting full system upgrade\n"
            "[2026-10-03T08:00:00-0500] [PACMAN] Running 'pacman -S gimp'\n"
            "[2026-10-09T21:30:00-0500] [PACMAN] starting full system upgrade\n"
            "[2026-10-09T21:31:00-0500] [ALPM] upgraded linux (6.17.1-1 -> 6.17.2-1)\n");
        QCOMPARE(lastFullUpdate(log), QDateTime(QDate(2026, 10, 10), QTime(2, 30), QTimeZone::utc()));
        QVERIFY(!lastFullUpdate(QStringLiteral("[2026-10-03T08:00:00-0500] [PACMAN] Running 'pacman -S gimp'\n")).isValid());
    }

    void updatesSpeakAWeekWorseAtATime()
    {
        Desk d;
        d.updates(12, 2);
        QVERIFY(d.ticker.isEmpty());
        QCOMPARE(d.fact(QStringLiteral("updates")).value(QStringLiteral("line")).toString(), QStringLiteral("12 waiting"));
        QVERIFY(d.logbook().contains(QStringLiteral("Updates  First look since starting: 12 waiting, Last updated 2 days ago.")));

        d.updates(14, 7);
        QCOMPARE(d.ticker, QStringList{QStringLiteral("Updates · 14 waiting | Last updated 7 days ago")});
        QCOMPARE(d.topics, QStringList{QStringLiteral("updates")});
        // More updates on the same day are not worse; a week later is.
        d.updates(20, 13);
        QCOMPARE(d.ticker.size(), 1);
        d.updates(20, 14);
        QCOMPARE(d.ticker.size(), 2);

        // Three weeks behind: the island, Updates' own, beside Storage's.
        d.updates(25, 21);
        QCOMPARE(d.fact(QStringLiteral("updates")).value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        d.look(91);
        QCOMPARE(d.fact(QStringLiteral("storage")).value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        QCOMPARE(d.core->facts().size(), 2);

        QVERIFY(d.core->act(QStringLiteral("updates"), QStringLiteral("open")));
        QCOMPARE(d.opened, QStringList{QStringLiteral("update")});
        QVERIFY(d.logbook().contains(QStringLiteral("Updates  You opened Check for updates.")));

        // Updated: settled, and the next wait starts over.
        d.updates(0, 0);
        QVERIFY(d.logbook().contains(QStringLiteral("Updates  Settled at Up to date, Last updated today.")));
        QCOMPARE(d.fact(QStringLiteral("updates")).value(QStringLiteral("level")).toString(), QStringLiteral("quiet"));
        d.updates(5, 7, 60 * 24 * 7);
        QCOMPARE(d.ticker.last(), QStringLiteral("Updates · 5 waiting | Last updated 7 days ago"));
    }

    void notNowQuietsUpdatesForAWeek()
    {
        Desk d;
        d.updates(30, 22);
        QVERIFY(d.core->act(QStringLiteral("updates"), QStringLiteral("not-now")));
        QVERIFY(d.logbook().contains(QStringLiteral("Updates  You said not now; quiet until 29 days behind.")));
        d.updates(30, 28, 60 * 24 * 2);
        QVERIFY(d.ticker.isEmpty());
        QCOMPARE(d.fact(QStringLiteral("updates")).value(QStringLiteral("attention")).toString(), QStringLiteral("none"));
        d.updates(30, 29);
        QCOMPARE(d.fact(QStringLiteral("updates")).value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
    }

    // Updated before Core said anything: the logbook still says so.
    void updatingQuietlyIsWrittenDown()
    {
        Desk d;
        d.updates(3, 2);
        QVERIFY(d.ticker.isEmpty());
        d.updates(0, 0);
        QCOMPARE(d.logbook().count(QStringLiteral("Updates  Settled at Up to date, Last updated today.")), 1);
        d.updates(0, 0);
        QCOMPARE(d.logbook().count(QStringLiteral("Settled at Up to date")), 1);
    }

    void aFailedLookLeavesTheLastFact()
    {
        Desk d;
        d.updates(4, 8);
        d.core->seeUpdates(UpdatesLook{d.now.addSecs(60), false, 0, {}});
        QCOMPARE(d.fact(QStringLiteral("updates")).value(QStringLiteral("waiting")).toInt(), 4);
        QCOMPARE(d.ticker.size(), 1);
    }

    void updatesSurviveARestart()
    {
        Desk d;
        d.updates(9, 10);
        d.make();
        QCOMPARE(d.fact(QStringLiteral("updates")).value(QStringLiteral("line")).toString(), QStringLiteral("9 waiting"));
        d.updates(9, 10);
        QCOMPARE(d.ticker.size(), 1);
        const QString saved = read(d.dir.filePath(QStringLiteral("core/attention.ini")));
        QVERIFY(saved.contains(QStringLiteral("[Updates]")));
        QVERIFY(saved.contains(QStringLiteral("Waiting=9")));
    }

    void theNoticeSettingMovesUpdatesMarksAndNotStorages()
    {
        Desk d;
        QCOMPARE(d.core->notice(), 50);
        d.setNotice(QStringLiteral("quiet"));
        QCOMPARE(d.core->updatesLimits().ticker, 21);
        d.updates(10, 10);
        QVERIFY(d.ticker.isEmpty());
        // Storage has a setting of its own.
        d.look(76);
        QCOMPARE(d.topics, QStringList{QStringLiteral("storage")});

        d.setNotice(QStringLiteral("eager"));
        QCOMPARE(d.core->updatesLimits().island, 10);
        d.updates(10, 4);
        QCOMPARE(d.topics, (QStringList{QStringLiteral("storage"), QStringLiteral("updates")}));

        // Anything else reads as the default.
        d.setNotice(QStringLiteral("loud"));
        QCOMPARE(d.core->notice(), 50);
    }

    // [Storage] WarnBelow, the free space the person chose to be told at.
    void theDriveSpeaksAtTheSpaceThePersonChose()
    {
        Desk d;
        // 200 GB, 72 GB of it free: room enough.
        d.look(64);
        QVERIFY(d.ticker.isEmpty());
        // Felt at once, without waiting for the next look, and without a new
        // look at the drive.
        d.setWarnBelow(80);
        d.core->reconsider();
        d.core->reconsider();
        QCOMPARE(d.ticker, QStringList{QStringLiteral("Storage · 64% full | 72 GB free")});
        QCOMPARE(read(d.dir.filePath(QStringLiteral("core/storage.tsv"))).count(QLatin1Char('\n')), 1);
        // Turned down again, what was said is forgotten.
        d.setWarnBelow(10);
        d.core->reconsider();
        QCOMPARE(d.fact().value(QStringLiteral("level")).toString(), QStringLiteral("quiet"));
        d.look(94);
        QCOMPARE(d.ticker.size(), 1);
        d.look(95);
        QCOMPARE(d.ticker.size(), 2);
        // No number, or one below zero, is the default.
        d.setWarnBelow(-5);
        QCOMPARE(d.core->storageLimits().warnBelow, 0);
    }

    void theNoticeSliderMovesTheMarksBetweenItsEnds()
    {
        Desk d;
        // The ends and the middle are the three steps it replaced.
        d.setNotice(QStringLiteral("0"));
        QCOMPARE(d.core->updatesLimits().island, 45);
        d.setNotice(QStringLiteral("50"));
        QCOMPARE(d.core->updatesLimits().ticker, 7);
        d.setNotice(QStringLiteral("100"));
        QCOMPARE(d.core->updatesLimits().ticker, 3);
        // Between, in a straight line.
        d.setNotice(QStringLiteral("25"));
        QCOMPARE(d.core->updatesLimits().ticker, 14);
        QCOMPARE(d.core->updatesLimits().island, 33);
        d.setNotice(QStringLiteral("75"));
        QCOMPARE(d.core->updatesLimits().island, 16);
        // Out of range holds at the end.
        d.setNotice(QStringLiteral("140"));
        QCOMPARE(d.core->notice(), 100);
        d.setNotice(QStringLiteral("-5"));
        QCOMPARE(d.core->notice(), 0);
        // A slider set to 80 is felt at the next look.
        d.setNotice(QStringLiteral("80"));
        d.updates(10, 5);
        QCOMPARE(d.topics, (QStringList{QStringLiteral("updates")}));
    }

    void updatesSwitchedOffAreSilentAndAbsent()
    {
        Desk d;
        {
            QSettings settings(d.dir.filePath(QStringLiteral("corerc")), QSettings::IniFormat);
            settings.setValue(QStringLiteral("Updates/Enabled"), false);
        }
        QVERIFY(!d.core->watchesUpdates());
        d.updates(40, 40);
        QVERIFY(d.fact(QStringLiteral("updates")).isEmpty());
        QVERIFY(d.ticker.isEmpty());
        QVERIFY(!d.core->act(QStringLiteral("updates"), QStringLiteral("open")));
    }

    void healthKeepsOnlyItsOwnProblems()
    {
        const HealthLook look = readHealthFacts(QStringLiteral("problem\tservices\tServices\tOne didn't start.\n"
                                                               "problem\tspace\tSpace\t1 GB free of 477 GB.\n"
                                                               "look\tcrashes\tCrashes\t3 this week.\n"
                                                               "good\tdrive\tDrive\tIt reports no problems.\n"
                                                               "a line that isn't one\n"),
                                                Start);
        QCOMPARE(look.problems.size(), 1);
        QCOMPARE(look.problems.first().id, QStringLiteral("services"));
        const HealthFact fact = judge(look);
        QCOMPARE(fact.problems, 1);
        // Everything the Health check counts, though Core speaks of the one.
        QCOMPARE(fact.line, QStringLiteral("3 to look at"));
        QCOMPARE(fact.detail, QStringLiteral("Services: One didn't start."));
        QCOMPARE(fact.level, Level::Ticker);
        QCOMPARE(judge(readHealthFacts(QString(), Start)).line, QStringLiteral("All good"));
    }

    void healthSpeaksOfANewProblemAndAFailingDriveGetsTheIsland()
    {
        Desk d;
        QVERIFY(d.core->healthDue());
        d.health({});
        QVERIFY(d.ticker.isEmpty());
        QVERIFY(!d.core->healthDue());
        d.health({QStringLiteral("services")});
        QCOMPARE(d.ticker, QStringList{QStringLiteral("Health · 1 to look at | Services: It went wrong.")});
        QCOMPARE(d.topics, QStringList{QStringLiteral("health")});
        // The same problem again is not news.
        d.health({QStringLiteral("services")});
        QCOMPARE(d.ticker.size(), 1);
        // The drive failing is the one that takes the island, and leads.
        d.health({QStringLiteral("services"), QStringLiteral("drive")});
        QCOMPARE(d.ticker.size(), 1);
        const QVariantMap fact = d.fact(QStringLiteral("health"));
        QCOMPARE(fact.value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        QCOMPARE(fact.value(QStringLiteral("detail")).toString(), QStringLiteral("Drive: It went wrong."));
        QVERIFY(d.core->act(QStringLiteral("health"), QStringLiteral("open")));
        QCOMPARE(d.opened, QStringList{QStringLiteral("health")});
        QVERIFY(d.logbook().contains(QStringLiteral("Health  Showed the island: 2 to look at")));
    }

    void aWornBatterySpeaksOnceAtTheTickerNeverTheIsland()
    {
        Desk d;
        d.health({});
        d.now = d.now.addDays(HealthEveryDays);
        const QString worn = QStringLiteral("problem\tbattery\tBattery\tHolds 64% of its original charge. It runs out "
                                            "sooner than it did new.\n");
        d.core->seeHealth(readHealthFacts(worn, d.now));
        QCOMPARE(d.ticker.size(), 1);
        QVERIFY(d.ticker.first().startsWith(QStringLiteral("Health · 1 to look at | Battery: Holds 64%")));
        QCOMPARE(d.fact(QStringLiteral("health")).value(QStringLiteral("attention")).toString(), QStringLiteral("none"));
        // The next week's look, still worn, is not news.
        d.now = d.now.addDays(HealthEveryDays);
        d.core->seeHealth(readHealthFacts(worn, d.now));
        QCOMPARE(d.ticker.size(), 1);
    }

    void healthLooksAgainAfterAWeekAndSurvivesARestart()
    {
        Desk d;
        d.health({QStringLiteral("packages")});
        d.make();
        QCOMPARE(d.fact(QStringLiteral("health")).value(QStringLiteral("line")).toString(), QStringLiteral("1 to look at"));
        QVERIFY(!d.core->healthDue());
        d.now = d.now.addDays(HealthEveryDays);
        QVERIFY(d.core->healthDue());
        // Nothing new after the restart: the problem was already spoken of.
        d.health({QStringLiteral("packages")}, 0);
        QCOMPARE(d.ticker.size(), 1);
        // Fixed: settled, so a problem later speaks again.
        d.health({});
        QVERIFY(d.logbook().contains(QStringLiteral("Health  Settled at All good")));
        d.health({QStringLiteral("packages")});
        QCOMPARE(d.ticker.size(), 2);
    }

    // What the Health check found is Core's answer too, at once and for the
    // week, and a person reading it there isn't told again.
    void theHealthChecksOwnLookIsCoresAnswer()
    {
        Desk d;
        d.health({});
        QCOMPARE(d.fact(QStringLiteral("health")).value(QStringLiteral("line")).toString(), QStringLiteral("All good"));
        QVERIFY(d.core->toLookAt().isEmpty());
        d.now = d.now.addDays(4);
        d.core->healthLooked(QStringLiteral("problem\tservices\tServices\tIt is gone.\tgsr-ui.service\n"
                                            "look\tcrashes\tCrashes\t6 this week.\n"
                                            "look\tpkgcache\tOld copies\tThey take 5.9 GB.\n"
                                            "good\tdrive\tDrive\tIt reports no problems.\n"));
        QCOMPARE(d.fact(QStringLiteral("health")).value(QStringLiteral("line")).toString(), QStringLiteral("3 to look at"));
        QCOMPARE(d.fact(QStringLiteral("health")).value(QStringLiteral("toLookAt")).toInt(), 3);
        QVERIFY(d.ticker.isEmpty());
        QCOMPARE(d.core->looks().constFirst().value(QStringLiteral("found")).toString(), QStringLiteral("3 to look at"));
        const QList<QVariantMap> items = d.core->toLookAt();
        QCOMPARE(items.size(), 3);
        QCOMPARE(items.at(0).value(QStringLiteral("problem")).toBool(), true);
        QCOMPARE(items.at(0).value(QStringLiteral("helper")).toString(), QStringLiteral("health"));
        QCOMPARE(items.at(0).value(QStringLiteral("entry")).toString(), QStringLiteral("gsr-ui.service"));
        QCOMPARE(items.at(2).value(QStringLiteral("helper")).toString(), QStringLiteral("space"));
        QVERIFY(items.at(2).value(QStringLiteral("entry")).toString().isEmpty());
        // Only what was found can be turned off, and only by its own call:
        // words typed in Search open the Helper and no more.
        QVERIFY(d.core->turnOff(QStringLiteral("gsr-ui.service")));
        QVERIFY(!d.core->turnOff(QStringLiteral("gsr-ui")));
        QVERIFY(!d.core->turnOff(QString()));
        QCOMPARE(d.turnedOff, QStringList{QStringLiteral("gsr-ui.service")});
        QVERIFY(d.core->openAction(QStringLiteral("health"), QStringLiteral("gsr-ui.service")));
        QCOMPARE(d.turnedOff.size(), 1);
        // The week starts again from that look.
        d.now = d.now.addDays(HealthEveryDays - 1);
        QVERIFY(!d.core->healthDue());
        // Core's own look finds the same: still not news. All of it is kept
        // through a restart.
        d.health({QStringLiteral("services")});
        QVERIFY(d.ticker.isEmpty());
        d.core->healthLooked(QStringLiteral("look\tcrashes\tCrashes\t6 this week.\n"));
        d.make();
        QCOMPARE(d.fact(QStringLiteral("health")).value(QStringLiteral("line")).toString(), QStringLiteral("1 to look at"));
        QVERIFY(!d.core->healthDue());
        // A failing drive read there takes no island; nothing said is no look.
        d.core->healthLooked(QStringLiteral("problem\tdrive\tDrive\tIt is failing.\n"));
        QCOMPARE(d.fact(QStringLiteral("health")).value(QStringLiteral("attention")).toString(), QStringLiteral("none"));
        d.core->healthLooked(QString());
        QCOMPARE(d.fact(QStringLiteral("health")).value(QStringLiteral("line")).toString(), QStringLiteral("1 to look at"));
        // The Backup topic speaks of a backup in trouble: here it counts, is no
        // problem of Health's, and opens Backup.
        d.core->healthLooked(QStringLiteral("problem\tbackup\tBackup\tIt is damaged.\n"));
        QCOMPARE(d.fact(QStringLiteral("health")).value(QStringLiteral("toLookAt")).toInt(), 1);
        QCOMPARE(d.fact(QStringLiteral("health")).value(QStringLiteral("problems")).toInt(), 0);
        QCOMPARE(d.core->toLookAt().constFirst().value(QStringLiteral("helper")).toString(), QStringLiteral("backup"));
    }

    // A backup in trouble counts from the first look Core takes, and in what a
    // person opens, though the last look over the computer is older than it.
    void theBackupCountsAsItIsNow()
    {
        Desk d;
        d.backup.known = true;
        d.backup.drive = QStringLiteral("Samsung T7");
        d.backup.made = d.backup.last = d.now;
        d.core->healthLooked(QStringLiteral("look\tcrashes\tCrashes\t6 this week.\n"));
        QCOMPARE(d.core->toLookAt().size(), 1);
        QSignalSpy wanted(d.core.get(), &Core::healthWanted);
        d.backup.damaged = true;
        d.core->readHealth();
        QVERIFY(wanted.isEmpty());
        QCOMPARE(d.core->toLookAt().size(), 2);
        QCOMPARE(d.core->toLookAt().constLast().value(QStringLiteral("helper")).toString(), QStringLiteral("backup"));
        QCOMPARE(d.fact(QStringLiteral("health")).value(QStringLiteral("line")).toString(), QStringLiteral("2 to look at"));
        QVERIFY(d.ticker.isEmpty());
        // Once, however often it is read, and kept through a restart.
        d.core->readHealth();
        d.make();
        QCOMPARE(d.core->toLookAt().size(), 2);
        // Put right, it goes at Core's next look.
        d.backup.damaged = false;
        d.core->check();
        QCOMPARE(d.core->toLookAt().size(), 1);
        // One that went wrong while Core was away counts at its first look.
        d.backup.damaged = true;
        d.make();
        d.core->check();
        QCOMPARE(d.core->toLookAt().size(), 2);
    }

    // Opening what Core sees takes an old look again, once, and what it finds
    // is read there and not said.
    void anOldLookIsTakenAgainWhenRead()
    {
        Desk d;
        QSignalSpy wanted(d.core.get(), &Core::healthWanted);
        d.core->readHealth();
        QCOMPARE(wanted.size(), 1);
        d.health({});
        d.core->readHealth();
        QCOMPARE(wanted.size(), 1);
        d.now = d.now.addSecs(HealthReadMinutes * 60);
        d.core->readHealth();
        QCOMPARE(wanted.size(), 2);
        d.core->beginLook(QStringLiteral("health"));
        d.core->readHealth();
        QCOMPARE(wanted.size(), 2);
        d.health({QStringLiteral("services")});
        QVERIFY(d.ticker.isEmpty());
        // The next one, by itself, speaks as ever.
        d.health({QStringLiteral("services"), QStringLiteral("pacman")});
        QCOMPARE(d.ticker.size(), 1);
    }

    // An older Core kept only its own problems, so its "All good" may not be:
    // it looks again rather than wait for the week.
    void anOlderCoresHealthIsLookedAtAgain()
    {
        Desk d;
        d.health({});
        QVERIFY(!d.core->healthDue());
        {
            QSettings saved(d.dir.filePath(QStringLiteral("core/attention.ini")), QSettings::IniFormat);
            saved.remove(QStringLiteral("HealthOthers"));
        }
        d.make();
        QVERIFY(d.core->healthDue());
        d.health({}, 0);
        QVERIFY(!d.core->healthDue());
        d.make();
        QVERIFY(!d.core->healthDue());
    }

    void notNowQuietsHealthUntilAProblemMore()
    {
        Desk d;
        d.health({QStringLiteral("services")});
        QVERIFY(d.core->act(QStringLiteral("health"), QStringLiteral("not-now")));
        QVERIFY(d.logbook().contains(QStringLiteral("Health  You said not now; quiet until a problem more.")));
        d.health({QStringLiteral("services"), QStringLiteral("packages")});
        QCOMPARE(d.ticker.size(), 2);
    }

    void healthSwitchedOffIsSilentAndAbsent()
    {
        Desk d;
        {
            QSettings settings(d.dir.filePath(QStringLiteral("corerc")), QSettings::IniFormat);
            settings.setValue(QStringLiteral("Health/Enabled"), false);
        }
        QVERIFY(!d.core->healthDue());
        d.health({QStringLiteral("drive")});
        QVERIFY(d.fact(QStringLiteral("health")).isEmpty());
        QVERIFY(d.ticker.isEmpty());
        QVERIFY(!d.core->act(QStringLiteral("health"), QStringLiteral("open")));
    }

    void aWindowsInstallerIsNamedForItsProgram()
    {
        QVERIFY(isWindowsInstaller(QStringLiteral("ZoomInstaller.exe")));
        QVERIFY(isWindowsInstaller(QStringLiteral("Setup.MSI")));
        QVERIFY(!isWindowsInstaller(QStringLiteral("zoom.deb")));
        QVERIFY(!isWindowsInstaller(QStringLiteral("ZoomInstaller.exe.part")));
        const QList<std::pair<const char *, const char *>> names{
            {"ZoomInstaller.exe", "Zoom"},
            {"ChromeSetup.exe", "Chrome"},
            {"SteamSetup.exe", "Steam"},
            {"Firefox Installer.exe", "Firefox"},
            {"vlc-3.0.21-win64.exe", "vlc"},
            {"Discord-Setup-x64 (1).exe", "Discord"},
            {"spotify_installer-1.2.45.exe", "spotify"},
            {"OBS-Studio-30.2-Full-Installer-x64.exe", "OBS Studio"},
            {"setup.exe", ""},
        };
        for (const auto &[file, name] : names)
            QCOMPARE(programName(QString::fromUtf8(file)), QString::fromUtf8(name));
    }

    void aWindowsInstallerGetsTheIslandOnceAndFindsTheLinuxVersion()
    {
        Desk d;
        QVERIFY(d.core->watchesDownloads());
        QVERIFY(d.fact(QStringLiteral("windows")).isEmpty());
        d.core->seeInstaller(QStringLiteral("ZoomInstaller.exe"));
        QVariantMap fact = d.fact(QStringLiteral("windows"));
        QCOMPARE(fact.value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        QCOMPARE(fact.value(QStringLiteral("line")).toString(), QStringLiteral("ZoomInstaller.exe is for Windows"));
        QCOMPARE(fact.value(QStringLiteral("detail")).toString(),
                 QStringLiteral("Windows programs don't run here. Find the Linux version of Zoom"));
        QCOMPARE(fact.value(QStringLiteral("actionText")).toString(), QStringLiteral("Find Zoom"));
        QVERIFY(d.ticker.isEmpty());
        // Another the same day: the island's allowance is spent, so the ticker.
        d.core->seeInstaller(QStringLiteral("ChromeSetup.exe"));
        QCOMPARE(d.ticker, QStringList{QStringLiteral("Windows programs · ChromeSetup.exe is for Windows | "
                                                      "Windows programs don't run here. Find the Linux version of Chrome")});
        QVERIFY(d.core->act(QStringLiteral("windows"), QStringLiteral("open")));
        QCOMPARE(d.opened, QStringList{QStringLiteral("install: Chrome")});
        // Once looked at, it's no longer news.
        QVERIFY(d.fact(QStringLiteral("windows")).isEmpty());
        QVERIFY(d.logbook().contains(QStringLiteral("Windows programs  You looked for the Linux version of ChromeSetup.exe.")));
        // Not a Windows installer: nothing.
        d.core->seeInstaller(QStringLiteral("notes.pdf"));
        QCOMPARE(d.ticker.size(), 1);
    }

    void shufflesTrialSpeaksAtFourteenThreeAndOneDayAndWhenItEnds()
    {
        Desk d;
        const auto look = [&d](int left) {
            d.trial.known = true;
            d.trial.state = left > 0 ? QStringLiteral("trial") : QStringLiteral("ended");
            d.trial.ends = QDate(2027, 3, 18);
            d.trial.daysLeft = left;
            d.now = QDateTime(QDate(2027, 3, 18).addDays(-left), QTime(12, 0), QTimeZone::utc());
            d.core->check();
        };
        // Far from the end: nothing.
        look(40);
        QVERIFY(d.fact(QStringLiteral("trial")).isEmpty());
        QVERIFY(d.ticker.isEmpty());
        look(14);
        QVariantMap fact = d.fact(QStringLiteral("trial"));
        QCOMPARE(fact.value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        QCOMPARE(fact.value(QStringLiteral("title")).toString(), QStringLiteral("Shuffle trial"));
        QCOMPARE(fact.value(QStringLiteral("line")).toString(), QStringLiteral("14 days left"));
        QCOMPARE(fact.value(QStringLiteral("detail")).toString(),
                 QStringLiteral("Your trial ends on Thu 18 Mar. Without a key, this PC switches to plain KDE Plasma "
                                "and keeps every app and file."));
        QCOMPARE(fact.value(QStringLiteral("actionText")).toString(), QStringLiteral("Add key"));
        QCOMPARE(fact.value(QStringLiteral("dismissText")).toString(), QStringLiteral("Not now"));
        QCOMPARE(fact.value(QStringLiteral("icon")).toString(), QStringLiteral("co.goodinput.Shuffle"));
        const auto choices = fact.value(QStringLiteral("choices")).value<QList<QVariantMap>>();
        QCOMPARE(choices.size(), 1);
        QCOMPARE(choices.first().value(QStringLiteral("text")).toString(), QStringLiteral("Buy Shuffle"));
        QVERIFY(d.ticker.isEmpty());
        // Not now: quiet the next days, until 3 are left.
        QVERIFY(d.core->act(QStringLiteral("trial"), QStringLiteral("not-now")));
        QVERIFY(d.fact(QStringLiteral("trial")).isEmpty());
        look(10);
        look(4);
        QVERIFY(d.fact(QStringLiteral("trial")).isEmpty());
        look(3);
        QCOMPARE(d.fact(QStringLiteral("trial")).value(QStringLiteral("line")).toString(), QStringLiteral("3 days left"));
        // Buy Shuffle opens the shop and closes the island.
        QVERIFY(d.core->act(QStringLiteral("trial"), QStringLiteral("buy")));
        QCOMPARE(d.urlsOpened, QStringList{QStringLiteral("https://shuffleplasma.com/buy")});
        QVERIFY(d.fact(QStringLiteral("trial")).isEmpty());
        look(2);
        QVERIFY(d.fact(QStringLiteral("trial")).isEmpty());
        look(1);
        QCOMPARE(d.fact(QStringLiteral("trial")).value(QStringLiteral("line")).toString(), QStringLiteral("1 day left"));
        // Add key opens the Shuffle page in System Settings.
        QVERIFY(d.core->act(QStringLiteral("trial"), QStringLiteral("open")));
        QCOMPARE(d.settingsOpened, QStringList{QStringLiteral("kcm_shuffle")});
        look(0);
        fact = d.fact(QStringLiteral("trial"));
        QCOMPARE(fact.value(QStringLiteral("line")).toString(), QStringLiteral("Your trial has ended"));
        QCOMPARE(fact.value(QStringLiteral("detail")).toString(),
                 QStringLiteral("Shuffle stays on until you sign out. Then this PC opens plain KDE Plasma with all your "
                                "apps and files. Add a key any time to bring Shuffle back."));
        QCOMPARE(fact.value(QStringLiteral("dismissText")).toString(), QStringLiteral("Switch now"));
        // Switch now, in Not now's place: Plasma's Sign Out question.
        QVERIFY(d.core->act(QStringLiteral("trial"), QStringLiteral("not-now")));
        QCOMPARE(d.signOutsAsked, 1);
        QVERIFY(d.fact(QStringLiteral("trial")).isEmpty());
        const QString logbook = d.logbook();
        QVERIFY(logbook.contains(QStringLiteral("Shuffle trial  Showed the island: 14 days left")));
        QVERIFY(logbook.contains(QStringLiteral("Shuffle trial  You chose to switch now; opened the Sign Out question.")));
        // What was said is kept across a restart: the ended island isn't shown again.
        d.make();
        d.core->check();
        QVERIFY(d.fact(QStringLiteral("trial")).isEmpty());
    }

    void notNowKeepsShuffleAWeekLongerThreeTimes()
    {
        Desk d;
        const QDate end(2027, 3, 18);
        const QString trial = QStringLiteral("trial");
        d.trial.known = true;
        d.trial.state = trial;
        d.trial.ends = end;
        d.trial.putOffLeft = 3;
        const auto look = [&d](const QDate &day) {
            d.now = QDateTime(day, QTime(12, 0), QTimeZone::utc());
            d.trial.daysLeft = int(qMax<qint64>(0, day.daysTo(d.trial.ends)));
            d.trial.state = d.trial.daysLeft > 0 ? QStringLiteral("trial") : QStringLiteral("ended");
            d.core->check();
        };
        // Days before the last, Not now only quiets the reminder.
        look(end.addDays(-14));
        QVERIFY(!d.fact(trial).value(QStringLiteral("detail")).toString().contains(QStringLiteral("a week longer")));
        QVERIFY(d.core->act(trial, QStringLiteral("not-now")));
        QCOMPARE(d.putOffs, 0);
        // The last day offers the week.
        look(end.addDays(-1));
        QCOMPARE(d.fact(trial).value(QStringLiteral("detail")).toString(),
                 QStringLiteral("Your trial ends on Thu 18 Mar. Without a key, this PC switches to plain KDE Plasma and "
                                "keeps every app and file. \"Not now\" keeps Shuffle a week longer, up to 3 times."));
        // inputOS couldn't: the card is back.
        d.putsOff = false;
        QVERIFY(d.core->act(trial, QStringLiteral("not-now")));
        QCOMPARE(d.fact(trial).value(QStringLiteral("line")).toString(), QStringLiteral("1 day left"));
        d.putsOff = true;
        QVERIFY(d.core->act(trial, QStringLiteral("not-now")));
        QCOMPARE(d.putOffs, 2);
        QVERIFY(d.fact(trial).isEmpty());
        // Quiet through the week, also at 3 days, until its last day.
        look(end.addDays(4));
        QVERIFY(d.fact(trial).isEmpty());
        look(end.addDays(6));
        QCOMPARE(d.fact(trial).value(QStringLiteral("line")).toString(), QStringLiteral("1 day left"));
        // Closing the card puts nothing off.
        QVERIFY(d.core->act(trial, QStringLiteral("dismiss")));
        QCOMPARE(d.putOffs, 2);
        // Ended with weeks left: Not now, not Switch now.
        look(end.addDays(7));
        QCOMPARE(d.fact(trial).value(QStringLiteral("dismissText")).toString(), QStringLiteral("Not now"));
        QVERIFY(d.core->act(trial, QStringLiteral("not-now")));
        look(end.addDays(13));
        QVERIFY(d.fact(trial).value(QStringLiteral("detail")).toString().endsWith(QStringLiteral("a week longer, one last time.")));
        QVERIFY(d.core->act(trial, QStringLiteral("not-now")));
        QCOMPARE(d.putOffs, 4);
        QCOMPARE(d.signOutsAsked, 0);
        // None left: the last card's answer is Switch now again.
        look(end.addDays(21));
        QCOMPARE(d.fact(trial).value(QStringLiteral("dismissText")).toString(), QStringLiteral("Switch now"));
        QVERIFY(d.core->act(trial, QStringLiteral("not-now")));
        QCOMPARE(d.putOffs, 4);
        QCOMPARE(d.signOutsAsked, 1);
    }

    void aLicenceThatEndedSaysSo()
    {
        Desk d;
        // The trial before it ended, and Core never ran while the key was good:
        // what was said then doesn't hold the licence's reminders back.
        d.trial.known = true;
        d.trial.state = QStringLiteral("ended");
        d.trial.ends = QDate(2028, 1, 3);
        d.now = QDateTime(QDate(2028, 1, 3), QTime(12, 0), QTimeZone::utc());
        d.core->check();
        QVERIFY(!d.fact(QStringLiteral("trial")).isEmpty());
        d.trial.licence = true;
        d.trial.state = QStringLiteral("trial");
        d.trial.ends = QDate(2028, 2, 9);
        d.trial.daysLeft = 30;
        d.now = QDateTime(QDate(2028, 1, 10), QTime(12, 0), QTimeZone::utc());
        d.core->check();
        QVERIFY(d.fact(QStringLiteral("trial")).isEmpty());
        d.trial.daysLeft = 14;
        d.now = QDateTime(QDate(2028, 1, 26), QTime(12, 0), QTimeZone::utc());
        d.core->check();
        const QVariantMap fact = d.fact(QStringLiteral("trial"));
        QCOMPARE(fact.value(QStringLiteral("title")).toString(), QStringLiteral("Shuffle licence"));
        QCOMPARE(fact.value(QStringLiteral("detail")).toString(),
                 QStringLiteral("Your licence has ended and Shuffle stays until Wed 9 Feb. Without a renewed one, this PC "
                                "then switches to plain KDE Plasma and keeps every app and file."));
    }

    void aKeyEndsShufflesTrialIsland()
    {
        Desk d;
        d.trial.known = true;
        d.trial.state = QStringLiteral("trial");
        d.trial.ends = QDate(2027, 3, 18);
        d.trial.daysLeft = 5;
        d.now = QDateTime(QDate(2027, 3, 13), QTime(12, 0), QTimeZone::utc());
        d.core->check();
        QVERIFY(!d.fact(QStringLiteral("trial")).isEmpty());
        // keyportal: state=keyed reads as no trial.
        d.trial = TrialLook();
        d.core->check();
        QVERIFY(d.fact(QStringLiteral("trial")).isEmpty());
        QVERIFY(!d.core->act(QStringLiteral("trial"), QStringLiteral("open")));
    }

    void shufflesTrialDuringDoNotDisturbGoesToTheTicker()
    {
        Desk d;
        d.doNotDisturb = true;
        d.trial.known = true;
        d.trial.state = QStringLiteral("trial");
        d.trial.ends = QDate(2027, 3, 18);
        d.trial.daysLeft = 14;
        d.now = QDateTime(QDate(2027, 3, 4), QTime(12, 0), QTimeZone::utc());
        d.core->check();
        QVERIFY(d.fact(QStringLiteral("trial")).isEmpty());
        QCOMPARE(d.ticker.size(), 1);
        QVERIFY(d.ticker.first().startsWith(QStringLiteral("Shuffle trial · 14 days left | ")));
    }

    void aBackupLeftTooLongIsSaidOnceAtAWeekAndAgainAtTwo()
    {
        Desk d;
        const auto after = [&d](int days) {
            d.now = d.backup.last.addDays(days).addSecs(3600);
            d.core->check();
        };
        const QString topic = QStringLiteral("backup");
        // None set up: nothing, ever.
        d.core->check();
        QVERIFY(d.fact(topic).isEmpty());
        QVERIFY(!d.core->act(topic, QStringLiteral("open")));
        d.backup.known = true;
        d.backup.drive = QStringLiteral("Samsung T7");
        d.backup.made = d.backup.last = Start;
        after(6);
        QVERIFY(d.fact(topic).isEmpty());
        QVERIFY(d.ticker.isEmpty());
        after(7);
        QCOMPARE(d.ticker, QStringList{QStringLiteral("Backup · 7 days since the last one | Plug in Samsung T7 and it catches up by itself")});
        QCOMPARE(d.topics, QStringList{topic});
        QCOMPARE(d.fact(topic).value(QStringLiteral("attention")).toString(), QStringLiteral("none"));
        after(9);
        QCOMPARE(d.ticker.size(), 1);
        QCOMPARE(d.fact(topic).value(QStringLiteral("line")).toString(), QStringLiteral("9 days since the last one"));
        after(14);
        QCOMPARE(d.ticker.size(), 1);
        QCOMPARE(d.fact(topic).value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        QVERIFY(d.core->act(topic, QStringLiteral("not-now")));
        after(20);
        QCOMPARE(d.fact(topic).value(QStringLiteral("attention")).toString(), QStringLiteral("none"));
        // Kept across a restart: not said again.
        d.make();
        d.core->check();
        QCOMPARE(d.fact(topic).value(QStringLiteral("attention")).toString(), QStringLiteral("none"));
        after(28);
        QCOMPARE(d.fact(topic).value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        QVERIFY(d.core->act(topic, QStringLiteral("open")));
        QCOMPARE(d.opened, QStringList{topic});
        // The drive came back: settled, and the next time starts over.
        d.backup.last = d.now;
        d.core->check();
        QVERIFY(d.fact(topic).isEmpty());
        QVERIFY(d.logbook().contains(QStringLiteral("Backup  Settled at Backed up today, To Samsung T7.")));
        after(8);
        QCOMPARE(d.ticker.size(), 2);
    }

    void aBackupThatNeedsThePersonIsSaidTheSameDay()
    {
        const auto said = [](const QString &failed, int days, bool damaged = false) {
            BackupLook look;
            look.known = true;
            look.drive = QStringLiteral("Samsung T7");
            look.last = Start;
            look.failed = failed;
            look.damaged = damaged;
            const BackupFact fact = judge(look, Start.addDays(days));
            return QStringLiteral("%1 %2").arg(fact.step).arg(fact.words);
        };
        QCOMPARE(said({}, 0), QStringLiteral("0 Backed up today, to Samsung T7."));
        QCOMPARE(said({}, 1), QStringLiteral("0 Backed up yesterday, to Samsung T7."));
        QCOMPARE(said(QStringLiteral("full"), 1), QStringLiteral("1 The drive is full. The last backup didn't fit on Samsung T7."));
        QCOMPARE(said(QStringLiteral("read-only"), 1), QStringLiteral("1 The drive can't be written to. Samsung T7 can only be read."));
        QCOMPARE(said(QStringLiteral("no-password"), 0),
                 QStringLiteral("1 Your password no longer opens it. Change it in Backup, and it does again."));
        // One pulled out halfway carries on by itself, and an unknown reason
        // gets a second try.
        QCOMPARE(said(QStringLiteral("unplugged"), 1), QStringLiteral("0 Backed up yesterday, to Samsung T7."));
        QCOMPARE(said(QStringLiteral("failed"), 1), QStringLiteral("0 Backed up yesterday, to Samsung T7."));
        QCOMPARE(said(QStringLiteral("failed"), 2), QStringLiteral("1 2 days since the last one. The last try stopped partway."));
        // A disk inside the computer waits for a person to open it.
        QCOMPARE(said(QStringLiteral("closed"), 1), QStringLiteral("0 Backed up yesterday, to Samsung T7."));
        QCOMPARE(said(QStringLiteral("closed"), 2),
                 QStringLiteral("1 2 days since the last one. Open Samsung T7 in Files and it catches up by itself."));
        QCOMPARE(said({}, 0, true), QStringLiteral("2 Part of it is damaged. Your files on this computer are fine."));
        // Before the first has finished, from the day it was set up, and a
        // drive without a name.
        BackupLook look;
        look.known = true;
        look.made = Start;
        QCOMPARE(judge(look, Start).words, QStringLiteral("The first backup to the backup drive hasn't finished yet."));
        QCOMPARE(judge(look, Start.addDays(8)).words,
                 QStringLiteral("The first one hasn't finished. Plug in the backup drive and it catches up by itself."));
        // More notices, sooner; fewer, later.
        QCOMPARE(backupLimits(100).ticker, 3);
        QCOMPARE(backupLimits(0).ticker, 14);
    }

    void aFolderOnTheNetworkIsToldWithoutTouchingIt()
    {
        QTemporaryDir dir;
        const QString home = QFileInfo(dir.path()).canonicalFilePath();
        QVERIFY(QDir(home).mkpath(QStringLiteral("Downloads/in")) && QDir(home).mkpath(QStringLiteral("my share/x")) && QDir(home).mkpath(QStringLiteral("vault")));
        const auto link = [&home](const char *to, const char *name) { return ::symlink(to, QFile::encodeName(home + QLatin1Char('/') + QLatin1String(name)).constData()) == 0; };
        QVERIFY(link("my share/x", "byLink") && link("../nowhere/./gone", "dead") && link("round", "round") && link("Downloads", "here") && link("byLink/deep", "twice"));
        const QByteArray mounts = QStringLiteral("22 1 0:20 / / rw - ext4 /dev/sda1 rw\n"
                                                 "40 22 0:40 / %1/my\\040share rw shared:3 - nfs4 nas:/all rw\n"
                                                 "41 22 0:41 / %1/vault rw - fuse.gocryptfs %1/v rw\n"
                                                 "42 22 0:42 / %1/cloud rw - fuse.rclone drive: rw\n"
                                                 "43 22 0:43 / %1/auto rw - autofs systemd-1 rw\n").arg(home).toUtf8();
        const auto away = [&](const char *name) { return onNetwork(home + QLatin1Char('/') + QLatin1String(name), mounts); };
        for (const char *name : {"my share", "my share/x", "byLink", "twice", "cloud", "auto"})
            QVERIFY2(away(name), name);
        for (const char *name : {"Downloads", "Downloads/in", "here", "dead", "round", "vault", "my", "my shared"})
            QVERIFY2(!away(name), name);
        QVERIFY(!onNetwork(home));
    }

    void theBackupsNoteIsRead()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("backup.json"));
        QVERIFY(!readBackup(path).known);
        const auto write = [&path](const QByteArray &text) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(text);
        };
        write("{\"id\": \"a1\", \"label\": \"Samsung T7\", \"made\": \"2026-10-01T08:00:00+02:00\",\n"
              " \"last\": {\"time\": \"2026-10-14T21:05:09+02:00\", \"files\": 12}, \"failed\": \"full\", \"sound\": true}");
        BackupLook look = readBackup(path);
        QVERIFY(look.known && !look.damaged);
        QCOMPARE(look.drive, QStringLiteral("Samsung T7"));
        QCOMPARE(look.failed, QStringLiteral("full"));
        QCOMPARE(look.last, QDateTime(QDate(2026, 10, 14), QTime(19, 5, 9), QTimeZone::utc()));
        write("{\"id\": \"a1\", \"made\": \"2026-10-01T08:00:00+02:00\", \"last\": null, \"failed\": null, \"sound\": false}");
        look = readBackup(path);
        QVERIFY(look.known && look.damaged && !look.last.isValid());
        write("half a fi");
        QVERIFY(!readBackup(path).known);
    }

    void inputOSsTrialStatusIsReadForToday()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("status"));
        const auto write = [&file](const QByteArray &text) {
            QFile out(file);
            QVERIFY(out.open(QIODevice::WriteOnly));
            out.write(text);
        };
        QVERIFY(!readTrial(file, QDate(2027, 3, 1), true).known);
        write("state=trial\nstarted=2026-12-18\nends=2027-03-18\nseen=2027-03-01\n");
        TrialLook look = readTrial(file, QDate(2027, 3, 4), true);
        QVERIFY(look.known);
        QCOMPARE(look.daysLeft, 14);
        QCOMPARE(trialStep(look), 1);
        // A clock set back counts from the latest day seen.
        QCOMPARE(readTrial(file, QDate(2026, 12, 25), true).daysLeft, 17);
        QCOMPARE(trialStep(readTrial(file, QDate(2027, 3, 15), true)), 2);
        QCOMPARE(trialStep(readTrial(file, QDate(2027, 3, 17), true)), 3);
        // A clock the network hasn't set, wrongly far ahead, ends nothing.
        look = readTrial(file, QDate(2030, 1, 1), false);
        QCOMPARE(look.state, QStringLiteral("trial"));
        QCOMPARE(look.daysLeft, 17);
        // The last day is the day it ends.
        look = readTrial(file, QDate(2027, 3, 18), true);
        QCOMPARE(look.state, QStringLiteral("ended"));
        QCOMPARE(trialStep(look), 4);
        write("state=keyed\n");
        QVERIFY(!readTrial(file, QDate(2027, 3, 18), true).known);
        // Once returned to plain Plasma, Core isn't there to read it, and says nothing.
        write("state=returned\nends=2027-03-18\n");
        QVERIFY(!readTrial(file, QDate(2027, 3, 20), true).known);
        write("state=ending\nwhat=licence\nends=2028-02-09\nseen=2028-02-01\nput-off-left=2\n");
        look = readTrial(file, QDate(2028, 2, 8), true);
        QVERIFY(look.licence);
        QCOMPARE(look.state, QStringLiteral("trial"));
        QCOMPARE(look.putOffLeft, 2);
        QCOMPARE(trialStep(look), 3);
        // Nobody has signed in with Shuffle yet: no end, and nothing to say.
        write("state=trial\ndays=90\n");
        QVERIFY(!readTrial(file, QDate(2027, 3, 20), true).known);
        write("state=trial\nends=soon\n");
        QVERIFY(!readTrial(file, QDate(2027, 3, 20), true).known);
    }

    void toldNotToTellAgainItStopsForGood()
    {
        Desk d;
        d.core->seeInstaller(QStringLiteral("ZoomInstaller.exe"));
        QVERIFY(d.core->act(QStringLiteral("windows"), QStringLiteral("never")));
        QVERIFY(!d.core->watchesDownloads());
        QVERIFY(d.fact(QStringLiteral("windows")).isEmpty());
        d.make();
        QVERIFY(!d.core->watchesDownloads());
        d.now = d.now.addDays(2);
        d.core->seeInstaller(QStringLiteral("ChromeSetup.exe"));
        QVERIFY(d.ticker.isEmpty());
        QVERIFY(d.fact(QStringLiteral("windows")).isEmpty());
    }

    void windowsProgramsSwitchedOffAreSilent()
    {
        Desk d;
        {
            QSettings settings(d.dir.filePath(QStringLiteral("corerc")), QSettings::IniFormat);
            settings.setValue(QStringLiteral("Windows/Enabled"), false);
        }
        QVERIFY(!d.core->watchesDownloads());
        d.core->seeInstaller(QStringLiteral("ZoomInstaller.exe"));
        QVERIFY(d.fact(QStringLiteral("windows")).isEmpty());
        QVERIFY(!d.core->act(QStringLiteral("windows"), QStringLiteral("open")));
    }

    void aReplacedKernelAsksForARestartOncePerKernel()
    {
        Desk d;
        d.core->lookAtRestart();
        QVERIFY(d.ticker.isEmpty());
        QVERIFY(!d.core->act(QStringLiteral("restart"), QStringLiteral("open")));
        // Do Not Disturb holds it until it is off.
        d.kernelGone = QStringLiteral("6.17.5-arch1-1");
        d.doNotDisturb = true;
        d.core->lookAtRestart();
        QVERIFY(d.ticker.isEmpty());
        d.doNotDisturb = false;
        d.core->lookAtRestart();
        QCOMPARE(d.ticker, QStringList{QStringLiteral(
                               "Restart to finish an update | USB drives and new devices work again after a restart")});
        QCOMPARE(d.topics, QStringList{QStringLiteral("restart")});
        QVERIFY(d.logbook().contains(QStringLiteral("Restart  An update replaced the running kernel (6.17.5-arch1-1)")));
        // Said once for that kernel, through a restart of Core too.
        d.core->lookAtRestart();
        d.make();
        d.core->lookAtRestart();
        QCOMPARE(d.ticker.size(), 1);
        // A tap asks Plasma's Restart question; nothing restarts by itself.
        QVERIFY(d.core->act(QStringLiteral("restart"), QStringLiteral("open")));
        QCOMPARE(d.restartsAsked, 1);
        // The next kernel the update replaces is said again.
        d.kernelGone = QStringLiteral("6.17.6-arch1-1");
        d.core->lookAtRestart();
        QCOMPARE(d.ticker.size(), 2);
        // Switched off: silent.
        {
            QSettings settings(d.dir.filePath(QStringLiteral("corerc")), QSettings::IniFormat);
            settings.setValue(QStringLiteral("Restart/Enabled"), false);
        }
        d.kernelGone = QStringLiteral("6.17.7-arch1-1");
        d.core->lookAtRestart();
        QCOMPARE(d.ticker.size(), 2);
        QVERIFY(!d.core->act(QStringLiteral("restart"), QStringLiteral("open")));
    }

    void aChangedDesktopAsksToSignOutOnceASignIn()
    {
        Desk d;
        d.shuffle = true;
        d.core->lookAtRestart();
        QVERIFY(d.ticker.isEmpty());
        QVERIFY(!d.core->act(QStringLiteral("signout"), QStringLiteral("open")));
        d.desktopChanged = true;
        d.doNotDisturb = true;
        d.core->lookAtRestart();
        QVERIFY(d.ticker.isEmpty());
        d.doNotDisturb = false;
        d.core->lookAtRestart();
        QCOMPARE(d.ticker, QStringList{QStringLiteral(
                               "Sign out to finish the Shuffle update | Your desktop picks up its new parts when you sign back in")});
        QCOMPARE(d.topics, QStringList{QStringLiteral("signout")});
        // Once in this sign-in, through a restart of Core too.
        d.core->lookAtRestart();
        d.make();
        d.core->lookAtRestart();
        QCOMPARE(d.ticker.size(), 1);
        QVERIFY(d.core->act(QStringLiteral("signout"), QStringLiteral("open")));
        QCOMPARE(d.signOutsAsked, 1);
        QCOMPARE(d.restartsAsked, 0);
        // The next sign-in, with Shuffle gone: said again, in plain words.
        d.signIn = QStringLiteral("2");
        d.shuffle = false;
        d.core->lookAtRestart();
        QCOMPARE(d.ticker.last(), QStringLiteral(
                                      "Sign out to finish an update | Your desktop picks up its new parts when you sign back in"));
        // A replaced kernel says only restart, which finishes both.
        d.signIn = QStringLiteral("3");
        d.kernelGone = QStringLiteral("6.17.5-arch1-1");
        d.core->lookAtRestart();
        QCOMPARE(d.ticker.size(), 3);
        QVERIFY(d.ticker.last().startsWith(QStringLiteral("Restart to finish an update")));
        d.core->lookAtRestart();
        QCOMPARE(d.ticker.size(), 3);
    }

    void downloadsSpeakPastFiveGigabytesAndAgainFiveLater()
    {
        Desk d;
        QVERIFY(d.core->watchesTidy());
        d.core->seeTidy(4 * Gb);
        QVERIFY(d.ticker.isEmpty());
        d.core->seeTidy(qint64(7.4 * Gb));
        QCOMPARE(d.ticker, QStringList{QStringLiteral("Downloads · 7.4 GB | Tidy up Downloads")});
        QCOMPARE(d.topics, QStringList{QStringLiteral("tidy")});
        QVERIFY(d.logbook().contains(QStringLiteral("Tidy up  Told the ticker: Downloads and the Desktop hold 7.4 GB.")));
        // Growing, but not yet 5 GB more: quiet.
        d.core->seeTidy(11 * Gb);
        QCOMPARE(d.ticker.size(), 1);
        // Remembered through a restart.
        d.make();
        d.core->seeTidy(12 * Gb);
        QCOMPARE(d.ticker.size(), 1);
        d.core->seeTidy(qint64(12.5 * Gb));
        QCOMPARE(d.ticker.size(), 2);
        // Tidied to 2 GB: the next mark is 7 GB.
        d.core->seeTidy(2 * Gb);
        d.core->seeTidy(6 * Gb);
        QCOMPARE(d.ticker.size(), 2);
        // Do Not Disturb holds it until it is off.
        d.doNotDisturb = true;
        d.core->seeTidy(8 * Gb);
        QCOMPARE(d.ticker.size(), 2);
        d.doNotDisturb = false;
        d.core->seeTidy(8 * Gb);
        QCOMPARE(d.ticker.size(), 3);
        // A tap opens the card.
        QVERIFY(d.core->act(QStringLiteral("tidy"), QStringLiteral("open")));
        QCOMPARE(d.opened, QStringList{QStringLiteral("tidy")});
        QVERIFY(d.logbook().contains(QStringLiteral("Tidy up  You opened Tidy up Downloads.")));
        // Switched off: silent, and a tap opens nothing.
        {
            QSettings settings(d.dir.filePath(QStringLiteral("corerc")), QSettings::IniFormat);
            settings.setValue(QStringLiteral("Tidy/Enabled"), false);
        }
        QVERIFY(!d.core->watchesTidy());
        d.core->seeTidy(40 * Gb);
        QCOMPARE(d.ticker.size(), 3);
        QVERIFY(!d.core->act(QStringLiteral("tidy"), QStringLiteral("open")));
    }

    void theAppStoreIsOfferedOnlyWhereMissing()
    {
        Desk d;
        bool missing = true;
        d.wire = [&missing](Core::Hooks &hooks) { hooks.appStoreMissing = [&missing] { return missing; }; };
        d.make();
        QSignalSpy changed(d.core.get(), &Core::actionsChanged);
        const auto ids = [&d] {
            QStringList list;
            for (const QVariantMap &action : d.core->offeredActions())
                list.append(action.value(QStringLiteral("id")).toString());
            return list;
        };
        QVERIFY(!ids().contains(QStringLiteral("appstore")));
        d.core->lookAtAppStore();
        QCOMPARE(changed.size(), 1);
        // The app store is offered just before Install an app.
        QCOMPARE(ids().indexOf(QStringLiteral("appstore")) + 1, ids().indexOf(QStringLiteral("install")));
        // Looking again with nothing changed says nothing.
        d.core->lookAtAppStore();
        QCOMPARE(changed.size(), 1);
        QVERIFY(d.core->openAction(QStringLiteral("appstore"), QStringLiteral("anything")));
        QCOMPARE(d.opened.last(), QStringLiteral("appstore"));
        missing = false;
        d.core->check();
        QCOMPARE(changed.size(), 2);
        QVERIFY(!ids().contains(QStringLiteral("appstore")));
        // Its card still opens, to say the computer has one.
        QVERIFY(d.core->openAction(QStringLiteral("appstore"), QString()));
    }

    void theHelpersAnswerToWindowsWords()
    {
        const auto findsBy = [](const QString &words) {
            for (const QVariantMap &action : Core::actions()) {
                if (action.value(QStringLiteral("keywords")).toStringList().contains(words))
                    return action.value(QStringLiteral("id")).toString();
            }
            return QString();
        };
        QCOMPARE(findsBy(QStringLiteral("add or remove programs")), QStringLiteral("install"));
        QCOMPARE(findsBy(QStringLiteral("disk cleanup")), QStringLiteral("space"));
        QCOMPARE(findsBy(QStringLiteral("windows update")), QStringLiteral("update"));
        QCOMPARE(findsBy(QStringLiteral("system restore")), QStringLiteral("restore"));
    }

    void devicesAreReadFromWhatTheBusSays()
    {
        // UDisks2: only a drive that can be unplugged.
        const auto stick = driveFrom({{QStringLiteral("Id"), QStringLiteral("SanDisk-Cruzer-Blade-4C53")},
                                      {QStringLiteral("Vendor"), QStringLiteral("SanDisk")},
                                      {QStringLiteral("Model"), QStringLiteral("Cruzer_Blade  ")},
                                      {QStringLiteral("Removable"), true}});
        QVERIFY(stick);
        QCOMPARE(stick->id, QStringLiteral("SanDisk-Cruzer-Blade-4C53"));
        QCOMPARE(stick->name, QStringLiteral("SanDisk Cruzer Blade"));
        QVERIFY(!driveFrom({{QStringLiteral("Id"), QStringLiteral("Samsung-SSD-990")}, {QStringLiteral("Removable"), false}}));
        QCOMPARE(driveFrom({{QStringLiteral("Id"), QStringLiteral("x")}, {QStringLiteral("Removable"), true}})->name,
                 QStringLiteral("A drive"));
        // BlueZ: only once paired, by its own name.
        const QVariantMap headphones{{QStringLiteral("Address"), QStringLiteral("AC:80:0A:12:34:56")},
                                     {QStringLiteral("Alias"), QStringLiteral("WH-1000XM4")},
                                     {QStringLiteral("Paired"), true}};
        QCOMPARE(bluetoothFrom(headphones)->name, QStringLiteral("WH-1000XM4"));
        QCOMPARE(bluetoothFrom(headphones)->id, QStringLiteral("AC:80:0A:12:34:56"));
        // Saved, and connected only while BlueZ says so.
        QVERIFY(!bluetoothFrom(headphones)->connected);
        QVariantMap on = headphones;
        on.insert(QStringLiteral("Connected"), true);
        QVERIFY(bluetoothFrom(on)->connected);
        QVariantMap unpaired = headphones;
        unpaired.insert(QStringLiteral("Paired"), false);
        QVERIFY(!bluetoothFrom(unpaired));
        // A printer by the model systemd describes it with.
        QCOMPARE(printerFrom(QStringLiteral("LaserJet_M110we"))->name, QStringLiteral("LaserJet M110we"));
        QVERIFY(!printerFrom(QStringLiteral("  ")));
        QCOMPARE(deviceSettingsPage(DeviceKind::Bluetooth), QStringLiteral("kcm_bluetooth"));
    }

    void theDriveWithSavedThingsOpensTheirCard()
    {
        const QString own = QStringLiteral("1111-AAAA");
        const QString saved = QStringLiteral("2222-BBBB");
        const QStringList bring{QStringLiteral("bring")};
        {
            // In at the first sign-in; said once while it stays in.
            Desk d;
            d.savedThings = {saved, false};
            QVERIFY(d.core->awaitsSavedThings());
            d.core->seeFilesystems({own, saved.toLower()});
            d.core->openWaiting();
            QCOMPARE(d.opened, bring);
            d.core->seeFilesystems({own, saved, QStringLiteral("3333-CCCC")});
            d.core->openWaiting();
            QCOMPARE(d.opened, bring);
        }
        Desk d;
        d.savedThings = {saved, false};
        d.core->seeFilesystems({own});
        d.core->openWaiting();
        QVERIFY(d.opened.isEmpty());
        // Plugged in later, and again after Not now.
        d.core->seeFilesystems({own, saved});
        d.core->openWaiting();
        QCOMPARE(d.opened, bring);
        d.savedThings.later = true;
        d.core->seeFilesystems({own});
        d.core->openWaiting();
        d.core->seeFilesystems({own, saved});
        d.core->openWaiting();
        QCOMPARE(d.opened, bring + bring);
        // Left in after Not now, the next sign-in says nothing.
        d.opened.clear();
        d.make();
        d.core->seeFilesystems({own, saved});
        d.core->openWaiting();
        QVERIFY(d.opened.isEmpty());
        // Brought over, or nothing saved: nothing waits.
        d.savedThings = {};
        QVERIFY(!d.core->awaitsSavedThings());
        d.core->seeFilesystems({own});
        d.core->openWaiting();
        d.core->seeFilesystems({own, saved, QString()});
        d.core->openWaiting();
        QVERIFY(d.opened.isEmpty());
        // Switched off.
        d.savedThings = {saved, false};
        QSettings(d.dir.filePath(QStringLiteral("corerc")), QSettings::IniFormat).setValue(QStringLiteral("Bring/Enabled"), false);
        d.core->seeFilesystems({own});
        d.core->openWaiting();
        d.core->seeFilesystems({own, saved});
        d.core->openWaiting();
        QVERIFY(d.opened.isEmpty() && !d.core->awaitsSavedThings());
    }

    void theCardOfSavedThingsWaitsForTheWelcome()
    {
        const QString saved = QStringLiteral("2222-BBBB");
        const QStringList bring{QStringLiteral("bring")};
        Desk d;
        d.savedThings = {saved, false};
        d.welcome = Welcome::SettingUp;
        d.core->seeFilesystems({saved});
        d.core->openWaiting();
        QVERIFY(d.opened.isEmpty() && d.ticker.isEmpty() && d.core->openWaits());
        // A moment between Set up's programs is not its end.
        d.welcome = Welcome::None;
        d.core->openWaiting();
        d.welcome = Welcome::SettingUp;
        d.core->openWaiting();
        QVERIFY(d.opened.isEmpty());
        // Left open for long, the ticker says it, once.
        d.now = d.now.addSecs(700);
        d.core->openWaiting();
        d.core->openWaiting();
        QCOMPARE(d.ticker, QStringList{QStringLiteral("Your things are here · Bring them in | The USB drive they were saved to is plugged in")});
        d.welcome = Welcome::None;
        d.core->openWaiting();
        d.core->openWaiting();
        QCOMPARE(d.opened, bring);
        QVERIFY(!d.core->openWaits());
        // The desktop restarted under the card: again, but not without end.
        for (int fell = 0; fell < 4; ++fell) {
            d.core->savedCardFell();
            d.core->openWaiting();
        }
        QCOMPARE(d.opened, bring + bring + bring);
        // Plugged in over the welcome: said at once, and opened from there.
        d.opened.clear();
        d.ticker.clear();
        d.welcome = Welcome::SettingUp;
        d.core->seeFilesystems({});
        d.core->seeFilesystems({saved});
        QCOMPARE(d.ticker.size(), 1);
        QVERIFY(d.core->act(QStringLiteral("bring"), QStringLiteral("open")));
        QCOMPARE(d.opened, bring);
        // Taken out, or answered, while it waited.
        d.opened.clear();
        d.core->seeFilesystems({});
        d.core->seeFilesystems({saved});
        QVERIFY(d.core->openWaits());
        d.core->seeFilesystems({});
        QVERIFY(!d.core->openWaits());
        d.core->seeFilesystems({saved});
        d.savedThings = {};
        d.welcome = Welcome::None;
        d.core->openWaiting();
        d.core->openWaiting();
        QVERIFY(d.opened.isEmpty() && !d.core->openWaits());

        // The start page may stay open for days: the ticker says it at once.
        Desk later;
        later.savedThings = {saved, false};
        later.welcome = Welcome::StartPage;
        later.core->seeFilesystems({saved});
        QCOMPARE(later.ticker.size(), 1);
        QVERIFY(later.opened.isEmpty());

        const auto is = [](const QString &line, bool reached = false) { return welcomeOf(line.split(QLatin1Char(' ')), reached); };
        QCOMPARE(is(QStringLiteral("/usr/bin/shuffle-settings --first-run")), Welcome::SettingUp);
        QCOMPARE(is(QStringLiteral("/usr/bin/shuffle-settings --first-run"), true), Welcome::StartPage);
        QCOMPARE(is(QStringLiteral("/usr/bin/shuffle-settings --start")), Welcome::StartPage);
        QCOMPARE(is(QStringLiteral("/usr/bin/shuffle-settings --welcome setup"), true), Welcome::SettingUp);
        QCOMPARE(is(QStringLiteral("/bin/bash /usr/bin/shuffle-setup on"), true), Welcome::SettingUp);
        QCOMPARE(is(QStringLiteral("/usr/bin/shuffle-settings")), Welcome::None);
        QCOMPARE(is(QString()), Welcome::None);
    }

    void theInstallersNoteAndTheAnswerToItAreRead()
    {
        QTemporaryDir dir;
        const QString note = dir.filePath(QStringLiteral("note"));
        const QString answer = dir.filePath(QStringLiteral("answer"));
        const auto put = [](const QString &path, const QByteArray &words) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly) && file.write(words) == words.size());
        };
        const QString pat = QStringLiteral("pat");
        QVERIFY(readSavedThings(note, answer, pat).drive.isEmpty());
        put(note, R"({"version": 1, "uuid": "2222-BBBB", "folder": "Pat", "saved": 9, "person": "pat"})");
        QCOMPARE(readSavedThings(note, answer, pat).drive, QStringLiteral("2222-BBBB"));
        QVERIFY(readSavedThings(note, answer, QStringLiteral("ann")).drive.isEmpty());
        put(answer, R"({"came": [], "later": {"folder": "Pat", "saved": 9}})");
        QVERIFY(readSavedThings(note, answer, pat).later);
        put(answer, R"({"came": [{"folder": "Pat", "saved": 8}], "later": {"folder": "Pat", "saved": 8}})");
        QVERIFY(!readSavedThings(note, answer, pat).drive.isEmpty() && !readSavedThings(note, answer, pat).later);
        put(answer, R"({"came": [{"folder": "Pat", "saved": 9}]})");
        QVERIFY(readSavedThings(note, answer, pat).drive.isEmpty());
        // Two people's: each account is asked until something came over there.
        put(note, R"({"version": 1, "uuid": "2222-BBBB", "folder": "Pat", "saved": 9, "person": "pat", "others": [{"folder": "Ann", "saved": 10}]})");
        const QString ann = QStringLiteral("ann");
        QVERIFY(readSavedThings(note, answer, pat).drive.isEmpty());
        QVERIFY(!readSavedThings(note, dir.filePath(QStringLiteral("none")), ann).drive.isEmpty());
        put(answer, R"({"came": [{"folder": "Ann", "saved": 10}]})");
        QVERIFY(readSavedThings(note, answer, ann).drive.isEmpty());
        // Ann's was saved first, though the new account is Pat's.
        put(note, R"({"version": 1, "uuid": "2222-BBBB", "folder": "Ann", "saved": 9, "person": "pat", "others": [{"folder": "Pat", "saved": 10}]})");
        QVERIFY(!readSavedThings(note, dir.filePath(QStringLiteral("none")), pat).drive.isEmpty());
        put(answer, R"({"came": [{"folder": "Pat", "saved": 10}], "later": null})");
        QVERIFY(readSavedThings(note, answer, pat).drive.isEmpty());
        put(answer, R"({"came": [{"folder": "Ann", "saved": 9}], "later": null})");
        QVERIFY(readSavedThings(note, answer, ann).drive.isEmpty());
        put(note, "not json");
        QVERIFY(readSavedThings(note, answer, pat).drive.isEmpty());
    }

    void aNewDeviceSpeaksOnceAtTheTickerAndOpensItsSettings()
    {
        Desk d;
        QVERIFY(d.core->watchesDevices());
        const Device stick{DeviceKind::Drive, QStringLiteral("SanDisk-1"), QStringLiteral("SanDisk Cruzer Blade")};
        const Device disk{DeviceKind::Drive, QStringLiteral("WD-2"), QStringLiteral("WD Elements")};
        const Device printer{DeviceKind::Printer, QStringLiteral("LaserJet M110we"), QStringLiteral("LaserJet M110we")};
        // What is there when Core first looks is known already.
        d.core->seeDevices(DeviceKind::Drive, {stick});
        d.core->seeDevices(DeviceKind::Printer, {});
        QVERIFY(d.ticker.isEmpty());
        QVERIFY(d.logbook().contains(QStringLiteral("Devices  Looked at the drives here: 1 known.")));
        // One plugged in later is news once, at the ticker, during Do Not Disturb too.
        d.doNotDisturb = true;
        d.core->seeDevices(DeviceKind::Drive, {stick, disk});
        QCOMPARE(d.ticker, QStringList{QStringLiteral("New drive · Set it up | WD Elements")});
        QCOMPARE(d.topics, QStringList{QStringLiteral("devices")});
        QVERIFY(d.logbook().contains(QStringLiteral("Devices  New drive: WD Elements.")));
        d.core->seeDevices(DeviceKind::Drive, {stick});
        d.core->seeDevices(DeviceKind::Drive, {stick, disk});
        QCOMPARE(d.ticker.size(), 1);
        // It never takes the island, and has no fact.
        for (const QVariantMap &fact : d.core->facts())
            QVERIFY(fact.value(QStringLiteral("topic")).toString() != QStringLiteral("devices"));
        // A tap opens the settings for the kind it spoke of last.
        d.core->seeDevices(DeviceKind::Printer, {printer});
        QCOMPARE(d.ticker.last(), QStringLiteral("New printer · Set it up | LaserJet M110we"));
        QVERIFY(d.core->act(QStringLiteral("devices"), QStringLiteral("open")));
        QCOMPARE(d.settingsOpened, QStringList{QStringLiteral("kcm_printer_manager")});
        QVERIFY(d.logbook().contains(QStringLiteral("Devices  You opened the printer settings.")));
        QVERIFY(!d.core->act(QStringLiteral("devices"), QStringLiteral("not-now")));
        // Known across a restart.
        d.make();
        d.core->seeDevices(DeviceKind::Printer, {printer});
        d.core->seeDevices(DeviceKind::Drive, {stick, disk});
        QCOMPARE(d.ticker.size(), 2);
        QVERIFY(d.core->act(QStringLiteral("devices"), QStringLiteral("open")));
        // A kind whose settings page isn't installed is kept in the logbook alone.
        d.settingsInstalled.removeAll(QStringLiteral("kcm_bluetooth"));
        d.core->seeDevices(DeviceKind::Bluetooth, {});
        d.core->seeDevices(DeviceKind::Bluetooth, {{DeviceKind::Bluetooth, QStringLiteral("AC:80"), QStringLiteral("WH-1000XM4")}});
        QCOMPARE(d.ticker.size(), 2);
        QVERIFY(d.logbook().contains(QStringLiteral("Devices  New Bluetooth device: WH-1000XM4.")));
    }

    void controllersAndScreensAreReadFromTheKernelsFolders()
    {
        QTemporaryDir sys;
        const auto put = [&sys](const QString &path, const QByteArray &bytes) {
            QDir().mkpath(QFileInfo(sys.filePath(path)).absolutePath());
            QFile file(sys.filePath(path));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(bytes);
        };
        // A game pad, and a keyboard's event node beside it that is no
        // controller.
        put(QStringLiteral("input/js0/device/name"), "Xbox Wireless Controller\n");
        put(QStringLiteral("input/js0/device/id/vendor"), "045e\n");
        put(QStringLiteral("input/js0/device/id/product"), "0b13\n");
        put(QStringLiteral("input/js0/device/uniq"), "98:7a:14:00:00:01\n");
        put(QStringLiteral("input/event3/device/name"), "AT Translated Set 2 keyboard\n");
        // The kernel gives a js node to an absolute pointer too, such as a
        // virtual machine's mouse: left, right and middle buttons, X and Y,
        // and a wheel. It is no controller.
        put(QStringLiteral("input/js1/device/name"), "Demo absolute mouse\n");
        put(QStringLiteral("input/js1/device/id/vendor"), "1234\n");
        put(QStringLiteral("input/js1/device/id/product"), "5678\n");
        put(QStringLiteral("input/js1/device/capabilities/key"), "70000 0 0 0 0\n");
        put(QStringLiteral("input/js1/device/capabilities/abs"), "3\n");
        // A game pad that lists its buttons: BTN_SOUTH and BTN_EAST, with the
        // sticks.
        put(QStringLiteral("input/js2/device/name"), "8BitDo Pro 2\n");
        put(QStringLiteral("input/js2/device/id/vendor"), "2dc8\n");
        put(QStringLiteral("input/js2/device/id/product"), "6003\n");
        put(QStringLiteral("input/js2/device/capabilities/key"), "3000000000000 0 0 0 0\n");
        put(QStringLiteral("input/js2/device/capabilities/abs"), "3003f\n");
        // A wheel with pedals and no buttons the kernel names for a pad.
        put(QStringLiteral("input/js3/device/name"), "Racing wheel\n");
        put(QStringLiteral("input/js3/device/id/vendor"), "046d\n");
        put(QStringLiteral("input/js3/device/id/product"), "c24f\n");
        put(QStringLiteral("input/js3/device/capabilities/key"), "0\n");
        put(QStringLiteral("input/js3/device/capabilities/abs"), "703\n");
        const QList<Device> found = controllersIn(sys.filePath(QStringLiteral("input")));
        QStringList names;
        for (const Device &d : found)
            names.append(d.name);
        QCOMPARE(names, (QStringList{QStringLiteral("Xbox Wireless Controller"), QStringLiteral("8BitDo Pro 2"),
                                     QStringLiteral("Racing wheel")}));
        const QList<Device> pads = found.mid(0, 1);
        QCOMPARE(pads.size(), 1);
        QCOMPARE(pads.first().kind, DeviceKind::Controller);
        QCOMPARE(pads.first().name, QStringLiteral("Xbox Wireless Controller"));
        QCOMPARE(pads.first().id, QStringLiteral("045e:0b13:98:7a:14:00:00:01"));

        // A screen's EDID: maker DEL, model 0xa0f1, its name in a 0xFC
        // descriptor.
        QByteArray edid(128, '\0');
        const QByteArray header("\x00\xff\xff\xff\xff\xff\xff\x00", 8);
        edid.replace(0, 8, header);
        const quint16 maker = ('D' - 'A' + 1) << 10 | ('E' - 'A' + 1) << 5 | ('L' - 'A' + 1);
        edid[8] = char(maker >> 8);
        edid[9] = char(maker & 0xff);
        edid[10] = char(0xf1);
        edid[11] = char(0xa0);
        edid[12] = 0x2a;
        const QByteArray named = QByteArray("\x00\x00\x00\xfc\x00", 5) + QByteArray("DELL U2723QE\n");
        edid.replace(72, named.size(), named);
        const auto dell = screenFrom(edid, QStringLiteral("DP-1"));
        QVERIFY(dell);
        QCOMPARE(dell->name, QStringLiteral("DELL U2723QE"));
        QCOMPARE(dell->id, QStringLiteral("DEL-a0f1-42"));
        QVERIFY(!screenFrom(QByteArray(20, '\0'), QStringLiteral("DP-1")));

        put(QStringLiteral("drm/card1-eDP-1/status"), "connected\n");
        put(QStringLiteral("drm/card1-eDP-1/edid"), QByteArray(edid).replace(12, 1, "\x01"));
        put(QStringLiteral("drm/card1-DP-1/status"), "connected\n");
        put(QStringLiteral("drm/card1-DP-1/edid"), edid);
        put(QStringLiteral("drm/card1-HDMI-A-1/status"), "disconnected\n");
        put(QStringLiteral("drm/card1-HDMI-A-1/edid"), QByteArray());
        const QList<Device> screens = screensIn(sys.filePath(QStringLiteral("drm")));
        QCOMPARE(screens.size(), 2);
        // The computer's own screen is not one the person connected.
        for (const Device &screen : screens)
            QCOMPARE(screen.connected, screen.name == dell->name && screen.id == dell->id);

        // Through Core: what is there at first is known; a screen plugged in
        // later is news, and opens Display Configuration.
        Desk d;
        d.settingsInstalled << QStringLiteral("kcm_kscreen") << QStringLiteral("kcm_gamecontroller");
        d.core->seeDevices(DeviceKind::Screen, {screens.first()});
        d.core->seeDevices(DeviceKind::Controller, {});
        QVERIFY(d.logbook().contains(QStringLiteral("Devices  Looked at the screens here: 1 known.")));
        QVERIFY(d.logbook().contains(QStringLiteral("Devices  Looked at the game controllers here: 0 known.")));
        d.core->seeDevices(DeviceKind::Screen, screens);
        QCOMPARE(d.ticker, QStringList{QStringLiteral("New screen · Set it up | DELL U2723QE")});
        QVERIFY(d.core->act(QStringLiteral("devices"), QStringLiteral("open")));
        QCOMPARE(d.settingsOpened.last(), QStringLiteral("kcm_kscreen"));
        d.core->seeDevices(DeviceKind::Controller, pads);
        QCOMPARE(d.ticker.last(), QStringLiteral("New game controller · Set it up | Xbox Wireless Controller"));
        // Known across a restart, and the tap still opens the right page.
        d.make();
        d.core->seeDevices(DeviceKind::Controller, pads);
        d.core->seeDevices(DeviceKind::Screen, screens);
        QCOMPARE(d.ticker.size(), 2);
        QVERIFY(d.core->act(QStringLiteral("devices"), QStringLiteral("open")));
        QCOMPARE(d.settingsOpened.last(), QStringLiteral("kcm_gamecontroller"));
        QVERIFY(d.logbook().contains(QStringLiteral("Devices  You opened the game controller settings.")));
    }

    void theDevicesRowCountsWhatIsConnectedNow()
    {
        Desk d;
        const auto row = [&d] {
            for (const QVariantMap &seen : d.core->sees()) {
                if (seen.value(QStringLiteral("id")).toString() == QLatin1String("devices"))
                    return seen.value(QStringLiteral("value")).toString() + QLatin1String(" | ") + seen.value(QStringLiteral("detail")).toString();
            }
            return QString();
        };
        const auto paired = [](const char *address, bool connected) {
            return Device{DeviceKind::Bluetooth, QLatin1String(address), QStringLiteral("Mouse"), connected};
        };
        QCOMPARE(row(), QStringLiteral("Not looked yet | "));
        // The same mouse saved three times, and in use once.
        d.core->seeDevices(DeviceKind::Bluetooth, {paired("AC:01", false), paired("AC:02", false), paired("AC:03", true)});
        QCOMPARE(row(), QStringLiteral("1 connected | 3 saved Bluetooth devices"));
        d.core->seeDevices(DeviceKind::Drive, {{DeviceKind::Drive, QStringLiteral("a"), QStringLiteral("Backup")}});
        d.core->seeDevices(DeviceKind::Screen, {{DeviceKind::Screen, QStringLiteral("own"), QStringLiteral("Panel"), false},
                                                {DeviceKind::Screen, QStringLiteral("dell"), QStringLiteral("DELL")}});
        QCOMPARE(row(), QStringLiteral("3 connected | 3 saved Bluetooth devices"));
        // A pad on Bluetooth is one device, though two lists hold it.
        d.core->seeDevices(DeviceKind::Bluetooth, {paired("AC:03", true), paired("98:7A", true)});
        d.core->seeDevices(DeviceKind::Controller, {{DeviceKind::Controller, QStringLiteral("045e:0b13:98:7a"), QStringLiteral("Pad")}});
        QCOMPARE(row(), QStringLiteral("4 connected | 2 saved Bluetooth devices"));
        // All of them forgotten.
        d.core->seeDevices(DeviceKind::Controller, {});
        d.core->seeDevices(DeviceKind::Bluetooth, {});
        QCOMPARE(row(), QStringLiteral("2 connected | "));
    }

    void devicesSwitchedOffAreSilent()
    {
        Desk d;
        {
            QSettings settings(d.dir.filePath(QStringLiteral("corerc")), QSettings::IniFormat);
            settings.setValue(QStringLiteral("Devices/Enabled"), false);
        }
        QVERIFY(!d.core->watchesDevices());
        d.core->seeDevices(DeviceKind::Drive, {});
        d.core->seeDevices(DeviceKind::Drive, {{DeviceKind::Drive, QStringLiteral("WD-2"), QStringLiteral("WD Elements")}});
        QVERIFY(d.ticker.isEmpty());
        QVERIFY(!d.core->act(QStringLiteral("devices"), QStringLiteral("open")));
    }

    void workspaceMemoryAsksOnceOnTheIsland()
    {
        Desk d;
        QVERIFY(d.core->watchesMemory());
        QVERIFY(!d.core->bringsBackAlways());
        // Nothing saved, or a session with no apps: nothing to say.
        d.core->seeSavedSession(SavedSession());
        QVERIFY(d.core->facts().isEmpty());
        d.core->seeSavedSession(session(d.now, 14, FourApps));
        const QVariantMap fact = d.fact(QStringLiteral("memory"));
        QCOMPARE(fact.value(QStringLiteral("line")).toString(), QStringLiteral("Bring back 4 apps from yesterday?"));
        QCOMPARE(fact.value(QStringLiteral("detail")).toString(), QStringLiteral("Each one goes back to its place"));
        QCOMPARE(fact.value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        QCOMPARE(fact.value(QStringLiteral("actionText")).toString(), QStringLiteral("Bring back"));
        QCOMPARE(fact.value(QStringLiteral("apps")).toStringList().first(), QStringLiteral("Firefox"));
        QCOMPARE(fact.value(QStringLiteral("choices")).value<QList<QVariantMap>>().first().value(QStringLiteral("action")).toString(),
                 QStringLiteral("always"));
        QVERIFY(d.ticker.isEmpty());
        QVERIFY(d.logbook().contains(QStringLiteral("Workspace Memory  Showed the island: Bring back 4 apps from yesterday?")));
        // The same session again, as after Core restarts, is not news.
        d.make();
        d.core->seeSavedSession(session(d.now, 14, FourApps));
        QCOMPARE(d.fact(QStringLiteral("memory")).value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        QVERIFY(d.ticker.isEmpty());

        // Bring back: Cards is asked, once, and the island goes.
        QVERIFY(d.core->act(QStringLiteral("memory"), QStringLiteral("open")));
        QCOMPARE(d.bringBacks, 1);
        QVERIFY(d.fact(QStringLiteral("memory")).isEmpty());
        QVERIFY(!d.core->act(QStringLiteral("memory"), QStringLiteral("open")));
        QCOMPARE(d.bringBacks, 1);
        BringBackRun run;
        run.accepted = true;
        run.finished = true;
        run.launched = FourApps;
        run.placed = 4;
        d.core->broughtBack(run);
        // Asked, so no ticker afterwards.
        QVERIFY(d.ticker.isEmpty());
        QVERIFY(d.logbook().contains(QStringLiteral("Workspace Memory  Brought back 4 apps; 4 in place, 0 missed.")));
        QVERIFY(!d.core->bringsBackAlways());
    }

    // The desktop's own restore reopened the apps: only the ones still
    // missing are offered, and none missing is no offer at all.
    void onlyTheAppsNotOpenAreOffered()
    {
        Desk d;
        const QVariantMap answer{{QStringLiteral("available"), true},
                                 {QStringLiteral("count"), 4},
                                 {QStringLiteral("apps"), FourApps},
                                 {QStringLiteral("missing"), QStringList{FourApps.at(1)}},
                                 {QStringLiteral("when"), qlonglong(d.now.addSecs(-2 * 3600).toSecsSinceEpoch())}};
        const SavedSession some = savedSessionFrom(answer);
        QCOMPARE(some.count, 1);
        QCOMPARE(some.apps, QStringList{FourApps.at(1)});
        d.core->seeSavedSession(some);
        QCOMPARE(d.fact(QStringLiteral("memory")).value(QStringLiteral("line")).toString(),
                 QStringLiteral("Bring back 1 app from earlier today?"));

        Desk e;
        QVariantMap open = answer;
        open.insert(QStringLiteral("missing"), QStringList{});
        const SavedSession none = savedSessionFrom(open);
        QVERIFY(none.allOpen);
        QVERIFY(!none.available);
        e.core->seeSavedSession(none);
        QVERIFY(e.fact(QStringLiteral("memory")).isEmpty());
        QVERIFY(e.ticker.isEmpty());
        QCOMPARE(e.dismissed, 1);
        QVERIFY(e.logbook().contains(QStringLiteral("Workspace Memory  Every app Cards remembers is open already; nothing to bring back.")));

        // An older Cards that names nothing missing is offered as before.
        QVariantMap older = answer;
        older.remove(QStringLiteral("missing"));
        QCOMPARE(savedSessionFrom(older).count, 4);
    }

    void notNowLeavesTheDesktopAndTellsCards()
    {
        Desk d;
        d.core->seeSavedSession(session(d.now, 2, FourApps.mid(0, 1)));
        QCOMPARE(d.fact(QStringLiteral("memory")).value(QStringLiteral("line")).toString(),
                 QStringLiteral("Bring back 1 app from earlier today?"));
        QVERIFY(d.core->act(QStringLiteral("memory"), QStringLiteral("not-now")));
        QCOMPARE(d.dismissed, 1);
        QCOMPARE(d.bringBacks, 0);
        QVERIFY(d.fact(QStringLiteral("memory")).isEmpty());
        QVERIFY(d.logbook().contains(QStringLiteral("Workspace Memory  You said not now; the desktop stays as it is.")));
        QVERIFY(!d.core->act(QStringLiteral("memory"), QStringLiteral("never")));

        // The next sign-in's session is news again; a second the same day
        // goes to the ticker, as does one during Do Not Disturb.
        d.now = d.now.addSecs(3600);
        d.core->seeSavedSession(session(d.now, 1, FourApps));
        QVERIFY(d.fact(QStringLiteral("memory")).isEmpty());
        QCOMPARE(d.ticker, QStringList{QStringLiteral("Bring back 4 apps from earlier today? | Each one goes back to its place")});
        QCOMPARE(d.topics, QStringList{QStringLiteral("memory")});
        // The ticker's tap brings them back.
        QVERIFY(d.core->act(QStringLiteral("memory"), QStringLiteral("open")));
        QCOMPARE(d.bringBacks, 1);
        d.now = d.now.addDays(1);
        d.doNotDisturb = true;
        d.core->seeSavedSession(session(d.now, 20, FourApps));
        QCOMPARE(d.ticker.size(), 2);
        // A session from weeks ago is not offered.
        d.doNotDisturb = false;
        d.now = d.now.addDays(1);
        d.core->seeSavedSession(session(d.now, 24 * 30, FourApps));
        QCOMPARE(d.ticker.size(), 2);
        QVERIFY(d.logbook().contains(QStringLiteral("not offered")));
    }

    void alwaysBringsThemBackWithNoIsland()
    {
        Desk d;
        d.core->seeSavedSession(session(d.now, 30, FourApps));
        QVERIFY(d.fact(QStringLiteral("memory")).value(QStringLiteral("line")).toString().startsWith(QStringLiteral("Bring back 4 apps from ")));
        QVERIFY(d.core->act(QStringLiteral("memory"), QStringLiteral("always")));
        QCOMPARE(d.bringBacks, 1);
        QVERIFY(d.core->bringsBackAlways());
        QCOMPARE(QSettings(d.dir.filePath(QStringLiteral("corerc")), QSettings::IniFormat)
                     .value(QStringLiteral("WorkspaceMemory/Always")).toBool(),
                 true);
        QVERIFY(d.fact(QStringLiteral("memory")).isEmpty());

        // The next sign-in: no island, Cards is asked straight away, and the
        // ticker says so once it is done.
        d.now = d.now.addDays(1);
        d.core->seeSavedSession(session(d.now, 12, FourApps));
        QCOMPARE(d.bringBacks, 2);
        QVERIFY(d.fact(QStringLiteral("memory")).isEmpty());
        QVERIFY(d.ticker.isEmpty());
        BringBackRun run;
        run.accepted = true;
        run.finished = true;
        run.launched = FourApps;
        run.placed = 4;
        d.core->broughtBack(run);
        QCOMPARE(d.ticker, QStringList{QStringLiteral("Brought back 4 apps | As you left them")});
        QVERIFY(d.logbook().contains(QStringLiteral("as you chose Always")));
        // One that didn't open in time is said.
        d.now = d.now.addDays(1);
        d.core->seeSavedSession(session(d.now, 12, FourApps));
        run.placed = 3;
        run.missed = 1;
        d.core->broughtBack(run);
        QCOMPARE(d.ticker.last(), QStringLiteral("Brought back 3 apps | 1 didn't open in time"));
        // Settings turns Always off: the island asks again.
        {
            QSettings settings(d.dir.filePath(QStringLiteral("corerc")), QSettings::IniFormat);
            settings.setValue(QStringLiteral("WorkspaceMemory/Always"), false);
        }
        d.now = d.now.addDays(1);
        d.core->seeSavedSession(session(d.now, 12, FourApps));
        QCOMPARE(d.bringBacks, 3);
        QCOMPARE(d.fact(QStringLiteral("memory")).value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
    }

    void workspaceMemorySwitchedOffIsSilent()
    {
        Desk d;
        {
            QSettings settings(d.dir.filePath(QStringLiteral("corerc")), QSettings::IniFormat);
            settings.setValue(QStringLiteral("WorkspaceMemory/Enabled"), false);
            settings.setValue(QStringLiteral("WorkspaceMemory/Always"), true);
        }
        QVERIFY(!d.core->watchesMemory());
        d.core->seeSavedSession(session(d.now, 12, FourApps));
        QVERIFY(d.core->facts().isEmpty());
        QCOMPARE(d.bringBacks, 0);
        QVERIFY(!d.core->act(QStringLiteral("memory"), QStringLiteral("open")));
    }

    void wordsForWhenAndWhich()
    {
        const QDateTime thursday(QDate(2026, 10, 29), QTime(9, 0));
        QCOMPARE(fromWhen(thursday.addSecs(-3600), thursday), QStringLiteral("from earlier today"));
        QCOMPARE(fromWhen(thursday.addDays(-1), thursday), QStringLiteral("from yesterday"));
        QCOMPARE(fromWhen(thursday.addDays(-3), thursday), QStringLiteral("from Monday"));
        QCOMPARE(fromWhen(thursday.addDays(-10), thursday), QStringLiteral("from 19 October"));
        QCOMPARE(namesList({QStringLiteral("Firefox")}), QStringLiteral("Firefox"));
        QCOMPARE(namesList({QStringLiteral("Firefox"), QStringLiteral("Notes")}), QStringLiteral("Firefox and Notes"));
        QCOMPARE(namesList({QStringLiteral("Firefox"), QStringLiteral("Notes"), QStringLiteral("Mail")}),
                 QStringLiteral("Firefox, Notes and Mail"));
        QCOMPARE(namesList({QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("D"), QStringLiteral("E")}),
                 QStringLiteral("A, B, C and 2 more"));
        QCOMPARE(appName(QStringLiteral("org.kde.dolphin")), QStringLiteral("Dolphin"));
    }

    void kadunceIsAskedOnTheBusAndCoreLaunchesWhatItNames()
    {
        QDBusConnection standIn = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("kadunce"));
        QVERIFY(standIn.isConnected());
        StandInKadunce kadunce;
        const QDateTime saved = QDateTime::currentDateTimeUtc().addSecs(-3600 * 14);
        kadunce.saved = {{QStringLiteral("available"), true}, {QStringLiteral("count"), 3},
                         {QStringLiteral("apps"), QStringList{QStringLiteral("org.mozilla.firefox"), QStringLiteral("org.kde.kate"),
                                                              QStringLiteral("spotify")}},
                         {QStringLiteral("when"), qint64(saved.toSecsSinceEpoch())},
                         {QStringLiteral("clean"), true},
                         {QStringLiteral("windows"), 4}};
        kadunce.plan = {{QStringLiteral("accepted"), true},
                        {QStringLiteral("launch"), QStringList{QStringLiteral("org.mozilla.firefox"), QStringLiteral("org.kde.kate")}},
                        {QStringLiteral("alreadyOpen"), QStringList{QStringLiteral("spotify")}},
                        {QStringLiteral("count"), 2}};
        QVERIFY(standIn.registerObject(QStringLiteral("/Kadunce"), &kadunce, QDBusConnection::ExportAllSlots));
        const QString service = QStringLiteral("org.kde.KWin");
        QVERIFY(standIn.registerService(service));

        KadunceMemory memory(QDBusConnection::sessionBus(), service);
        std::optional<SavedSession> got;
        bool answered = false;
        memory.savedSession([&](const std::optional<SavedSession> &s) {
            got = s;
            answered = true;
        });
        QTRY_VERIFY(answered);
        QVERIFY(got);
        QVERIFY(got->available);
        QCOMPARE(got->count, 3);
        QCOMPARE(got->apps.last(), QStringLiteral("spotify"));
        QCOMPARE(got->when.toSecsSinceEpoch(), saved.toSecsSinceEpoch());
        QCOMPARE(got->windows, 4);

        // Bring back: Cards is armed first, then Core launches each app it
        // names, and the run ends when Cards says so.
        QStringList launched;
        std::optional<BringBackRun> run;
        memory.bringBack([&](const QString &id) { launched.append(id); }, [&](const BringBackRun &r) { run = r; });
        QTRY_COMPARE(launched.size(), 2);
        QVERIFY(memory.running());
        QCOMPARE(kadunce.calls.mid(kadunce.calls.indexOf(QStringLiteral("bringBack"))).first(), QStringLiteral("bringBack"));
        QVERIFY(!QUuid::fromString(kadunce.token).isNull());
        QVERIFY(!run);
        kadunce.finish(2, 0);
        QTRY_VERIFY(run.has_value());
        QVERIFY(run->accepted);
        QVERIFY(run->finished);
        QCOMPARE(run->launched, launched);
        QCOMPARE(run->alreadyOpen, QStringList{QStringLiteral("spotify")});
        QCOMPARE(run->placed, 2);
        QVERIFY(!memory.running());

        // Busy: nothing is launched.
        kadunce.plan = {{QStringLiteral("accepted"), false}, {QStringLiteral("reason"), QStringLiteral("busy")}};
        run.reset();
        launched.clear();
        memory.bringBack([&](const QString &id) { launched.append(id); }, [&](const BringBackRun &r) { run = r; });
        QTRY_VERIFY(run.has_value());
        QVERIFY(!run->accepted);
        QCOMPARE(run->reason, QStringLiteral("busy"));
        QVERIFY(launched.isEmpty());

        memory.dismissSavedSession();
        QTRY_VERIFY(kadunce.calls.contains(QStringLiteral("dismissSavedSession")));
        // The version is asked once.
        QCOMPARE(kadunce.calls.count(QStringLiteral("version")), 1);

        // A version Core doesn't know answers nothing.
        KadunceMemory newer(QDBusConnection::sessionBus(), service);
        kadunce.version = 2;
        answered = false;
        newer.savedSession([&](const std::optional<SavedSession> &s) {
            got = s;
            answered = true;
        });
        QTRY_VERIFY(answered);
        QVERIFY(!got);
        // And no Kadunce at all answers nothing either.
        KadunceMemory none(QDBusConnection::sessionBus(), QStringLiteral("org.example.NoKadunce"));
        answered = false;
        none.savedSession([&](const std::optional<SavedSession> &s) {
            got = s;
            answered = true;
        });
        QTRY_VERIFY(answered);
        QVERIFY(!got);
        standIn.unregisterService(service);
        QDBusConnection::disconnectFromBus(QStringLiteral("kadunce"));
    }

    void anAutomationIsOfferedOnceAfterThreeTimes()
    {
        Desk d;
        QVERIFY(d.core->watchesAutomations());
        QVERIFY(d.core->automations().isEmpty());
        // Twice is not a habit yet.
        d.core->seeOpenTogether({together(ThreeApps, 2, d.now)});
        QVERIFY(d.core->facts().isEmpty());
        // Three times: one offer, on the island, in the draft's words.
        d.core->seeOpenTogether({together(ThreeApps, 3, d.now),
                                 together({QStringLiteral("a"), QStringLiteral("b")}, 3, d.now.addDays(-2))});
        QVariantMap fact = d.fact(QStringLiteral("automations"));
        QCOMPARE(fact.value(QStringLiteral("line")).toString(), QStringLiteral("Open Mail, Notes and Firefox when you sign in?"));
        QCOMPARE(fact.value(QStringLiteral("detail")).toString(), QStringLiteral("You've started with these three times"));
        QCOMPARE(fact.value(QStringLiteral("actionText")).toString(), QStringLiteral("Yes, each time"));
        QCOMPARE(fact.value(QStringLiteral("dismissText")).toString(), QStringLiteral("Not now"));
        QCOMPARE(fact.value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        QVERIFY(d.ticker.isEmpty());
        QVERIFY(d.appsOpened.isEmpty());
        // One offer at a time: the other set waits.
        d.core->seeOpenTogether({together({QStringLiteral("a"), QStringLiteral("b")}, 5, d.now)});
        QCOMPARE(d.fact(QStringLiteral("automations")).value(QStringLiteral("line")).toString(),
                 QStringLiteral("Open Mail, Notes and Firefox when you sign in?"));

        // Yes: kept in the settings file with its own switch, nothing opened now.
        QVERIFY(d.core->act(QStringLiteral("automations"), QStringLiteral("open")));
        QVERIFY(d.fact(QStringLiteral("automations")).isEmpty());
        QVERIFY(d.appsOpened.isEmpty());
        const QList<Automation> kept = d.core->automations();
        QCOMPARE(kept.size(), 1);
        QCOMPARE(kept.first().group, QStringLiteral("Automation 1"));
        QCOMPARE(kept.first().apps, together(ThreeApps, 3, d.now).apps);
        QCOMPARE(kept.first().names.last(), QStringLiteral("Firefox"));
        QVERIFY(kept.first().enabled);
        QVERIFY(d.logbook().contains(QStringLiteral("Automations  You said yes: Mail, Notes and Firefox open when you sign in")));
        // Never offered again, even seen more.
        d.core->seeOpenTogether({together(ThreeApps, 9, d.now)});
        QVERIFY(d.fact(QStringLiteral("automations")).isEmpty());

        // The other set, the next day: Not now is for good too.
        d.now = d.now.addDays(1);
        d.core->seeOpenTogether({together(ThreeApps, 9, d.now), together({QStringLiteral("a"), QStringLiteral("b")}, 5, d.now)});
        fact = d.fact(QStringLiteral("automations"));
        QCOMPARE(fact.value(QStringLiteral("line")).toString(), QStringLiteral("Open A and B when you sign in?"));
        QCOMPARE(fact.value(QStringLiteral("detail")).toString(), QStringLiteral("You've started with these five times"));
        QVERIFY(d.core->act(QStringLiteral("automations"), QStringLiteral("not-now")));
        QCOMPARE(d.core->automations().size(), 1);
        d.now = d.now.addDays(1);
        d.core->seeOpenTogether({together({QStringLiteral("a"), QStringLiteral("b")}, 8, d.now)});
        QVERIFY(d.fact(QStringLiteral("automations")).isEmpty());
        QVERIFY(!d.core->act(QStringLiteral("automations"), QStringLiteral("open")));
    }

    void anOfferWaitsOutDoNotDisturbAndTodaysIsland()
    {
        Desk d;
        d.doNotDisturb = true;
        d.core->seeOpenTogether({together(ThreeApps, 3, d.now)});
        QVERIFY(d.core->facts().isEmpty());
        QVERIFY(d.ticker.isEmpty());
        d.doNotDisturb = false;
        d.core->seeOpenTogether({together(ThreeApps, 3, d.now)});
        QVERIFY(!d.fact(QStringLiteral("automations")).isEmpty());
        QVERIFY(d.core->act(QStringLiteral("automations"), QStringLiteral("dismiss")));
        // A second set the same day waits for tomorrow, never the ticker.
        d.core->seeOpenTogether({together({QStringLiteral("a"), QStringLiteral("b")}, 3, d.now)});
        QVERIFY(d.fact(QStringLiteral("automations")).isEmpty());
        QVERIFY(d.ticker.isEmpty());
        d.now = d.now.addDays(1);
        d.core->seeOpenTogether({together({QStringLiteral("a"), QStringLiteral("b")}, 3, d.now)});
        QVERIFY(!d.fact(QStringLiteral("automations")).isEmpty());
        // Survives a restart while it waits for an answer.
        d.make();
        QVERIFY(!d.fact(QStringLiteral("automations")).isEmpty());
        QVERIFY(d.core->act(QStringLiteral("automations"), QStringLiteral("open")));
        QCOMPARE(d.core->automations().first().apps, (QStringList{QStringLiteral("a"), QStringLiteral("b")}));
    }

    void acceptedAutomationsOpenOnceASignInWithTheirSwitch()
    {
        Desk d;
        const QString rc = d.dir.filePath(QStringLiteral("corerc"));
        addAutomation(rc, together(ThreeApps, 3, d.now).apps, {QStringLiteral("Mail"), QStringLiteral("Notes"), QStringLiteral("Firefox")}, d.now);
        addAutomation(rc, {QStringLiteral("org.kde.kate"), QStringLiteral("org.mozilla.firefox")}, {}, d.now);
        QCOMPARE(readAutomations(rc).last().group, QStringLiteral("Automation 2"));
        // Firefox is coming back with Workspace Memory, so it isn't opened twice.
        QVERIFY(d.core->runAutomations({QStringLiteral("org.mozilla.firefox")}));
        QCOMPARE(d.appsOpened.size(), 1);
        QCOMPARE(d.appsOpened.first(), (QStringList{QStringLiteral("mail"), QStringLiteral("org.kde.notes"), QStringLiteral("org.kde.kate")}));
        QVERIFY(d.logbook().contains(QStringLiteral("Automations  Opened at sign-in, as you said yes to: Mail, Notes and Firefox; Kate and Firefox.")));
        // Once a sign-in, however often Core starts in it.
        d.make();
        QVERIFY(!d.core->runAutomations());
        QCOMPARE(d.appsOpened.size(), 1);
        // Its switch in Settings: off, it opens nothing.
        {
            QSettings settings(rc, QSettings::IniFormat);
            settings.setValue(QStringLiteral("Automation 1/Enabled"), false);
            settings.setValue(QStringLiteral("Automation 2/Enabled"), false);
        }
        d.signIn = QStringLiteral("2");
        QVERIFY(!d.core->runAutomations());
        QCOMPARE(d.appsOpened.size(), 1);
        // The topic switched off: nothing is offered or opened.
        {
            QSettings settings(rc, QSettings::IniFormat);
            settings.setValue(QStringLiteral("Automation 1/Enabled"), true);
            settings.setValue(QStringLiteral("Automations/Enabled"), false);
        }
        d.signIn = QStringLiteral("3");
        QVERIFY(!d.core->watchesAutomations());
        QVERIFY(!d.core->runAutomations());
        d.core->seeOpenTogether({together({QStringLiteral("x"), QStringLiteral("y")}, 4, d.now)});
        QVERIFY(d.core->facts().isEmpty());
        QCOMPARE(d.appsOpened.size(), 1);
    }

    void kadunceOpenTogetherComesOffTheBus()
    {
        QDBusConnection standIn = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("kadunce"));
        StandInKadunce kadunce;
        const qint64 seen = QDateTime::currentSecsSinceEpoch();
        kadunce.together = {QVariantMap{{QStringLiteral("apps"), QStringList{QStringLiteral("org.mozilla.firefox"), QStringLiteral("mail")}},
                                        {QStringLiteral("count"), 3},
                                        {QStringLiteral("lastSeen"), seen}},
                            QVariantMap{{QStringLiteral("apps"), QStringList{QStringLiteral("solo")}},
                                        {QStringLiteral("count"), 7},
                                        {QStringLiteral("lastSeen"), seen}}};
        QVERIFY(standIn.registerObject(QStringLiteral("/Kadunce"), &kadunce, QDBusConnection::ExportAllSlots));
        QVERIFY(standIn.registerService(QStringLiteral("org.kde.KWin")));
        KadunceMemory memory(QDBusConnection::sessionBus());
        std::optional<QList<OpenSet>> sets;
        bool answered = false;
        memory.openTogether([&](const std::optional<QList<OpenSet>> &s) {
            sets = s;
            answered = true;
        });
        QTRY_VERIFY(answered);
        QVERIFY(sets);
        // A set of one app is no set.
        QCOMPARE(sets->size(), 1);
        QCOMPARE(sets->first().apps, (QStringList{QStringLiteral("mail"), QStringLiteral("org.mozilla.firefox")}));
        QCOMPARE(sets->first().count, 3);
        QCOMPARE(sets->first().lastSeen.toSecsSinceEpoch(), seen);
        // Through Core, to the offer.
        Desk d;
        d.core->seeOpenTogether(*sets);
        QCOMPARE(d.fact(QStringLiteral("automations")).value(QStringLiteral("line")).toString(),
                 QStringLiteral("Open Mail and Firefox when you sign in?"));
        standIn.unregisterService(QStringLiteral("org.kde.KWin"));
        QDBusConnection::disconnectFromBus(QStringLiteral("kadunce"));
    }

    void layoutsAreKeptInTheSettingsFile()
    {
        Desk d;
        const QString rc = d.dir.filePath(QStringLiteral("corerc"));
        d.setNotice(QStringLiteral("60"));
        QSignalSpy changed(d.core.get(), &Core::layoutsChanged);
        QVERIFY(d.core->layouts().isEmpty());
        // An empty name, or no groups, saves nothing.
        QCOMPARE(d.core->saveLayout(QStringLiteral("  "), QStringLiteral(R"([{"apps":["a"],"stack":false}])"), false), QString());
        QCOMPARE(d.core->saveLayout(QStringLiteral("Coding"), QStringLiteral("[]"), false), QString());
        QCOMPARE(d.core->saveLayout(QStringLiteral("Coding"), QStringLiteral("not json"), false), QString());
        QCOMPARE(changed.size(), 0);

        // An id with .desktop loses it, an app is kept once for each
        // of its windows, and a group of one is no Stack.
        const QString coding = d.core->saveLayout(
            QStringLiteral("Coding"),
            QStringLiteral(R"([{"apps":["com.mitchellh.ghostty.desktop","com.anthropic.claude"],"stack":true,"names":["x"]},)"
                           R"({"apps":["org.mozilla.firefox"],"stack":true},{"apps":[],"stack":false}])"),
            false);
        QCOMPARE(coding, QStringLiteral("1"));
        QCOMPARE(changed.size(), 1);
        const QString reading = d.core->saveLayout(QStringLiteral("Reading"),
                                                   QStringLiteral(R"([{"apps":["org.kde.okular"],"stack":false}])"), true);
        QCOMPARE(reading, QStringLiteral("2"));
        // Qt writes the group's space as %20, as it does for Automations.
        QVERIFY(read(rc).contains(QStringLiteral("[Layout%201]")));
        QVERIFY(read(rc).contains(QStringLiteral("Groups=")));

        const QList<QVariantMap> layouts = d.core->layoutsForBus();
        QCOMPARE(layouts.size(), 2);
        QCOMPARE(layouts.first().value(QStringLiteral("id")).toString(), QStringLiteral("1"));
        QCOMPARE(layouts.first().value(QStringLiteral("name")).toString(), QStringLiteral("Coding"));
        QVERIFY(!layouts.first().value(QStringLiteral("atSignIn")).toBool());
        const QList<QVariantMap> groups = layouts.first().value(QStringLiteral("groups")).value<QList<QVariantMap>>();
        QCOMPARE(groups.size(), 2);
        QCOMPARE(groups.at(0).value(QStringLiteral("apps")).toStringList(),
                 (QStringList{QStringLiteral("com.mitchellh.ghostty"), QStringLiteral("com.anthropic.claude")}));
        QCOMPARE(groups.at(0).value(QStringLiteral("names")).toStringList(),
                 (QStringList{QStringLiteral("Ghostty"), QStringLiteral("Claude")}));
        QVERIFY(groups.at(0).value(QStringLiteral("stack")).toBool());
        QCOMPARE(groups.at(1).value(QStringLiteral("names")).toStringList(), QStringList{QStringLiteral("Firefox")});
        QVERIFY(!groups.at(1).value(QStringLiteral("stack")).toBool());
        QVERIFY(layouts.last().value(QStringLiteral("atSignIn")).toBool());

        // The same name, whatever its case, replaces that layout and keeps
        // its id.
        QCOMPARE(d.core->saveLayout(QStringLiteral("coding"), QStringLiteral(R"([{"apps":["org.kde.kate"],"stack":false}])"), true),
                 QStringLiteral("1"));
        QCOMPARE(d.core->layouts().size(), 2);
        QCOMPARE(d.core->layouts().first().name, QStringLiteral("coding"));
        QCOMPARE(d.core->layouts().first().groups, (QList<LayoutGroup>{{{QStringLiteral("org.kde.kate")}, false}}));
        QVERIFY(d.core->layouts().first().atSignIn);
        QCOMPARE(d.core->layouts().first().added, d.now);

        // Its switch, and forgetting it.
        QVERIFY(d.core->setLayoutAtSignIn(QStringLiteral("2"), false));
        QVERIFY(!d.core->layouts().last().atSignIn);
        QVERIFY(!d.core->setLayoutAtSignIn(QStringLiteral("9"), true));
        QVERIFY(d.core->removeLayout(QStringLiteral("1")));
        QVERIFY(!d.core->removeLayout(QStringLiteral("1")));
        QVERIFY(!d.core->removeLayout(QStringLiteral("General")));
        QCOMPARE(d.core->layouts().size(), 1);
        QCOMPARE(d.core->layouts().first().id, QStringLiteral("2"));
        QCOMPARE(changed.size(), 5);
        // The settings Core reads at the top of the file are untouched.
        QCOMPARE(d.core->notice(), 60);
        QVERIFY(d.logbook().contains(QStringLiteral("Layouts  Saved Coding: 3 apps in 2 groups.")));
        QVERIFY(d.logbook().contains(QStringLiteral("Layouts  Saved Reading: 1 app in 1 group.")));
        QVERIFY(d.logbook().contains(QStringLiteral("Layouts  Removed coding.")));
    }

    void theCurrentDeskIsCardsWithTheAppsNames()
    {
        Desk d;
        QVariantMap desk;
        d.core->currentLayout([&desk](const QVariantMap &answer) { desk = answer; });
        QVERIFY(!desk.value(QStringLiteral("available")).toBool());
        QVERIFY(desk.value(QStringLiteral("groups")).value<QList<QVariantMap>>().isEmpty());
        d.cards = CurrentDesk{QStringLiteral("desktop-1"),
                              {{{QStringLiteral("com.mitchellh.ghostty"), QStringLiteral("com.anthropic.claude")}, true},
                               {{QStringLiteral("org.mozilla.firefox")}, false}}};
        d.core->currentLayout([&desk](const QVariantMap &answer) { desk = answer; });
        QVERIFY(desk.value(QStringLiteral("available")).toBool());
        QCOMPARE(desk.value(QStringLiteral("workspace")).toString(), QStringLiteral("desktop-1"));
        const QList<QVariantMap> groups = desk.value(QStringLiteral("groups")).value<QList<QVariantMap>>();
        QCOMPARE(groups.size(), 2);
        QCOMPARE(groups.first().value(QStringLiteral("names")).toStringList(),
                 (QStringList{QStringLiteral("Ghostty"), QStringLiteral("Claude")}));
        QCOMPARE(groups.last().value(QStringLiteral("names")).toStringList(), QStringList{QStringLiteral("Firefox")});
    }

    // Settings writes the file through KDE, which hands a quote inside a value
    // back so Qt reads on over the lines after it: none is kept there, one from
    // before is mended, and a line past mending costs only itself.
    void aQuoteInTheSettingsFileCostsNothingAfterIt()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("split-rock-corerc"));
        const auto read = [&path] {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        const auto write = [&path](const QByteArray &text) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(text) == text.size();
        };
        const QDateTime added = QDateTime::currentDateTime();
        const QList<LayoutGroup> groups{{{QStringLiteral("firefox"), QStringLiteral("org.kde.dolphin")}, true}};
        saveLayout(path, QStringLiteral("27\" desk"), groups, false, added);
        saveLayout(path, QStringLiteral("Tom's \"big\" one, at home"), groups, false, added);
        addAutomation(path, {QStringLiteral("a"), QStringLiteral("b")}, {QStringLiteral("Calc \"pro\""), QStringLiteral("Mail, too")}, added);
        QVERIFY2(!read().contains("\\\""), read().constData());
        QList<Layout> kept = readLayouts(path);
        QCOMPARE(kept.size(), 2);
        QCOMPARE(kept.first().name, QStringLiteral("27\u201D desk"));
        QCOMPARE(kept.last().name, QStringLiteral("Tom's \u201Cbig\u201D one, at home"));
        QCOMPARE(kept.first().groups, groups);
        QCOMPARE(readAutomations(path).first().names, (QStringList{QStringLiteral("Calc \u201Cpro\u201D"), QStringLiteral("Mail, too")}));
        // The same name, typed as before, still replaces that layout.
        QCOMPARE(saveLayout(path, QStringLiteral("27\" DESK"), groups, false, added).id, kept.first().id);

        // As it was written before, and then as KDE leaves that.
        const QByteArray before =
            "[Layout%201]\nGroups=\"[{\\\"apps\\\":[\\\"firefox\\\",\\\"org.kde.dolphin\\\"],\\\"stack\\\":true}]\"\nName=27\\\" desk\n\n"
            "[Layout%202]\nGroups=\"[{\\\"apps\\\":[\\\"firefox\\\",\\\"org.kde.dolphin\\\"],\\\"stack\\\":true}]\"\n"
            "Name=\"Tom's \\\"big\\\" one, at home\"\n\n[WorkspaceMemory]\nAlways=true\n";
        for (const QByteArray &text : {before, QByteArray(before).replace("\\\"", "\\\\\"")}) {
            QVERIFY(write(text));
            QCOMPARE(readLayouts(path).size(), 2);
            QCOMPARE(readLayouts(path).first().groups, groups);
            QCOMPARE(readLayouts(path).first().name, QStringLiteral("27\u201D desk"));
            QCOMPARE(readLayouts(path).last().name, QStringLiteral("Tom's \u201Cbig\u201D one, at home"));
            QVERIFY(QSettings(path, QSettings::IniFormat).value(QStringLiteral("WorkspaceMemory/Always")).toBool());
            QVERIFY(!read().contains("\\\""));
        }

        // By hand: a quote with no partner, a line that says nothing, and one
        // that ends in a backslash.
        QVERIFY(write("[Layout%201]\nName=\"Desk\nnonsense\nGroups=\"[{\\\\apps\\\\:[\\\\vlc\\\\],\\\\stack\\\\:false}]\"\nAdded=x\\\n"
                      "AtSignIn=true\n"));
        QCOMPARE(readLayouts(path).size(), 1);
        QCOMPARE(readLayouts(path).first().name, QStringLiteral("Desk"));
        QVERIFY(readLayouts(path).first().atSignIn);

        // What needs nothing is left byte for byte.
        for (const QByteArray &whole : {QByteArray("A=\"a, b\\\\\"\nB=c:\\\\d\\\\e\n; \"it's\nC=\"x,\\\\\", y\n"), QByteArray(), QByteArray("[A]\nx=1")})
            QCOMPARE(splitrock::mendedSettings(whole), whole);
    }

    // 1.2 and before read a file like the last test's as one long name, and the
    // next save kept it so. The layouts it hid come back beside those saved
    // since, and nothing is saved over a file that can't be made whole.
    void layoutsHiddenInANameComeBack()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("split-rock-corerc"));
        const auto read = [](const QString &path) {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        const auto write = [&path](const QByteArray &text) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(text) == text.size();
        };
        const QList<LayoutGroup> groups{{{QStringLiteral("firefox"), QStringLiteral("vlc")}, true}};
        // As the shipped version left it, after a look was chosen: Layout 3 and
        // 4 and the health check's switch are in Layout 2's name, and a new
        // Layout 3 and a second "Film" were saved since.
        const QByteArray kept = "Groups=\"[{\\\\apps\\\\:[\\\\firefox\\\\,\\\\vlc\\\\],\\\\stack\\\\:true}]\"\n";
        const QByteArray hidden = "Groups=[{\\\\apps\\\\:[\\\\firefox\\\\\", \\\\vlc\\\\], \"\\\\stack\\\\:true}]\\n";
        const QByteArray left = "[General]\nNotice=60\n\n[Layout%201]\n" + kept + "Name=Daily\n\n"
            "[Layout%202]\n" + kept + "Name=\"27\\\\ desk\\nOpened=2026-12-24T10:00:00Z\\n\\n[Layout%203]\\nAtSignIn=true\\n"
            + hidden + "Name=Work\", \"home\\n\\n[Layout%204]\\n" + hidden + "Name=Film\\n\\n[Health]\\nEnabled=false\\n\\n"
            "[WorkspaceMemory]\\nAlways=true\"\n\n[Layout%203]\n" + kept + "Name=New one\n\n"
            "[Layout%204]\nGroups=\"[{\\\\apps\\\\:[\\\\steam\\\\],\\\\stack\\\\:false}]\"\nName=Film\n\n[WorkspaceMemory]\nAlways=false\n";
        QVERIFY(write(left));
        const QList<Layout> layouts = readLayouts(path);
        QStringList names;
        for (const Layout &layout : layouts) {
            names.append(layout.id + QLatin1Char(' ') + layout.name);
            QCOMPARE(layout.groups, layout.id == QLatin1String("4") ? (QList<LayoutGroup>{{{QStringLiteral("steam")}, false}}) : groups);
        }
        QCOMPARE(names, (QStringList{QStringLiteral("1 Daily"), QStringLiteral("2 27\u201D desk"), QStringLiteral("3 New one"),
                                     QStringLiteral("4 Film"), QStringLiteral("5 Work, home"), QStringLiteral("6 Film (2)")}));
        QVERIFY(layouts.at(1).opened.isValid());
        QVERIFY(layouts.at(4).atSignIn);
        {
            // A switch it hid is set again; one turned since stays as turned.
            QSettings settings(path, QSettings::IniFormat);
            QCOMPARE(settings.value(QStringLiteral("Health/Enabled")).toString(), QStringLiteral("false"));
            QCOMPARE(settings.value(QStringLiteral("WorkspaceMemory/Always")).toBool(), false);
        }
        // The file as it was stays beside it, and mending is over in one go.
        QCOMPARE(read(path + QStringLiteral(".before-mending")), left);
        const QByteArray mended = read(path);
        QCOMPARE(splitrock::mendedSettings(mended), mended);
        QVERIFY(setLayoutOpened(path, QStringLiteral("5"), QDateTime::currentDateTime()));
        QCOMPARE(readLayouts(path).size(), 6);

        // One saved again since, just as it was, comes back once; a name told
        // apart takes a number that is free.
        QByteArray again = left;
        again.replace("[Layout%203]\n" + kept + "Name=New one\n", "[Layout%203]\n" + QByteArray(kept).replace("\\\\", "\\\"") + "Name=\"Work, home\"\n\n"
                      "[Layout%208]\nGroups=\"[{\\\\apps\\\\:[\\\\gimp\\\\],\\\\stack\\\\:false}]\"\nName=Film (2)\n");
        QVERIFY(write(again));
        names.clear();
        for (const Layout &layout : readLayouts(path))
            names.append(layout.name);
        QCOMPARE(names, (QStringList{QStringLiteral("Daily"), QStringLiteral("27\u201D desk"), QStringLiteral("Work, home"),
                                     QStringLiteral("Film"), QStringLiteral("Film (2)"), QStringLiteral("Film (3)")}));
        // A smaller mend later keeps the copy that held them.
        QVERIFY(write("[Layout%201]\n" + kept + "Name=27\\\" desk\n"));
        QCOMPARE(readLayouts(path).size(), 1);
        QCOMPARE(read(path + QStringLiteral(".before-mending")), again);

        // A name with a comma whose quotes were lost is still a name.
        QVERIFY(write("[Layout%201]\n" + kept + "Name=a \\\\b, c\\\\ d\n"));
        QCOMPARE(readLayouts(path).size(), 1);

        // While the file can't be mended, every save is refused and it stays.
        QVERIFY(write(left));
        QLockFile busy(path + QStringLiteral(".lock"));
        QVERIFY(busy.lock());
        QVERIFY(saveLayout(path, QStringLiteral("Another"), groups, false, QDateTime::currentDateTime()).id.isEmpty());
        QVERIFY(!removeLayout(path, QStringLiteral("1")));
        QVERIFY(!setLayoutAtSignIn(path, QStringLiteral("1"), true));
        QVERIFY(!setLayoutOpened(path, QStringLiteral("1"), QDateTime::currentDateTime()));
        QVERIFY(addAutomation(path, {QStringLiteral("a")}, {QStringLiteral("A")}, QDateTime::currentDateTime()).group.isEmpty());
        QCOMPARE(read(path), left);
        busy.unlock();
        QCOMPARE(saveLayout(path, QStringLiteral("Another"), groups, false, QDateTime::currentDateTime()).id, QStringLiteral("7"));
        QCOMPARE(readLayouts(path).size(), 7);
    }

    void aLayoutKeepsWhereEachGroupStood()
    {
        // Only a place's own keys are kept, each as its type.
        const QVariantMap place = placeOf({{QStringLiteral("display"), QStringLiteral(" DP-1 ")},
                                           {QStringLiteral("pane"), true},
                                           {QStringLiteral("run"), 2},
                                           {QStringLiteral("x"), 0.5},
                                           {QStringLiteral("width"), QStringLiteral("wide")},
                                           {QStringLiteral("pictureWidth"), 0.25},
                                           {QStringLiteral("title"), QStringLiteral("Notes")}});
        QCOMPARE(place, (QVariantMap{{QStringLiteral("display"), QStringLiteral("DP-1")},
                                     {QStringLiteral("pane"), true},
                                     {QStringLiteral("run"), 2.0},
                                     {QStringLiteral("x"), 0.5},
                                     {QStringLiteral("pictureWidth"), 0.25}}));
        QVERIFY(placeOf({{QStringLiteral("apps"), QStringList{QStringLiteral("mail")}}, {QStringLiteral("pane"), false}}).isEmpty());

        // Cards reading every display: each group takes its display's size.
        const QVariantMap left{{QStringLiteral("apps"), QStringList{QStringLiteral("com.mitchellh.ghostty")}},
                               {QStringLiteral("display"), QStringLiteral("DP-1")},
                               {QStringLiteral("pane"), true},
                               {QStringLiteral("shown"), true},
                               {QStringLiteral("x"), 0.0},
                               {QStringLiteral("y"), 0.0},
                               {QStringLiteral("width"), 0.5},
                               {QStringLiteral("height"), 1.0}};
        const QVariantMap other{{QStringLiteral("apps"), QStringList{QStringLiteral("org.mozilla.firefox")}},
                                {QStringLiteral("display"), QStringLiteral("eDP-1")}};
        const CurrentDesk read = currentDeskFrom(
            {{QStringLiteral("workspace"), QStringLiteral("desktop-1")},
             {QStringLiteral("groups"), QVariantList{left}},
             {QStringLiteral("everywhere"), QVariantList{left, other}},
             {QStringLiteral("displays"),
              QVariantList{QVariantMap{{QStringLiteral("name"), QStringLiteral("DP-1")},
                                       {QStringLiteral("x"), 0},
                                       {QStringLiteral("y"), 0},
                                       {QStringLiteral("width"), 2194},
                                       {QStringLiteral("height"), 1463}},
                           QVariantMap{{QStringLiteral("name"), QStringLiteral("eDP-1")},
                                       {QStringLiteral("x"), 2194},
                                       {QStringLiteral("y"), 400},
                                       {QStringLiteral("width"), 1280},
                                       {QStringLiteral("height"), 800}}}}});
        QCOMPARE(read.groups.size(), 2);
        QCOMPARE(read.groups.first().place.value(QStringLiteral("displayWidth")).toDouble(), 2194.0);
        QCOMPARE(read.groups.first().place.value(QStringLiteral("width")).toDouble(), 0.5);
        QCOMPARE(read.groups.last().place.value(QStringLiteral("displayX")).toDouble(), 2194.0);
        QVERIFY(!read.groups.last().place.contains(QStringLiteral("pane")));
        QVERIFY(read.groups.first().place.value(QStringLiteral("shown")).toBool());
        QVERIFY(!read.groups.last().place.contains(QStringLiteral("shown")));
        // An older Cards names the display in use only, and no places.
        QCOMPARE(currentDeskFrom({{QStringLiteral("groups"),
                                   QVariantList{QVariantMap{{QStringLiteral("apps"), QStringList{QStringLiteral("mail")}}}}}})
                     .groups,
                 (QList<LayoutGroup>{{{QStringLiteral("mail")}, false}}));

        // Each quote kept as a backslash; read as meant.
        QCOMPARE(groupsFromJson(QStringLiteral("[{\\apps\\:[\\zen\\],\\stack\\:false},"
                                               "{\\apps\\:[\\mail\\,\\ghostty\\],\\stack\\:true}]")),
                 (QList<LayoutGroup>{{{QStringLiteral("zen")}, false}, {{QStringLiteral("mail"), QStringLiteral("ghostty")}, true}}));

        // Kept on disk and read back the same, and sent on to Cards.
        QCOMPARE(groupsFromJson(groupsToJson(read.groups)), read.groups);
        const QList<QVariantMap> sent = groupsToBus(read.groups);
        QCOMPARE(sent.first().value(QStringLiteral("display")).toString(), QStringLiteral("DP-1"));
        QVERIFY(sent.first().value(QStringLiteral("pane")).toBool());

        // A save that names the apps alone takes the places of the desk last
        // read; one that names places keeps its own.
        Desk d;
        d.cards = read;
        d.core->currentLayout([](const QVariantMap &) {});
        d.core->saveLayout(QStringLiteral("Desk"),
                           QStringLiteral(R"([{"apps":["com.mitchellh.ghostty"],"stack":false},{"apps":["mail"],"stack":false}])"),
                           false);
        QCOMPARE(d.core->layouts().first().groups.first().place, read.groups.first().place);
        QVERIFY(d.core->layouts().first().groups.last().place.isEmpty());
        const QList<QVariantMap> told = d.core->layoutsForBus().first().value(QStringLiteral("groups")).value<QList<QVariantMap>>();
        QCOMPARE(told.first().value(QStringLiteral("displayHeight")).toDouble(), 1463.0);
        d.core->saveLayout(QStringLiteral("Desk"),
                           QStringLiteral(R"([{"apps":["com.mitchellh.ghostty"],"stack":false,"display":"HDMI-A-1"}])"), false);
        QCOMPARE(d.core->layouts().first().groups.first().place,
                 (QVariantMap{{QStringLiteral("display"), QStringLiteral("HDMI-A-1")}}));
    }

    void openingALayoutLaunchesWhatCardsNames()
    {
        Desk d;
        const QString id = d.core->saveLayout(
            QStringLiteral("Coding"),
            QStringLiteral(R"([{"apps":["com.mitchellh.ghostty","com.anthropic.claude"],"stack":true},{"apps":["mail"],"stack":false}])"),
            false);
        QSignalSpy opened(d.core.get(), &Core::layoutOpened);
        QVERIFY(d.core->layoutsForBus().first().value(QStringLiteral("opened")).toString().isEmpty());
        std::optional<bool> accepted;
        QVERIFY(!d.core->openLayout(QStringLiteral("7"), [&accepted](bool a) { accepted = a; }));
        QVERIFY(d.arranged.isEmpty());
        QVERIFY(!accepted);

        // Cards is asked to arrange it; Core launches what Cards names.
        d.plan.launch = {QStringLiteral("com.anthropic.claude"), QStringLiteral("mail")};
        d.plan.alreadyOpen = {QStringLiteral("com.mitchellh.ghostty")};
        QVERIFY(d.core->openLayout(id, [&accepted](bool a) { accepted = a; }));
        QCOMPARE(accepted, std::optional<bool>(true));
        QCOMPARE(d.arranged.size(), 1);
        QCOMPARE(d.arranged.first().first().apps.size(), 2);
        QVERIFY(d.arranged.first().first().stack);
        QCOMPARE(d.appsOpened, (QList<QStringList>{{QStringLiteral("com.anthropic.claude"), QStringLiteral("mail")}}));
        // One run at a time.
        QVERIFY(!d.core->openLayout(id));
        QCOMPARE(d.arranged.size(), 1);

        // The run ends with Mail missing: the island is told its name.
        d.endRun(2, {QStringLiteral("mail")});
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.first().at(0).toString(), id);
        QCOMPARE(opened.first().at(1).toInt(), 2);
        QCOMPARE(opened.first().at(2).toInt(), 1);
        QCOMPARE(opened.first().at(3).toStringList(), QStringList{QStringLiteral("Mail")});
        QVERIFY(d.logbook().contains(QStringLiteral("Layouts  Opened Coding: launched 2 apps, with 1 already open; 2 in place, 1 missed (Mail).")));
        // Core keeps when it opened, for the island that names the last one,
        // and saving under its name again keeps it.
        const QString openedAt = d.now.toUTC().toString(Qt::ISODate);
        QCOMPARE(d.core->layoutsForBus().first().value(QStringLiteral("opened")).toString(), openedAt);
        d.now = d.now.addSecs(600);
        d.core->saveLayout(
            QStringLiteral("Coding"),
            QStringLiteral(R"([{"apps":["com.mitchellh.ghostty","com.anthropic.claude"],"stack":true},{"apps":["mail"],"stack":false}])"),
            false);
        QCOMPARE(d.core->layoutsForBus().first().value(QStringLiteral("opened")).toString(), openedAt);

        // Cards busy: refused, nothing launched, nothing opened.
        d.plan = {false, {}, {}, QStringLiteral("busy")};
        accepted.reset();
        QVERIFY(d.core->openLayout(id, [&accepted](bool a) { accepted = a; }));
        QCOMPARE(accepted, std::optional<bool>(false));
        QCOMPARE(d.appsOpened.size(), 1);
        QCOMPARE(opened.size(), 1);
        QVERIFY(d.logbook().contains(QStringLiteral("Layouts  Cards didn't open Coding: it was arranging the desk already.")));
        QCOMPARE(d.core->layoutsForBus().first().value(QStringLiteral("opened")).toString(), openedAt);

        // During a bring-back, Core refuses at once.
        d.plan = {true, {}, {}, {}};
        d.core->seeSavedSession(session(d.now, 14, FourApps));
        QVERIFY(d.core->act(QStringLiteral("memory"), QStringLiteral("open")));
        QVERIFY(!d.core->openLayout(id));
        BringBackRun run;
        run.accepted = true;
        run.finished = true;
        d.core->broughtBack(run);
        QVERIFY(d.core->openLayout(id));
    }

    void aSecondWindowOfAnAppIsSavedAndOpened()
    {
        Desk d;
        const QString id = d.core->saveLayout(
            QStringLiteral("Two"),
            QStringLiteral(R"([{"apps":["ghostty"]},{"apps":["kcalc"]},{"apps":["ghostty"]}])"), false);
        QCOMPARE(d.core->layouts().first().groups.size(), 3);
        QCOMPARE(d.core->layouts().first().groups.at(2).apps, QStringList{QStringLiteral("ghostty")});

        // Each takes the place one of them stood in.
        const LayoutGroup one{{QStringLiteral("ghostty")}, false, {{QStringLiteral("x"), 0.0}}};
        const LayoutGroup other{{QStringLiteral("ghostty")}, false, {{QStringLiteral("x"), 0.5}}};
        const LayoutGroup bare{{QStringLiteral("ghostty")}, false, {}};
        const QList<LayoutGroup> stood = placedAs({bare, bare}, {one, other});
        QCOMPARE(stood.at(0).place, one.place);
        QCOMPARE(stood.at(1).place, other.place);

        // None is running: one is launched and then opens another window.
        d.plan = layoutPlanFrom(
            {{QStringLiteral("accepted"), true},
             {QStringLiteral("launch"), QStringList{QStringLiteral("ghostty"), QStringLiteral("kcalc"), QStringLiteral("ghostty")}},
             {QStringLiteral("newWindow"), QStringList{QStringLiteral("ghostty")}}});
        QVERIFY(d.core->openLayout(id));
        QCOMPARE(d.appsOpened, (QList<QStringList>{{QStringLiteral("kcalc"), QStringLiteral("ghostty")}}));
        QCOMPARE(d.newWindows, (QList<QStringList>{{QStringLiteral("ghostty")}}));
    }

    void anAppOpenOnAnotherWorkspaceOpensAnotherWindow()
    {
        const LayoutPlan plan = layoutPlanFrom(
            {{QStringLiteral("accepted"), true},
             {QStringLiteral("launch"), QStringList{QStringLiteral("claude"), QStringLiteral("mail"), QStringLiteral("spotify")}},
             {QStringLiteral("newWindow"), QStringList{QStringLiteral("claude"), QStringLiteral("claude"), QStringLiteral("other")}}});
        QCOMPARE(plan.newWindow, QStringList{QStringLiteral("claude")});

        // However many are asked for, no more start than a layout holds.
        const LayoutPlan many = layoutPlanFrom(
            {{QStringLiteral("accepted"), true},
             {QStringLiteral("launch"), QStringList(500, QStringLiteral("claude"))},
             {QStringLiteral("newWindow"), QStringList(499, QStringLiteral("claude"))}});
        QCOMPARE(many.launch.size(), 64);
        QCOMPARE(many.newWindow.size(), 64);

        // An automation opened Claude this sign-in: it stands somewhere, and
        // still opens another window for the layout.
        Desk d;
        addAutomation(d.dir.filePath(QStringLiteral("corerc")), {QStringLiteral("claude")}, {}, d.now);
        QVERIFY(d.core->runAutomations());
        d.appsOpened.clear();
        const QString id = d.core->saveLayout(
            QStringLiteral("Work"),
            QStringLiteral(R"([{"apps":["claude"]},{"apps":["mail"]},{"apps":["spotify"]}])"), false);
        d.plan = plan;
        QVERIFY(d.core->openLayout(id));
        QCOMPARE(d.newWindows, (QList<QStringList>{{QStringLiteral("claude")}}));
        QCOMPARE(d.appsOpened, (QList<QStringList>{{QStringLiteral("mail"), QStringLiteral("spotify")}}));

        // What New window runs, as the desktop file has it.
        const QString file = QStringLiteral("[Desktop Entry]\nExec=app %U\nActions=quit;new-window;\n"
                                            "[Desktop Action quit]\nExec=app --quit\n"
                                            "[Desktop Action new-window]\nName=New Window\nExec=\"/opt/An App/app\" --new-window %U 100%%\n");
        QCOMPARE(newWindowCommand(file),
                 (QStringList{QStringLiteral("/opt/An App/app"), QStringLiteral("--new-window"), QStringLiteral("100%")}));
        QVERIFY(newWindowCommand(QStringLiteral("[Desktop Entry]\nExec=app\n[Desktop Action quit]\nExec=app --quit\n")).isEmpty());
        // Under a longer name, as VS Code has it, and never a private window.
        const QString code = QStringLiteral("[Desktop Entry]\nExec=code %F\nActions=new-empty-window;\n"
                                            "[Desktop Action new-empty-window]\nName=New Empty Window\nExec=code --new-window %F\n");
        QCOMPARE(newWindowCommand(code), (QStringList{QStringLiteral("code"), QStringLiteral("--new-window")}));
        const QString apart = QStringLiteral("[Desktop Action new-private-window]\nExec=app --private\n");
        QVERIFY(newWindowCommand(apart).isEmpty());
        QCOMPARE(newWindowCommand(apart + code + QStringLiteral("[Desktop Action NewWindow]\nExec=app --new\n")),
                 (QStringList{QStringLiteral("app"), QStringLiteral("--new")}));
    }

    void layoutsOpenAtSignInOnceTheMemoryQuestionIsSettled()
    {
        Desk d;
        const QString rc = d.dir.filePath(QStringLiteral("corerc"));
        d.core->saveLayout(QStringLiteral("Coding"), QStringLiteral(R"([{"apps":["org.kde.kate"],"stack":false}])"), true);
        d.core->saveLayout(QStringLiteral("Music"), QStringLiteral(R"([{"apps":["spotify"],"stack":false}])"), false);
        d.core->saveLayout(QStringLiteral("Mail"), QStringLiteral(R"([{"apps":["mail","org.mozilla.firefox"],"stack":true}])"), true);
        // An automation opened Firefox this sign-in already.
        addAutomation(rc, {QStringLiteral("org.mozilla.firefox"), QStringLiteral("org.kde.notes")}, {}, d.now);

        // The question stands on the island: the layouts wait for the answer.
        d.core->seeSavedSession(session(d.now, 14, FourApps));
        QVERIFY(!d.core->memorySettled());
        QVERIFY(d.core->runAutomations());
        QVERIFY(d.core->openLayoutsAtSignIn());
        QVERIFY(d.arranged.isEmpty());
        // Bring back: still waiting, until Cards has brought them back.
        QVERIFY(d.core->act(QStringLiteral("memory"), QStringLiteral("open")));
        QVERIFY(d.arranged.isEmpty());
        BringBackRun run;
        run.accepted = true;
        run.finished = true;
        d.core->broughtBack(run);
        QVERIFY(d.core->memorySettled());
        // Then each switched on, one after another.
        QCOMPARE(d.arranged.size(), 1);
        QCOMPARE(d.arranged.first().first().apps, QStringList{QStringLiteral("org.kde.kate")});
        d.endRun(1);
        QCOMPARE(d.arranged.size(), 2);
        QCOMPARE(d.arranged.last().first().apps, (QStringList{QStringLiteral("mail"), QStringLiteral("org.mozilla.firefox")}));
        d.endRun(2);
        QCOMPARE(d.arranged.size(), 2);

        // Once a sign-in, however often Core starts in it.
        d.make();
        QVERIFY(!d.core->openLayoutsAtSignIn());
        QCOMPARE(d.arranged.size(), 2);

        // Not now settles it too; and Firefox, which an automation is
        // opening, isn't launched a second time.
        d.signIn = QStringLiteral("2");
        d.make();
        d.now = d.now.addDays(1);
        d.core->seeSavedSession(session(d.now, 12, FourApps));
        QVERIFY(d.core->runAutomations());
        d.plan.launch = {QStringLiteral("org.kde.kate")};
        QVERIFY(d.core->openLayoutsAtSignIn());
        QCOMPARE(d.arranged.size(), 2);
        QVERIFY(d.core->act(QStringLiteral("memory"), QStringLiteral("not-now")));
        QCOMPARE(d.arranged.size(), 3);
        QCOMPARE(d.appsOpened.last(), QStringList{QStringLiteral("org.kde.kate")});
        d.plan.launch = {QStringLiteral("mail"), QStringLiteral("org.mozilla.firefox")};
        d.endRun(1);
        QCOMPARE(d.arranged.size(), 4);
        QCOMPARE(d.appsOpened.last(), QStringList{QStringLiteral("mail")});
        d.endRun(2);

        // With nothing offered, they open straight away.
        d.signIn = QStringLiteral("3");
        d.make();
        d.core->seeSavedSession(SavedSession());
        QVERIFY(d.core->openLayoutsAtSignIn());
        QCOMPARE(d.arranged.size(), 5);
    }

    void layoutsGoThroughCardsAndTheBus()
    {
        qDBusRegisterMetaType<QList<QVariantMap>>();
        QDBusConnection standIn = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("kadunce"));
        QVERIFY(standIn.isConnected());
        StandInKadunce kadunce;
        kadunce.desk = {{QStringLiteral("workspace"), QStringLiteral("desktop-2")},
                        {QStringLiteral("groups"),
                         QVariant::fromValue(QList<QVariantMap>{
                             {{QStringLiteral("apps"), QStringList{QStringLiteral("com.mitchellh.ghostty"), QStringLiteral("com.anthropic.claude")}},
                              {QStringLiteral("stack"), true}},
                             {{QStringLiteral("apps"), QStringList{QStringLiteral("mail")}}, {QStringLiteral("stack"), false}}})}};
        kadunce.layoutPlan = {{QStringLiteral("accepted"), true},
                              {QStringLiteral("launch"), QStringList{QStringLiteral("com.anthropic.claude"), QStringLiteral("mail")}},
                              {QStringLiteral("alreadyOpen"), QStringList{QStringLiteral("com.mitchellh.ghostty")}},
                              {QStringLiteral("reason"), QString()}};
        QVERIFY(standIn.registerObject(QStringLiteral("/Kadunce"), &kadunce, QDBusConnection::ExportAllSlots));
        const QString kwin = QStringLiteral("org.kde.KWin");
        QVERIFY(standIn.registerService(kwin));

        // Core, with Cards on the bus, offered on the bus.
        KadunceLayouts cards(QDBusConnection::sessionBus(), kwin);
        Desk d;
        d.wire = [&cards](Core::Hooks &hooks) {
            hooks.currentLayout = [&cards](std::function<void(std::optional<CurrentDesk>)> answered) {
                cards.currentLayout(std::move(answered));
            };
            hooks.arrangeLayout = [&cards](const QList<LayoutGroup> &groups, std::function<void(const LayoutPlan &)> armed,
                                           std::function<void(const LayoutRun &)> done) {
                cards.arrange(groups, std::move(armed), std::move(done));
            };
        };
        d.make();
        QDBusConnection bus = QDBusConnection::sessionBus();
        CoreService service(d.core.get());
        QVERIFY(service.publish(bus));
        QVERIFY(bus.registerService(QLatin1String(CoreService::Service)));
        QSignalSpy opened(&service, &CoreService::LayoutOpened);
        QSignalSpy changed(&service, &CoreService::LayoutsChanged);

        // A caller of its own, as Search is.
        QDBusConnection search = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("search"));
        const auto ask = [&search](const QString &method, const QVariantList &arguments = {}) {
            QDBusMessage call = QDBusMessage::createMethodCall(QLatin1String(CoreService::Service), QLatin1String(CoreService::Path),
                                                               QStringLiteral("io.github.carlsonjm.SplitRock.Core"), method);
            call.setArguments(arguments);
            return search.asyncCall(call, 5000);
        };

        // The desk now, from Cards, with the apps' names.
        QDBusPendingReply<QVariantMap> current = ask(QStringLiteral("CurrentLayout"));
        QTRY_VERIFY(current.isFinished());
        QVERIFY2(!current.isError(), qPrintable(current.error().message()));
        QVERIFY(current.value().value(QStringLiteral("available")).toBool());
        QCOMPARE(current.value().value(QStringLiteral("workspace")).toString(), QStringLiteral("desktop-2"));
        QList<QVariantMap> groups;
        current.value().value(QStringLiteral("groups")).value<QDBusArgument>() >> groups;
        QCOMPARE(groups.size(), 2);
        QCOMPARE(groups.first().value(QStringLiteral("names")).toStringList(),
                 (QStringList{QStringLiteral("Ghostty"), QStringLiteral("Claude")}));
        QVERIFY(groups.first().value(QStringLiteral("stack")).toBool());

        // Saved as Search sends it, and listed.
        QDBusPendingReply<QString> saved = ask(
            QStringLiteral("SaveLayout"),
            {QStringLiteral("Coding"),
             QStringLiteral(R"([{"apps":["com.mitchellh.ghostty","com.anthropic.claude"],"stack":true},{"apps":["mail"],"stack":false}])"),
             false});
        QTRY_VERIFY(saved.isFinished());
        QCOMPARE(saved.value(), QStringLiteral("1"));
        QTRY_COMPARE(changed.size(), 1);
        QDBusPendingReply<QList<QVariantMap>> listed = ask(QStringLiteral("Layouts"));
        QTRY_VERIFY(listed.isFinished());
        QVERIFY2(!listed.isError(), qPrintable(listed.error().message()));
        QCOMPARE(listed.value().size(), 1);
        QCOMPARE(listed.value().first().value(QStringLiteral("name")).toString(), QStringLiteral("Coding"));
        QDBusPendingReply<bool> switched = ask(QStringLiteral("SetLayoutAtSignIn"), {QStringLiteral("1"), true});
        QTRY_VERIFY(switched.isFinished());
        QVERIFY(switched.value());

        // Opened: Cards gets the groups, Core launches what it names, and
        // the run's end comes back as LayoutOpened with what was missed.
        QDBusPendingReply<bool> unknown = ask(QStringLiteral("OpenLayout"), {QStringLiteral("5")});
        QTRY_VERIFY(unknown.isFinished());
        QVERIFY(!unknown.value());
        QDBusPendingReply<bool> open = ask(QStringLiteral("OpenLayout"), {QStringLiteral("1")});
        QTRY_VERIFY(open.isFinished());
        QVERIFY2(!open.isError(), qPrintable(open.error().message()));
        QVERIFY(open.value());
        QCOMPARE(kadunce.arrangedGroups.size(), 2);
        QCOMPARE(kadunce.arrangedGroups.first().value(QStringLiteral("apps")).toStringList().size(), 2);
        QVERIFY(kadunce.arrangedGroups.first().value(QStringLiteral("stack")).toBool());
        QVERIFY(!QUuid::fromString(kadunce.layoutToken).isNull());
        QCOMPARE(d.appsOpened, (QList<QStringList>{{QStringLiteral("com.anthropic.claude"), QStringLiteral("mail")}}));
        kadunce.placed(QStringLiteral("com.mitchellh.ghostty"), true);
        kadunce.placed(QStringLiteral("com.anthropic.claude"), true);
        kadunce.placed(QStringLiteral("mail"), false);
        kadunce.layoutDone(2, 1);
        QTRY_COMPARE(opened.size(), 1);
        QCOMPARE(opened.first().at(0).toString(), QStringLiteral("1"));
        QCOMPARE(opened.first().at(1).toInt(), 2);
        QCOMPARE(opened.first().at(2).toInt(), 1);
        QCOMPARE(opened.first().at(3).toStringList(), QStringList{QStringLiteral("Mail")});
        QVERIFY(!cards.running());
        // Opening it changed the layouts: it is now the one opened last.
        QTRY_COMPARE(changed.size(), 3);

        // Cards busy: OpenLayout answers false.
        kadunce.layoutPlan = {{QStringLiteral("accepted"), false}, {QStringLiteral("reason"), QStringLiteral("busy")}};
        QDBusPendingReply<bool> busy = ask(QStringLiteral("OpenLayout"), {QStringLiteral("1")});
        QTRY_VERIFY(busy.isFinished());
        QVERIFY(!busy.value());
        QCOMPARE(opened.size(), 1);

        QDBusPendingReply<bool> removed = ask(QStringLiteral("RemoveLayout"), {QStringLiteral("1")});
        QTRY_VERIFY(removed.isFinished());
        QVERIFY(removed.value());
        QTRY_COMPARE(changed.size(), 4);
        // The layout version is asked once.
        QCOMPARE(kadunce.calls.count(QStringLiteral("layoutVersion")), 1);

        // Without Cards, CurrentLayout says it isn't available.
        standIn.unregisterService(kwin);
        KadunceLayouts none(QDBusConnection::sessionBus(), QStringLiteral("org.example.NoKadunce"));
        std::optional<CurrentDesk> nothing = CurrentDesk();
        bool answered = false;
        none.currentLayout([&](const std::optional<CurrentDesk> &desk) {
            nothing = desk;
            answered = true;
        });
        QTRY_VERIFY(answered);
        QVERIFY(!nothing);

        QDBusConnection::disconnectFromBus(QStringLiteral("search"));
        bus.unregisterService(QLatin1String(CoreService::Service));
        bus.unregisterObject(QLatin1String(CoreService::Path));
        QDBusConnection::disconnectFromBus(QStringLiteral("kadunce"));
    }

    void cardsArrangesOneDeskAtATimeAndNamesWhatMissed()
    {
        QDBusConnection standIn = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("kadunce"));
        StandInKadunce kadunce;
        kadunce.layoutPlan = {{QStringLiteral("accepted"), true},
                              {QStringLiteral("launch"), QStringList{QStringLiteral("a"), QStringLiteral("b")}}};
        QVERIFY(standIn.registerObject(QStringLiteral("/Kadunce"), &kadunce, QDBusConnection::ExportAllSlots));
        QVERIFY(standIn.registerService(QStringLiteral("org.kde.KWin")));
        KadunceLayouts cards(QDBusConnection::sessionBus());
        std::optional<LayoutPlan> armed;
        std::optional<LayoutRun> run;
        cards.arrange({{{QStringLiteral("a"), QStringLiteral("b")}, true}}, [&](const LayoutPlan &p) { armed = p; },
                      [&](const LayoutRun &r) { run = r; });
        QTRY_VERIFY(armed.has_value());
        QCOMPARE(armed->launch, (QStringList{QStringLiteral("a"), QStringLiteral("b")}));
        QVERIFY(cards.running());
        // A second arrangement while one runs is turned down at once.
        std::optional<LayoutRun> second;
        cards.arrange({{{QStringLiteral("c")}, false}}, {}, [&](const LayoutRun &r) { second = r; });
        QVERIFY(second.has_value());
        QVERIFY(!second->accepted);
        QCOMPARE(second->reason, QStringLiteral("busy"));
        // A finish for another run is not this one's.
        const QString token = kadunce.layoutToken;
        kadunce.layoutToken = QStringLiteral("someone-else");
        kadunce.layoutDone(2, 0);
        kadunce.layoutToken = token;
        kadunce.placed(QStringLiteral("a"), true);
        QTest::qWait(200);
        QVERIFY(!run);
        // b never said it arrived, so it is the one missed.
        kadunce.layoutDone(1, 1);
        QTRY_VERIFY(run.has_value());
        QVERIFY(run->accepted);
        QVERIFY(run->finished);
        QCOMPARE(run->placed, 1);
        QCOMPARE(run->missedApps, QStringList{QStringLiteral("b")});
        QVERIFY(!cards.running());

        // A version Core doesn't know arranges nothing.
        kadunce.version = 2;
        KadunceLayouts newer(QDBusConnection::sessionBus());
        run.reset();
        armed.reset();
        newer.arrange({{{QStringLiteral("a")}, false}}, [&](const LayoutPlan &p) { armed = p; },
                      [&](const LayoutRun &r) { run = r; });
        QTRY_VERIFY(run.has_value());
        QVERIFY(!run->accepted);
        QVERIFY(!armed);
        QVERIFY(!kadunce.calls.contains(QStringLiteral("cancelLayout")));
        standIn.unregisterService(QStringLiteral("org.kde.KWin"));
        QDBusConnection::disconnectFromBus(QStringLiteral("kadunce"));
    }

    void focusSaysOnceWhatCameInDuringDoNotDisturb()
    {
        Desk d;
        QVERIFY(d.core->watchesFocus());
        d.core->focusEnded(7);
        const QVariantMap focus = d.fact(QStringLiteral("focus"));
        QCOMPARE(focus.value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        QCOMPARE(focus.value(QStringLiteral("line")).toString(), QStringLiteral("While you were focused"));
        QCOMPARE(focus.value(QStringLiteral("detail")).toString(), QStringLiteral("7 notifications"));
        QCOMPARE(focus.value(QStringLiteral("actionText")).toString(), QStringLiteral("See them"));
        QVERIFY(d.ticker.isEmpty());
        QVERIFY(d.logbook().contains(QStringLiteral("Focus  Showed the island: While you were focused, 7 notifications.")));
        // See them opens the notifications, and it is no longer news.
        // Answered on a display, they open on that display alone.
        QVERIFY(d.core->act(QStringLiteral("focus"), QStringLiteral("open"), QStringLiteral("DP-1")));
        QCOMPARE(d.notificationsOpened, 1);
        QCOMPARE(d.notificationsScreen, QStringLiteral("DP-1"));
        QVERIFY(d.fact(QStringLiteral("focus")).isEmpty());
        QVERIFY(d.logbook().contains(QStringLiteral("Focus  You opened the notifications.")));
        QVERIFY(!d.core->act(QStringLiteral("focus"), QStringLiteral("open")));
        // A second time the same day is on the island again: the person
        // ended it, so there is no daily allowance.
        d.now = d.now.addSecs(3600);
        d.core->focusEnded(1);
        QVERIFY(d.ticker.isEmpty());
        QCOMPARE(d.fact(QStringLiteral("focus")).value(QStringLiteral("detail")).toString(), QStringLiteral("1 notification"));
        QVERIFY(d.core->act(QStringLiteral("focus"), QStringLiteral("open")));
        QVERIFY(d.fact(QStringLiteral("focus")).isEmpty());
        // The next day, the island again; it survives a restart.
        d.now = d.now.addDays(1);
        d.core->focusEnded(2);
        d.make();
        QCOMPARE(d.fact(QStringLiteral("focus")).value(QStringLiteral("detail")).toString(), QStringLiteral("2 notifications"));
        QVERIFY(d.core->act(QStringLiteral("focus"), QStringLiteral("dismiss")));
        QVERIFY(d.fact(QStringLiteral("focus")).isEmpty());
    }

    void focusNamesWhatCoreHeldBack()
    {
        Desk d;
        // The drive passes the island's mark during Do Not Disturb: the ticker only.
        d.doNotDisturb = true;
        d.look(92);
        QCOMPARE(d.ticker.size(), 1);
        d.doNotDisturb = false;
        d.core->focusEnded(3);
        QCOMPARE(d.fact(QStringLiteral("focus")).value(QStringLiteral("detail")).toString(),
                 QStringLiteral("3 notifications · Storage waiting"));
        QVERIFY(d.core->act(QStringLiteral("focus"), QStringLiteral("dismiss")));
        // Held once is said once.
        d.now = d.now.addDays(1);
        d.core->focusEnded(0);
        QVERIFY(d.fact(QStringLiteral("focus")).isEmpty());
        QVERIFY(d.logbook().contains(QStringLiteral("Focus  Do Not Disturb ended; nothing came in.")));
        // With nothing counting notifications, what was held opens its own card.
        d.doNotDisturb = true;
        d.updates(12, 30);
        d.doNotDisturb = false;
        d.core->focusEnded(-1);
        const QVariantMap focus = d.fact(QStringLiteral("focus"));
        QCOMPARE(focus.value(QStringLiteral("detail")).toString(), QStringLiteral("Updates waiting"));
        QCOMPARE(focus.value(QStringLiteral("actionText")).toString(), QStringLiteral("Open"));
        QVERIFY(d.core->act(QStringLiteral("focus"), QStringLiteral("open")));
        QCOMPARE(d.opened, QStringList{QStringLiteral("update")});
        QCOMPARE(d.notificationsOpened, 0);
    }

    // Ended inside the notifications, where what came in is in front of the
    // person: no island. Opening the notifications any other way takes the
    // island down.
    void focusSeenInTheNotificationsNeedsNoIsland()
    {
        Desk d;
        d.doNotDisturb = true;
        d.look(92);
        d.doNotDisturb = false;
        d.core->focusEnded(5, true);
        QVERIFY(d.fact(QStringLiteral("focus")).isEmpty());
        QCOMPARE(d.ticker.size(), 1);
        QVERIFY(d.logbook().contains(QStringLiteral("Focus  Do Not Disturb ended in the notifications; 5 came in, shown there.")));
        // What was held is not said again later.
        d.now = d.now.addSecs(600);
        d.core->focusEnded(0);
        QVERIFY(d.fact(QStringLiteral("focus")).isEmpty());

        d.now = d.now.addSecs(600);
        d.core->focusEnded(3);
        QCOMPARE(d.fact(QStringLiteral("focus")).value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        d.core->notificationsSeen();
        QVERIFY(d.fact(QStringLiteral("focus")).isEmpty());
        QVERIFY(d.logbook().contains(QStringLiteral("Focus  You saw them in the notifications.")));
        QCOMPARE(d.notificationsOpened, 0);
        // Seen again: nothing more to do.
        d.core->notificationsSeen();
        QVERIFY(!d.core->act(QStringLiteral("focus"), QStringLiteral("open")));
    }

    // The quiet the desktop keeps while the screen is shared ends the same
    // way, said as sharing; the next Do Not Disturb is focus again.
    void sharingSaysWhatCameInWhileTheScreenWasShared()
    {
        Desk d;
        d.core->focusEnded(3, false, true);
        const QVariantMap sharing = d.fact(QStringLiteral("focus"));
        QCOMPARE(sharing.value(QStringLiteral("attention")).toString(), QStringLiteral("island"));
        QCOMPARE(sharing.value(QStringLiteral("line")).toString(), QStringLiteral("While you were sharing"));
        QCOMPARE(sharing.value(QStringLiteral("detail")).toString(), QStringLiteral("3 notifications"));
        QCOMPARE(sharing.value(QStringLiteral("actionText")).toString(), QStringLiteral("See them"));
        // It survives a restart as sharing.
        d.make();
        QCOMPARE(d.fact(QStringLiteral("focus")).value(QStringLiteral("line")).toString(), QStringLiteral("While you were sharing"));
        QVERIFY(d.core->act(QStringLiteral("focus"), QStringLiteral("open")));
        QCOMPARE(d.notificationsOpened, 1);
        d.now = d.now.addDays(1);
        d.core->focusEnded(0, false, true);
        QVERIFY(d.fact(QStringLiteral("focus")).isEmpty());
        QVERIFY(d.logbook().contains(QStringLiteral("Focus  Sharing the screen ended; nothing came in.")));
        d.core->focusEnded(2, true, true);
        QVERIFY(d.fact(QStringLiteral("focus")).isEmpty());
        QVERIFY(d.logbook().contains(QStringLiteral("Focus  Sharing the screen ended in the notifications; 2 came in, shown there.")));
        d.core->focusEnded(4);
        QCOMPARE(d.fact(QStringLiteral("focus")).value(QStringLiteral("line")).toString(), QStringLiteral("While you were focused"));
    }

    void focusSwitchedOffIsSilent()
    {
        Desk d;
        {
            QSettings settings(d.dir.filePath(QStringLiteral("corerc")), QSettings::IniFormat);
            settings.setValue(QStringLiteral("Focus/Enabled"), false);
        }
        QVERIFY(!d.core->watchesFocus());
        d.core->focusEnded(5);
        QVERIFY(d.fact(QStringLiteral("focus")).isEmpty());
        QVERIFY(d.ticker.isEmpty());
        QVERIFY(!d.core->act(QStringLiteral("focus"), QStringLiteral("open")));
    }

    void theBusOffersTheFacts()
    {
        // The test's own bus connection to itself, where there is a bus.
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (!bus.isConnected())
            QSKIP("No session bus for this test.");
        Desk d;
        d.look(92);
        CoreService service(d.core.get());
        QVERIFY(service.publish(bus));
        QVERIFY(bus.registerService(QLatin1String(CoreService::Service)));
        qDBusRegisterMetaType<QList<QVariantMap>>();
        const QDBusReply<QList<QVariantMap>> facts
            = bus.call(QDBusMessage::createMethodCall(QLatin1String(CoreService::Service), QLatin1String(CoreService::Path),
                                                      QStringLiteral("io.github.carlsonjm.SplitRock.Core"), QStringLiteral("Facts")));
        QVERIFY2(facts.isValid(), qPrintable(facts.error().message()));
        QCOMPARE(facts.value().size(), 1);
        QCOMPARE(facts.value().first().value(QStringLiteral("line")).toString(), QStringLiteral("92% full"));
        const QDBusReply<QList<QVariantMap>> actions
            = bus.call(QDBusMessage::createMethodCall(QLatin1String(CoreService::Service), QLatin1String(CoreService::Path),
                                                      QStringLiteral("io.github.carlsonjm.SplitRock.Core"), QStringLiteral("Actions")));
        QVERIFY2(actions.isValid(), qPrintable(actions.error().message()));
        QCOMPARE(actions.value().size(), 13);
        // Do Not Disturb ended, as the notifications tell it.
        QDBusMessage ended = QDBusMessage::createMethodCall(QLatin1String(CoreService::Service), QLatin1String(CoreService::Path),
                                                            QStringLiteral("io.github.carlsonjm.SplitRock.Core"),
                                                            QStringLiteral("FocusEnded"));
        ended.setArguments({QVariant::fromValue(4u)});
        const QDBusMessage reply = bus.call(ended);
        QVERIFY2(reply.type() == QDBusMessage::ReplyMessage, qPrintable(reply.errorMessage()));
        QCOMPARE(d.fact(QStringLiteral("focus")).value(QStringLiteral("detail")).toString(), QStringLiteral("4 notifications"));
        // Opening the notifications takes it down.
        const QDBusMessage seen = bus.call(QDBusMessage::createMethodCall(
            QLatin1String(CoreService::Service), QLatin1String(CoreService::Path), QStringLiteral("io.github.carlsonjm.SplitRock.Core"),
            QStringLiteral("NotificationsSeen")));
        QVERIFY2(seen.type() == QDBusMessage::ReplyMessage, qPrintable(seen.errorMessage()));
        QVERIFY(d.fact(QStringLiteral("focus")).isEmpty());
        // The next day, sharing the screen ended, as the notifications tell it.
        d.now = d.now.addDays(1);
        QDBusMessage shared = QDBusMessage::createMethodCall(QLatin1String(CoreService::Service), QLatin1String(CoreService::Path),
                                                             QStringLiteral("io.github.carlsonjm.SplitRock.Core"),
                                                             QStringLiteral("SharingEnded"));
        shared.setArguments({QVariant::fromValue(2u)});
        const QDBusMessage sharedReply = bus.call(shared);
        QVERIFY2(sharedReply.type() == QDBusMessage::ReplyMessage, qPrintable(sharedReply.errorMessage()));
        QCOMPARE(d.fact(QStringLiteral("focus")).value(QStringLiteral("line")).toString(), QStringLiteral("While you were sharing"));
        bus.unregisterService(QLatin1String(CoreService::Service));
        bus.unregisterObject(QLatin1String(CoreService::Path));
    }
};

QTEST_GUILESS_MAIN(TestCore)
#include "test_core.moc"
