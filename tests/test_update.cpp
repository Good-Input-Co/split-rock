// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Update card's routine, read from what the computer's own programs print
// and run with scripts of the test's own: nothing here looks at or changes
// this computer.
#include "app/PackageNames.h"
#include "app/SystemUpdate.h"
#include "settings/StartFiles.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSignalSpy>
#include <QScopeGuard>
#include <QTest>
#include <QTemporaryDir>
#include <QTimeZone>

#include "AdminStandIn.h"

#include <algorithm>

using namespace splitrock;

namespace {

QString fixture(const QString &name)
{
    QFile file(QStringLiteral(FIXTURES_DIR "/update/") + name);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

const QDateTime Now = QDateTime(QDate(2026, 10, 9), QTime(21, 0), QTimeZone::utc());

// A Chore whose programs the test can run itself.
class OpenChore : public Chore
{
public:
    using Chore::AtTimeLimit;
    using Chore::run;
};

} // namespace

class TestUpdate : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void onlyTheFreshLookWaitsForAFetch()
    {
        // The quick look only reads, so a fetch under way never holds it up.
        QVERIFY(!SystemUpdate::quickLook().contains(QStringLiteral("$CHECKUPDATES_DB/db.lck")));
        QVERIFY(SystemUpdate::quickLook().contains(QStringLiteral("pacman -Qu")));
    }

    void theLookReadsWhatIsWaiting()
    {
        const SystemUpdate::Plan plan = SystemUpdate::readLook(fixture(QStringLiteral("look.txt")), Now);
        QCOMPARE(plan.system, 6);
        // The ignored one is left out; community packages never join the update.
        QCOMPARE(plan.community, 1);
        QCOMPARE(plan.apps, 2);
        // What a person notices, most noticeable first.
        QCOMPARE(plan.highlights, (QStringList{QStringLiteral("A new Linux kernel"), QStringLiteral("KDE Plasma 6.8.0"),
                                               QStringLiteral("Graphics drivers"), QStringLiteral("Firefox 144")}));
        QVERIFY(plan.restartLikely);
        QVERIFY(plan.snapshots);
        QVERIFY(plan.blockers.isEmpty());
        // Only the notice since the last update, on 1 October.
        QCOMPARE(plan.news.size(), 1);
        QCOMPARE(plan.news.first().link, QStringLiteral("https://archlinux.org/news/plasma-68-themes/"));
        QVERIFY(plan.warnings.first().startsWith(QStringLiteral("Arch posted a notice")));
        QVERIFY(plan.warnings.join(QLatin1Char(' ')).contains(QStringLiteral("battery is at 72%")));
        // Shuffle is installed, and Plasma moves to 6.8.
        QVERIFY(plan.warnings.join(QLatin1Char(' ')).contains(QStringLiteral("Shuffle has its update for Plasma 6.8")));
        QVERIFY(plan.desktopRisk);
        // Apps by the names people know, the system's own parts counted.
        const QVariantMap map = plan.toMap();
        const QVariantList named = map.value(QStringLiteral("named")).toList();
        QCOMPARE(named.size(), 1);
        QCOMPARE(named.first().toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Firefox"));
        QCOMPARE(named.first().toMap().value(QStringLiteral("size")).toString(), QStringLiteral("67 MB"));
        QCOMPARE(map.value(QStringLiteral("parts")).toInt(), 2);
    }

    void theLookListsEveryPackageBigPiecesFirst()
    {
        const SystemUpdate::Plan plan = SystemUpdate::readLook(fixture(QStringLiteral("look.txt")), Now);
        QStringList names;
        for (const SystemUpdate::Package &p : plan.list)
            names.append(p.name);
        // The kernel, Plasma, KWin and the graphics drivers, then the rest by
        // name, with the new dependency pacman would bring.
        QCOMPARE(names, (QStringList{QStringLiteral("linux-cachyos"), QStringLiteral("plasma-workspace"), QStringLiteral("kwin"),
                                     QStringLiteral("mesa"), QStringLiteral("firefox"), QStringLiteral("plasma-login-manager"),
                                     QStringLiteral("python")}));
        QCOMPARE(plan.list.at(1).piece, QStringLiteral("KDE Plasma"));
        QVERIFY(plan.list.at(1).step);
        // A fix, not a step.
        QVERIFY(!plan.list.at(0).step);
        QVERIFY(plan.list.at(4).piece.isEmpty());
        QVERIFY(plan.list.at(5).from.isEmpty());
        QCOMPARE(plan.list.at(0).size, qint64(157286400));
        QCOMPARE(plan.download, qint64(70254592 + 9437184 + 157286400 + 31457280 + 2097152 + 12582912));
        QCOMPARE(plan.appIds, (QStringList{QStringLiteral("org.gimp.GIMP"), QStringLiteral("org.videolan.VLC")}));

        // As the card reads it: versions without the epoch, sizes in words.
        const QVariantList rows = plan.toMap().value(QStringLiteral("list")).toList();
        const QVariantMap mesa = rows.at(3).toMap();
        QCOMPARE(mesa.value(QStringLiteral("from")).toString(), QStringLiteral("25.2.3"));
        QCOMPARE(mesa.value(QStringLiteral("to")).toString(), QStringLiteral("25.2.4"));
        QCOMPARE(mesa.value(QStringLiteral("size")).toString(), QStringLiteral("30 MB"));
        QCOMPARE(plan.toMap().value(QStringLiteral("pieces")).toList().size(), 4);
        QCOMPARE(plan.toMap().value(QStringLiteral("download")).toString(), QStringLiteral("270 MB"));

        // Headers and firmware are not the kernel.
        QString look = fixture(QStringLiteral("look.txt"));
        look.replace(QStringLiteral("python 3.13.7-1"), QStringLiteral("linux-cachyos-headers 6.17.1-1 -> 6.17.2-1\npython 3.13.7-1"));
        const SystemUpdate::Plan headers = SystemUpdate::readLook(look, Now);
        const auto it = std::find_if(headers.list.cbegin(), headers.list.cend(),
                                     [](const SystemUpdate::Package &p) { return p.name == QLatin1String("linux-cachyos-headers"); });
        QVERIFY(it != headers.list.cend());
        QVERIFY(it->piece.isEmpty());
    }

    void shuffleFromItsOwnFolderIsSeenToo()
    {
        QString look = fixture(QStringLiteral("look.txt"));
        look.replace(QStringLiteral("shuffle-plasma 1.0.0-1"), QStringLiteral("shuffle ~/.local/share"));
        QVERIFY(SystemUpdate::readLook(look, Now).desktopRisk);
        // Without Shuffle, Plasma 6.8 is only on the list.
        look.replace(QStringLiteral("shuffle ~/.local/share\n"), QString());
        const SystemUpdate::Plan plan = SystemUpdate::readLook(look, Now);
        QVERIFY(!plan.desktopRisk);
        QVERIFY(!plan.warnings.join(QLatin1Char(' ')).contains(QStringLiteral("Shuffle")));
        // KWin moving a step alone asks too.
        look = fixture(QStringLiteral("look.txt"));
        look.replace(QStringLiteral("plasma-workspace 6.7.5-1 -> 6.8.0-1\n"), QString());
        const SystemUpdate::Plan kwin = SystemUpdate::readLook(look, Now);
        QVERIFY(kwin.desktopRisk);
        QVERIFY(kwin.warnings.join(QLatin1Char(' ')).contains(QStringLiteral("KWin 6.8")));
    }

    void anUpdateWaitsForPowerSpaceAndTheLock()
    {
        QString look = fixture(QStringLiteral("look.txt"));
        look.replace(QStringLiteral("battery 72"), QStringLiteral("battery 31"));
        look.replace(QStringLiteral("48000000"), QStringLiteral("1048576"));
        look.replace(QStringLiteral("@@ busy\n"), QStringLiteral("@@ busy\nlocked\n"));
        const SystemUpdate::Plan plan = SystemUpdate::readLook(look, Now);
        QCOMPARE(plan.blockers.size(), 3);
        QVERIFY(plan.blockers.join(QLatin1Char(' ')).contains(QStringLiteral("battery is at 31%")));
        QVERIFY(plan.blockers.join(QLatin1Char(' ')).contains(QStringLiteral("1.0 GB is free")));
        QVERIFY(plan.blockers.join(QLatin1Char(' ')).contains(QStringLiteral("installing right now")));

        // A lock left by an update that was cut off never clears by waiting.
        look = fixture(QStringLiteral("look.txt")).replace(QStringLiteral("@@ busy\n"), QStringLiteral("@@ busy\nstuck\n"));
        QCOMPARE(SystemUpdate::readLook(look, Now).blockers.size(), 1);
        QVERIFY(SystemUpdate::readLook(look, Now).blockers.first().contains(QStringLiteral("Open Update")));
        QVERIFY(SystemUpdate::readLook(look, Now).cutOff);

        // Plugged in, nothing about the battery.
        look = fixture(QStringLiteral("look.txt")).replace(QStringLiteral("ac 0"), QStringLiteral("ac 1"));
        QVERIFY(!SystemUpdate::readLook(look, Now).warnings.join(QLatin1Char(' ')).contains(QStringLiteral("battery")));
    }

    void aCutOffUpdateIsPutRightFirst()
    {
        QTemporaryDir dir;
        const QString lock = dir.filePath(QStringLiteral("db.lck"));
        const auto leave = [&lock] { QFile file(lock); return file.open(QIODevice::WriteOnly); };
        QVERIFY(leave());
        SystemUpdate update;
        update.setElevate({});
        update.setRegister({}, {});
        QStringList written;
        update.setWriteDown([&written](const QString &, const QString &title, const QString &, QString *) {
            written.append(title);
            return true;
        });
        // Nothing is waiting, and still the card says what was cut off.
        update.setLookScript(QStringLiteral("echo '@@ system'; [ -n \"$1\" ]; echo '@@ busy'; [ -e '%1' ] && echo stuck; "
                                            "printf '@@ community\\n@@ apps\\n@@ news\\n@@ end\\n'").arg(lock));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("cutoff"));
        update.start();
        QCOMPARE(update.stage(), QStringLiteral("cutoff"));

        // The password box closed: nothing changed, and it says so.
        update.setAdmin({QStringLiteral("/bin/sh"), QStringLiteral("-c"), QStringLiteral("exit 126")});
        update.clearCutOff();
        QCOMPARE(update.stage(), QStringLiteral("clearing"));
        QTRY_COMPARE(update.stage(), QStringLiteral("cutoff"));
        QVERIFY(update.cutOffNote().contains(QStringLiteral("nothing was changed")));
        QVERIFY(QFile::exists(lock));

        // Put right: the lock goes, and the card looks again by itself.
        update.setAdmin({QStringLiteral("/bin/sh"), QStringLiteral("-c"),
                         QStringLiteral("[ \"$1\" = clear-lock ] && rm '%1'").arg(lock), QStringLiteral("admin")});
        update.clearCutOff();
        QTRY_COMPARE(update.stage(), QStringLiteral("nothing"));
        QVERIFY(!QFile::exists(lock));
        QVERIFY(update.cutOffNote().isEmpty());
        QCOMPARE(written.size(), 2);

        // The lock went, and the rest of it stopped: said once it has looked.
        QVERIFY(leave());
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("cutoff"));
        update.setLookScript(QStringLiteral("printf '@@ system\\n@@ unfinished\\nyes\\n@@ community\\n@@ apps\\n@@ news\\n@@ end\\n'"));
        update.setAdmin({QStringLiteral("/bin/sh"), QStringLiteral("-c"),
                         QStringLiteral("[ \"$1 $3\" = 'clear-lock 1' ] && echo 'The lock an update left behind is cleared.'; exit 1"),
                         QStringLiteral("admin")});
        update.clearCutOff();
        QTRY_COMPARE(update.stage(), QStringLiteral("cutoff"));
        QVERIFY(update.cutOffNote().contains(QStringLiteral("put it right once more")));
        QVERIFY(QFile::remove(lock));

