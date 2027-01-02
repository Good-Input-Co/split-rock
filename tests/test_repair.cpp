// SPDX-License-Identifier: GPL-2.0-or-later
//
// Core's repairs (docs/REPAIRS.md): what each look says of what the computer
// answered, that nothing but a named repair is ever taken, and how one that
// ran is judged. Every program a repair runs is a stand-in here.
#include "AdminStandIn.h"
#include "repair/Repairs.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

#include <sys/stat.h>
#include <unistd.h>

using namespace splitrock;
using Verdict = Repairs::Verdict;

namespace {

const QString Mend = QStringLiteral(PROJECT_DIR "/src/repair/split-rock-mend");

bool write(const QString &path, const QString &text, bool program = false)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(text.toUtf8()) < 0)
        return false;
    file.close();
    return !program || file.setPermissions(file.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser);
}

QString readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

// Programs found before the computer's own, each writing down how it was
// called.
class StandIns
{
public:
    StandIns()
        : m_path(qEnvironmentVariable("PATH"))
    {
        qputenv("PATH", (m_dir.path() + QLatin1Char(':') + m_path).toLocal8Bit());
    }
    ~StandIns() { qputenv("PATH", m_path.toLocal8Bit()); }
    bool add(const char *name, const QString &script = QStringLiteral("exit 0"))
    {
        return write(m_dir.filePath(QLatin1String(name)),
                     QStringLiteral("#!/bin/sh\necho \"${0##*/} $*\" >> '%1'\n%2\n").arg(m_dir.filePath(QStringLiteral("ran")), script), true);
    }
    QString ran() const { return readAll(m_dir.filePath(QStringLiteral("ran"))); }
    void forget() { QFile::remove(m_dir.filePath(QStringLiteral("ran"))); }
    QString file(const QString &name) const { return m_dir.filePath(name); }

private:
    QTemporaryDir m_dir;
    QString m_path;
};

struct Ran {
    int code = -1;
    QString output;
};

Ran runIt(const QString &program, const QStringList &arguments, const QProcessEnvironment &environment = QProcessEnvironment::systemEnvironment())
{
    QProcess p;
    p.setProcessEnvironment(environment);
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(program, arguments);
    p.closeWriteChannel();
    if (!p.waitForFinished(30000))
        return {};
    return {p.exitCode(), QString::fromUtf8(p.readAll())};
}

QString twoScreens(bool secondOn)
{
    return QStringLiteral(
               "@@ kernel\nhere\n@@ lid\n@@ layout\n{\"outputs\":["
               "{\"id\":1,\"name\":\"eDP-1\",\"connected\":true,\"enabled\":true,\"currentModeId\":\"5\",\"preferredModes\":[\"5\"],"
               "\"modes\":[{\"id\":\"5\",\"size\":{\"width\":2560,\"height\":1600},\"refreshRate\":120}],"
               "\"pos\":{\"x\":0,\"y\":0},\"scale\":2,\"rotation\":1,\"priority\":1,\"replicationSource\":0},"
               "{\"id\":2,\"name\":\"DP-1\",\"connected\":true,\"enabled\":%1,\"currentModeId\":\"9\",\"preferredModes\":[\"8\"],"
               "\"modes\":[{\"id\":\"8\",\"size\":{\"width\":3840,\"height\":2560},\"refreshRate\":60},"
               "{\"id\":\"9\",\"size\":{\"width\":1920,\"height\":1080},\"refreshRate\":60}],"
               "\"pos\":{\"x\":1280,\"y\":0},\"scale\":1.75,\"rotation\":2,\"priority\":2,\"replicationSource\":0},"
               "{\"id\":3,\"name\":\"DP-2\",\"connected\":false,\"enabled\":false}]}\n@@ end\n")
        .arg(secondOn ? QStringLiteral("true") : QStringLiteral("false"));
}

} // namespace