        // With more updates waiting, the next one finishes it, and says so.
        const SystemUpdate::Plan next = SystemUpdate::readLook(
            QStringLiteral("@@ system\nkcalc 1-1 -> 2-1\n@@ snapshots\nyes\n@@ unfinished\nyes\n@@ community\n@@ apps\n@@ news\n@@ end\n"), Now);
        QVERIFY(!next.cutOff && next.blockers.isEmpty());
        QVERIFY(next.warnings.join(QLatin1Char(' ')).contains(QStringLiteral("before its last steps")));

        // A package left half changed: pacman won't touch it again, so the
        // lock alone isn't offered as the way to finish.
        const SystemUpdate::Plan half = SystemUpdate::readLook(
            QStringLiteral("@@ system\n@@ snapshots\nyes\n@@ halfway\nkcalc-26.12.0-1\n@@ community\n@@ apps\n@@ news\n@@ end\n"), Now);
        QVERIFY(half.cutOff && half.halfway);
        QVERIFY(half.blockers.join(QLatin1Char(' ')).contains(QStringLiteral("restore point from before that update")));
        // With no restore points it warns, and the rest can update.
        const SystemUpdate::Plan none = SystemUpdate::readLook(
            QStringLiteral("@@ system\n@@ snapshots\n@@ halfway\nkcalc-26.12.0-1\n@@ community\n@@ apps\n@@ news\n@@ end\n"), Now);
        QVERIFY(!none.cutOff && none.blockers.isEmpty());
        QVERIFY(none.warnings.join(QLatin1Char(' ')).contains(QStringLiteral("half changed")));

        // inputOS still looking it over: wait for its answer.
        const SystemUpdate::Plan checking = SystemUpdate::readLook(
            QStringLiteral("@@ system\n@@ busy\nchecking\n@@ halfway\n@@ community\n@@ apps\n@@ news\n@@ end\n"), Now);
        QVERIFY(!checking.cutOff);
        QVERIFY(checking.blockers.join(QLatin1Char(' ')).contains(QStringLiteral("few minutes")));