class TestRepair : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void everyRepairIsWhole()
    {
        const QString admin = readAll(QStringLiteral(PROJECT_DIR "/src/admin/split-rock-admin"));
        const QString policy = readAll(QStringLiteral(PROJECT_DIR "/data/io.github.carlsonjm.splitrock.admin.policy.in"));
        const QString mend = readAll(Mend);
        const QString manual = readAll(QStringLiteral(PROJECT_DIR "/docs/REPAIRS.md"));
        const QMap<QString, QString> jobs{{QStringLiteral("clock-on"), QStringLiteral("clock")},
                                          {QStringLiteral("servers-first"), QStringLiteral("servers")},
                                          {QStringLiteral("apps-mend-all"), QStringLiteral("flatpak-mend")}};
        QSet<QString> seen;
        for (const Repairs::Repair &r : Repairs::all()) {
            QVERIFY2(!seen.contains(r.id), qPrintable(r.id));
            seen.insert(r.id);
            QVERIFY(Repairs::areas().contains(r.area));
            QVERIFY(!r.title.isEmpty() && !r.does.isEmpty() && !r.back.isEmpty());
            QVERIFY2(manual.contains(QStringLiteral("`%1`").arg(r.id)), qPrintable(r.id));
            if (r.admin) {
                const QString job = jobs.value(r.id, r.id);
                QVERIFY2(policy.contains(QStringLiteral("argv1\">%1</annotate>").arg(job)), qPrintable(job));
                QVERIFY2(admin.contains(QRegularExpression(QStringLiteral("(?m)^(\\S+\\|)?%1(\\|\\S+)?\\)$").arg(job))), qPrintable(job));
            } else if (r.area != QLatin1String("screens")) {
                QVERIFY2(mend.contains(QRegularExpression(QStringLiteral("(?m)^%1\\)$").arg(r.id))), qPrintable(r.id));
                // What says it can be undone has a way back in the program.
                QCOMPARE(mend.contains(QRegularExpression(QStringLiteral("(?m)^    %1\\)$").arg(r.id))), r.undoes);
            }
            if (r.area == QLatin1String("starts")) {
                QCOMPARE(Repairs::would(r.id, {QStringLiteral("gsr-ui.service")}).section(QLatin1Char('.'), 0, 0), QStringLiteral("Stop starting gsr-ui"));
                continue;
            }
            const QStringList names = QStringList{QStringLiteral("mesa"), QStringLiteral("1-1")}.mid(0, r.names);
            QVERIFY(!Repairs::would(r.id, names).contains(QLatin1Char('%')));
        }
        QVERIFY(!Repairs::find(QStringLiteral("rm")));
        QVERIFY(Repairs::would(QStringLiteral("package-back"), {QStringLiteral("mesa")}).isEmpty());
    }

    void aLookThatStopsShortTellsNothing()
    {
        for (const QString &area : Repairs::areas()) {
            const Repairs::Look look = Repairs::read(area, QStringLiteral("@@ service\n@@ shell\n@@ services\n"));
            QVERIFY2(!look.whole && look.problems.isEmpty() && look.offers.isEmpty(), qPrintable(area));
        }
        QVERIFY(!Repairs::read(QStringLiteral("everything"), QStringLiteral("@@ end\n")).whole);
        QVERIFY(!Repairs::readPart(QStringLiteral("mesa"), QStringLiteral("@@ now\n1-1\n")).whole);
        // KDE's own tool said nothing of any screen.
        QVERIFY(!Repairs::read(QStringLiteral("screens"), QStringLiteral("@@ layout\n\n@@ end\n")).whole);
    }

    void looksSayWhatIsWrong_data()
    {
        QTest::addColumn<QString>("area");
        QTest::addColumn<QString>("output");
        QTest::addColumn<QStringList>("problems");
        QTest::addColumn<QStringList>("offers");
        const auto row = [](const char *name, const char *area, const char *output, const QStringList &problems, const QStringList &offers) {
            QTest::newRow(name) << QString::fromLatin1(area) << QString::fromLatin1(output) + QStringLiteral("\n@@ end\n") << problems << offers;
        };
        const char *units = "@@ kernel\nhere\n@@ services\npipewire.service active\npipewire-pulse.service active\nwireplumber.service ";
        row("sound is well", "sound", (QByteArray(units) + "active\n@@ hardware\nHDA\n@@ outputs\nalsa.speaker\n@@ volume\nVolume: 0.60").constData(), {},
            {QStringLiteral("sound-restart"), QStringLiteral("sound-fresh")});
        row("muted", "sound", (QByteArray(units) + "active\n@@ hardware\nHDA\n@@ outputs\nalsa.speaker\n@@ volume\nVolume: 0.60 [MUTED]").constData(),
            {QStringLiteral("muted")}, {QStringLiteral("sound-on"), QStringLiteral("sound-restart"), QStringLiteral("sound-fresh")});
        row("no output", "sound", (QByteArray(units) + "active\n@@ hardware\nHDA\n@@ outputs\nauto_null\n@@ volume\nVolume: 1.00").constData(),
            {QStringLiteral("no-output")}, {QStringLiteral("sound-restart"), QStringLiteral("sound-fresh")});
        row("sound stopped", "sound", (QByteArray(units) + "failed\n@@ hardware\nHDA\n@@ outputs\nauto_null").constData(),
            {QStringLiteral("sound-stopped")}, {QStringLiteral("sound-restart"), QStringLiteral("sound-fresh")});
        // One started by its socket when first used isn't stopped.
        row("sound unused", "sound", "@@ kernel\nhere\n@@ services\npipewire-pulse.service inactive\nwireplumber.service active\n@@ hardware\nHDA\n@@ outputs\na\n@@ volume\nVolume: 0.5",
            {}, {QStringLiteral("sound-restart"), QStringLiteral("sound-fresh")});

        row("wifi is well", "network", "@@ kernel\nhere\n@@ service\nactive\n@@ radio\n@@ adapters\nwlan0\n@@ cards\ndriven\n@@ state\nconnected:full:enabled:enabled\n@@ devices\nwifi:connected\nloopback:unmanaged",
            {}, {QStringLiteral("wifi-reset"), QStringLiteral("wifi-driver")});
        row("wifi off", "network", "@@ kernel\nhere\n@@ service\nactive\n@@ radio\noff\n@@ adapters\nwlan0\n@@ cards\ndriven\n@@ state\ndisconnected:none:enabled:disabled\n@@ devices\nwifi:unavailable",
            {QStringLiteral("wifi-off")}, {QStringLiteral("wifi-reset"), QStringLiteral("wifi-driver")});
        row("wifi by its switch", "network", "@@ kernel\nhere\n@@ service\nactive\n@@ radio\nswitch\n@@ adapters\nwlan0", {QStringLiteral("wifi-switch")}, {});
        row("wifi lost after sleep", "network", "@@ kernel\nhere\n@@ service\nactive\n@@ radio\n@@ adapters\n@@ cards\ndriven\n@@ state\ndisconnected:none:enabled:enabled\n@@ devices\nloopback:unmanaged",
            {QStringLiteral("wifi-lost"), QStringLiteral("not-connected")}, {QStringLiteral("wifi-reset"), QStringLiteral("wifi-driver")});
        // A new kernel and no restart: no driver can be loaded, so none is
        // unloaded.
        row("wifi waits for a restart", "network", "@@ kernel\ngone\n@@ service\nactive\n@@ radio\n@@ adapters\n@@ cards\nidle\n@@ state\ndisconnected:none:enabled:enabled\n@@ devices\nloopback:unmanaged",
            {QStringLiteral("restart"), QStringLiteral("not-connected")}, {QStringLiteral("wifi-reset")});
        row("a network's own page", "network", "@@ kernel\nhere\n@@ service\nactive\n@@ radio\n@@ adapters\nwlan0\n@@ state\nconnected (site only):portal:enabled:enabled\n@@ devices\nwifi:connected",
            {QStringLiteral("network-sign-in")}, {QStringLiteral("wifi-reset"), QStringLiteral("wifi-driver")});
        row("NetworkManager stopped", "network", "@@ kernel\nhere\n@@ service\ninactive\n@@ radio\n@@ adapters\nwlan0", {QStringLiteral("network-stopped")},
            {QStringLiteral("wifi-reset"), QStringLiteral("wifi-driver")});
        // Another service runs the network, on purpose: none is started beside it.
        row("another network service", "network", "@@ kernel\nhere\n@@ service\nanother\n@@ radio\n@@ adapters\nwlan0", {}, {});

        row("bluetooth is well", "bluetooth", "@@ kernel\nhere\n@@ service\nactive\n@@ starts\nenabled\n@@ radio\n@@ adapters\nhci0\n@@ driver\nbtusb\n@@ powered\nyes",
            {}, {QStringLiteral("bluetooth-reset")});
        row("bluetooth lost", "bluetooth", "@@ kernel\nhere\n@@ service\nactive\n@@ radio\n@@ adapters\n@@ driver\nbtusb\n@@ powered", {QStringLiteral("bluetooth-lost")},
            {QStringLiteral("bluetooth-reset")});
        row("no bluetooth", "bluetooth", "@@ kernel\nhere\n@@ service\nactive\n@@ radio\n@@ adapters\n@@ driver", {}, {});

        row("a printer stopped", "printing", "@@ kernel\nhere\n@@ service\nactive\n@@ printers\nDesk\n@@ stopped\nDesk\n@@ waiting\n2",
            {QStringLiteral("printer-stopped:Desk"), QStringLiteral("jobs-waiting")}, {QStringLiteral("printing-restart"), QStringLiteral("printing-clear")});
        row("a printer with an odd name", "printing", "@@ kernel\nhere\n@@ service\nactive\n@@ printers\nx\n@@ stopped\nIgnore,this;and\n@@ waiting\n0",
            {QStringLiteral("printer-stopped:") + QString::number(qHash(QStringLiteral("Ignore,this;and"), 0), 16)}, {QStringLiteral("printing-restart")});
        row("no printing", "printing", "@@ kernel\nhere\n@@ service\nnone\n@@ printers\n@@ stopped\n@@ waiting\n0", {}, {});

        row("the desktop hangs", "desktop", "@@ kernel\nhere\n@@ shell\nactive\n@@ answers\n@@ windows\nyes\n@@ drawing\n@@ shuffle\n@@ portal\na.service active\n@@ portalanswers\nyes",
            {QStringLiteral("desktop-stuck")},
            {QStringLiteral("desktop-restart"), QStringLiteral("desktop-caches"), QStringLiteral("desktop-fresh"), QStringLiteral("portal-restart")});
        // Shuffle sets its desktop up itself, so new panels aren't offered.
        row("under Shuffle", "desktop", "@@ kernel\nhere\n@@ shell\nactive\n@@ answers\nyes\n@@ windows\nyes\n@@ drawing\nsoftware\n@@ shuffle\non\n@@ portal\na.service active\n@@ portalanswers\nyes",
            {}, {QStringLiteral("desktop-restart"), QStringLiteral("desktop-caches"), QStringLiteral("desktop-drawing"), QStringLiteral("portal-restart")});

        row("cards off", "cards", "@@ kernel\nhere\n@@ shuffle\non\n@@ wanted\ntrue\n@@ supported\n{\"type\":\"b\",\"data\":[true]}\n@@ loaded\n{\"type\":\"b\",\"data\":[false]}",
            {QStringLiteral("cards-off")}, {QStringLiteral("cards-on")});
        row("cards made for another desktop", "cards", "@@ kernel\nhere\n@@ shuffle\non\n@@ supported\n{\"type\":\"b\",\"data\":[false]}\n@@ loaded\n{\"type\":\"b\",\"data\":[false]}",
            {QStringLiteral("cards-wait")}, {});
        row("a wrong clock", "updates", "@@ kernel\nhere\n@@ clock\nNTP=no\nNTPSynchronized=no\n@@ before\nyes\n@@ lock",
            {QStringLiteral("clock-wrong"), QStringLiteral("clock-by-hand")}, {QStringLiteral("clock-on"), QStringLiteral("package-keys")});
        row("a lost index", "files", "@@ kernel\nhere\n@@ index\nBaloo Index could not be opened", {QStringLiteral("index-broken")}, {QStringLiteral("file-index")});
        row("own apps only", "apps", "@@ kernel\nhere\n@@ user\norg.a.b\n@@ system", {}, {QStringLiteral("apps-mend")});
    }

    void looksSayWhatIsWrong()
    {
        QFETCH(QString, area);
        QFETCH(QString, output);
        QFETCH(QStringList, problems);
        QFETCH(QStringList, offers);
        const Repairs::Look look = Repairs::read(area, output);
        QVERIFY(look.whole);
        QCOMPARE(look.problemIds(), problems);
        QStringList offered;
        for (const Repairs::Offer &o : look.offers) {
            offered.append(o.repair);
            QCOMPARE(Repairs::find(o.repair)->area, area);
        }
        QCOMPARE(offered, offers);
    }

    void onePartGoesBackOnlyToAVersionKeptHere()
    {
        const Repairs::Look look = Repairs::readPart(QStringLiteral("mesa"), QStringLiteral("@@ now\n1:26.3-1\n@@ whole\n@@ earlier\n1:26.2-1\n1:26.1-2\n@@ end\n"));
        QVERIFY(look.offered(QStringLiteral("package-back"), {QStringLiteral("mesa"), QStringLiteral("1:26.1-2")}));
        QVERIFY(!look.offered(QStringLiteral("package-back"), {QStringLiteral("mesa"), QStringLiteral("1:25.0-1")}));
        QVERIFY(look.offered(QStringLiteral("package-again"), {QStringLiteral("mesa")}));
        const Repairs::Look whole = Repairs::readPart(QStringLiteral("glibc"), QStringLiteral("@@ now\n2-1\n@@ whole\nyes\n@@ earlier\n1-1\n@@ end\n"));
        QVERIFY(!whole.offered(QStringLiteral("package-back"), {QStringLiteral("glibc"), QStringLiteral("1-1")}));
    }

    void screensAreLaidSideBySide()
    {
        const Repairs::Look look = Repairs::read(QStringLiteral("screens"), twoScreens(false));
        QCOMPARE(look.problemIds(), QStringList{QStringLiteral("off:DP-1")});
        // The one that is on stays as it is; the other goes to its right.
        QCOMPARE(Repairs::screensOn(look, false).join(QLatin1Char(' ')),
                 QStringLiteral("output.2.enable output.2.mode.8 output.2.rotation.none output.2.position.1280,0 output.2.priority.2"));
        const QStringList plain = Repairs::screensOn(look, true);
        QVERIFY(plain.contains(QStringLiteral("output.1.position.0,0")) && plain.contains(QStringLiteral("output.2.position.1280,0")));
        QCOMPARE(Repairs::screensAsTheyAre(look).last(), QStringLiteral("output.2.disable"));

        const Repairs::Look on = Repairs::read(QStringLiteral("screens"), twoScreens(true));
        QCOMPARE(on.problemIds(), QStringList{QStringLiteral("size:DP-1")});
        const QStringList now = Repairs::screensAsTheyAre(on);
        QVERIFY(now.contains(QStringLiteral("output.2.rotation.left")) && now.contains(QStringLiteral("output.2.scale.1.7500")));
        // A laptop's own screen under its closed lid is off on purpose.
        const Repairs::Look shut = Repairs::read(QStringLiteral("screens"), twoScreens(true).replace(QStringLiteral("@@ lid\n"), QStringLiteral("@@ lid\nclosed\n")));
        QVERIFY(!Repairs::screensOn(shut, true).join(QLatin1Char(' ')).contains(QLatin1String("output.1.")));

        // The desktop's word for a mode ends in a command line, so one that
        // is anything more stops the repair before a command is made.
        QVERIFY(Repairs::onlyScreenSettings(plain + now + Repairs::screensAsTheyAre(look)));
        for (const char *mode : {"8;id", "8 output.1.disable", "$(id)", "8\n", "", "`id`", "8'", "8&"}) {
            QString odd = twoScreens(false);
            QVERIFY(odd.contains(QStringLiteral("\"8\"")));
            odd.replace(QStringLiteral("\"8\""), QString::fromUtf8(QJsonDocument(QJsonArray{QString::fromLatin1(mode)}).toJson(QJsonDocument::Compact)).mid(1).chopped(1));
            const QStringList settings = Repairs::screensOn(Repairs::read(QStringLiteral("screens"), odd), true);
            QVERIFY2(settings.filter(QStringLiteral("output.2.")).isEmpty() || !Repairs::onlyScreenSettings(settings), mode);
        }

        // Everything worked out is what the program takes, and nothing else is.
        StandIns standIns;
        QVERIFY(standIns.add("kscreen-doctor"));
        for (const QStringList &settings : {Repairs::screensOn(look, false), plain, Repairs::screensAsTheyAre(look), now})
            QCOMPARE(runIt(Mend, QStringList{QStringLiteral("screens")} + settings).code, 0);
        QVERIFY(standIns.ran().contains(QStringLiteral("kscreen-doctor output.2.enable output.2.mode.8")));
        standIns.forget();
        for (const char *setting : {"", "--help", "output.1.enable;id", "output.1.enable\noutput.2.disable", "output.DP-1.enable", "output.1.iccprofile./etc/passwd",
                                    "output.1.mode.$(id)", "output.1", " output.1.enable"}) {
            QVERIFY2(runIt(Mend, {QStringLiteral("screens"), QStringLiteral("output.1.enable"), QString::fromLatin1(setting)}).code == 2, setting);
        }
        QVERIFY(standIns.ran().isEmpty());
    }

    void nothingButANamedRepairIsTaken()
    {
        StandIns standIns;
        for (const char *tool : {"systemctl", "wpctl", "kscreen-doctor", "kwriteconfig6", "busctl", "balooctl6", "flatpak", "mv", "rm", "nmcli", "rfkill", "modprobe",
                                 "cupsenable", "cancel", "timedatectl", "pacman", "pacman-key", "snapper", "bluetoothctl"})
            QVERIFY(standIns.add(tool));
        const QList<QStringList> person{
            {}, {QStringLiteral("sh")}, {QStringLiteral("look")}, {QStringLiteral("look"), QStringLiteral("everything")}, {QStringLiteral("sound-on")},
            {QStringLiteral("sound-on"), QStringLiteral("../../x")}, {QStringLiteral("sound-on"), QStringLiteral("-x")},
            {QStringLiteral("sound-on"), QStringLiteral("a b")}, {QStringLiteral("sound-restart"), QStringLiteral("x")},
            {QStringLiteral("desktop-caches"), QStringLiteral("/home")}, {QStringLiteral("back"), QStringLiteral("sound-on"), QStringLiteral("../x")},
            {QStringLiteral("back"), QStringLiteral("sound-on"), QStringLiteral("never-was")}, {QStringLiteral("file-index"), QStringLiteral("now")},
            {QStringLiteral("app-clean"), QStringLiteral("m")}, {QStringLiteral("app-clean"), QStringLiteral("m"), QStringLiteral("../x")},
            {QStringLiteral("look"), QStringLiteral("app")}, {QStringLiteral("look"), QStringLiteral("app"), QStringLiteral("-Q")}, {QStringLiteral("look"), QStringLiteral("sound"), QStringLiteral("x")},
            {QStringLiteral("start-off"), QStringLiteral("m")}, {QStringLiteral("start-off"), QStringLiteral("m"), QStringLiteral("../x.service")},
            {QStringLiteral("start-off"), QStringLiteral("m"), QStringLiteral("x.service"), QStringLiteral("y.service")},
            {QStringLiteral("start-off"), QStringLiteral("m"), QStringLiteral("x.timer")}, {QStringLiteral("start-off"), QStringLiteral("m"), QStringLiteral("a'b.service")},
            {QStringLiteral("start-off"), QStringLiteral("m"), QStringLiteral("-x.service")}, {QStringLiteral("start-off"), QStringLiteral("m"), QStringLiteral("nowhere.service")}};
        for (const QStringList &arguments : person)
            QVERIFY2(runIt(Mend, arguments).code == 2, qPrintable(arguments.join(QLatin1Char('|'))));
        const QString name = QStringLiteral("Split Rock"), one = QStringLiteral("1");
        const QList<QStringList> admin{
            {QStringLiteral("wifi-reset"), QStringLiteral("wlan0")}, {QStringLiteral("wifi-driver"), QStringLiteral("mt7921e")},
            {QStringLiteral("bluetooth-reset"), QStringLiteral("hci0")}, {QStringLiteral("printing-restart"), QStringLiteral("Desk")},
            {QStringLiteral("printing-clear"), QStringLiteral("-a")}, {QStringLiteral("clock")}, {QStringLiteral("clock"), QStringLiteral("2026")},
            {QStringLiteral("servers")}, {QStringLiteral("servers"), QStringLiteral("https://x.example")}, {QStringLiteral("servers-look"), QStringLiteral("core")},
            {QStringLiteral("flatpak-mend"), QStringLiteral("--user")}, {QStringLiteral("package-versions")},
            {QStringLiteral("package-versions"), QStringLiteral("../x")}, {QStringLiteral("package-keys")}, {QStringLiteral("package-keys"), QStringLiteral("Anyone"), one},
            {QStringLiteral("package-again"), name, one}, {QStringLiteral("package-again"), name, one, QStringLiteral("--overwrite=*")},
            {QStringLiteral("package-back"), name, one, QStringLiteral("mesa")}, {QStringLiteral("package-back"), name, one, QStringLiteral("mesa"), QStringLiteral("26")},
            {QStringLiteral("package-back"), name, one, QStringLiteral("mesa"), QStringLiteral("../1-1")},
            {QStringLiteral("package-back"), name, one, QStringLiteral("mesa"), QStringLiteral("1-1;id")},
            {QStringLiteral("package-back"), name, one, QStringLiteral("mesa"), QStringLiteral("*-1")},
            {QStringLiteral("package-back"), name, one, QStringLiteral("mesa"), QStringLiteral("1-1"), QStringLiteral("2-1")}};
        for (const QStringList &arguments : admin)
            QVERIFY2(runIt(adminInSource().first(), arguments).code == 2, qPrintable(arguments.join(QLatin1Char('|'))));
        QVERIFY2(standIns.ran().isEmpty(), qPrintable(standIns.ran()));
    }

    void anotherNetworkServiceIsLeftToIt()
    {
        StandIns standIns;
        for (const char *tool : {"rfkill", "nmcli"})
            QVERIFY(standIns.add(tool));
        QTemporaryDir dir;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_SYS"), dir.path());
        // How NetworkManager starts, whether it runs, and the others at work.
        const auto with = [&standIns](const char *starts, const char *runs, const char *others) {
            return standIns.add("systemctl", QStringLiteral("case \"$1 $2\" in\n'is-enabled NetworkManager.service') echo %1 ;;\n"
                                                            "'is-active --quiet') %2 ;;\n'is-active --') %2 && echo active || echo inactive ;;\n"
                                                            "list-units*) echo '%3' ;;\nesac")
                                                 .arg(QLatin1String(starts), QLatin1String(runs), QLatin1String(others)));
        };
        const auto service = [&] {
            const QString output = runIt(Mend, {QStringLiteral("look"), QStringLiteral("network")}, env).output;
            return output.section(QStringLiteral("@@ service\n"), 1).section(QLatin1Char('\n'), 0, 0);
        };
        const char *networkd = "systemd-networkd.service loaded active running Network Configuration";
        QVERIFY(with("disabled", "false", networkd));
        QCOMPARE(service(), QStringLiteral("another"));
        standIns.forget();
        const Ran refused = runIt(adminInSource().first(), {QStringLiteral("wifi-reset")}, env);
        QCOMPARE(refused.code, 2);
        QVERIFY2(refused.output.contains(QStringLiteral("another service runs the network")), qPrintable(refused.output));
        QVERIFY(!standIns.ran().contains(QStringLiteral("restart")) && !standIns.ran().contains(QStringLiteral("rfkill")));
        // Nothing else runs it, or it is meant to start: it has only stopped.
        QVERIFY(with("disabled", "false", ""));
        QCOMPARE(service(), QStringLiteral("inactive"));
        QVERIFY(with("enabled", "false", networkd));
        QCOMPARE(service(), QStringLiteral("inactive"));
        QVERIFY(with("disabled", "true", networkd));
        QCOMPARE(service(), QStringLiteral("active"));
        QCOMPARE(runIt(adminInSource().first(), {QStringLiteral("wifi-reset")}, env).code, 0);
    }

    void aDriverIsOnlyUnloadedWhenItCanComeBack()
    {
        StandIns standIns;
        for (const char *tool : {"modprobe", "modinfo", "rfkill", "sleep", "systemctl", "bluetoothctl", "journalctl"})
            QVERIFY(standIns.add(tool));
        QTemporaryDir dir;
        const QString sys = dir.filePath(QStringLiteral("sys"));
        const QString device = sys + QStringLiteral("/bus/pci/devices/0000:01:00.0");
        QVERIFY(write(device + QStringLiteral("/class"), QStringLiteral("0x028000\n")));
        QVERIFY(QDir().mkpath(sys + QStringLiteral("/module/mt7921e")) && QDir().mkpath(sys + QStringLiteral("/drivers/mt")));
        QVERIFY(QFile::link(sys + QStringLiteral("/module/mt7921e"), sys + QStringLiteral("/drivers/mt/module")));
        QVERIFY(QFile::link(sys + QStringLiteral("/drivers/mt"), device + QStringLiteral("/driver")));
        QVERIFY(QDir().mkpath(sys + QStringLiteral("/class/net/wlan0/phy80211")));
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_SYS"), sys);
        env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_MODULES"), dir.filePath(QStringLiteral("modules")));
        const QString admin = adminInSource().first();
        // An update took the running kernel's drivers away.
        const Ran gone = runIt(admin, {QStringLiteral("wifi-driver")}, env);
        QCOMPARE(gone.code, 2);
        QVERIFY(gone.output.contains(QStringLiteral("restart first")));
        QVERIFY(!standIns.ran().contains(QStringLiteral("modprobe")));
        // They are here: out, and in again.
        QProcess uname;
        uname.start(QStringLiteral("uname"), {QStringLiteral("-r")});
        QVERIFY(uname.waitForFinished());
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("modules/")) + QString::fromUtf8(uname.readAll()).trimmed()));
        QCOMPARE(runIt(admin, {QStringLiteral("wifi-driver")}, env).code, 0);
        QVERIFY(standIns.ran().contains(QStringLiteral("modprobe -r -- mt7921e\nmodprobe -- mt7921e\n")));
        // One that won't go is still told to load.
        QVERIFY(standIns.add("modprobe", QStringLiteral("[ \"$1\" != -r ]")));
        standIns.forget();
        QCOMPARE(runIt(admin, {QStringLiteral("wifi-driver")}, env).code, 1);
        QVERIFY(standIns.ran().contains(QStringLiteral("modprobe -- mt7921e\n")));
        // What is built on it goes out first and comes in last, whatever
        // refuses to go.
        QVERIFY(QDir().mkpath(sys + QStringLiteral("/module/mt7921e/holders/mt_top/")) && QDir().mkpath(sys + QStringLiteral("/module/mt_top/holders/mt_roof")));
        QVERIFY(QDir().mkpath(sys + QStringLiteral("/module/mt7921e/holders/not a name")));
        QVERIFY(standIns.add("modprobe"));
        standIns.forget();
        QCOMPARE(runIt(admin, {QStringLiteral("wifi-driver")}, env).code, 0);
        QVERIFY2(standIns.ran().contains(QStringLiteral("modprobe -r -- mt_roof\nmodprobe -r -- mt_top\nmodprobe -r -- mt7921e\n"
                                                        "modprobe -- mt7921e\nmodprobe -- mt_top\nmodprobe -- mt_roof\n")), qPrintable(standIns.ran()));
        QVERIFY(standIns.add("modprobe", QStringLiteral("[ \"$1 $3\" != '-r mt_top' ]")));
        standIns.forget();
        QCOMPARE(runIt(admin, {QStringLiteral("wifi-driver")}, env).code, 1);
        QVERIFY(standIns.ran().contains(QStringLiteral("modprobe -r -- mt_top\nmodprobe -- mt_top\nmodprobe -- mt_roof\n")));
        QVERIFY(!standIns.ran().contains(QStringLiteral("modprobe -r -- mt7921e")));
        // One of them can't be loaded again: none is unloaded.
        QVERIFY(standIns.add("modinfo", QStringLiteral("[ \"$4\" != mt_roof ]")));
        standIns.forget();
        QCOMPARE(runIt(admin, {QStringLiteral("wifi-driver")}, env).code, 2);
        QVERIFY(!standIns.ran().contains(QStringLiteral("modprobe")));
        QVERIFY(standIns.add("modinfo"));
        // The computer's own switch: nothing is touched.
        QVERIFY(write(sys + QStringLiteral("/class/rfkill/rfkill0/type"), QStringLiteral("wlan\n")));
        QVERIFY(write(sys + QStringLiteral("/class/rfkill/rfkill0/hard"), QStringLiteral("1\n")));
        standIns.forget();
        QCOMPARE(runIt(admin, {QStringLiteral("wifi-driver")}, env).code, 2);
        QVERIFY(standIns.ran().isEmpty());

        // Bluetooth: one that answers keeps its driver, one that is missing
        // has it loaded again.
        QVERIFY(standIns.add("modprobe", QStringLiteral("[ \"$1\" = -r ] || mkdir -p '%1/class/bluetooth/hci0'").arg(sys)));
        QVERIFY(QDir().mkpath(sys + QStringLiteral("/module/btusb")));
        QCOMPARE(runIt(admin, {QStringLiteral("bluetooth-reset")}, env).code, 0);
        QVERIFY(standIns.ran().contains(QStringLiteral("modprobe -r -- btusb\nmodprobe -- btusb\n")));
        standIns.forget();
        QCOMPARE(runIt(admin, {QStringLiteral("bluetooth-reset")}, env).code, 0);
        QVERIFY(!standIns.ran().contains(QStringLiteral("modprobe")));
        QVERIFY(standIns.ran().contains(QStringLiteral("bluetoothctl power on")));
    }

    void onePartGoesBackOnlySignedAndAlone()
    {
        StandIns standIns;
        QTemporaryDir dir;
        const QString db = dir.filePath(QStringLiteral("db"));
        const QString cache = dir.filePath(QStringLiteral("pkg"));
        const auto installed = [&](const QString &name, const QString &base) {
            return write(QStringLiteral("%1/local/%2-2-1/desc").arg(db, name), QStringLiteral("%NAME%\n%1\n\n%VERSION%\n2-1\n\n%BASE%\n%2\n").arg(name, base));
        };
        QVERIFY(installed(QStringLiteral("foo"), QStringLiteral("foo")) && installed(QStringLiteral("foo-libs"), QStringLiteral("foo"))
                && installed(QStringLiteral("bar"), QStringLiteral("bar")));
        const auto kept = [&](const QString &file, bool sig = true) {
            return write(cache + QLatin1Char('/') + file, QStringLiteral("x")) && (!sig || write(cache + QLatin1Char('/') + file + QStringLiteral(".sig"), QStringLiteral("s")));
        };
        QVERIFY(kept(QStringLiteral("foo-1-1-x86_64.pkg.tar.zst")) && kept(QStringLiteral("foo-0.9-1-any.pkg.tar.zst"), false)
                && kept(QStringLiteral("foo-bar-1-1-x86_64.pkg.tar.zst")) && kept(QStringLiteral("foo-2-1-x86_64.pkg.tar.zst")));
        QVERIFY(standIns.add("pacman-conf", QStringLiteral("echo '%1/'").arg(db)));
        QVERIFY(standIns.add("vercmp", QStringLiteral("[ \"$1\" = \"$2\" ] && echo 0 && exit; [ \"$(printf '%s\\n' \"$1\" \"$2\" | sort -V | head -n 1)\" = \"$1\" ] && echo -1 || echo 1")));
        QVERIFY(standIns.add("pacman-key", QStringLiteral("[ ! -e '%1' ]").arg(standIns.file(QStringLiteral("forged")))));
        QVERIFY(standIns.add("bsdtar", QStringLiteral("case $1 in -tf) cat '%1' ;; -tvf) cat '%2' ;; -xOf) cat '%3' ;; esac 2>/dev/null; exit 0")
                                           .arg(standIns.file(QStringLiteral("older")), standIns.file(QStringLiteral("modes")), standIns.file(QStringLiteral("script")))));
        QVERIFY(standIns.add("getcap", QStringLiteral("[ ! -e '%1' ] || echo 'x cap_net_raw=ep'").arg(standIns.file(QStringLiteral("able")))));
        QVERIFY(standIns.add("pacman", QStringLiteral("case $* in\n'-Q -- foo') echo 'foo 2-1' ;;\n-Qi*) echo 'Groups : None' ;;\n-Qlq*) cat '%2' 2>/dev/null ;;\n"
                                                      "*--print*) echo foo; [ -e '%1' ] && echo other || echo foo-libs ;;\nesac\nexit 0")
                                          .arg(standIns.file(QStringLiteral("more")), standIns.file(QStringLiteral("holds")))));
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_PKGCACHE"), cache);
        env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_LOGS"), dir.path());
        const QString admin = adminInSource().first();
        // Only a signed, older copy of this very package is listed.
        const Ran list = runIt(admin, {QStringLiteral("package-versions"), QStringLiteral("foo")}, env);
        QVERIFY2(list.output.contains(QStringLiteral("@@ earlier\n1-1\n@@ end")), qPrintable(list.output));
        const QStringList back{QStringLiteral("package-back"), QStringLiteral("Split Rock"), QStringLiteral("0"), QStringLiteral("foo"), QStringLiteral("1-1")};
        const auto refused = [&](const QString &why) {
            standIns.forget();
            const Ran ran = runIt(admin, back, env);
            const bool changed = standIns.ran().contains(QStringLiteral("pacman -U --noconfirm"));
            return ran.code == 2 && ran.output.contains(why) && !changed;
        };
        // What was made with it has no copy.
        QVERIFY(refused(QStringLiteral("no copy of foo-libs 1-1")));
        QVERIFY(kept(QStringLiteral("foo-libs-1-1-x86_64.pkg.tar.zst")));
        QVERIFY(write(standIns.file(QStringLiteral("forged")), {}));
        QVERIFY(refused(QStringLiteral("isn't signed by anyone")));
        QVERIFY(QFile::remove(standIns.file(QStringLiteral("forged"))));
        QVERIFY(write(standIns.file(QStringLiteral("more")), {}));
        QVERIFY(refused(QStringLiteral("other parts would change")));
        QVERIFY(QFile::remove(standIns.file(QStringLiteral("more"))));
        // What the part holds decides, here or in the older copy, whatever it
        // is called; and so does the system being built on it.
        const QString together = QStringLiteral("only goes back with the rest");
        const auto with = [&](const char *file, const QString &text) {
            const bool stopped = write(standIns.file(QString::fromLatin1(file)), text) && refused(together);
            return QFile::remove(standIns.file(QString::fromLatin1(file))) && stopped;
        };
        for (const char *path : {"usr/lib/systemd/system/foo.service", "etc/systemd/system/foo.service", "usr/share/dbus-1/system-services/a.service",
                                 "usr/share/dbus-1/system.d/a.conf", "usr/share/polkit-1/actions/a.policy", "etc/polkit-1/rules.d/a.rules",
                                 "usr/lib/security/pam_a.so", "etc/pam.d/a", "boot/a.img", "usr/lib/modules/1/a.ko", "usr/lib/udev/rules.d/a.rules",
                                 "usr/lib/initcpio/install/a", "usr/share/libalpm/hooks/a.hook", "etc/sudoers.d/a", "etc/ld.so.conf.d/a.conf",
                                 "usr/lib/tmpfiles.d/a.conf", "etc/cron.d/a", "usr/bin/mount.a",
                                 "usr/lib/NetworkManager/dispatcher.d/a", "etc/NetworkManager/dispatcher.d/a", "usr/lib/cups/backend/a", "etc/profile.d/a.sh"}) {
            QVERIFY2(with("holds", QStringLiteral("/usr/bin/foo\n/%1\n").arg(QLatin1String(path))), path);
            QVERIFY2(with("older", QStringLiteral("usr/bin/foo\n%1\n").arg(QLatin1String(path))), path);
        }
        const QString own = dir.filePath(QStringLiteral("own"));
        QVERIFY(write(own, QStringLiteral("x")));
        QVERIFY(QFile::setPermissions(own, QFile::ReadOwner | QFile::ExeOwner));
        QCOMPARE(::chmod(QFile::encodeName(own).constData(), 04755), 0);
        QVERIFY(with("holds", own + QLatin1Char('\n')));
        QCOMPARE(::chmod(QFile::encodeName(own).constData(), 0755), 0);
        QVERIFY(with("modes", QStringLiteral("-rwsr-xr-x  0 root root 1 Jan 1 00:00 usr/bin/foo\n")));
        QVERIFY(with("modes", QStringLiteral("-rwxr-sr-x  0 root root 1 Jan 1 00:00 usr/bin/foo\n")));
        QVERIFY(with("script", QStringLiteral("post_install() {\n  setcap cap_net_raw+ep usr/bin/foo\n}\n")));
        QVERIFY(write(standIns.file(QStringLiteral("holds")), own + QLatin1Char('\n')));
        QVERIFY(with("able", {}));
        // base needs what foo-libs gives, through another.
        const auto entry = [&](const QString &name, const QString &rest) {
            return write(QStringLiteral("%1/local/%2-2-1/desc").arg(db, name), QStringLiteral("%NAME%\n%1\n\n%VERSION%\n2-1\n\n%BASE%\n%2\n").arg(name, rest));
        };
        QVERIFY(entry(QStringLiteral("base"), QStringLiteral("base\n\n%DEPENDS%\nbar>=1")));
        QVERIFY(entry(QStringLiteral("bar"), QStringLiteral("bar\n\n%DEPENDS%\nlibfoo.so=1-64")));
        QVERIFY(entry(QStringLiteral("foo-libs"), QStringLiteral("foo\n\n%PROVIDES%\nlibfoo.so=1-64")));
        QVERIFY(refused(QStringLiteral("foo-libs only goes back with the rest")));
        QVERIFY(installed(QStringLiteral("foo-libs"), QStringLiteral("foo")));
        // A person's own service, and an ordinary program, are neither.
        QVERIFY(write(standIns.file(QStringLiteral("holds")), QStringLiteral("/usr/lib/systemd/user/foo.service\n/usr/share/dbus-1/services/a.service\n") + own + QLatin1Char('\n')));
        QVERIFY(write(standIns.file(QStringLiteral("older")), QStringLiteral("usr/lib/systemd/user/foo.service\nusr/bin/foo\n")));
        QVERIFY(write(standIns.file(QStringLiteral("modes")), QStringLiteral("-rwxr-xr-x  0 root root 1 Jan 1 00:00 usr/bin/foo\n")));
        standIns.forget();
        const Ran ran = runIt(admin, back, env);
        QVERIFY2(ran.code == 0, qPrintable(ran.output));
        QVERIFY(standIns.ran().contains(QStringLiteral("pacman -U --noconfirm --noprogressbar --color never -- %1/foo-1-1-x86_64.pkg.tar.zst "
                                                       "%1/foo-libs-1-1-x86_64.pkg.tar.zst\n").arg(cache)));
        // A link planted in place of a copy is never followed.
        QVERIFY(QFile::remove(cache + QStringLiteral("/foo-1-1-x86_64.pkg.tar.zst")));
        QVERIFY(QFile::link(dir.filePath(QStringLiteral("x")), cache + QStringLiteral("/foo-1-1-x86_64.pkg.tar.zst")));
        QVERIFY(refused(QStringLiteral("no copy of foo 1-1")));
    }

    void verdictsAreHonest()
    {
        const auto look = [](const QStringList &problems, bool whole = true) {
            Repairs::Look l;
            l.whole = whole;
            for (const QString &p : problems)
                l.problems.append(Repairs::Problem{p, p, {}});
            return l;
        };
        const QStringList none, a{QStringLiteral("a")}, ab{QStringLiteral("a"), QStringLiteral("b")};
        QCOMPARE(Repairs::verdict(look(a), look(none)), Verdict::Helped);
        QCOMPARE(Repairs::verdict(look(ab), look(a)), Verdict::Partly);
        QCOMPARE(Repairs::verdict(look(a), look(a)), Verdict::DidntHelp);
        QCOMPARE(Repairs::verdict(look(none), look(a)), Verdict::DidntHelp);
        QCOMPARE(Repairs::verdict(look(none), look(none)), Verdict::CantTell);
        QCOMPARE(Repairs::verdict(look(a), look(none, false)), Verdict::CantTell);
    }

    void aRepairLooksMendsAndLooksAgain()
    {
        // The printing look, whose repair is the administrator's, and so runs
        // outside the change runner's guard.
        QTemporaryDir dir;
        const QString fixed = dir.filePath(QStringLiteral("fixed"));
        const QString mend = QStringLiteral("printf '@@ service\\nactive\\n@@ printers\\nDesk\\n@@ stopped\\n'; [ -e '%1' ] || echo Desk; echo '@@ end'").arg(fixed);
        const auto make = [&](const QString &adminScript, const QString &id) {
            Repairs repairs;
            repairs.setElevate({});
            repairs.setSettle(50);
            repairs.setMend(adminStandIn(mend));
            repairs.setAdmin(adminStandIn(adminScript));
            std::optional<Repairs::Outcome> outcome;
            QString why;
            if (!repairs.make(id, {}, [&outcome](const Repairs::Outcome &o) { outcome = o; }, &why))
                return Repairs::Outcome{};
            // One at a time.
            if (repairs.make(id, {}, [](const Repairs::Outcome &) {}, &why) || !repairs.busy())
                qFatal("two at once");
            if (!QTest::qWaitFor([&outcome] { return outcome.has_value(); }, 10000))
                return Repairs::Outcome{};
            return *outcome;
        };
        Repairs::Outcome o = make(QStringLiteral("exit 0"), QStringLiteral("printing-restart"));
        QCOMPARE(o.verdict, Verdict::DidntHelp);
        QVERIFY(o.said.contains(QStringLiteral("didn't help")));
        o = make(QStringLiteral("exit 126"), QStringLiteral("printing-restart"));
        QCOMPARE(o.verdict, Verdict::NotMade);
        // Nothing waits, so there is nothing to throw away: it isn't offered,
        // and asking for it by name changes nothing.
        o = make(QStringLiteral("touch '%1'").arg(fixed), QStringLiteral("printing-clear"));
        QCOMPARE(o.verdict, Verdict::NotMade);
        QVERIFY(!QFile::exists(fixed));
        o = make(QStringLiteral("[ \"$1\" = printing-restart ] && [ $# -eq 1 ] && touch '%1'").arg(fixed), QStringLiteral("printing-restart"));
        QCOMPARE(o.verdict, Verdict::Helped);
        o = make(QStringLiteral("exit 0"), QStringLiteral("printing-restart"));
        QCOMPARE(o.verdict, Verdict::CantTell);
    }

    void whatWasSetAsideComesBack()
    {
        StandIns standIns;
        QVERIFY(standIns.add("systemctl"));
        QVERIFY(standIns.add("wpctl", QStringLiteral("[ \"$1\" = get-volume ] && echo 'Volume: 0.10 [MUTED]'; exit 0")));
        const QString state = qEnvironmentVariable("XDG_STATE_HOME");
        const QString file = state + QStringLiteral("/wireplumber/default-routes");
        QVERIFY(write(file, QStringLiteral("mine")));
        const QString mark = QStringLiteral("test-%1").arg(QCoreApplication::applicationPid());
        QCOMPARE(runIt(Mend, {QStringLiteral("sound-fresh"), mark}).code, 0);
        QVERIFY(!QFile::exists(file));
        // The same run is never made twice, which would lose what it kept.
        QCOMPARE(runIt(Mend, {QStringLiteral("sound-fresh"), mark}).code, 2);
        QVERIFY(write(file, QStringLiteral("newer")));
        QCOMPARE(runIt(Mend, {QStringLiteral("back"), QStringLiteral("sound-fresh"), mark}).code, 0);
        QCOMPARE(readAll(file), QStringLiteral("mine"));
        QCOMPARE(readAll(state + QStringLiteral("/split-rock/mend/%1/after/default-routes").arg(mark)), QStringLiteral("newer"));

        const QString volume = mark + QStringLiteral("-v");
        standIns.forget();
        QCOMPARE(runIt(Mend, {QStringLiteral("sound-on"), volume}).code, 0);
        QVERIFY(standIns.ran().contains(QStringLiteral("set-volume @DEFAULT_AUDIO_SINK@ 0.40")));
        QCOMPARE(runIt(Mend, {QStringLiteral("back"), QStringLiteral("sound-on"), volume}).code, 0);
        QVERIFY(standIns.ran().endsWith(QStringLiteral("wpctl set-volume @DEFAULT_AUDIO_SINK@ 0.10\nwpctl set-mute @DEFAULT_AUDIO_SINK@ 1\n")));
    }

    // Those that are silent or behind go last, none is added or lost, and the
    // order comes back; not over a list changed since.
    void serversThatDontAnswerGoLast()
    {
        QTemporaryDir dir;
        const QString etc = dir.filePath(QStringLiteral("etc"));
        const QString list = etc + QStringLiteral("/pacman.d/mirrorlist");
        QVERIFY(write(etc + QStringLiteral("/pacman.conf"), QStringLiteral(
            "[options]\nInclude = /etc/pacman.d/other\n[core]\nInclude = /etc/pacman.d/mirrorlist\n[extra]\nInclude = /etc/pacman.d/mirrorlist\n"
            "[mine]\nInclude = /etc/pacman.d/alone\n[odd]\nInclude = /etc/pacman.d/../shadow\n[x]\nServer = https://inline.example/x\n")));
        const QString was = QStringLiteral("# mine\nServer = https://silent.example/$repo/os/$arch\n#Server = https://off.example/$repo\n"
                                           "Server = https://old.example/$repo/os/$arch\nServer = https://good.example/$repo/os/$arch\n"
                                           "Server = https://page.example/$repo/os/$arch\n");
        QVERIFY(write(list, was));
        QVERIFY(write(etc + QStringLiteral("/pacman.d/alone"), QStringLiteral("Server = https://silent.example/a\n")));
        StandIns standIns;
        QVERIFY(standIns.add("curl", QStringLiteral(
            "for url in \"$@\"; do :; done\n"
            "case $url in\n"
            "*good.example/core/os/*/core.db) printf '200|application/octet-stream|Mon, 28 Dec 2026 13:10:32 GMT' ;;\n"
            "*old.example/*) printf '200|application/octet-stream|Mon, 21 Dec 2026 13:10:32 GMT' ;;\n"
            "*page.example/*) printf '200|text/html|' ;;\n"
            "*) printf '000||'; exit 6 ;;\n"
            "esac")));
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("SPLIT_ROCK_ADMIN_ETC"), etc);
        environment.insert(QStringLiteral("SPLIT_ROCK_ADMIN_STATE"), dir.filePath(QStringLiteral("state")));
        environment.insert(QStringLiteral("SPLIT_ROCK_ADMIN_DBLOCK"), dir.filePath(QStringLiteral("lock")));
        const auto admin = [&](const QStringList &arguments) { return runIt(adminInSource().first(), arguments, environment); };
        const auto look = [&] {
            return Repairs::read(QStringLiteral("updates"), QStringLiteral("@@ clock\nNTP=yes\n@@ end\n") + admin({QStringLiteral("servers-look")}).output);
        };
        QCOMPARE(admin({QStringLiteral("servers-look")}).output,
                 QStringLiteral("@@ servers\nmirrorlist\tsilent.example\t1\tsilent\t0\nmirrorlist\told.example\t2\told\t7\n"
                                "mirrorlist\tgood.example\t3\tgood\t0\nmirrorlist\tpage.example\t4\tsilent\t0\nalone\tsilent.example\t1\tsilent\t0\n@@ end\n"));
        QCOMPARE(look().problemIds(), QStringList{QStringLiteral("server-silent:silent.example")});
        QVERIFY(look().offered(QStringLiteral("servers-first"), {}));

        QVERIFY(write(dir.filePath(QStringLiteral("lock")), {}));
        QCOMPARE(admin({QStringLiteral("servers"), QStringLiteral("on")}).code, 2);
        QFile::remove(dir.filePath(QStringLiteral("lock")));
        QCOMPARE(admin({QStringLiteral("servers"), QStringLiteral("off")}).code, 2);
        const Ran on = admin({QStringLiteral("servers"), QStringLiteral("on")});
        QVERIFY2(on.code == 0, qPrintable(on.output));
        const QStringList now = readAll(list).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        QVERIFY(now.at(2).contains(QStringLiteral("good.example")));
        QVERIFY(now.at(now.size() - 2).contains(QStringLiteral("silent.example")) && now.last().contains(QStringLiteral("old.example")));
        QCOMPARE(now.size(), was.split(QLatin1Char('\n'), Qt::SkipEmptyParts).size() + 1);
        QVERIFY(look().problems.isEmpty());
        QVERIFY(!look().offered(QStringLiteral("servers-first"), {}));
        // Nothing is better than the first now.
        QCOMPARE(admin({QStringLiteral("servers"), QStringLiteral("on")}).code, 2);
        const QString sorted = readAll(list);
        QVERIFY(write(list, sorted + QStringLiteral("# by hand\n")));
        QCOMPARE(admin({QStringLiteral("servers"), QStringLiteral("off")}).code, 2);
        QVERIFY(write(list, sorted));
        QCOMPARE(admin({QStringLiteral("servers"), QStringLiteral("off")}).code, 0);
        QCOMPARE(readAll(list), was);

        // Made twice, it goes back to the first order; and a date that hasn't
        // come puts nobody first, nor is a password before a server's name shown.
        QCOMPARE(admin({QStringLiteral("servers"), QStringLiteral("on")}).code, 0);
        QVERIFY(standIns.add("curl", QStringLiteral(
            "for url in \"$@\"; do :; done\n"
            "case $url in *old.example/*) printf '200|application/octet-stream|Mon, 28 Dec 2026 13:10:32 GMT' ;; *) printf '000||'; exit 6 ;; esac")));
        QCOMPARE(admin({QStringLiteral("servers"), QStringLiteral("on")}).code, 0);
        QVERIFY(look().problems.isEmpty());
        QCOMPARE(admin({QStringLiteral("servers"), QStringLiteral("off")}).code, 0);
        QCOMPARE(readAll(list), was);
        QVERIFY(write(list, QStringLiteral("Server = https://me:se@cret@today.example/$repo\nServer = https://liar.example/$repo\n")));
        QVERIFY(standIns.add("curl", QStringLiteral(
            "for url in \"$@\"; do :; done\n"
            "case $url in *today.example/*) printf '200|application/octet-stream|%s' \"$(date -uR)\" ;;\n"
            "*liar.example/*) printf '200|application/octet-stream|Fri, 01 Jan 2038 00:00:00 GMT' ;; *) printf '000||'; exit 6 ;; esac")));
        QVERIFY(admin({QStringLiteral("servers-look")}).output.startsWith(
            QStringLiteral("@@ servers\nmirrorlist\ttoday.example\t1\tgood\t0\nmirrorlist\tliar.example\t2\tgood\t0\n")));
        QCOMPARE(admin({QStringLiteral("servers"), QStringLiteral("on")}).code, 2);

        // With no answer at all, the internet is the likelier fault.
        QVERIFY(standIns.add("curl", QStringLiteral("printf '000||'; exit 6")));
        QCOMPARE(look().problemIds(), QStringList{QStringLiteral("servers-none")});
        QVERIFY(!look().offered(QStringLiteral("servers-first"), {}));
    }

    // Only what goes by the app's own names is set aside, never while it is
    // open, and it comes back over what the app made since.
    void oneAppOpensAsIfNew()
    {
        QTemporaryDir dir;
        // An app this computer has no launcher for, so the stand-in names a
        // launcher in the one folder the program reads them from.
        QDir launchers(QStringLiteral("/usr/share/applications"));
        QString launcher;
        for (const QString &name : launchers.entryList({QStringLiteral("*.desktop")}, QDir::Files)) {
            const QString text = readAll(launchers.filePath(name));
            if (!text.contains(QStringLiteral("NoDisplay=true"), Qt::CaseInsensitive) && text.contains(QStringLiteral("\nExec=")))
                launcher = name;
        }
        if (launcher.isEmpty())
            QSKIP("no launcher here");
        const QString config = dir.filePath(QStringLiteral("config/")), state = dir.filePath(QStringLiteral("state/")), proc = dir.filePath(QStringLiteral("proc/"));
        for (const char *name : {"Drawing/one", "drawingrc", "drawing-other", "kdeglobals", "plasmarc"})
            QVERIFY(write(config + QLatin1String(name), QStringLiteral("old")));
        QVERIFY(QFile::link(config + QStringLiteral("kdeglobals"), config + QStringLiteral("DRAWING")));
        QVERIFY(write(state + QStringLiteral("drawingstaterc"), QStringLiteral("old")));
        QDir().mkpath(proc);
        StandIns standIns;
        QVERIFY(standIns.add("pacman", QStringLiteral("printf '%s\\n' '/usr/share/applications/%1' /usr/bin/drawing /usr/share/drawing.jar").arg(launcher)));
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("XDG_CONFIG_HOME"), config.chopped(1));
        environment.insert(QStringLiteral("XDG_STATE_HOME"), state.chopped(1));
        environment.insert(QStringLiteral("SPLIT_ROCK_MEND_PROC"), proc.chopped(1));
        const auto mend = [&](const QStringList &arguments) { return runIt(Mend, arguments, environment); };
        const auto part = [&] {
            return Repairs::readPart(QStringLiteral("drawing"), QStringLiteral("@@ now\n1-1\n@@ whole\n@@ earlier\n@@ end\n") + mend({QStringLiteral("look"), QStringLiteral("app"), QStringLiteral("drawing")}).output);
        };
        QVERIFY(part().offered(QStringLiteral("app-clean"), {QStringLiteral("drawing")}));

        // Open, by its own program or as another program's second word.
        QVERIFY(QDir().mkpath(proc + QStringLiteral("7")));
        QVERIFY(write(proc + QStringLiteral("7/cmdline"), QStringLiteral("/usr/bin/python") + QChar(0) + QStringLiteral("/usr/bin/drawing")));
        QCOMPARE(part().facts.last(), QStringLiteral("No earlier version of it is kept on this computer."));
        QVERIFY(part().facts.join(QLatin1Char(' ')).contains(QStringLiteral("It is open now")));
        const Ran open = mend({QStringLiteral("app-clean"), QStringLiteral("a1"), QStringLiteral("drawing")});
        QCOMPARE(open.code, 2);
        QVERIFY(QFile::exists(config + QStringLiteral("drawingrc")));
        // Started by its name alone, with nothing but its words to read.
        QVERIFY(part().open);
        QVERIFY(write(proc + QStringLiteral("7/cmdline"), QStringLiteral("drawing") + QChar(0) + QStringLiteral("a.png")));
        QVERIFY(part().open);
        QVERIFY(write(proc + QStringLiteral("7/cmdline"), QStringLiteral("/usr/bin/cat") + QChar(0) + QStringLiteral("a/drawing")));
        QVERIFY(!part().open);
        QVERIFY(write(proc + QStringLiteral("7/cmdline"), QStringLiteral("java") + QChar(0) + QStringLiteral("-Xmx1g") + QChar(0) + QStringLiteral("-jar") + QChar(0) + QStringLiteral("/usr/share/drawing.jar")));
        QVERIFY(part().open);
        QDir(proc + QStringLiteral("7")).removeRecursively();

        const Ran clean = mend({QStringLiteral("app-clean"), QStringLiteral("a1"), QStringLiteral("drawing")});
        QVERIFY2(clean.code == 0, qPrintable(clean.output));
        QCOMPARE(QDir(config).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System, QDir::Name),
                 (QStringList{QStringLiteral("DRAWING"), QStringLiteral("drawing-other"), QStringLiteral("kdeglobals"), QStringLiteral("plasmarc")}));
        QVERIFY(!QFile::exists(state + QStringLiteral("drawingstaterc")));
        QVERIFY(!part().offered(QStringLiteral("app-clean"), {QStringLiteral("drawing")}));

        QVERIFY(write(config + QStringLiteral("Drawing/two"), QStringLiteral("new")));
        QVERIFY(write(config + QStringLiteral("drawingrc"), QStringLiteral("new")));
        const Ran back = mend({QStringLiteral("back"), QStringLiteral("app-clean"), QStringLiteral("a1")});
        QVERIFY2(back.code == 0, qPrintable(back.output));
        QCOMPARE(readAll(config + QStringLiteral("drawingrc")), QStringLiteral("old"));
        QCOMPARE(readAll(config + QStringLiteral("Drawing/one")), QStringLiteral("old"));
        QVERIFY(!QFile::exists(config + QStringLiteral("Drawing/two")));
        QCOMPARE(readAll(state + QStringLiteral("drawingstaterc")), QStringLiteral("old"));
        QCOMPARE(readAll(state + QStringLiteral("split-rock/mend/a1/after/config/Drawing/two")), QStringLiteral("new"));
    }

    // Only an entry of the person's own, that is on, and whose program is gone.
    void whatStartsAGoneProgramIsTurnedOffAndOnAgain()
    {
        if (QFile::exists(QStringLiteral("/var/lib/pacman/db.lck")))
            QSKIP("an update is running here");
        QTemporaryDir config;
        const QString units = config.filePath(QStringLiteral("systemd/user/"));
        const QString wants = units + QStringLiteral("default.target.wants/");
        const QString starts = config.filePath(QStringLiteral("autostart/"));
        const QStringList services{QStringLiteral("gone"), QStringLiteral("here"), QStringLiteral("off"), QStringLiteral("drive"), QStringLiteral("changed"), QStringLiteral("a\\x2db")};
        for (const QString &name : services) {
            QVERIFY(write(units + name + QStringLiteral(".service"), QStringLiteral("[Service]\n")));
            QDir().mkpath(wants);
            if (name != QLatin1String("off"))
                QVERIFY(QFile::link(units + name + QStringLiteral(".service"), wants + name + QStringLiteral(".service")));
        }
        // A package's own, turned on by the person.
        QVERIFY(QFile::link(QStringLiteral("/usr/lib/systemd/user/theirs.service"), wants + QStringLiteral("theirs.service")));
        StandIns standIns;
        const auto entry = [&](const char *name, const QString &lines) {
            return write(starts + QLatin1String(name) + QStringLiteral(".desktop"), QStringLiteral("[Desktop Entry]\nType=Application\n") + lines + QStringLiteral("\n[Desktop Action x]\nExec=/usr/bin/sh\n"));
        };
        QVERIFY(entry("Old App", QStringLiteral("Name=Old App\nExec=\"/opt/old app/run\" --quiet")));
        QVERIFY(entry("bare", QStringLiteral("Name=Bare\nExec=no-such-program-here %U")));
        QVERIFY(entry("shell", QStringLiteral("Name=Shell\nExec=sh -c /usr/bin/none")));
        QVERIFY(entry("hidden", QStringLiteral("Name=Hidden\nExec=/usr/bin/none\nHidden=true")));
        QVERIFY(entry("gnome", QStringLiteral("Name=Gnome\nExec=/usr/bin/none\nOnlyShowIn=GNOME;")));
        QVERIFY(entry("notkde", QStringLiteral("Name=Other\nExec=/usr/bin/none\nNotShowIn=KDE;")));
        // Named without its folder, and only in this session's own path.
        QVERIFY(standIns.add("only-in-the-path"));
        QVERIFY(entry("path", QStringLiteral("Name=Path\nExec=only-in-the-path")));
        QVERIFY(write(config.filePath(QStringLiteral("home/bin/own-bin")), QStringLiteral("x")));
        QVERIFY(entry("own", QStringLiteral("Name=Own\nExec=own-bin")));
        QVERIFY(entry("home", QStringLiteral("Name=Home\nExec=/nowhere/run")));

        QVERIFY(standIns.add("systemctl", QStringLiteral(
            "case \"$*\" in\n"
            "*is-active*) echo failed ;;\n"
            "*show*)\n"
            "    for name in \"$@\"; do :; done\n"
            "    program=/usr/bin/none; file=%1$name\n"
            "    case $name in here*) program=/bin/sh ;; drive*) program=/run/media/none ;; changed*) file=/etc/systemd/user/$name ;; esac\n"
            "    printf 'ExecStart={ path=%s ; argv[]=%s --daemon ; ignore_errors=no }\\nDescription=The %s one\\nFragmentPath=%s\\n' \"$program\" \"$program\" \"$name\" \"$file\" ;;\n"
            "esac").arg(units)));
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("XDG_CONFIG_HOME"), config.path());
        environment.insert(QStringLiteral("HOME"), config.filePath(QStringLiteral("home")));
        const auto look = [&] { return Repairs::read(QStringLiteral("starts"), runIt(Mend, {QStringLiteral("look"), QStringLiteral("starts")}, environment).output); };
        const auto ids = [&] { QStringList all = look().problemIds(); all.sort(); return all; };
        QCOMPARE(ids(), (QStringList{QStringLiteral("gone:Old App.desktop"), QStringLiteral("gone:a\\x2db.service"), QStringLiteral("gone:bare.desktop"), QStringLiteral("gone:gone.service")}));
        QVERIFY(look().offered(QStringLiteral("start-off"), {QStringLiteral("gone.service")}));
        QCOMPARE(look().problems.at(2).words, QStringLiteral("\u201cOld App\u201d is gone, but is still set to start when you sign in."));

        const QString mark = QStringLiteral("starts-%1").arg(QCoreApplication::applicationPid());
        for (const char *name : {"here.service", "off.service", "drive.service", "changed.service", "theirs.service", "shell.desktop", "hidden.desktop"})
            QVERIFY2(runIt(Mend, {QStringLiteral("start-off"), mark, QLatin1String(name)}, environment).code == 2, name);
        QVERIFY(QFile::exists(wants + QStringLiteral("here.service")));

        const QString link = wants + QStringLiteral("a\\x2db.service");
        const Ran off = runIt(Mend, {QStringLiteral("start-off"), mark, QStringLiteral("a\\x2db.service")}, environment);
        QVERIFY2(off.code == 0, qPrintable(off.output));
        QVERIFY(!QFileInfo(link).isSymLink());
        QVERIFY(QFile::exists(units + QStringLiteral("a\\x2db.service")));
        QVERIFY(standIns.ran().contains(QStringLiteral("reset-failed -- a")));
        QCOMPARE(ids().size(), 3);
        QCOMPARE(runIt(Mend, {QStringLiteral("back"), QStringLiteral("start-off"), mark}, environment).code, 0);
        QVERIFY(QFileInfo(link).isSymLink());
        QCOMPARE(ids().size(), 4);

        const QString app = starts + QStringLiteral("Old App.desktop");
        const QString was = readAll(app);
        QCOMPARE(runIt(Mend, {QStringLiteral("start-off"), mark + QStringLiteral("-d"), QStringLiteral("Old App.desktop")}, environment).code, 0);
        QCOMPARE(readAll(app).count(QStringLiteral("Hidden=true")), 1);
        QCOMPARE(ids().size(), 3);
        QCOMPARE(runIt(Mend, {QStringLiteral("back"), QStringLiteral("start-off"), mark + QStringLiteral("-d")}, environment).code, 0);
        QCOMPARE(readAll(app), was);

        // Judged by its own entry, while another is still wrong; and an
        // update that runs tells nothing.
        const Repairs::Look two = look();
        QCOMPARE(Repairs::only(two, QStringLiteral("start-off"), {QStringLiteral("gone.service")}).problems.size(), 1);
        QCOMPARE(Repairs::only(two, QStringLiteral("start-off"), {QStringLiteral("other.service")}).problems.size(), 0);
        QVERIFY(Repairs::read(QStringLiteral("starts"), QStringLiteral("@@ busy\nyes\n@@ own\n1\n@@ gone\nx.service\t/usr/bin/x\tX\n@@ end\n")).offers.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestRepair)
#include "test_repair.moc"