        // The look's own lines, on a list as a cut-off update leaves it.
        const auto file = [&dir](const QString &name, const QByteArray &text = {}) {
            QFile f(dir.filePath(name));
            return QDir().mkpath(QFileInfo(f).path()) && f.open(QIODevice::WriteOnly) && f.write(text) == text.size();
        };
        QVERIFY(file(QStringLiteral("local/kcalc-26.12.0-1/mtree")));
        // Made by hand, with no list of files: whole all the same.
        QVERIFY(file(QStringLiteral("local/gimp-3-1/desc")));
        QVERIFY(file(QStringLiteral("local/vlc-3-1/desc")) && file(QStringLiteral("local/vlc-3-1/mtree")));
        QString lines = SystemUpdate::fullLook().section(QStringLiteral("echo \"@@ halfway\""), 1).section(QStringLiteral("echo \"@@ returns\""), 0, 0);
        lines.replace(QStringLiteral("/var/lib/pacman/local"), dir.filePath(QStringLiteral("local")));
        lines.replace(QStringLiteral("/var/lib/inputos/cut-off-update"), dir.filePath(QStringLiteral("note")));
        const auto halfway = [&lines] {
            QProcess sh;
            sh.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), lines});
            sh.waitForFinished();
            return QString::fromUtf8(sh.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        };
        QCOMPARE(halfway(), QStringList{QStringLiteral("kcalc-26.12.0-1")});
        // inputOS's own check of a cut-off update, by its last word.
        QVERIFY(file(QStringLiteral("note"), "1798144241 whole\n"));
        QCOMPARE(halfway().size(), 1);
        QVERIFY(file(QStringLiteral("note"), "1798144241 restore\n"));
        QCOMPARE(halfway().constLast(), QStringLiteral("inputOS"));
    }

    // On inputOS a start after a cut goes back by itself: the advice is a
    // restart, and only once the update was really cut off.
    void aRestartGoesBackByItself()
    {
        const QString look = QStringLiteral("@@ system\n@@ snapshots\n@@ inside\n%1@@ busy\n%2@@ halfway\ninputOS\n@@ returns\n8\n"
                                            "@@ community\n@@ apps\n@@ news\n@@ end\n");
        SystemUpdate::Plan plan = SystemUpdate::readLook(look.arg(QString(), QString()), Now);
        QVERIFY(plan.cutOff && plan.halfway);
        QCOMPARE(plan.returns, 8);
        QCOMPARE(plan.toMap().value(QStringLiteral("returns")).toInt(), 8);
        QVERIFY(plan.blockers.join(QLatin1Char(' ')).contains(QStringLiteral("Restart to go back")));
        // inputOS still looking it over: nothing to restart for yet.
        plan = SystemUpdate::readLook(look.arg(QString(), QStringLiteral("checking\n")), Now);
        QVERIFY(!plan.cutOff && plan.blockers.first().contains(QStringLiteral("few minutes")));
        // Started from it: kept first, and nothing says to restart as usual.
        plan = SystemUpdate::readLook(look.arg(QStringLiteral("8\n"), QString()), Now);
        QVERIFY(plan.inside && !plan.cutOff);
        QVERIFY(plan.blockers.first().contains(QStringLiteral("Keep it")) && !plan.blockers.first().contains(QStringLiteral("as usual")));

        // The lines themselves.
        QTemporaryDir dir;
        const auto file = [&dir](const QString &name, const QByteArray &text) {
            QFile f(dir.filePath(name));
            return QDir().mkpath(QFileInfo(f).path()) && f.open(QIODevice::WriteOnly) && f.write(text) == text.size();
        };
        QString lines = Chore::returnsScript();
        for (const char *path : {"/var/lib/pacman/local", "/var/lib/inputos", "/proc/cmdline", "pgrep"})
            lines.replace(QLatin1String(path), dir.filePath(QString::fromLatin1(path).section(QLatin1Char('/'), -1)));
        QVERIFY(file(QStringLiteral("pgrep"), "#!/bin/sh\n[ -e \"$0.works\" ]\n"));
        QVERIFY(QFile::setPermissions(dir.filePath(QStringLiteral("pgrep")), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const auto returns = [&lines] {
            QProcess sh;
            sh.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), lines});
            sh.waitForFinished();
            return QString::fromUtf8(sh.readAll()).trimmed().remove(QStringLiteral("@@ returns")).trimmed();
        };
        QVERIFY(file(QStringLiteral("cmdline"), "root=UUID=a rootflags=subvol=/@ quiet\n"));
        QVERIFY(file(QStringLiteral("inputos/cut-off-update"), "1798812864 restore\n"));
        QVERIFY(file(QStringLiteral("local/vlc-3-1/desc"), "x"));
        // No update kept open: nothing goes back by itself.
        QCOMPARE(returns(), QString());
        QVERIFY(file(QStringLiteral("inputos/update-open"),
                     "{\"pre\": 8, \"entry\": \"inputOS.Restore-points.2027.inputOS\", \"opened\": 1798812742, \"refused\": 0}\n"));
        QCOMPARE(returns(), QStringLiteral("8"));
        // An update at work, or a check not done, says nothing.
        QVERIFY(file(QStringLiteral("pgrep.works"), "x"));
        QCOMPARE(returns(), QString());
        QVERIFY(QFile::remove(dir.filePath(QStringLiteral("pgrep.works"))));
        QVERIFY(file(QStringLiteral("local/boost-libs-1.92-1/mtree"), "x"));
        QVERIFY(file(QStringLiteral("inputos/cut-off-update"), "1798812864 checking\n"));
        QCOMPARE(returns(), QString());
        // No word from inputOS, and a package left half unpacked.
        QVERIFY(QFile::remove(dir.filePath(QStringLiteral("inputos/cut-off-update"))));
        QCOMPARE(returns(), QStringLiteral("8"));
        // All of it whole: the update is open because it only just ended.
        QVERIFY(QFile::remove(dir.filePath(QStringLiteral("local/boost-libs-1.92-1/mtree"))));
        QVERIFY(QDir(dir.path()).rmdir(QStringLiteral("local/boost-libs-1.92-1")));
        QCOMPARE(returns(), QString());
        // Started from the restore point already.
        QVERIFY(file(QStringLiteral("cmdline"), "root=UUID=a rootflags=subvol=/@snapshots/8/snapshot quiet\n"));
        QCOMPARE(returns(), QStringLiteral("8"));
    }

    // Looking around in a restore point: the lock came with it, and an update
    // from there waits, with nothing offered that clears it.
    void insideARestorePointUpdatesWait()
    {
        const QString look = QStringLiteral("@@ system\nkcalc 1-1 -> 2-1\n@@ snapshots\n@@ inside\n7\n@@ busy\nstuck\n@@ halfway\n"
                                            "kcalc-26.12.0-1\n@@ community\n@@ apps\n@@ news\n@@ end\n");
        const SystemUpdate::Plan plan = SystemUpdate::readLook(look, Now);
        QVERIFY(plan.inside && !plan.cutOff && !plan.halfway);
        QVERIFY(plan.blockers.first().contains(QStringLiteral("started from a restore point")));

        QTemporaryDir dir;
        const QString asked = dir.filePath(QStringLiteral("asked"));
        SystemUpdate update;
        update.setElevate({});
        update.setRegister({}, {});
        update.setAdmin({QStringLiteral("/bin/sh"), QStringLiteral("-c"), QStringLiteral("touch '%1'").arg(asked)});
        update.setWriteDown([](const QString &, const QString &, const QString &, QString *) { return true; });
        update.setLookScript(QStringLiteral("printf '%s' '%1'").arg(look));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("inside"));
        update.clearCutOff();
        update.start();
        QCOMPARE(update.stage(), QStringLiteral("inside"));
        QVERIFY(!QFile::exists(asked));

        // The look's own lines: the number, from any folder, unless it can be
        // written to, as one kept for good.
        QString lines = SystemUpdate::fullLook().section(QStringLiteral("echo \"@@ inside\""), 1).section(QStringLiteral("echo \"@@ busy\""), 0, 0);
        lines.replace(QStringLiteral("/proc/cmdline"), dir.filePath(QStringLiteral("cmdline")));
        const auto inside = [&](const QByteArray &line, const QString &root) {
            QFile file(dir.filePath(QStringLiteral("cmdline")));
            if (!file.open(QIODevice::WriteOnly) || file.write(line) != line.size())
                return QStringLiteral("couldn't write");
            file.close();
            QProcess sh;
            sh.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), QStringLiteral("btrfs() { %1; }\n").arg(root) + lines});
            sh.waitForFinished();
            return QString::fromUtf8(sh.readAllStandardOutput()).trimmed();
        };
        const QByteArray numbered = "rw rootflags=noatime,subvol=/@snapshots/7/snapshot splash\n";
        QCOMPARE(inside(numbered, QStringLiteral("echo ro=true")), QStringLiteral("7"));
        QCOMPARE(inside(numbered, QStringLiteral("return 1")), QStringLiteral("7"));
        QCOMPARE(inside(numbered, QStringLiteral("echo ro=false")), QString());
        QCOMPARE(inside("rw rootflags=subvol=/@/.snapshots/12/snapshot\n", QStringLiteral("return 1")), QStringLiteral("12"));
        QCOMPARE(inside("rw rootflags=subvol=/@\n", QStringLiteral("return 1")), QString());
    }

    void withoutRestorePointsItSaysSo()
    {
        QString look = fixture(QStringLiteral("look.txt"));
        look.replace(QStringLiteral("@@ snapshots\nyes\n"), QStringLiteral("@@ snapshots\n"));
        QVERIFY(SystemUpdate::readLook(look, Now).warnings.join(QLatin1Char(' ')).contains(QStringLiteral("restore points")));
        const SystemUpdate::Plan plan = SystemUpdate::readLook(fixture(QStringLiteral("look.txt")), Now);
        QVERIFY(!plan.warnings.join(QLatin1Char(' ')).contains(QStringLiteral("restore points")));
    }

    void nothingWaitingIsNothing()
    {
        const SystemUpdate::Plan plan = SystemUpdate::readLook(QStringLiteral("@@ system\n@@ community\n@@ apps\n@@ end\n"), Now);
        QVERIFY(plan.nothing());
        // Where checkupdates is missing the count is unknown, not nothing.
        QVERIFY(!SystemUpdate::readLook(QStringLiteral("@@ system\n@@ nochecker\n@@ apps\n"), Now).nothing());
    }

    void pacmansLinesBecomeProgress()
    {
        int done = 0;
        int total = 0;
        QString now;
        for (const QString &line : fixture(QStringLiteral("update.out")).split(QLatin1Char('\n'))) {
            const SystemUpdate::Step step = SystemUpdate::readStep(line, done, total);
            if (step.total > 0)
                total = step.total;
            if (step.counts)
                ++done;
            if (!step.now.isEmpty())
                now = step.now;
            if (line.startsWith(QLatin1String("upgrading kwin")))
                QCOMPARE(step.now, QStringLiteral("Installing 2 of 6: kwin"));
        }
        QCOMPARE(total, 6);
        QCOMPARE(done, 6);
        QCOMPARE(now, QStringLiteral("Finishing up"));
    }

    // What is copied for someone else holds neither the key and PC number in
    // Shuffle's update address, nor a password, nor whose computer it is.
    void whatIsSharedLeavesThePersonOut()
    {
        const QString home = QStringLiteral("/home/test");
        const QString said = SystemUpdate::toShare(
            QStringLiteral("error: failed retrieving file 'shuffle.db' from updates.example.com : 404\n"
                           "Server = https://updates.example.com/AAAA-BBBB/pc-0123456789abcdef01234567/x86_64/shuffle.db\n"
                           "error: 'HTTPS://sam:hunter2@mirror.example.org:8080/repo?token=zzz' failed\n"
                           "AAAA-BBBB/pc-0123456789abcdef01234567/x86_64\n"
                           "warning: /home/test/.cache/x and /home/test, /home/test-2/y, /home/user/z\n"
                           "hook ran for test@desk (test)\n"
                           "upgrading testdisk-icons..."), home);
        for (const char *secret : {"AAAA", "pc-0", "hunter2", "sam", "zzz", "test/", "test@", "(test)", "test-2", "/user"})
            QVERIFY2(!said.contains(QLatin1String(secret)), qPrintable(QLatin1String(secret) + QStringLiteral(" in ") + said));
        QVERIFY(said.contains(QStringLiteral("error: failed retrieving file 'shuffle.db' from updates.example.com : 404")));
        QVERIFY(said.contains(QStringLiteral("https://updates.example.com/[left out]\n")));
        QVERIFY(said.contains(QStringLiteral("mirror.example.org:8080/[left out]' failed")));
        QVERIFY(said.contains(QStringLiteral("~/.cache/x and ~, /home/[name]/y, /home/[name]/z")));
        QVERIFY(said.contains(QStringLiteral("testdisk-icons")));

        // The key itself, wherever it shows, as this PC's own list has it.
        QTemporaryDir store;
        QFile source(store.filePath(QStringLiteral("shuffle-source")));
        QVERIFY(source.open(QIODevice::WriteOnly));
        source.write("# Shuffle\nServer = https://updates.example.com/AAAA-BBBB/pc-0123456789abcdef01234567/$arch\n");
        source.close();
        const QString key = Chore::updateKey(source.fileName());
        QCOMPARE(key, QStringLiteral("AAAA-BBBB"));
        QVERIFY(Chore::updateKey(store.filePath(QStringLiteral("none"))).isEmpty());
        QCOMPARE(Chore::toShare(QStringLiteral("updates.example.com/AAAA-BBBB/x86_64 aaaa-bbbb PC-0123456789ABCDEF01234567"), home, key),
                 QStringLiteral("updates.example.com/[key]/x86_64 [key] [address left out]"));
    }

    void aFailureIsSaidPlainly()
    {
        QVERIFY(SystemUpdate::whyFailed(QString(), 126).contains(QStringLiteral("password prompt was closed")));
        QVERIFY(SystemUpdate::whyFailed(QStringLiteral("Not allowed: the password wasn't right."), 126)
                    .contains(QStringLiteral("The password window closed without the right password, so nothing was changed")));
        // A change the register runs carries on when the card stops waiting.
        QVERIFY(SystemUpdate::whyFailed(QStringLiteral("Still running: it carries on by itself."), 124)
                    .contains(QStringLiteral("still running. It carries on by itself")));
        QVERIFY(SystemUpdate::whyFailed(QStringLiteral("error: could not fully load metadata for package kcalc-26.12.0-1\n"
                                                       "error: failed to prepare transaction (invalid or corrupted package)"), 1)
                    .contains(QStringLiteral("cut off")));
        // As pacman 7 prints them: a file a power cut left empty, then a key
        // this computer doesn't have.
        const QString corrupted = QStringLiteral(
            "error: which: signature from \"A Packager <a@example.org>\" is %1\n"
            ":: File /var/cache/pacman/pkg/which-2.26-1-x86_64.pkg.tar.zst is corrupted (invalid or corrupted package (PGP signature)).\n"
            "Do you want to delete it? [Y/n] error: failed to commit transaction (invalid or corrupted package (PGP signature))");
        QVERIFY(SystemUpdate::whyFailed(corrupted.arg(QStringLiteral("invalid")), 1).contains(QStringLiteral("cut short")));
        QVERIFY(SystemUpdate::whyFailed(corrupted.arg(QStringLiteral("unknown trust")), 1).contains(QStringLiteral("security keys")));
        QVERIFY(SystemUpdate::whyFailed(QStringLiteral("Another change is running: unable to lock database. Nothing was changed."), 1)
                    .contains(QStringLiteral("Another change is still running")));
        QVERIFY(SystemUpdate::whyFailed(QStringLiteral("error: failed to init transaction (unable to lock database)"), 1)
                    .contains(QStringLiteral("Something else was installing")));
        QVERIFY(SystemUpdate::whyFailed(QStringLiteral("error: failed retrieving file 'x' : Could not resolve host"), 1)
                    .contains(QStringLiteral("internet")));
        QVERIFY(SystemUpdate::whyFailed(QStringLiteral("error: failed to commit transaction (conflicting files)"), 1)
                    .contains(QStringLiteral("same file")));
        QVERIFY(SystemUpdate::whyFailed(QStringLiteral("error: failed to prepare transaction (could not satisfy dependencies)"), 1)
                    .contains(QStringLiteral("outside the official shelf")));
        // pacman's own words for a full disk and for a package gone from the
        // server, neither of which is the internet connection.
        const QString full = QStringLiteral(
            "error: failed retrieving file 'nodejs-26.15.1-1-x86_64.pkg.tar.zst' from example.org : Failure writing output to "
            "destination, passed 8192 returned 0\nwarning: failed to retrieve some files\n"
            "error: failed to commit transaction (download library error)\n");
        QVERIFY(SystemUpdate::whyFailed(full, 1).contains(QStringLiteral("disk filled up")));
        const QString gone = QStringLiteral(
            "error: failed retrieving file 'nodejs-26.8.1-2-x86_64.pkg.tar.zst' from example.org : The requested URL returned "
            "error: 404\nwarning: failed to retrieve some files\n");
        QVERIFY(SystemUpdate::whyFailed(gone, 1).contains(QStringLiteral("haven't reached the download server")));
        QVERIFY(Chore::whyFailed(gone, 1, QStringLiteral("Installing Node")).contains(QStringLiteral("Update this computer, then try again")));
        QVERIFY(!SystemUpdate::whyFailed(QStringLiteral("something new"), 1).isEmpty());
    }

    // A wrong password changed nothing: Try again asks for it at once,
    // without looking over the list again (0.2.test4 W1).
    void aWrongPasswordIsAskedAgainAtOnce()
    {
        QTemporaryDir dir;
        SystemUpdate update;
        update.setElevate({});
        update.setLookScript(QStringLiteral("echo x >> '%1/looks'; cat '" FIXTURES_DIR "/update/look.txt'").arg(dir.path()));
        update.setAdmin(adminStandIn(QStringLiteral("if [ -e '%1/asked' ]; then cat '" FIXTURES_DIR "/update/update.out'; "
                                                    "else touch '%1/asked'; echo \"Not allowed: the password wasn't right.\"; exit 126; fi")
                                         .arg(dir.path())));
        update.setAppsScript(QStringLiteral("true"));
        update.setAfterScript(QStringLiteral("echo '@@ end'"));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        update.start();
        update.confirm();
        QTRY_COMPARE(update.stage(), QStringLiteral("failed"));
        QVERIFY2(update.result().why.contains(QStringLiteral("without the right password")), qPrintable(update.result().why));
        const auto looks = [&dir] {
            QFile f(dir.filePath(QStringLiteral("looks")));
            return f.open(QIODevice::ReadOnly) ? f.readAll().count('x') : 0;
        };
        QVERIFY(update.resultMap().value(QStringLiteral("passwordWrong")).toBool());
        const int before = looks();
        update.passwordAgain();
        QTRY_COMPARE(update.stage(), QStringLiteral("done"));
        QCOMPARE(looks(), before);
    }

    // A look stopped at its time limit takes everything it started with it:
    // its pipeline once ran on beside the next look (0.2.test4 W1).
    void aStoppedLookLeavesNothingRunning()
    {
        QTemporaryDir dir;
        SystemUpdate update;
        update.setElevate({});
        update.setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look.txt'"));
        update.setQuickLookScript(QStringLiteral("echo '@@ system'; (sleep 18; touch '%1/late') | cat").arg(dir.path()));
        update.check();
        QTRY_COMPARE_WITH_TIMEOUT(update.stage(), QStringLiteral("ready"), 20000);
        QTest::qWait(4000);
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("late"))));
    }

    // A look that fetches is stopped at its limit, but its fetch finishes by
    // itself and clears its own lock, as checkupdates does on a slow line
    // (Fable A1 on 2e123b6).
    void aStoppedFetchFinishesByItself()
    {
        QTemporaryDir dir;
        OpenChore chore;
        const QString fetch = QStringLiteral("(touch '%1/db.lck'; sleep 3; rm '%1/db.lck'; touch '%1/fetched') | cat").arg(dir.path());
        int code = 0;
        bool done = false;
        chore.run({QStringLiteral("sh"), QStringLiteral("-c"), fetch}, 1000, [&](int c, const QString &) { code = c; done = true; });
        QTRY_VERIFY_WITH_TIMEOUT(done, 3000);
        QCOMPARE(code, -1);
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(dir.filePath(QStringLiteral("fetched"))), 6000);
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("db.lck"))));

        // Stopped with everything it started, it leaves nothing running.
        QTemporaryDir other;
        done = false;
        chore.run({QStringLiteral("sh"), QStringLiteral("-c"), QStringLiteral("(sleep 3; touch '%1/late') | cat").arg(other.path())}, 1000,
                  [&](int, const QString &) { done = true; }, {}, OpenChore::AtTimeLimit::WholeGroup);
        QTRY_VERIFY_WITH_TIMEOUT(done, 3000);
        QTest::qWait(4000);
        QVERIFY(!QFile::exists(other.filePath(QStringLiteral("late"))));
    }

    void theWholeUpdateRuns()
    {
        SystemUpdate update;
        update.setElevate({});
        update.setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look.txt'"));
        update.setAdmin(adminStandIn(QStringLiteral("cat '" FIXTURES_DIR "/update/update.out'; echo split-rock-pre=41; echo split-rock-post=42; sleep 0.5")));
        update.setAppsScript(QStringLiteral("echo Updating apps"));
        update.setAfterScript(QStringLiteral("printf '@@ kernel\\nrestart\\n@@ settings\\n/etc/pacman.conf.pacnew\\n@@ failed\\n@@ end\\n'"));

        update.check();
        QCOMPARE(update.stage(), QStringLiteral("looking"));
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        QCOMPARE(update.plan().system, 6);

        QSignalSpy finished(&update, &SystemUpdate::finished);
        update.start();
        // Plasma moves a step under Shuffle: asked once more first.
        QCOMPARE(update.stage(), QStringLiteral("confirming"));
        update.confirm();
        // Then the list is looked at again before anything changes.
        QCOMPARE(update.stage(), QStringLiteral("rechecking"));
        // Looking again changes nothing, so it can still be closed.
        QVERIFY(update.canClose());
        QTRY_COMPARE(update.stage(), QStringLiteral("updating"));
        // Never closed while it runs.
        update.close();
        QCOMPARE(update.stage(), QStringLiteral("updating"));
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(update.stage(), QStringLiteral("done"));
        const SystemUpdate::Result result = update.result();
        QVERIFY(result.ok);
        QCOMPARE(result.installed, 6);
        QCOMPARE(result.pre, 41);
        QCOMPARE(result.post, 42);
        QVERIFY(result.restart);
        QVERIFY(result.appsUpdated);
        QCOMPARE(result.settingsFiles, QStringList{QStringLiteral("/etc/pacman.conf.pacnew")});
        QVERIFY(update.log().contains(QStringLiteral("upgrading python...")));
        QCOMPARE(update.arrived().size(), 6);
        update.close();
        QCOMPARE(update.stage(), QString());
    }

    void aFailedUpdateSaysWhy()
    {
        SystemUpdate update;
        update.setElevate({});
        update.setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look.txt'"));
        update.setAdmin(adminStandIn(QStringLiteral("echo 'error: failed to init transaction (unable to lock database)'; exit 1")));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        update.start();
        update.confirm();
        QTRY_COMPARE(update.stage(), QStringLiteral("failed"));
        QVERIFY(!update.result().ok);
        QVERIFY(update.result().why.contains(QStringLiteral("Something else was installing")));
    }

    // pacman names a package as it begins it: the one it stopped in isn't in.
    void aPackageIsInOnceTheNextBegins()
    {
        SystemUpdate update;
        update.setElevate({});
        update.setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look.txt'"));
        update.setAdmin(adminStandIn(QStringLiteral("echo 'upgrading firefox...'; echo 'upgrading kwin...'; exit 1")));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        update.start();
        update.confirm();
        QTRY_COMPARE(update.stage(), QStringLiteral("failed"));
        QCOMPARE(update.arrived(), QStringList{QStringLiteral("firefox")});
    }

    // Nothing says how far a download has got, so the bar only moves; it
    // counts once packages go in.
    void theBarCountsOnlyWhatGoesIn()
    {
        SystemUpdate update;
        update.setElevate({});
        update.setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look.txt'"));
        update.setAdmin(adminStandIn(QStringLiteral(
            "echo 'Packages (6) firefox-1-1'; echo ':: Retrieving packages...'; echo ' firefox-1-1-x86_64 downloading...'; sleep 0.5; "
            "echo 'upgrading firefox...'; sleep 0.5; exit 1")));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        update.start();
        update.confirm();
        QTRY_COMPARE(update.now(), QStringLiteral("Downloading"));
        QCOMPARE(update.total(), 0);
        QTRY_VERIFY(update.now().startsWith(QStringLiteral("Installing 1 of 6")));
        QCOMPARE(update.total(), 6);
        QTRY_COMPARE(update.stage(), QStringLiteral("failed"));
    }

    // pacman ends well when its own lists show nothing to do: that is no
    // finished update, and its empty restore point is gone again.
    void anUpdateThatFoundNothingSaysSo()
    {
        SystemUpdate update;
        update.setElevate({});
        update.setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look.txt'"));
        update.setAdmin(adminStandIn(QStringLiteral("echo split-rock-pre=5; echo ' there is nothing to do'; echo split-rock-dropped=5")));
        update.setAppsScript(QStringLiteral("echo Updating apps"));
        update.setAfterScript(QStringLiteral("printf '@@ kernel\\nrestart\\n@@ settings\\n@@ failed\\n@@ end\\n'"));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        update.start();
        update.confirm();
        QTRY_COMPARE(update.stage(), QStringLiteral("failed"));
        QVERIFY(update.result().why.contains(QStringLiteral("nothing to install")));
        QCOMPARE(update.result().pre, -1);
        QVERIFY(update.arrived().isEmpty());
    }

    // pacman ends well when a last step fails. Without start-up files a restart
    // may not come back, so the card doesn't ask for one.
    void anUpdateWithoutStartFilesSaysNotToRestart()
    {
        QTemporaryDir boot;
        setStartFolders({boot.path()});
        const auto putBack = qScopeGuard([] {
            forgetStartFilesMissing();
            setStartFolders({QStringLiteral("/boot"), QStringLiteral("/efi")});
        });
        SystemUpdate update;
        update.setElevate({});
        update.setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look.txt'"));
        update.setAdmin(adminStandIn(QStringLiteral("echo 'upgrading linux...'; echo '==> ERROR: Image generation FAILED'; "
                                                    "echo 'error: command failed to execute correctly'; echo split-rock-pre=5; echo split-rock-post=6")));
        update.setAppsScript(QStringLiteral("echo Updating apps"));
        update.setAfterScript(QStringLiteral("printf '@@ kernel\\nrestart\\n@@ settings\\n@@ failed\\n@@ end\\n'"));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        update.start();
        update.confirm();
        QTRY_COMPARE(update.stage(), QStringLiteral("failed"));
        QVERIFY(update.result().why.contains(QStringLiteral("Don't restart yet")));
        QCOMPARE(update.result().pre, 5);
        QVERIFY(update.result().why.contains(QStringLiteral("go back to the restore point")));
        // Another step's failure does no harm, and is no news here.
        QVERIFY(!SystemUpdate::startFilesFailed(QStringLiteral("==> WARNING: Possibly missing firmware\nerror: command failed to execute correctly\n")));
        QVERIFY(!SystemUpdate::startFilesFailed(QStringLiteral("==> ERROR: something\n")));
        QVERIFY(!SystemUpdate::startFilesFailed(QStringLiteral("==> ERROR: Hook 'old' cannot be found\n==> WARNING: errors were encountered during the build. The image may not be complete.\n"
                                                               "error: command failed to execute correctly\n")));
        // Looked at again with nothing waiting, it still says so: never that
        // nothing needs doing. No restore point is named that isn't known.
        update.setLookScript(QStringLiteral("printf '@@ system\\n@@ news\\n@@ end\\n'"));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("failed"));
        QVERIFY(update.result().why.contains(QStringLiteral("Don't restart yet")));
        QVERIFY(!update.result().why.contains(QStringLiteral("restore point")));
        // Made since, by hand or by anything else, it is over. A boot loader's own
        // file and an image nothing could be written to are not that.
        const auto make = [&boot](const QString &name, const QByteArray &inside) {
            QVERIFY(QDir(boot.path()).mkpath(QFileInfo(name).path()));
            QFile file(boot.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(inside);
            file.flush();
            QVERIFY(file.setFileTime(QDateTime::currentDateTime().addSecs(5), QFileDevice::FileModificationTime));
        };
        QVERIFY(startFilesMissing());
        make(QStringLiteral("EFI/fw/fwupdx64.efi"), "x");
        make(QStringLiteral("abc/linux/initramfs-linux.img"), {});
        QVERIFY(startFilesMissing());
        make(QStringLiteral("EFI/Linux/arch-linux.efi"), "x");
        QVERIFY(!startFilesMissing());
        noteStartFilesMissing();
        QVERIFY(QFile::remove(boot.filePath(QStringLiteral("EFI/Linux/arch-linux.efi"))));
        QVERIFY(startFilesMissing());
        make(QStringLiteral("abc/linux/initramfs-linux.img"), "x");
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("nothing"));
        QVERIFY(!startFilesMissing());
    }

    // An app goes by the name and icon its launcher gives.
    void anAppsRowCarriesItsLaunchersIcon()
    {
        const QStringList lines{QStringLiteral("cmake\tCMake\tCMakeSetup"), QStringLiteral("firefox\tFirefox\t")};
        QCOMPARE(readLauncherNames(lines).value(QStringLiteral("cmake")), QStringLiteral("CMake"));
        QCOMPARE(readLauncherIcons(lines).value(QStringLiteral("cmake")), QStringLiteral("CMakeSetup"));
        QCOMPARE(readLauncherNames(lines).value(QStringLiteral("firefox")), QStringLiteral("Firefox"));
        QVERIFY(!readLauncherIcons(lines).contains(QStringLiteral("firefox")));
    }

    void ourOwnPackagesGoByTheirOwnNames()
    {
        // inputOS's own package holds Ghostty's entry, and Search's holds Apps'.
        const auto named = [] {
            const SystemUpdate::Plan plan = SystemUpdate::readLook(
                QStringLiteral("@@ system\ninputos-defaults 0.1-93 -> 0.1-95\ninputos-light 1-1 -> 1-2\ntettegouche 1-1 -> 2-1\n"
                               "split-rock 1-1 -> 2-1\nghostty 1-1 -> 2-1\n@@ launchers\n"
                               "inputos-defaults\tGhostty\tcom.mitchellh.ghostty\ntettegouche\tApps\tco.goodinput.tettegouche-apps\n"
                               "split-rock\tSplit Rock Settings\tio.github.carlsonjm.SplitRock\nghostty\tGhostty\tcom.mitchellh.ghostty\n@@ end\n"),
                Now);
            QMap<QString, QString> found;
            for (const QVariant &row : plan.toMap().value(QStringLiteral("named")).toList())
                found.insert(row.toMap().value(QStringLiteral("name")).toString(), row.toMap().value(QStringLiteral("icon")).toString());
            return found;
        };
        const QMap<QString, QString> rows = named();
        QCOMPARE(rows.keys(), (QStringList{QStringLiteral("Ghostty"), QStringLiteral("Split Rock"), QStringLiteral("Tettegouche"),
                                           QStringLiteral("inputOS")}));
        QVERIFY(!rows.value(QStringLiteral("inputOS")).contains(QStringLiteral("ghostty")));
        QVERIFY(rows.value(QStringLiteral("Tettegouche")).contains(QStringLiteral("tettegouche-logo")));
        QVERIFY(rows.value(QStringLiteral("Split Rock")).contains(QStringLiteral("SplitRock")));
        QVERIFY(rows.value(QStringLiteral("Ghostty")).contains(QStringLiteral("ghostty")));
    }

    void archsNoticesStayOffInputOS()
    {
        QTemporaryDir dir;
        const auto put = [&dir](const QString &name, const QByteArray &text) {
            QFile file(dir.filePath(name));
            return file.open(QIODevice::WriteOnly) && file.write(text) == text.size()
                && file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        };
        QVERIFY(put(QStringLiteral("curl"), "#!/bin/sh\necho '<rss>notice</rss>'\n"));
        QVERIFY(put(QStringLiteral("inputos"), "NAME=\"inputOS\"\nID=inputos\nID_LIKE=arch\n"));
        QVERIFY(put(QStringLiteral("arch"), "NAME=\"Arch Linux\"\nID=arch\n"));
        // The look's last section alone, as it runs.
        const auto news = [&dir](QString look, const QString &system) {
            QProcess sh;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("PATH"), dir.path() + QLatin1Char(':') + env.value(QStringLiteral("PATH")));
            env.insert(QStringLiteral("SPLIT_ROCK_OS_RELEASE"), dir.filePath(system));
            sh.setProcessEnvironment(env);
            sh.start(QStringLiteral("sh"), {QStringLiteral("-c"), look.mid(look.indexOf(QStringLiteral("echo \"@@ news\"")))});
            sh.waitForFinished();
            return QString::fromUtf8(sh.readAllStandardOutput() + sh.readAllStandardError());
        };
        QCOMPARE(news(SystemUpdate::fullLook(), QStringLiteral("arch")), QStringLiteral("@@ news\n<rss>notice</rss>\n\n@@ end\n"));
        QCOMPARE(news(SystemUpdate::fullLook(), QStringLiteral("inputos")), QStringLiteral("@@ news\n\n@@ end\n"));
        // The quick look fetches nothing anywhere.
        QVERIFY(!SystemUpdate::quickLook().contains(QStringLiteral("curl")));
        QCOMPARE(news(SystemUpdate::quickLook(), QStringLiteral("arch")), QStringLiteral("@@ news\n\n@@ end\n"));
    }

    void anUpdateThatChangedSinceItWasReadIsShownAgain()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString look = fixture(QStringLiteral("look.txt"));
        QFile first(dir.filePath(QStringLiteral("first.txt")));
        QVERIFY(first.open(QIODevice::WriteOnly));
        first.write(look.toUtf8());
        first.close();
        QFile second(dir.filePath(QStringLiteral("second.txt")));
        QVERIFY(second.open(QIODevice::WriteOnly));
        second.write(QString(look).replace(QStringLiteral("python 3.13.7-1 -> 3.13.8-1"),
                                           QStringLiteral("python 3.13.7-1 -> 3.13.8-1\nqt6-base 6.9.3-1 -> 6.10.0-1")).toUtf8());
        second.close();
        QFile updated(dir.filePath(QStringLiteral("updated")));

        SystemUpdate update;
        update.setElevate({});
        update.setLookScript(QStringLiteral("cd '%1' && if [ -e seen ]; then cat second.txt; else touch seen; cat first.txt; fi").arg(dir.path()));
        update.setAdmin(adminStandIn(QStringLiteral("touch '%1'").arg(updated.fileName())));
        update.setAppsScript(QStringLiteral("true"));
        update.setAfterScript(QStringLiteral("echo '@@ end'"));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        QCOMPARE(update.plan().system, 6);
        update.start();
        update.confirm();
        // Qt arrived in between: back to the list, nothing installed.
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        QVERIFY(update.plan().changed);
        QCOMPARE(update.plan().system, 7);
        QVERIFY(!updated.exists());
        QVERIFY(update.planMap().value(QStringLiteral("changed")).toBool());

        // Read again, and the same list: it updates.
        update.start();
        update.confirm();
        QTRY_COMPARE(update.stage(), QStringLiteral("done"));
        QVERIFY(updated.exists());
    }

    // The card opens on the list the last fetch left, and the fresh look puts
    // it right in place; Update tapped meanwhile is answered by that look.
    // checkupdates that couldn't fetch, as with no network, lists nothing
    // either: that is never told as nothing waiting. Each case runs the
    // card's own look with a stand-in checkupdates.
    void aLookThatCouldNotFetchIsNotNothing()
    {
        QTemporaryDir home;
        const QString checker = home.filePath(QStringLiteral("checkupdates"));
        const auto answers = [&checker](const QByteArray &body) {
            QFile file(checker);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("#!/bin/sh\n" + body + "\n");
            file.close();
            QVERIFY(file.setPermissions(file.permissions() | QFileDevice::ExeOwner));
        };
        // Only what the look needs to count, so nothing here asks the
        // network or this computer's own packages.
        for (const QString &tool : {QStringLiteral("pacman"), QStringLiteral("curl"), QStringLiteral("flatpak"),
                                    QStringLiteral("paru")}) {
            QFile file(home.filePath(tool));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("#!/bin/sh\nexit 1\n");
            file.close();
            QVERIFY(file.setPermissions(file.permissions() | QFileDevice::ExeOwner));
        }
        // Room enough, however full this computer's own drive is.
        QFile df(home.filePath(QStringLiteral("df")));
        QVERIFY(df.open(QIODevice::WriteOnly));
        df.write("#!/bin/sh\necho Filesystem\necho '/dev/x 90000000 10000000 80000000 12% /'\n");
        df.close();
        QVERIFY(df.setPermissions(df.permissions() | QFileDevice::ExeOwner));
        const QString setUp = QStringLiteral("PATH='%1':\"$PATH\"; XDG_CACHE_HOME='%1/cache'; export PATH XDG_CACHE_HOME\n").arg(home.path());
        SystemUpdate update;
        update.setElevate({});
        update.setQuickLookScript(QString());
        update.setLookScript(setUp + SystemUpdate::fullLook());

        answers("echo '==> ERROR: Cannot fetch updates' >&2; exit 1");
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("unfetched"));
        QCOMPARE(update.plan().system, -1);
        QCOMPARE(update.waiting(), -1);

        answers("echo 'firefox 143.0-1 -> 144.0-1'");
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        QCOMPARE(update.waiting(), 1);

        // Lost between reading and updating: nothing installs, and the last
        // count stands.
        answers("exit 1");
        update.start();
        if (update.stage() == QLatin1String("confirming"))
            update.confirm();
        QTRY_COMPARE(update.stage(), QStringLiteral("unfetched"));
        QCOMPARE(update.waiting(), 1);

        answers("exit 2");
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("nothing"));

        // Stopped while it was still fetching.
        QVERIFY(SystemUpdate::readLook(QStringLiteral("@@ system\n\nStopped: it was still running when its time was up."), Now).unfetched);
        // Cut while asking for apps: nothing waiting isn't known, and an update
        // that is known keeps every reason to wait.
        const QString cut = QStringLiteral("@@ system\n%1@@ free\n1000\n@@ busy\nlocked\n@@ community\n@@ apps\n");
        QVERIFY(SystemUpdate::readLook(cut.arg(QString()), Now).unfetched);
        const SystemUpdate::Plan known = SystemUpdate::readLook(cut.arg(QStringLiteral("htop 3.4-1 -> 3.5-1\n")), Now);
        QVERIFY(!known.unfetched);
        QCOMPARE(known.blockers.size(), 2);
        // Those reasons are read before anything only the network has.
        const QString look = SystemUpdate::fullLook();
        for (const char *section : {"free", "power", "snapshots", "busy"}) {
            const qsizetype at = look.indexOf(QStringLiteral("echo \"@@ %1\"").arg(QLatin1String(section)));
            QVERIFY(at > 0 && at < look.indexOf(QStringLiteral("echo \"@@ community\"")));
        }
        // A list from the last fetch stands; that nothing waits doesn't.
        QVERIFY(!SystemUpdate::quickLook().contains(QStringLiteral("unfetched")));
        update.setLookScript(QStringLiteral("sleep 0.3; echo '@@ system'; echo '@@ unfetched'"));
        update.setQuickLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look.txt'"));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        QTest::qWait(700);
        QCOMPARE(update.stage(), QStringLiteral("ready"));
        QCOMPARE(update.plan().system, 6);
        update.setQuickLookScript(QStringLiteral("printf '@@ system\\n@@ community\\n@@ apps\\n@@ end\\n'"));
        update.check();
        // An old list never says nothing waits: the card looks on, then says it couldn't check.
        QCOMPARE(update.stage(), QStringLiteral("looking"));
        QTRY_COMPARE(update.stage(), QStringLiteral("unfetched"));
    }

    // Closed while the fresh look still runs behind the list, it looks again
    // the next time it is asked for.
    void closedEarlyItOpensAgain()
    {
        SystemUpdate update;
        update.setLookScript(QStringLiteral("sleep 30"));
        update.setQuickLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look.txt'"));
        for (int i = 0; i < 2; ++i) {
            update.check();
            QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
            update.close();
            QCOMPARE(update.stage(), QString());
        }
    }

    // pacman prints what holds an update back beside its list, not with its
    // errors: the card's own look, run against a pacman that does the same.
    void theLookFindsWhatHoldsAnUpdateBack()
    {
        QTemporaryDir home;
        const auto standIn = [&home](const QString &name, const QByteArray &body) {
            QFile file(home.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("#!/bin/sh\n" + body + "\n");
            file.close();
            QVERIFY(file.setPermissions(file.permissions() | QFileDevice::ExeOwner));
        };
        standIn(QStringLiteral("checkupdates"), "echo 'qt6-base 6.11.2-3 -> 6.12.1-2'; echo 'htop 3.4.1-1 -> 3.4.2-1'");
        standIn(QStringLiteral("pacman"),
                "case $1 in\n"
                "-Sup) echo \":: installing qt6-base (6.12.1-2) breaks dependency 'qt6-base=6.11.2' required by kadunce\"\n"
                "  echo 'error: failed to prepare transaction (could not satisfy dependencies)' >&2; exit 1 ;;\n"
                "-Q) echo 'shuffle-plasma 1.1-1' ;;\n"
                "-Qi|-Si) printf 'Name : qt6-base\\nDepends On : None\\nProvides : None\\n\\nName : htop\\nDepends On : None\\nProvides : None\\n\\n' ;;\n"
                "*) exit 1 ;;\n"
                "esac");
        for (const QString &tool : {QStringLiteral("curl"), QStringLiteral("flatpak"), QStringLiteral("paru")})
            standIn(tool, "exit 1");
        QVERIFY(QDir(home.path()).mkpath(QStringLiteral("cache/split-rock/checkup-db/sync")));
        SystemUpdate update;
        update.setElevate({});
        update.setLookScript(QStringLiteral("PATH='%1':\"$PATH\"; XDG_CACHE_HOME='%1/cache'; export PATH XDG_CACHE_HOME\n").arg(home.path())
                             + SystemUpdate::fullLook());
        update.setRestScript(QStringLiteral("echo 'htop 3.4.2-1 100'"));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        QCOMPARE(update.plan().heldFor, QStringLiteral("Shuffle"));
        QCOMPARE(update.plan().held.size(), 1);
        QCOMPARE(update.plan().rest.size(), 1);
        QVERIFY(update.plan().restOk);
    }

    void theListShowsAtOnceThenFreshens()
    {
        const QString quick = SystemUpdate::quickLook();
        QVERIFY(quick.contains(QStringLiteral("pacman -Qu --dbpath \"$CHECKUPDATES_DB\"")));
        QVERIFY(quick.contains(QStringLiteral("flatpak remote-ls --updates --cached")));
        QVERIFY(quick.contains(QStringLiteral("@@ stale")));
        QVERIFY(!quick.contains(QStringLiteral("checkupdates 2>")));
        QVERIFY(!quick.contains(QStringLiteral("curl")));
        QVERIFY(!quick.contains(QStringLiteral("paru -Qua")));

        const QString look = fixture(QStringLiteral("look.txt"));
        const QString fresh = QString(look).replace(QStringLiteral("python 3.13.7-1 -> 3.13.8-1"),
                                                    QStringLiteral("python 3.13.7-1 -> 3.13.8-1\nqt6-base 6.9.3-1 -> 6.10.0-1"));
        QTemporaryDir dir;
        QFile updated(dir.filePath(QStringLiteral("updated")));
        SystemUpdate update;
        update.setElevate({});
        // The fresh look takes a moment, as a fetch does.
        update.setLookScript(QStringLiteral("sleep 1; cat <<'LOOK'\n") + fresh + QStringLiteral("\nLOOK"));
        update.setQuickLookScript(QStringLiteral("cat <<'LOOK'\n") + look + QStringLiteral("\nLOOK"));
        update.setAdmin(adminStandIn(QStringLiteral("touch '%1'").arg(updated.fileName())));
        update.setAppsScript(QStringLiteral("true"));
        update.setAfterScript(QStringLiteral("echo '@@ end'"));
        update.check();
        QTRY_COMPARE_WITH_TIMEOUT(update.stage(), QStringLiteral("ready"), 500);
        QCOMPARE(update.plan().system, 6);
        // In place, with no "the list changed" for a list the person had
        // only just been shown.
        QTRY_COMPARE_WITH_TIMEOUT(update.plan().system, 7, 5000);
        QCOMPARE(update.stage(), QStringLiteral("ready"));
        QVERIFY(!update.plan().changed);

        // Tapped while the fresh look runs: that look answers, and the same
        // list updates.
        SystemUpdate again;
        again.setElevate({});
        again.setLookScript(QStringLiteral("sleep 1; cat <<'LOOK'\n") + look + QStringLiteral("\nLOOK"));
        again.setQuickLookScript(QStringLiteral("cat <<'LOOK'\n") + look + QStringLiteral("\nLOOK"));
        again.setAdmin(adminStandIn(QStringLiteral("touch '%1'").arg(updated.fileName())));
        again.setAppsScript(QStringLiteral("true"));
        again.setAfterScript(QStringLiteral("echo '@@ end'"));
        again.check();
        QTRY_COMPARE_WITH_TIMEOUT(again.stage(), QStringLiteral("ready"), 500);
        again.start();
        again.confirm();
        QCOMPARE(again.stage(), QStringLiteral("rechecking"));
        QTRY_COMPARE_WITH_TIMEOUT(again.stage(), QStringLiteral("done"), 10000);
        QVERIFY(updated.exists());

        // The old list says nothing waits: that isn't said until the fresh
        // look agrees (0.2.test6 E11 said "up to date", then "1 update").
        SystemUpdate unsure;
        unsure.setElevate({});
        unsure.setLookScript(QStringLiteral("sleep 1; cat <<'LOOK'\n") + look + QStringLiteral("\nLOOK"));
        unsure.setQuickLookScript(QStringLiteral("printf '@@ system\\n@@ community\\n@@ apps\\n@@ end\\n'"));
        unsure.check();
        for (int i = 0; i < 12; ++i) {
            QTest::qWait(50);
            QCOMPARE(unsure.stage(), QStringLiteral("looking"));
        }
        QTRY_COMPARE_WITH_TIMEOUT(unsure.stage(), QStringLiteral("ready"), 5000);
        QCOMPARE(unsure.plan().system, 6);

        // No lists fetched yet: the card looks the long way, as before.
        SystemUpdate first;
        first.setElevate({});
        first.setLookScript(QStringLiteral("cat <<'LOOK'\n") + fresh + QStringLiteral("\nLOOK"));
        first.setQuickLookScript(QStringLiteral("echo '@@ stale'"));
        first.check();
        QTRY_COMPARE(first.stage(), QStringLiteral("ready"));
        QCOMPARE(first.plan().system, 7);
    }

    void aBlockedUpdateDoesNotStart()
    {
        QString look = fixture(QStringLiteral("look.txt")).replace(QStringLiteral("battery 72"), QStringLiteral("battery 20"));
        SystemUpdate update;
        update.setElevate({});
        update.setLookScript(QStringLiteral("cat <<'LOOK'\n") + look + QStringLiteral("\nLOOK"));
        update.setAdmin(adminStandIn(QStringLiteral("exit 99")));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        update.start();
        QCOMPARE(update.stage(), QStringLiteral("ready"));
    }

    void whatAHeldPackageIsTiedToWaitsWithIt()
    {
        const SystemUpdate::Plan plan = SystemUpdate::readLook(fixture(QStringLiteral("look-held.txt")), Now);
        QStringList held;
        for (const SystemUpdate::Package &p : plan.held)
            held.append(p.name);
        QStringList rest;
        for (const SystemUpdate::Package &p : plan.rest)
            rest.append(p.name);
        held.sort();
        rest.sort();
        // Qt, what uses it, what it uses, and what uses that.
        QCOMPARE(held, (QStringList{QStringLiteral("curl"), QStringLiteral("kio"), QStringLiteral("qt6-base"),
                                    QStringLiteral("qt6-declarative"), QStringLiteral("zstd")}));
        QCOMPARE(rest, (QStringList{QStringLiteral("firefox"), QStringLiteral("linux-cachyos"), QStringLiteral("python")}));
        QCOMPARE(plan.heldFirst, QStringList{QStringLiteral("qt6-base")});
        QCOMPARE(plan.heldFor, QStringLiteral("Shuffle"));
        // Not offered until pacman's own look agrees.
        QVERIFY(!plan.restOk);
        const QVariantMap card = plan.toMap().value(QStringLiteral("held")).toMap();
        QCOMPARE(card.value(QStringLiteral("heading")).toString(), QStringLiteral("System updates are waiting for Shuffle"));
        QVERIFY(card.value(QStringLiteral("sub")).toString().startsWith(QStringLiteral("Qt 6.12.1 is out, and Shuffle's matching build isn't yet.")));
        QVERIFY(card.value(QStringLiteral("sub")).toString().contains(QStringLiteral("Your apps can update now.")));
        QCOMPARE(card.value(QStringLiteral("apps")).toString(), QStringLiteral("Apps: Thunderbird, VLC"));
    }

    void aBigPieceNeverShowsABuildsOwnString()
    {
        const SystemUpdate::Plan plan = SystemUpdate::readLook(
            QStringLiteral("@@ system\nlinux-cachyos 7.3.6-1 -> 7.3.7-1\nlinux-cachyos-lts 6.18.65-1 -> 6.18.66-1\n"
                           "shuffle-plasma 1.1.20261130.r977.g8859999-1 -> 1.1.20261130.r978.ga844d48-1\n"
                           "kwin 6.8.3-1 -> 6.9.0-1\n@@ end\n"),
            Now);
        QStringList versions;
        for (const QVariant &row : plan.toMap().value(QStringLiteral("pieces")).toList())
            versions.append(row.toMap().value(QStringLiteral("piece")).toString() + QLatin1Char(':')
                            + row.toMap().value(QStringLiteral("version")).toString());
        const QString all = versions.join(QLatin1Char(','));
        QVERIFY2(versions.contains(QStringLiteral("Linux kernel:7.3.6 → 7.3.7")), qPrintable(all));
        QVERIFY2(versions.contains(QStringLiteral("Linux kernel (LTS):6.18.65 → 6.18.66")), qPrintable(all));
        QVERIFY2(versions.contains(QStringLiteral("Shuffle:Small update")), qPrintable(all));
        QVERIFY2(versions.contains(QStringLiteral("KWin, which draws the windows:6.8.3 → 6.9.0")), qPrintable(all));
        QVERIFY(!all.contains(QLatin1String("2026")));
    }

    void withoutAHoldNothingWaits()
    {
        const SystemUpdate::Plan plan = SystemUpdate::readLook(fixture(QStringLiteral("look.txt")), Now);
        QVERIFY(plan.held.isEmpty());
        QVERIFY(plan.toMap().value(QStringLiteral("held")).toMap().isEmpty());
    }

    void theRestGoesAheadWithoutWhatIsHeld()
    {
        QTemporaryDir dir;
        SystemUpdate update;
        update.setElevate({});
        update.setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look-held.txt'"));
        update.setRestScript(QStringLiteral("echo \"$1\" > '%1/ignored'; printf 'firefox 144.0-1 70254592\\nlinux-cachyos 6.17.2-1 157286400\\npython 3.13.8-1 0\\n'")
                                 .arg(dir.path()));
        update.setAdmin(adminStandIn(QStringLiteral("echo \"$@\" > '%1/admin'; echo 'upgrading firefox...'; echo split-rock-pre=7; echo split-rock-post=8")
                                         .arg(dir.path())));
        update.setAppsScript(QStringLiteral("echo Updating apps"));
        update.setAfterScript(QStringLiteral("printf '@@ end\\n'"));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        QVERIFY(update.plan().restOk);
        const QVariantMap card = update.plan().toMap().value(QStringLiteral("held")).toMap();
        QCOMPARE(card.value(QStringLiteral("heading")).toString(), QStringLiteral("Some updates are waiting for Shuffle"));
        QCOMPARE(card.value(QStringLiteral("rest")).toString(), QStringLiteral("The rest of the system, like the Linux kernel and Firefox"));
        QCOMPARE(card.value(QStringLiteral("restCount")).toString(), QStringLiteral("3 packages"));

        QSignalSpy finished(&update, &SystemUpdate::finished);
        update.startRest();
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(update.result().ok);
        QCOMPARE(update.result().heldBack, 5);
        QCOMPARE(update.result().heldFor, QStringLiteral("Shuffle"));
        QVERIFY(update.result().appsUpdated);
        QCOMPARE(update.waiting(), 5);
        QFile admin(dir.filePath(QStringLiteral("admin")));
        QVERIFY(admin.open(QIODevice::ReadOnly));
        const QString args = QString::fromUtf8(admin.readAll()).trimmed();
        QVERIFY2(args.startsWith(QStringLiteral("update-rest ")), qPrintable(args));
        for (const QString &name : {QStringLiteral("qt6-base"), QStringLiteral("zstd"), QStringLiteral("curl")})
            QVERIFY2(args.split(QLatin1Char(' ')).contains(name), qPrintable(args));
        QVERIFY(!args.contains(QStringLiteral("firefox")));
    }

    void theRestWaitsWhenPacmanWouldBringWhatIsHeld()
    {
        SystemUpdate update;
        update.setElevate({});
        update.setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look-held.txt'"));
        update.setRestScript(QStringLiteral("printf 'firefox 144.0-1 70254592\\nqt6-base 6.12.1-1 100\\n'"));
        update.setAdmin(adminStandIn(QStringLiteral("exit 99")));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        QVERIFY(!update.plan().restOk);
        update.startRest();
        QCOMPARE(update.stage(), QStringLiteral("ready"));
    }

    void theAppsUpdateOnTheirOwn()
    {
        SystemUpdate update;
        update.setElevate({});
        update.setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look-held.txt'"));
        update.setRestScript(QStringLiteral("exit 1"));
        // The system's update is never run.
        update.setAdmin(adminStandIn(QStringLiteral("exit 99")));
        update.setAppsScript(QStringLiteral("echo Updating apps"));
        update.setAfterScript(QStringLiteral("printf '@@ end\\n'"));
        update.check();
        QTRY_COMPARE(update.stage(), QStringLiteral("ready"));
        QSignalSpy finished(&update, &SystemUpdate::finished);
        update.startApps();
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(update.result().ok);
        QVERIFY(update.result().appsUpdated);
        QCOMPARE(update.result().installed, 0);
        QCOMPARE(update.result().heldBack, 8);
    }

    void aHeldUpdateIsSaidPlainly()
    {
        const QString why = SystemUpdate::whyFailed(
            QStringLiteral("error: failed to prepare transaction (could not satisfy dependencies)\n"
                           ":: installing qt6-base (6.12.1-1) breaks dependency 'qt6-base=6.12.0' required by kadunce"),
            1);
        QVERIFY2(why.startsWith(QStringLiteral("Some updates are waiting for Shuffle's matching build")), qPrintable(why));
        QVERIFY(SystemUpdate::whyFailed(QStringLiteral("split-rock-admin: held: zstd would be updated too"), 3)
                    .contains(QStringLiteral("tied to the updates still waiting")));
    }
};

QTEST_MAIN(TestUpdate)
#include "test_update.moc"
