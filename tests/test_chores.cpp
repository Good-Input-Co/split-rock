// SPDX-License-Identifier: GPL-2.0-or-later
//
// The upkeep cards past the Update card, read from what the computer's own
// programs print, and run with scripts of the test's own or with stand-ins for
// the system's programs on the PATH: nothing here looks at or changes this
// computer. Files are made and removed only inside the test's own home.
#include "app/AppInstall.h"
#include "app/Helpers.h"
#include "app/HealthCheck.h"
#include "app/RecentChanges.h"
#include "app/RestorePoints.h"
#include "app/SettingRows.h"
#include "app/SpaceCleanup.h"
#include "app/TidyUp.h"
#include "settings/StartFiles.h"
#include "settings/SettingsHistory.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>

#include "AdminStandIn.h"
#include "OldComputer.h"

#include <algorithm>
#include <unistd.h>
#include <QTimeZone>

using namespace splitrock;

namespace {

QString fixture(const QString &name)
{
    QFile file(QStringLiteral(FIXTURES_DIR "/chores/") + name);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

const QDateTime Now = QDateTime(QDate(2026, 10, 9), QTime(21, 0), QTimeZone::utc());

// A script that prints a fixture.
QString printing(const QString &name)
{
    return QStringLiteral("cat '" FIXTURES_DIR "/chores/") + name + QLatin1Char('\'');
}

bool write(const QString &path, const QString &text, bool executable = false)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    file.write(text.toUtf8());
    file.close();
    if (executable)
        file.setPermissions(file.permissions() | QFileDevice::ExeOwner);
    return true;
}

// Stand-ins for the system's programs, first on the PATH while the test runs.
class StandIns
{
public:
    StandIns()
        : m_path(qEnvironmentVariable("PATH"))
    {
        qputenv("PATH", (m_dir.path() + QLatin1Char(':') + m_path).toLocal8Bit());
    }
    ~StandIns() { qputenv("PATH", m_path.toLocal8Bit()); }
    bool add(const QString &name, const QString &script)
    {
        return write(m_dir.filePath(name), QStringLiteral("#!/bin/sh\n") + script, true);
    }
    QString path() const { return m_dir.path(); }

private:
    QTemporaryDir m_dir;
    QString m_path;
};

} // namespace

class TestChores : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // A wallpaper slideshow with the accent from the wallpaper has every color
    // of the scheme written out again with each picture. Only the accent is
    // written down, so a person's own changes keep their place in the list.
    void aSlideshowsColorsPushNothingOut()
    {
        QTemporaryDir config;
        QTemporaryDir folder;
        const auto write = [&config](const char *name, const QByteArray &text) {
            QFile file(config.filePath(QLatin1String(name)));
            QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
            file.write(text);
        };
        const auto picture = [&write](int shade) {
            const QByteArray color = QByteArray::number(shade) + ",20,30\n";
            QByteArray text = "[General]\nColorScheme=BreezeDark\nColorSchemeHash=" + QByteArray::number(shade)
                + "\nAccentColor=" + color;
            for (const char *group : {"Colors:Button", "Colors:View", "Colors:Window", "ColorEffects:Disabled", "WM"}) {
                text += QByteArray("\n[") + group + "]\n";
                for (int key = 0; key < 16; ++key)
                    text += "Color" + QByteArray::number(key) + '=' + color;
            }
            write("kdeglobals", text);
        };
        const QDateTime start(QDate::currentDate(), QTime(0, 0));
        SettingsHistory history(folder.path(), config.path());
        write("kwinrc", "[Plugins]\nblurEnabled=true\n");
        picture(0);
        history.look(start);
        write("kwinrc", "[Plugins]\nblurEnabled=false\n");
        history.look(start.addSecs(10));
        for (int shown = 1; shown <= 3; ++shown) {
            picture(shown);
            const auto found = history.look(start.addSecs(600 * shown));
            QCOMPARE(found.size(), 1);
            QCOMPARE(found.constFirst().key, QStringLiteral("AccentColor"));
        }
        QCOMPARE(history.changes().size(), 4);

        // Colors an earlier version wrote down leave with the next change.
        QFile list(folder.filePath(QStringLiteral("changes.jsonl")));
        QVERIFY(list.open(QIODevice::Append));
        const SettingsChange color{start.addSecs(1900), QStringLiteral("kdeglobals"), QStringLiteral("Colors:View"),
                                   QStringLiteral("BackgroundNormal"), QStringLiteral("1,2,3"), QStringLiteral("4,5,6"), true, true};
        list.write(QJsonDocument(color.toJson()).toJson(QJsonDocument::Compact) + '\n');
        list.close();
        QCOMPARE(history.changes().size(), 5);
        picture(4);
        history.look(start.addSecs(2400));
        const auto all = history.changes();
        QCOMPARE(all.size(), 5);
        QVERIFY(std::any_of(all.cbegin(), all.cend(), [](const SettingsChange &change) { return change.key == QLatin1String("blurEnabled"); }));
        QVERIFY(std::none_of(all.cbegin(), all.cend(), [](const SettingsChange &change) { return change.group == QLatin1String("Colors:View"); }));

        // The font of window titles sits among their colors, and is a choice.
        picture(5);
        QFile globals(config.filePath(QStringLiteral("kdeglobals")));
        QVERIFY(globals.open(QIODevice::Append));
        globals.write("activeFont=Inter,11\n");
        globals.close();
        const auto titled = history.look(start.addSecs(3000));
        QVERIFY(std::any_of(titled.cbegin(), titled.cend(), [](const SettingsChange &change) { return change.key == QLatin1String("activeFont"); }));
    }

    // What was chosen after a put back is listed above it, in the same file
    // and within a minute too; the same setting chosen again is a change of
    // its own, and Undo never takes it away.
    void aPutBackLosesNoNewerChoice()
    {
        QTemporaryDir config;
        QTemporaryDir folder;
        const auto write = [&config](const char *blur, const char *night) {
            QFile file(config.filePath(QStringLiteral("kwinrc")));
            QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
            file.write(QByteArray("[Plugins]\nblurEnabled=") + blur + "\n[NightColor]\nActive=" + night + "\n");
        };
        const QDateTime start(QDate::currentDate(), QTime(0, 0));
        const auto look = [&](int seconds) { SettingsHistory(folder.path(), config.path()).look(start.addSecs(seconds)); };
        write("true", "false");
        look(0);
        write("false", "false");
        look(10);
        ChangeRunner::Record back;
        back.id = QStringLiteral("p1");
        back.made = start.addSecs(40);
        back.status = QStringLiteral("done");
        back.proposal.title = QStringLiteral("Put back: Blur effect turned off");
        const SettingsChange first = SettingsHistory(folder.path(), config.path()).changes().constFirst();
        back.proposal.command = SettingRows::command(first, true, QStringLiteral("split-rock"));
        back.proposal.undo = SettingRows::command(first, false, QStringLiteral("split-rock"));
        write("true", "false");
        look(41);
        write("true", "true");
        look(60);
        RecentChanges recent;
        recent.setSettingsHistory(folder.path(), config.path());
        recent.setLookScript(QStringLiteral("printf '@@ end\\n'"));
        recent.setRecords([&back] { return QList<ChangeRunner::Record>{back}; });
        const auto titles = [&recent] {
            recent.check();
            QStringList list;
            if (QTest::qWaitFor([&recent] { return !recent.busy(); })) {
                for (const QVariant &item : recent.itemList())
                    list.append(item.toMap().value(QStringLiteral("title")).toString());
            }
            return list;
        };
        const QString off = QStringLiteral("Blur effect turned off");
        const QString night = QStringLiteral("Night Light turned on");
        QCOMPARE(titles(), (QStringList{night, back.proposal.title, off}));
        QVERIFY(!recent.undoLosesNewer(QStringLiteral("p1")));
        QCOMPARE(recent.latestMap().value(QStringLiteral("change")).toString(), QStringLiteral("p1"));

        write("false", "true");
        look(90);
        QCOMPARE(titles().size(), 3);
        QVERIFY(titles().constFirst().contains(QStringLiteral("and 1 more")));
        QVERIFY(recent.undoLosesNewer(QStringLiteral("p1")));
        QCOMPARE(recent.notice(), RecentChanges::undoLosesNewerWords());
        QCOMPARE(recent.itemList().value(1).toMap().value(QStringLiteral("action")).toString(), QString());
        QCOMPARE(recent.latestMap(), QVariantMap());
    }

    void initTestCase()
    {
        // Only ever the test's own home.
        QVERIFY(!qEnvironmentVariable("SPLIT_ROCK_TEST_HOME").isEmpty());
        QCOMPARE(QDir::homePath(), qEnvironmentVariable("SPLIT_ROCK_TEST_HOME"));
        // Nor the Trash on a drive of the computer the test runs on.
        qputenv("SPLIT_ROCK_DRIVES", "/nowhere");
        // With no temporary folder its paths are empty, which is the folder
        // the test runs in, or a script's own default: the real computer's.
        QVERIFY2(QTemporaryDir().isValid(), "No temporary folder could be made.");
    }

    void sizesAreReadAndSaid()
    {
        QCOMPARE(SpaceCleanup::readSize(QStringLiteral("take up 1.5G in the file system.")), qint64(1.5 * 1024 * 1024));
        QCOMPARE(SpaceCleanup::readSize(QStringLiteral("412.5 MiB")), qint64(412.5 * 1024));
        QCOMPARE(SpaceCleanup::readSize(QStringLiteral("nothing")), qint64(-1));
        QCOMPARE(Chore::size(3 * 1024 * 1024 + 300 * 1024), QStringLiteral("3.3 GB"));
        QCOMPARE(Chore::size(500 * 1024), QStringLiteral("500 MB"));
    }

    void spaceListsLeftoversBiggestFirst()
    {
        const SpaceCleanup::Look look = SpaceCleanup::readLook(fixture(QStringLiteral("space-look.txt"))
                                                               + fixture(QStringLiteral("space-unused.txt")));
        QCOMPARE(look.freeKb, qint64(48000000));
        QStringList ids;
        for (const SpaceCleanup::Item &item : look.items)
            ids.append(item.id);
        QCOMPARE(ids, (QStringList{QStringLiteral("pkgcache"), QStringLiteral("journal"), QStringLiteral("cache"),
                                   QStringLiteral("builds"), QStringLiteral("trash"), QStringLiteral("crashes"),
                                   QStringLiteral("orphans"), QStringLiteral("apps")}));
        const auto item = [&look](const QString &id) {
            return *std::find_if(look.items.cbegin(), look.items.cend(), [&id](const auto &i) { return i.id == id; });
        };
        // The copy of the version installed now is never counted.
        QCOMPARE(item(QStringLiteral("pkgcache")).count, 46);
        // 200 MB of logs stay.
        QCOMPARE(item(QStringLiteral("journal")).kb, qint64(1.4 * 1024 * 1024) - 200 * 1024);
        // Parts nothing uses and the trash wait for the person to pick them.
        QVERIFY(!item(QStringLiteral("orphans")).chosen);
        QCOMPARE(item(QStringLiteral("orphans")).list, (QStringList{QStringLiteral("python-pip"), QStringLiteral("qt5-tools")}));
        QVERIFY(!item(QStringLiteral("trash")).chosen);
        QCOMPARE(item(QStringLiteral("trash")).count, 3);
        QCOMPARE(item(QStringLiteral("apps")).list,
                 (QStringList{QStringLiteral("org.kde.Platform"), QStringLiteral("org.freedesktop.Platform")}));
        // Every row says exactly what is in it.
        QCOMPARE(item(QStringLiteral("pkgcache")).list,
                 (QStringList{QStringLiteral("firefox 131.0-1 · 70 MB"), QStringLiteral("kadunce 20261031.r394-1 · 2 MB"),
                              QStringLiteral("lib32-gcc-libs 14.2.1+r134+gab884fffe3fc-1"),
                              QStringLiteral("man-pages 6.19-1 · 6 MB")}));
        // By the names people know: a launcher's, or one known; the rest are
        // the system's own parts, in one line that opens to the full list.
        QStringList entries;
        for (const QVariant &entry : item(QStringLiteral("pkgcache")).entries) {
            const QVariantMap e = entry.toMap();
            entries.append(QStringList{e.value(QStringLiteral("name")).toString(), e.value(QStringLiteral("note")).toString(),
                                       e.value(QStringLiteral("size")).toString(), e.value(QStringLiteral("parts")).toString()}
                               .join(QLatin1Char('|')));
        }
        QCOMPARE(entries, (QStringList{QStringLiteral("Firefox|an older copy|70 MB|"),
                                       QStringLiteral("Manual pages|an older copy|6 MB|"),
                                       QStringLiteral("Kadunce|an older copy|2 MB|"),
                                       QStringLiteral("System parts|1 item||lib32-gcc-libs 14.2.1+r134+gab884fffe3fc-1")}));
        // The oldest finished logs go until the most recent 200 MB is left.
        QCOMPARE(item(QStringLiteral("journal")).list.size(), 2);
        QVERIFY2(item(QStringLiteral("journal")).list.first().startsWith(QStringLiteral("System log · 700 MB · ")),
                 qPrintable(item(QStringLiteral("journal")).list.join(QLatin1Char('|'))));
        QVERIFY(item(QStringLiteral("journal")).list.at(1).startsWith(QStringLiteral("Your apps' log · 600 MB · ")));
        QCOMPARE(item(QStringLiteral("crashes")).list.size(), 2);
        QVERIFY(item(QStringLiteral("crashes")).list.first().startsWith(QStringLiteral("kwin_wayland · 100 MB · ")));
        QVERIFY(item(QStringLiteral("crashes")).list.at(1).startsWith(QStringLiteral("plasma-browser · 50 MB · ")));
        QCOMPARE(item(QStringLiteral("cache")).list,
                 (QStringList{QStringLiteral("mozilla · 572 MB"), QStringLiteral("spotify · 128 MB")}));
        QCOMPARE(item(QStringLiteral("builds")).list, QStringList{QStringLiteral("~/.cache/paru/clone · 512 MB")});
        QCOMPARE(item(QStringLiteral("trash")).list,
                 (QStringList{QStringLiteral("Holiday photos · 195 MB"), QStringLiteral("notes.txt · 4 MB"),
                              QStringLiteral("old draft.odt · 800 KB")}));
        for (const SpaceCleanup::Item &each : look.items)
            QVERIFY2(!each.list.isEmpty(), qPrintable(each.id));
        QVERIFY(item(QStringLiteral("pkgcache")).admin);
        QVERIFY(!item(QStringLiteral("cache")).admin);
        QVERIFY(item(QStringLiteral("cache")).chosen);
        // A drive that doesn't record when a file was opened: age says
        // nothing of use, so clearing them is the person's to pick.
        const SpaceCleanup::Look byAge = SpaceCleanup::readLook(QStringLiteral(
            "@@ cache\n20000000 huggingface/hub/model.bin\n@@ cacheuse\nrw,noatime,compress=zstd:1\n@@ end\n"));
        QCOMPARE(byAge.items.size(), 1);
        QVERIFY(!byAge.items.constFirst().chosen);
        const SpaceCleanup::Look byUse = SpaceCleanup::readLook(QStringLiteral(
            "@@ cache\n20000000 huggingface/hub/model.bin\n@@ cacheuse\nrw,relatime,nodiratime\n@@ end\n"));
        QVERIFY(byUse.items.constFirst().chosen);

        // A name that isn't a package's is never offered.
        QString look2 = fixture(QStringLiteral("space-look.txt")) + fixture(QStringLiteral("space-unused.txt"));
        look2.replace(QStringLiteral("qt5-tools"), QStringLiteral("qt5-tools; rm -rf /"));
        const SpaceCleanup::Look odd = SpaceCleanup::readLook(look2);
        const auto orphans = std::find_if(odd.items.cbegin(), odd.items.cend(), [](const auto &i) { return i.id == QLatin1String("orphans"); });
        QCOMPARE(orphans->list, QStringList{QStringLiteral("python-pip")});
    }

    // The real look, in the test's own home: the trash lists what is in it.
    void theTrashSaysWhatItHolds()
    {
        const QString trash = QDir::homePath() + QStringLiteral("/.local/share/Trash");
        QDir(trash).removeRecursively();
        QVERIFY(write(trash + QStringLiteral("/files/Holiday photos/beach.jpg"), QString(5000, QLatin1Char('x'))));
        QVERIFY(write(trash + QStringLiteral("/files/notes.txt"), QStringLiteral("notes")));
        QVERIFY(write(trash + QStringLiteral("/files/.hidden"), QStringLiteral("h")));
        QVERIFY(write(trash + QStringLiteral("/info/notes.txt.trashinfo"), QStringLiteral("[Trash Info]\n")));
        SpaceCleanup space;
        space.setElevate({});
        space.setAdmin({QStringLiteral("false")});
        space.setYoursScript(QStringLiteral("true"));
        space.check();
        QTRY_VERIFY_WITH_TIMEOUT(space.stage() == QLatin1String("ready") || space.stage() == QLatin1String("nothing"), 60000);
        const QList<SpaceCleanup::Item> items = space.items();
        const auto it = std::find_if(items.cbegin(), items.cend(), [](const auto &i) { return i.id == QLatin1String("trash"); });
        QVERIFY(it != items.cend());
        QCOMPARE(it->count, 3);
        QCOMPARE(it->list.size(), 3);
        QVERIFY2(it->list.first().startsWith(QStringLiteral("Holiday photos · ")), qPrintable(it->list.join(QLatin1Char('|'))));
        QVERIFY(it->list.at(1).startsWith(QStringLiteral("notes.txt · ")));
        QDir(trash).removeRecursively();
    }

    // Emptying the trash empties every drive's, so what a stick's holds is
    // listed too, with the drive it is on.
    void theTrashListsOtherDrivesToo()
    {
        const QString trash = QDir::homePath() + QStringLiteral("/.local/share/Trash");
        QDir(trash).removeRecursively();
        QVERIFY(write(trash + QStringLiteral("/files/notes.txt"), QStringLiteral("notes")));
        QTemporaryDir drives;
        QVERIFY(drives.isValid());
        const QString stick = drives.filePath(QStringLiteral("Blue stick"));
        QVERIFY(write(stick + QStringLiteral("/.Trash-%1/files/old film.mkv").arg(getuid()), QString(300000, QLatin1Char('x'))));
        QVERIFY(write(stick + QStringLiteral("/.Trash-99999/files/someone else's.txt"), QStringLiteral("x")));
        qputenv("SPLIT_ROCK_DRIVES", QFile::encodeName(stick));
        SpaceCleanup space;
        space.setElevate({});
        space.setAdmin({QStringLiteral("false")});
        space.setYoursScript(QStringLiteral("true"));
        space.check();
        QTRY_VERIFY_WITH_TIMEOUT(space.stage() == QLatin1String("ready") || space.stage() == QLatin1String("nothing"), 60000);
        qputenv("SPLIT_ROCK_DRIVES", "/nowhere");
        QDir(trash).removeRecursively();
        const QList<SpaceCleanup::Item> items = space.items();
        const auto it = std::find_if(items.cbegin(), items.cend(), [](const auto &i) { return i.id == QLatin1String("trash"); });
        QVERIFY(it != items.cend());
        QCOMPARE(it->count, 2);
        QCOMPARE(it->detail, QStringLiteral("2 things you deleted. Emptied for good, on every drive."));
        QCOMPARE(it->list.size(), 2);
        QVERIFY2(it->list.first().startsWith(QStringLiteral("old film.mkv on Blue stick · ")), qPrintable(it->list.join(QLatin1Char('|'))));
        QVERIFY(it->list.at(1).startsWith(QStringLiteral("notes.txt · ")));
    }

    // Emptying takes whatever is there by then: something deleted, or a
    // stick plugged in, after the list was shown stops it and is shown.
    void theTrashIsEmptiedOnlyAsListed()
    {
        const QString trash = QDir::homePath() + QStringLiteral("/.local/share/Trash");
        QDir(trash).removeRecursively();
        QVERIFY(write(trash + QStringLiteral("/files/notes.txt"), QStringLiteral("notes")));
        QTemporaryDir drives;
        QVERIFY(drives.isValid());
        const QString stick = drives.filePath(QStringLiteral("Blue stick"));
        qputenv("SPLIT_ROCK_DRIVES", QFile::encodeName(stick));
        const QString late = trash + QStringLiteral("/files/late.txt");
        StandIns standIns;
        const QString emptied = drives.filePath(QStringLiteral("emptied"));
        QVERIFY(standIns.add(QStringLiteral("ktrash6"), QStringLiteral("echo \"$1\" >> '%1'\n").arg(emptied)));
        SpaceCleanup space;
        space.setElevate({});
        space.setAdmin({QStringLiteral("false")});
        space.setYoursScript(QStringLiteral("true"));
        space.setFreeScript(QStringLiteral("echo 1"));
        int written = 0;
        space.setWriteDown([&written](const QString &, const QString &, const QString &, QString *) { return ++written > 0; });
        const auto row = [&space] {
            const QList<SpaceCleanup::Item> items = space.items();
            const auto it = std::find_if(items.cbegin(), items.cend(), [](const auto &i) { return i.id == QLatin1String("trash"); });
            return it == items.cend() ? SpaceCleanup::Item{} : *it;
        };
        const auto onlyTheTrash = [&space] {
            for (const SpaceCleanup::Item &item : space.items())
                space.choose(item.id, item.id == QLatin1String("trash"));
        };
        space.check();
        QTRY_COMPARE_WITH_TIMEOUT(space.stage(), QStringLiteral("ready"), 60000);
        QCOMPARE(row().count, 1);

        // A stick plugged in since.
        QVERIFY(write(stick + QStringLiteral("/.Trash-%1/files/old film.mkv").arg(getuid()), QStringLiteral("x")));
        onlyTheTrash();
        space.start();
        QVERIFY(space.busy());
        QTRY_COMPARE(space.stage(), QStringLiteral("ready"));
        QVERIFY(space.listChanged().contains(QStringLiteral("nothing was cleared")));
        QCOMPARE(row().count, 2);
        QVERIFY(row().list.join(QLatin1Char('|')).contains(QStringLiteral("old film.mkv on Blue stick")));
        QVERIFY(!row().chosen);
        QVERIFY(!QFile::exists(emptied));
        QCOMPARE(written, 0);

        // A file deleted while the password was asked for: the rest is
        // cleared and the trash is left.
        space.setLookScript(QStringLiteral("printf '@@ crashes\\n5 1 core.app.1\\n@@ trashplaces\\n%s\\n@@ trash\\n4 1\\n@@ end\\n' '%1'")
                                .arg(trash + QStringLiteral("/files/notes.txt")));
        QVERIFY(QDir(stick).removeRecursively());
        const QString admin = drives.filePath(QStringLiteral("admin"));
        QVERIFY(write(admin, QStringLiteral("#!/bin/sh\n[ \"$1\" = free-space ] && echo x > '%1'\nexit 0\n").arg(late)));
        QVERIFY(QFile(admin).setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        space.setAdmin({admin});
        space.close();
        space.check();
        QTRY_COMPARE(space.stage(), QStringLiteral("ready"));
        QVERIFY(space.listChanged().isEmpty());
        space.choose(QStringLiteral("trash"), true);
        space.choose(QStringLiteral("crashes"), true);
        space.start();
        QTRY_COMPARE(space.stage(), QStringLiteral("done"));
        QVERIFY2(QFile::exists(late), "the admin stand-in ran");
        QVERIFY2(space.heldBack().contains(QStringLiteral("The Trash was left")), qPrintable(space.heldBack()));
        QVERIFY(!QFile::exists(emptied));

        // As listed, less one put back meanwhile: emptied.
        space.setAdmin({QStringLiteral("true")});
        space.setLookScript(QStringLiteral("printf '@@ trashplaces\\n%s\\n%s\\n@@ trash\\n4 2\\n@@ end\\n' '%1' '%2'")
                                .arg(trash + QStringLiteral("/files/notes.txt"), late));
        QVERIFY(QFile::remove(late));
        space.close();
        space.check();
        QTRY_COMPARE(space.stage(), QStringLiteral("ready"));
        space.choose(QStringLiteral("trash"), true);
        space.start();
        QTRY_COMPARE(space.stage(), QStringLiteral("done"));
        QVERIFY(QFile::exists(emptied));
        QCOMPARE(written, 2);
        qputenv("SPLIT_ROCK_DRIVES", "/nowhere");
        QDir(trash).removeRecursively();
    }

    void spaceCountsUnfinishedDownloads()
    {
        // Folders pacman left from downloads it never finished, which
        // paccache doesn't count; a name that isn't one is never offered.
        const SpaceCleanup::Look look = SpaceCleanup::readLook(QStringLiteral(
            "@@ pkgcache\npartial 2048 download-AbC123\npartial -1 download-XyZ789\npartial 10 ../etc\n"));
        QCOMPARE(look.items.size(), 1);
        const SpaceCleanup::Item item = look.items.first();
        QCOMPARE(item.id, QStringLiteral("pkgcache"));
        QCOMPARE(item.count, 2);
        QCOMPARE(item.kb, qint64(2048));
        QCOMPARE(item.list, QStringList{QStringLiteral("Unfinished downloads · 2 items")});
        const QVariantMap entry = item.entries.value(0).toMap();
        QCOMPARE(entry.value(QStringLiteral("name")).toString(), QStringLiteral("Unfinished downloads"));
        QCOMPARE(entry.value(QStringLiteral("note")).toString(), QStringLiteral("2 items"));
        // With nothing else in the row, it is named for them.
        QCOMPARE(item.title, QStringLiteral("Unfinished app downloads"));
        // None of them readable: no size, never 0 KB.
        const SpaceCleanup::Look closed = SpaceCleanup::readLook(QStringLiteral("@@ pkgcache\npartial -1 download-AbC123\n"));
        QCOMPARE(closed.items.value(0).kb, qint64(-1));
    }

    void spaceLooksForUnfinishedDownloads()
    {
        // The look's own lines, run on folders as pacman leaves them.
        QTemporaryDir pkgcache;
        const auto folder = [&pkgcache](const QString &name, const QString &age) {
            const QString path = pkgcache.filePath(name);
            write(path + QStringLiteral("/part.pkg.tar.zst.part"), QString(4096, QLatin1Char('x')));
            QProcess::execute(QStringLiteral("touch"), {QStringLiteral("-d"), age, path});
            return path;
        };
        folder(QStringLiteral("download-Open01"), QStringLiteral("2 hours ago"));
        const QString closed = folder(QStringLiteral("download-Shut02"), QStringLiteral("2 hours ago"));
        folder(QStringLiteral("download-Fresh3"), QStringLiteral("now"));
        // pacman's download user keeps its folders closed to the person.
        QVERIFY(QFile::setPermissions(closed, QFileDevice::Permissions()));
        const auto reopen = qScopeGuard([&closed] { QFile::setPermissions(closed, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner); });
        const auto look = [&pkgcache](const QString &lock) {
            QProcess sh;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("SPLIT_ROCK_PKGCACHE"), pkgcache.path());
            env.insert(QStringLiteral("SPLIT_ROCK_DBLOCK"), lock);
            sh.setProcessEnvironment(env);
            sh.start(QStringLiteral("sh"), {QStringLiteral("-c"), SpaceCleanup::unfinishedDownloadsScript()});
            sh.waitForFinished();
            QStringList lines = QString::fromUtf8(sh.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            // By folder name, the line's last word.
            std::sort(lines.begin(), lines.end(), [](const QString &a, const QString &b) {
                return a.section(QLatin1Char(' '), 2) < b.section(QLatin1Char(' '), 2);
            });
            return lines;
        };
        const QStringList lines = look(pkgcache.filePath(QStringLiteral("no-db.lck")));
        QCOMPARE(lines.size(), 2);
        QVERIFY2(lines.at(0).startsWith(QStringLiteral("partial ")) && lines.at(0).endsWith(QStringLiteral(" download-Open01"))
                     && !lines.at(0).startsWith(QStringLiteral("partial -1 ")),
                 qPrintable(lines.join(QLatin1Char('|'))));
        // A folder that can't be looked into has no size, not 0 (as root,
        // which reads every folder, it has one).
        if (::geteuid() != 0)
            QCOMPARE(lines.at(1), QStringLiteral("partial -1 download-Shut02"));
        else
            QVERIFY(lines.at(1).endsWith(QStringLiteral(" download-Shut02")));
        // While pacman holds its lock, none.
        QVERIFY(write(pkgcache.filePath(QStringLiteral("db.lck")), QString()));
        QVERIFY(look(pkgcache.filePath(QStringLiteral("db.lck"))).isEmpty());
    }

    void spaceClearsWhatIsChosen()
    {
        // Old and new cache files in the test's own home.
        const QString cache = QDir::homePath() + QStringLiteral("/.cache");
        QVERIFY(write(cache + QStringLiteral("/someapp/old.bin"), QStringLiteral("old")));
        QVERIFY(write(cache + QStringLiteral("/someapp/new.bin"), QStringLiteral("new")));
        QVERIFY(write(cache + QStringLiteral("/paru/clone/demo/PKGBUILD"), QStringLiteral("x")));
        QVERIFY(QProcess::execute(QStringLiteral("touch"), {QStringLiteral("-a"), QStringLiteral("-d"), QStringLiteral("40 days ago"),
                                                           cache + QStringLiteral("/someapp/old.bin")}) == 0);

        // The administrator's real job, with what it runs stood in for.
        StandIns standIns;
        // Two old copies, one of them the version installed now.
        QTemporaryDir pkgcache;
        const QString old = pkgcache.filePath(QStringLiteral("firefox-131.0-1-x86_64.pkg.tar.zst"));
        const QString inUse = pkgcache.filePath(QStringLiteral("kadunce-20261101.r409-1-x86_64.pkg.tar.zst"));
        QVERIFY(write(old, QStringLiteral("x")) && write(old + QStringLiteral(".sig"), QStringLiteral("s")));
        QVERIFY(write(inUse, QStringLiteral("x")));
        // A download pacman never finished, with pacman not running.
        const QString unfinished = pkgcache.filePath(QStringLiteral("download-AbC123"));
        QVERIFY(write(unfinished + QStringLiteral("/firefox-132.0-1-x86_64.pkg.tar.zst.part"), QStringLiteral("x")));
        QVERIFY(QProcess::execute(QStringLiteral("touch"), {QStringLiteral("-d"), QStringLiteral("2 hours ago"), unfinished}) == 0);
        // One touched in the last hour may be a download still going.
        const QString going = pkgcache.filePath(QStringLiteral("download-Going1"));
        QVERIFY(write(going + QStringLiteral("/kadunce.pkg.tar.zst.part"), QStringLiteral("x")));
        qputenv("SPLIT_ROCK_ADMIN_PKGCACHE", pkgcache.path().toUtf8());
        qputenv("SPLIT_ROCK_ADMIN_DBLOCK", pkgcache.filePath(QStringLiteral("no-db.lck")).toUtf8());
        QVERIFY(standIns.add(QStringLiteral("paccache"), QStringLiteral(
            "case $1 in -dvk1) echo '==> candidate packages:'; echo '%1'; echo '%2' ;; esac\n").arg(old, inUse)));
        QVERIFY(standIns.add(QStringLiteral("snapper"), QStringLiteral("exit 1\n")));
        QVERIFY(standIns.add(QStringLiteral("pacman"), QStringLiteral(
            "case $1 in -Qdtq) echo python-pip ;; -Q) echo 'kadunce 20261101.r409-1' ;; *) echo \"pacman $*\" ;; esac\n")));
        SpaceCleanup space;
        space.setElevate({});
        space.setAdmin(adminInSource());
        space.setLookScript(printing(QStringLiteral("space-look.txt")));
        space.setYoursScript(printing(QStringLiteral("yours-look.txt")));
        space.setFreeScript(QStringLiteral("echo 49048576"));
        QStringList written;
        space.setWriteDown([&written](const QString &id, const QString &title, const QString &undo, QString *) {
            written << id << title << undo;
            return true;
        });
        bool reported = false;
        space.setReport([&reported](const QString &, bool ok, const QString &, const QString &) { reported = ok; });

        space.check();
        QTRY_COMPARE(space.stage(), QStringLiteral("ready"));
        QVERIFY(space.needsPassword());
        // How much room the apps the person added take, for Your apps' row;
        // never one of the things cleared.
        QCOMPARE(space.yoursKb(), qint64(13997976));
        QCOMPARE(space.yoursSize(), QStringLiteral("13 GB"));
        // Only the person's own and the old copies; nothing of the real
        // computer's runs as the test.
        space.choose(QStringLiteral("journal"), false);
        space.choose(QStringLiteral("crashes"), false);
        space.choose(QStringLiteral("apps"), false);
        space.choose(QStringLiteral("orphans"), true);
        // Where restore points can't be counted with no password, none are
        // offered.
        const QList<SpaceCleanup::Item> items = space.items();
        QVERIFY(std::none_of(items.cbegin(), items.cend(),
                             [](const SpaceCleanup::Item &i) { return i.id == QLatin1String("restores"); }));
        space.start();
        QCOMPARE(space.stage(), QStringLiteral("clearing"));
        space.close();
        QCOMPARE(space.stage(), QStringLiteral("clearing"));
        QTRY_COMPARE(space.stage(), QStringLiteral("done"));
        QVERIFY(reported);
        QCOMPARE(space.freed(), QStringLiteral("1.0 GB"));
        QVERIFY(written.value(1).startsWith(QStringLiteral("Freed up space: ")));
        QVERIFY(written.value(2).contains(QStringLiteral("python-pip")));
        // The jobs, then of the parts the person saw only those still unused.
        // Old copies go, with their signatures; the copy of the version
        // installed now stays.
        QVERIFY2(space.log().contains(QStringLiteral("removed firefox-131.0-1-x86_64.pkg.tar.zst")), qPrintable(space.log()));
        QVERIFY(!QFile::exists(old) && !QFile::exists(old + QStringLiteral(".sig")));
        QVERIFY(QFile::exists(inUse));
        QVERIFY2(space.log().contains(QStringLiteral("removed download-AbC123")), qPrintable(space.log()));
        QVERIFY(!QFileInfo::exists(unfinished));
        QVERIFY(QFileInfo::exists(going));
        qunsetenv("SPLIT_ROCK_ADMIN_PKGCACHE");
        qunsetenv("SPLIT_ROCK_ADMIN_DBLOCK");
        QVERIFY2(space.log().contains(QStringLiteral("pacman -Rn --noconfirm --noprogressbar --color never -- python-pip\n")),
                 qPrintable(space.log()));
        // Unused for a month goes; the rest, and community build files kept
        // until chosen, stay.
        QVERIFY(!QFile::exists(cache + QStringLiteral("/someapp/old.bin")));
        QVERIFY(QFile::exists(cache + QStringLiteral("/someapp/new.bin")));
        QVERIFY(!QFile::exists(cache + QStringLiteral("/paru/clone")));
        QDir(cache).removeRecursively();
    }

    void onlyALockLeftBehindIsCleared()
    {
        QTemporaryDir dir;
        const QString lock = dir.filePath(QStringLiteral("db.lck"));
        const auto job = [&lock](const QStringList &arguments = {}) {
            QProcess p;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_DBLOCK"), lock);
            p.setProcessEnvironment(env);
            p.start(adminInSource().first(), QStringList{QStringLiteral("clear-lock")} + arguments);
            p.closeWriteChannel();
            return p.waitForFinished(20000) ? p.exitCode() : -1;
        };
        StandIns standIns;
        QVERIFY(standIns.add(QStringLiteral("pgrep"), QStringLiteral("exit 0\n")));
        QCOMPARE(job(), 0);
        QVERIFY(write(lock, QString()));
        QCOMPARE(job({QStringLiteral("now")}), 2);
        // A package manager is at work.
        QCOMPARE(job(), 2);
        QVERIFY(standIns.add(QStringLiteral("pgrep"), QStringLiteral("exit 1\n")));
        // None by a name it knows, yet something holds the lock open.
        QFile held(lock);
        QVERIFY(held.open(QIODevice::ReadOnly));
        QCOMPARE(job(), 2);
        QVERIFY(QFile::exists(lock));
        held.close();
        QCOMPARE(job(), 0);
        QVERIFY(!QFile::exists(lock));

        // Looking around in a restore point, the lock came with it and stays,
        // and nothing is installed; one kept for good can be written to.
        qputenv("SPLIT_ROCK_ADMIN_CMDLINE", dir.filePath(QStringLiteral("cmdline")).toUtf8());
        QVERIFY(write(dir.filePath(QStringLiteral("cmdline")), QStringLiteral("rw rootflags=subvol=/@snapshots/7/snapshot\n")));
        QVERIFY(standIns.add(QStringLiteral("pacman"), QStringLiteral("echo ran >> '%1'\n").arg(dir.filePath(QStringLiteral("ran")))));
        const auto change = [](const QStringList &arguments, QString *output) {
            QProcess p;
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(adminInSource().first(), arguments);
            p.closeWriteChannel();
            const bool ended = p.waitForFinished(20000);
            *output = QString::fromUtf8(p.readAll());
            return ended ? p.exitCode() : -1;
        };
        for (const QString &root : {QStringLiteral("echo ro=true\n"), QStringLiteral("exit 1\n")}) {
            QVERIFY(standIns.add(QStringLiteral("btrfs"), root));
            QVERIFY(write(lock, QString()));
            QCOMPARE(job(), 2);
            QVERIFY(QFile::exists(lock));
            const QString name = QStringLiteral("Split Rock");
            for (const QStringList &asked : {QStringList{QStringLiteral("update"), name, QStringLiteral("0")},
                                             QStringList{QStringLiteral("update-rest"), name, QStringLiteral("0"), QStringLiteral("qt6-base")},
                                             QStringList{QStringLiteral("install"), name, QStringLiteral("0"), QStringLiteral("kcalc")},
                                             QStringList{QStringLiteral("remove"), name, QStringLiteral("0"), QStringLiteral("kcalc")},
                                             QStringList{QStringLiteral("appstore"), name, QStringLiteral("0")},
                                             QStringList{QStringLiteral("restore-repair")}}) {
                QString output;
                QCOMPARE(change(asked, &output), 2);
                QVERIFY2(Chore::whyFailed(output, 2, QString()).contains(QStringLiteral("started from a restore point")), qPrintable(output));
            }
            QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("ran"))));
        }
        QVERIFY(standIns.add(QStringLiteral("btrfs"), QStringLiteral("echo ro=false\n")));
        QCOMPARE(job(), 0);
        QVERIFY(!QFile::exists(lock));
        qunsetenv("SPLIT_ROCK_ADMIN_CMDLINE");

        // Older than this start of the computer: the app store's service,
        // which only waits, isn't asked about.
        QVERIFY(write(lock, QString()));
        QVERIFY(held.open(QIODevice::ReadWrite));
        QVERIFY(held.setFileTime(QDateTime::fromSecsSinceEpoch(1000), QFileDevice::FileModificationTime));
        held.close();
        QVERIFY(standIns.add(QStringLiteral("pgrep"), QStringLiteral("case \"$2\" in *packagekitd*) exit 0 ;; esac\nexit 1\n")));
        QCOMPARE(job(), 0);
        QVERIFY(!QFile::exists(lock));
    }

    // pacman takes its last steps only for what the run that reaches them put
    // in, so what a cut-off update had put in goes in again.
    void aCutOffUpdateIsFinished()
    {
        QTemporaryDir dir;
        const QString lock = dir.filePath(QStringLiteral("db.lck"));
        const QString note = dir.filePath(QStringLiteral("state/cut-off-update"));
        const QString ran = dir.filePath(QStringLiteral("ran"));
        const auto job = [&dir, &lock](const QStringList &arguments) {
            QProcess p;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_DBLOCK"), lock);
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_STATE"), dir.filePath(QStringLiteral("state")));
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_LOGS"), dir.path());
            p.setProcessEnvironment(env);
            p.start(adminInSource().first(), arguments);
            p.closeWriteChannel();
            return p.waitForFinished(20000) ? p.exitCode() : -1;
        };
        const auto asked = [&ran] {
            QFile file(ran);
            const QString said = file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
            file.close();
            file.remove();
            return said.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        };
        StandIns standIns;
        QVERIFY(standIns.add(QStringLiteral("pgrep"), QStringLiteral("exit 1\n")));
        // mine was built here, so no list has it; gone is in the lists no more.
        const auto pacman = [&](int changes) {
            return standIns.add(QStringLiteral("pacman"),
                                QStringLiteral("case \"$1\" in\n-Qq) printf 'linux\\nmine\\nqt6-base\\nold\\n' ;;\n"
                                               "-Slq) printf 'linux\\nold\\nqt6-base\\nkcalc\\n' ;;\n-Sup) echo kcalc ;;\n"
                                               "*) echo \"$*\" >> '%1'; [ \"$1\" = -Sy ] || exit %2 ;;\nesac\n").arg(ran).arg(changes));
        };
        QVERIFY(pacman(1));
        const qint64 began = QDateTime::currentSecsSinceEpoch() - 60;
        const auto cutOff = [&] {
            QFile file(lock);
            return write(lock, QString()) && file.open(QIODevice::ReadWrite)
                && file.setFileTime(QDateTime::fromSecsSinceEpoch(began), QFileDevice::FileModificationTime);
        };
        const auto package = [&dir](const QString &name, qint64 when) {
            return QDir().mkpath(dir.filePath(QStringLiteral("local/%1-1-1").arg(name)))
                && write(dir.filePath(QStringLiteral("local/%1-1-1/desc").arg(name)),
                         QStringLiteral("%NAME%\n%1\n\n%VERSION%\n1-1\n\n%INSTALLDATE%\n%2\n\n%SIZE%\n%2\n").arg(name).arg(when));
        };
        QVERIFY(package(QStringLiteral("linux"), began + 5) && package(QStringLiteral("mine"), began + 6)
                // No list has a capital letter, and this one is the last by name.
                && package(QStringLiteral("zz-Thing"), began + 6)
                && package(QStringLiteral("qt6-base"), began + 7) && package(QStringLiteral("old"), began - 9000));
        const QString stamp = QDateTime::fromSecsSinceEpoch(began + 1).toUTC().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss")) + QStringLiteral("+0000");
        QVERIFY(write(dir.filePath(QStringLiteral("pacman.log")),
                      QStringLiteral("[%1] [PACMAN] Running 'pacman -Su --ignore kwin,plasma-workspace --noconfirm'\n"
                                     "[%1] [PACMAN] starting full system upgrade\n").arg(stamp)));
        const QString name = QStringLiteral("Split Rock");
        const QStringList putRight{QStringLiteral("clear-lock"), name, QStringLiteral("0")};
        const QString tail = QStringLiteral(" --noconfirm --noprogressbar --color never -- linux qt6-base");

        // The lock goes and the rest stops: what was put in stays written down.
        QVERIFY(cutOff());
        QCOMPARE(job(putRight), 1);
        QVERIFY(!QFile::exists(lock));
        QCOMPARE(asked(), QStringList{QStringLiteral("-Su --ignore kwin,plasma-workspace") + tail});
        QVERIFY(QFile::exists(note));

        // The next update takes it along, without what is held back.
        QCOMPARE(job({QStringLiteral("update"), name, QStringLiteral("0")}), 1);
        QCOMPARE(asked().constLast(), QStringLiteral("-Su") + tail);
        QCOMPARE(job({QStringLiteral("update-rest"), name, QStringLiteral("0"), QStringLiteral("qt6-base")}), 1);
        QCOMPARE(asked().constLast(), QStringLiteral("-Su --ignore qt6-base --noconfirm --noprogressbar --color never -- linux"));
        QVERIFY(QFile::exists(note));

        // Put right once more, with no lock left to clear.
        QVERIFY(pacman(0));
        QCOMPARE(job(putRight), 0);
        QCOMPARE(asked(), QStringList{QStringLiteral("-Su --ignore kwin,plasma-workspace") + tail});
        QVERIFY(!QFile::exists(note));
        // Nothing is left to finish, and an update is the plain one again.
        QCOMPARE(job(putRight), 0);
        QVERIFY(asked().isEmpty());
        QCOMPARE(job({QStringLiteral("update"), name, QStringLiteral("0")}), 0);
        QCOMPARE(asked(), QStringList{QStringLiteral("-Syu --noconfirm --noprogressbar --color never")});

        // Cut off in one install, not a whole update: only that goes in again.
        QVERIFY(write(dir.filePath(QStringLiteral("pacman.log")), QString()));
        QVERIFY(cutOff());
        QCOMPARE(job(putRight), 0);
        QCOMPARE(asked(), QStringList{QStringLiteral("-S") + tail});

        // Cut off before anything went in: the lock alone.
        for (const QString &one : {QStringLiteral("linux"), QStringLiteral("mine"), QStringLiteral("qt6-base"), QStringLiteral("zz-Thing")})
            QVERIFY(package(one, began - 1));
        QVERIFY(cutOff());
        QCOMPARE(job(putRight), 0);
        QVERIFY(!QFile::exists(lock) && asked().isEmpty() && !QFile::exists(note));
        QVERIFY(!QFile::exists(note + QStringLiteral(".names")));
    }

    // The administrator's jobs take only their checked arguments: anything
    // else is refused before a thing runs.
    void theAdministratorTakesOnlyItsNamedJobs()
    {
        StandIns standIns;
        const QString ran = standIns.path() + QStringLiteral("/ran");
        for (const char *tool : {"pacman", "snapper", "paccache", "journalctl", "find", "makepkg", "git", "systemctl", "flatpak", "sleep"})
            QVERIFY(standIns.add(QString::fromLatin1(tool), QStringLiteral("echo \"$0 $*\" >> '%1'\n").arg(ran)));
        QTemporaryDir logs;
        const auto job = [&logs](const QStringList &arguments) {
            QProcess p;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_LOGS"), logs.path());
            p.setProcessEnvironment(env);
            p.start(adminInSource().first(), arguments);
            p.closeWriteChannel();
            if (!p.waitForFinished(20000))
                return -1;
            return p.exitCode();
        };
        const QString name = QStringLiteral("Split Rock");
        const QString head = QStringLiteral("0123456789abcdef0123456789abcdef01234567");
        const QList<QStringList> refused{
            {},
            {QStringLiteral("sh"), QStringLiteral("-c"), QStringLiteral("id")},
            {QStringLiteral("update")},
            {QStringLiteral("update"), name, QStringLiteral("2")},
            {QStringLiteral("update"), QStringLiteral("Anyone"), QStringLiteral("1")},
            {QStringLiteral("update"), name, QStringLiteral("1"), QStringLiteral("--overwrite=*")},
            {QStringLiteral("install"), name, QStringLiteral("1"), QStringLiteral("--config=/tmp/x")},
            {QStringLiteral("install"), name, QStringLiteral("1"), QStringLiteral("vlc;id")},
            {QStringLiteral("install"), name, QStringLiteral("1"), QStringLiteral("vlc id")},
            {QStringLiteral("install"), name, QStringLiteral("1"), QStringLiteral("vlc\nid")},
            {QStringLiteral("install"), name, QStringLiteral("1"), QStringLiteral("VLC")},
            {QStringLiteral("install"), name, QStringLiteral("1"), QStringLiteral("$(id)")},
            {QStringLiteral("install"), name, QStringLiteral("1"), QStringLiteral("vlc"), QStringLiteral("gimp")},
            {QStringLiteral("remove"), name, QStringLiteral("1"), QStringLiteral(".hidden")},
            // What the system runs on is never removed, asked for directly.
            {QStringLiteral("remove"), name, QStringLiteral("1"), QStringLiteral("konsole")},
            {QStringLiteral("remove"), name, QStringLiteral("1"), QStringLiteral("plasma-workspace")},
            {QStringLiteral("kept")},
            {QStringLiteral("kept"), QStringLiteral("vlc;id")},
            {QStringLiteral("free-space"), name, QStringLiteral("1"), QStringLiteral("everything")},
            {QStringLiteral("free-space"), name, QStringLiteral("1"), QStringLiteral("--"), QStringLiteral("-dd")},
            {QStringLiteral("unused"), QStringLiteral("cmake")},
            {QStringLiteral("restore-list"), QStringLiteral("now")},
            {QStringLiteral("restore-undo"), QStringLiteral("8"), QStringLiteral("7")},
            {QStringLiteral("restore-undo"), QStringLiteral("0"), QStringLiteral("7")},
            {QStringLiteral("restore-undo"), QStringLiteral("1"), QStringLiteral("2..9")},
            {QStringLiteral("restore-keep")},
            {QStringLiteral("restore-keep"), QStringLiteral("0")},
            {QStringLiteral("restore-keep"), QStringLiteral("7;id")},
            // Not started from one.
            {QStringLiteral("restore-keep"), QStringLiteral("7")},
            // The job that built a community recipe is gone: asked for just
            // as it used to be, it is refused like any job there never was.
            {QStringLiteral("community"), name, QStringLiteral("1"), logs.path(), head, QStringLiteral("--"),
             QStringLiteral("demo")},
            {QStringLiteral("start-service")},
            {QStringLiteral("start-service"), QStringLiteral("bluetooth")},
            {QStringLiteral("start-service"), QStringLiteral("--all")},
            {QStringLiteral("start-service"), QStringLiteral("-x.service")},
            {QStringLiteral("start-service"), QStringLiteral("x;id.service")},
            {QStringLiteral("start-service"), QStringLiteral("a.service"), QStringLiteral("b.service")},
            {QStringLiteral("flatpak-back"), QStringLiteral("org.mozilla.firefox")},
            {QStringLiteral("flatpak-back"), QStringLiteral("org.mozilla.firefox"), QStringLiteral("abc")},
            {QStringLiteral("flatpak-back"), QStringLiteral("org.mozilla.firefox"), head},
            {QStringLiteral("flatpak-back"), QStringLiteral("--system"), head + head.left(24)},
            {QStringLiteral("flatpak-back"), QStringLiteral("firefox"), head + head.left(24)},
            {QStringLiteral("flatpak-back"), QStringLiteral("org..x.y"), head + head.left(24)},
            {QStringLiteral("appstore")},
            {QStringLiteral("appstore"), name},
            {QStringLiteral("appstore"), name, QStringLiteral("2")},
            {QStringLiteral("appstore"), QStringLiteral("Anyone"), QStringLiteral("1")},
            {QStringLiteral("appstore"), name, QStringLiteral("1"), QStringLiteral("vlc")},
        };
        for (const QStringList &arguments : refused)
            QVERIFY2(job(arguments) == 2, qPrintable(arguments.join(QLatin1Char('|'))));
        QVERIFY2(!QFile::exists(ran), qPrintable(QStringLiteral("something ran")));

        // The ones it was made for do run.
        QCOMPARE(job({QStringLiteral("install"), name, QStringLiteral("0"), QStringLiteral("lib32-gcc-libs")}), 0);
        QCOMPARE(job({QStringLiteral("restore-undo"), QStringLiteral("7"), QStringLiteral("8")}), 0);
        QCOMPARE(job({QStringLiteral("start-service"), QStringLiteral("bluetooth.service")}), 0);
        QCOMPARE(job({QStringLiteral("flatpak-back"), QStringLiteral("org.mozilla.firefox"), head + head.left(24)}), 0);
        QFile file(ran);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString said = QString::fromUtf8(file.readAll());
        QVERIFY2(said.contains(QStringLiteral("pacman -S --needed --noconfirm --noprogressbar --color never -- lib32-gcc-libs")),
                 qPrintable(said));
        QVERIFY(said.contains(QStringLiteral("snapper -c root undochange 7..8")));
        QVERIFY2(said.contains(QStringLiteral("systemctl is-failed --quiet -- bluetooth.service")), qPrintable(said));
        QVERIFY(said.contains(QStringLiteral("systemctl restart -- bluetooth.service")));
        QVERIFY(said.contains(QStringLiteral("flatpak update --system -y --noninteractive --commit=%1 -- org.mozilla.firefox")
                                  .arg(head + head.left(24))));
    }

    // Lists newer than the system, as after an update that failed once they
    // were fetched: an app is unpacked to one side first, and one that
    // couldn't open is not installed; the rest install as always.
    void anAppThatCouldNotOpenIsNotInstalled()
    {
        StandIns standIns;
        const QString ran = standIns.path() + QStringLiteral("/ran");
        const QString holding = standIns.path() + QStringLiteral("/holding");
        QVERIFY(standIns.add(QStringLiteral("pacman"), QStringLiteral(
            "eval last=\\${$#}\n"
            "case $1 in\n"
            "-Qu) echo 'qt6-base 6.11.2-3 -> 6.12.1-2'; echo 'nodejs 26.8.1-2 -> 26.15.1-1 [ignored]' ;;\n"
            "-Sp) case $* in *%l*) echo \"file:///cache/$last\" ;; *) echo \"$last\"; [ \"$last\" != pulls-node ] || echo nodejs ;; esac ;;\n"
            "-Sup) [ -e '%2' ] && echo \":: installing qt6-base (6.12.1-2) breaks dependency 'qt6-base=6.11.2' required by kadunce\" ;;\n"
            "-Sw) ;;\n"
            "-Qqo) echo qt6-base ;;\n"
            "*) echo \"pacman $*\" >> '%1' ;;\n"
            "esac\n").arg(ran, holding)));
        QVERIFY(standIns.add(QStringLiteral("pactree"), QStringLiteral("eval last=\\${$#}\necho \"$last\"\n[ \"$last\" = tree ] || echo qt6-base\n")));
        // Unpacks a program of the package's name.
        QVERIFY(standIns.add(QStringLiteral("bsdtar"), QStringLiteral(
            "case $2 in */huge) echo 'usr/bin/huge: Write failed: No space left on device' >&2; exit 1 ;; */torn) exit 1 ;; esac\n"
            "mkdir -p \"$4/usr/bin\"; printf '\\177ELF' > \"$4/usr/bin/${2##*/}\"; chmod +x \"$4/usr/bin/${2##*/}\"\n")));
        // The path to the package's libraries reaches the loader alone, as an
        // argument: in the environment, every tool here would load them.
        QVERIFY(standIns.add(QStringLiteral("loader"), QStringLiteral(
            "[ -z \"${LD_LIBRARY_PATH-}\" ] || { echo \"$0: version leaked not found (required by leak)\"; exit; }\n"
            "[ \"$1\" = --verify ] || [ \"$STAND_IN_TRACE\" = 1 ] || { echo \"version untraced not found\"; exit; }\n"
            "[ \"$1\" = --verify ] && exit 0\n"
            "case $3 in\n"
            "*/kcalc) echo \"$3: /usr/lib/libQt6Core.so.6: version \\`Qt_6.12' not found (required by $3)\" ;;\n"
            "*/extras) echo 'libgd.so.3 => not found'; echo \"undefined symbol: gdImageLine ($3)\" ;;\n"
            "esac\n")));
        for (const char *tool : {"snapper", "systemd-inhibit"})
            QVERIFY(standIns.add(QString::fromLatin1(tool), QStringLiteral("exit 1\n")));
        QTemporaryDir etc;
        QTemporaryDir logs;
        QString said;
        const auto install = [&](const QString &package) {
            QFile::remove(ran);
            QProcess p;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_LOGS"), logs.path());
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_ETC"), etc.path());
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_LOADER"), standIns.path() + QStringLiteral("/loader"));
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_TRACE"), QStringLiteral("STAND_IN_TRACE"));
            p.setProcessEnvironment(env);
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(adminInSource().first(), {QStringLiteral("install"), QStringLiteral("Split Rock"), QStringLiteral("0"), package});
            p.closeWriteChannel();
            if (!p.waitForFinished(20000))
                return -1;
            said = QString::fromUtf8(p.readAll());
            return p.exitCode();
        };
        // No room, or a package that won't unpack: said, never passed.
        QCOMPARE(install(QStringLiteral("huge")), 2);
        QVERIFY(!QFile::exists(ran));
        QVERIFY2(Chore::whyFailed(said, 2, QString()).contains(QStringLiteral("enough free space to check")), qPrintable(said));
        QCOMPARE(install(QStringLiteral("torn")), 2);
        QVERIFY(!QFile::exists(ran));
        QVERIFY2(Chore::whyFailed(said, 2, QString()).contains(QStringLiteral("couldn't be checked")), qPrintable(said));
        const auto why = [&said] { return Chore::whyFailed(said, 2, QStringLiteral("Installing KCalc")); };
        QCOMPARE(install(QStringLiteral("kcalc")), 2);
        QVERIFY2(said.contains(QStringLiteral("refused: update first: /usr/bin/kcalc: ")), qPrintable(said));
        QVERIFY(!QFile::exists(ran));
        QVERIFY2(why().contains(QStringLiteral("Update this computer, then try again")), qPrintable(why()));
        // It would bring one of the system's own parts forward alone.
        QCOMPARE(install(QStringLiteral("pulls-node")), 2);
        QVERIFY(!QFile::exists(ran));
        // Needs nothing that waits; and one that opens, short of an extra.
        for (const char *opens : {"tree", "clock", "extras"}) {
            QCOMPARE(install(QString::fromLatin1(opens)), 0);
            QVERIFY(QFile::exists(ran));
        }
        // Updating can't bring what Shuffle holds back: that is said, with
        // what can be done now.
        QVERIFY(write(holding, QString()));
        QCOMPARE(install(QStringLiteral("kcalc")), 2);
        QVERIFY2(said.contains(QStringLiteral("refused: held back by kadunce: ")), qPrintable(said));
        QVERIFY2(why().contains(QStringLiteral("waiting for Shuffle's matching build")), qPrintable(why()));
        QVERIFY(why().contains(QStringLiteral("Flathub")));
        QVERIFY(!why().contains(QStringLiteral("then try again")));
    }

    // A change that should have a restore point stops before it changes
    // anything when none can be taken; the person can say to go on without
    // one, or repair them. A computer that never took them isn't stopped.
    // OpenSSH 10.6 prints sshd -T's names in mixed case (0.2.test2, R6).
    void remoteLoginReadsTheServersAnswerInAnyCase()
    {
        StandIns standIns;
        QTemporaryDir dir;
        const QString ran = dir.filePath(QStringLiteral("ran"));
        QVERIFY(write(dir.filePath(QStringLiteral("units/sshd.service")), QStringLiteral("[Unit]\n")));
        QVERIFY(write(dir.filePath(QStringLiteral("etc/ssh/sshd_config")), QStringLiteral("Include /etc/ssh/sshd_config.d/*.conf\n")));
        // What the file says is what the server does.
        QVERIFY(standIns.add(QStringLiteral("sshd"), QStringLiteral(
            "[ \"$1\" = -T ] || exit 0\nf='%1'\n"
            "grep -q '^PasswordAuthentication no' \"$f\" 2>/dev/null && echo 'PasswordAuthentication no' || echo 'PasswordAuthentication yes'\n"
            "grep -q '^PermitRootLogin no' \"$f\" 2>/dev/null && echo 'PermitRootLogin no' || echo 'PermitRootLogin prohibit-password'\n"
            "echo 'KbdInteractiveAuthentication no'\n").arg(dir.filePath(QStringLiteral("etc/ssh/sshd_config.d/00-split-rock.conf")))));
        QVERIFY(standIns.add(QStringLiteral("ssh-keygen"), QStringLiteral("exit 0\n")));
        QVERIFY(standIns.add(QStringLiteral("ufw"), QStringLiteral("exit 1\n")));
        QVERIFY(standIns.add(QStringLiteral("systemctl"), QStringLiteral("echo \"systemctl $*\" >> '%1'\n").arg(ran)));
        QProcess p;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_ETC"), dir.filePath(QStringLiteral("etc")));
        env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_UNITS"), dir.filePath(QStringLiteral("units")));
        p.setProcessEnvironment(env);
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(adminInSource().first(), {QStringLiteral("remote-login"), QStringLiteral("on")});
        QVERIFY(p.waitForFinished(20000));
        const QString said = QString::fromUtf8(p.readAll());
        QVERIFY2(p.exitCode() == 0 && said.contains(QStringLiteral("Remote login is on, with keys only.")), qPrintable(said));
        QFile log(ran);
        QVERIFY(log.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(log.readAll()).contains(QStringLiteral("enable --now sshd.service")));
    }

    void aChangeStopsWhenNoRestorePointCanBeTaken()
    {
        StandIns standIns;
        QTemporaryDir dir;
        const QString ran = dir.filePath(QStringLiteral("ran"));
        const QString broken = dir.filePath(QStringLiteral("broken"));
        const QString drive = dir.filePath(QStringLiteral("drive"));
        const QString failed = dir.filePath(QStringLiteral("state/no-restore-point"));
        const QString kept = dir.filePath(QStringLiteral("points"));
        const QString nothing = dir.filePath(QStringLiteral("nothing-changed"));
        const QString config = dir.filePath(QStringLiteral("etc/snapper/configs/root"));
        QVERIFY(write(drive, QStringLiteral("btrfs\n")) && write(config, QStringLiteral("SUBVOLUME=\"/\"\n")));
        QVERIFY(standIns.add(QStringLiteral("stat"), QStringLiteral("cat '%1'\n").arg(drive)));
        QVERIFY(standIns.add(QStringLiteral("snapper"), QStringLiteral(
            "[ -d '%1' ] || { echo 'IO Error (open failed path:/.snapshots errno:2 (No such file or directory)).' >&2; exit 1; }\n"
            "[ ! -e '%2' ] || { echo 'IO Error (No space left on device).' >&2; exit 1; }\n"
            "echo \"snapper $3 $5\" >> '%3'\n"
            "[ \"$5\" = post ] && [ -e '%2.post' ] && { echo 'IO Error (No space left on device).' >&2; exit 1; }\n"
            "[ \"$3\" = create ] && echo 7\n"
            // An update changes files; one that changed nothing leaves only
            // pacman's fetched lists.
            "[ \"$3\" = status ] && { echo 'c..... /var/lib/pacman/sync/core.db'; [ -e '%4' ] || echo '+..... /usr/lib/thing'; }\n"
            "exit 0\n").arg(kept, broken, ran, nothing)));
        QVERIFY(standIns.add(QStringLiteral("pacman"), QStringLiteral(
            "case $1 in -Qdtq) echo libfoo ;; -Rn|-Syu|-S) echo \"pacman $1${SNAP_PAC_SKIP:+ alone}\" >> '%1' ;; esac\n").arg(ran)));
        QVERIFY(standIns.add(QStringLiteral("journalctl"), QStringLiteral("echo journal >> '%1'\n").arg(ran)));
        QVERIFY(standIns.add(QStringLiteral("btrfs"), QStringLiteral("[ \"$2\" = create ] && mkdir \"$3\"\n")));
        QVERIFY(standIns.add(QStringLiteral("systemctl"), QStringLiteral("[ \"$1\" != cat ]\n")));
        QVERIFY(standIns.add(QStringLiteral("makepkg"), QStringLiteral("exit 0\n")));
        // The system isn't on snapper's own list; what is there stays.
        const QString list = dir.filePath(QStringLiteral("etc/conf.d/snapper"));
        QVERIFY(write(list, QStringLiteral("# Kept\nSNAPPER_CONFIGS='home data'\n")));
        QVERIFY(standIns.add(QStringLiteral("systemd-inhibit"), QStringLiteral("exit 1\n")));
        QString said;
        const auto job = [&](const QStringList &arguments) {
            QFile::remove(ran);
            QProcess p;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_LOGS"), dir.path());
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_ETC"), dir.filePath(QStringLiteral("etc")));
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_STATE"), dir.filePath(QStringLiteral("state")));
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_RUN"), dir.filePath(QStringLiteral("run")));
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_POINTS"), kept);
            p.setProcessEnvironment(env);
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(adminInSource().first(), arguments);
            p.closeWriteChannel();
            if (!p.waitForFinished(20000))
                return -1;
            said = QString::fromUtf8(p.readAll());
            return p.exitCode();
        };
        const auto did = [&ran] {
            QFile file(ran);
            return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
        };
        const QString name = QStringLiteral("Split Rock");
        const QStringList update{QStringLiteral("update"), name, QStringLiteral("1")};
        const QStringList space{QStringLiteral("free-space"), name, QStringLiteral("1"), QStringLiteral("journal"),
                                QStringLiteral("--"), QStringLiteral("libfoo")};

        // The place they are kept is gone: nothing runs, and it's remembered.
        for (const QStringList &change : {update, QStringList{QStringLiteral("remove"), name, QStringLiteral("1"), QStringLiteral("tree")},
                                          QStringList{QStringLiteral("install"), name, QStringLiteral("1"), QStringLiteral("tree")}, space}) {
            QCOMPARE(job(change), 2);
            QVERIFY2(said.contains(QStringLiteral("refused: no restore point (broken): IO Error")), qPrintable(said));
            QCOMPARE(did(), QString());
            QVERIFY(QFile::exists(failed));
        }
        QVERIFY(Chore::whyFailed(said, 2, QString()).contains(QStringLiteral("so nothing was changed")));
        // Clearing what no restore point would bring back needs none.
        QCOMPARE(job(space.mid(0, 4)), 0);
        QCOMPARE(did(), QStringLiteral("journal\n"));
        // The person said to go on without one; that it failed stays known.
        QCOMPARE(job({QStringLiteral("update"), name, QStringLiteral("0")}), 0);
        QCOMPARE(did(), QStringLiteral("pacman -Syu\n"));
        QVERIFY(QFile::exists(failed));

        // Repaired: the place is made again, and one is taken to be sure.
        QVERIFY2(job({QStringLiteral("restore-repair")}) == 0, qPrintable(said));
        QVERIFY2(said.contains(QStringLiteral("split-rock-points=ok")), qPrintable(said));
        QCOMPARE(did(), QStringLiteral("snapper create single\nsnapper delete \n"));
        QVERIFY(!QFile::exists(failed));
        QFile listed(list);
        QVERIFY(listed.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(listed.readAll()), QStringLiteral("# Kept\nSNAPPER_CONFIGS=\"root home data\"\n"));
        QCOMPARE(job(update), 0);
        // pacman's own hook is told that this one is taken.
        QCOMPARE(did(), QStringLiteral("snapper create pre\npacman -Syu alone\nsnapper create post\nsnapper status \n"));
        QVERIFY2(said.contains(QStringLiteral("split-rock-post=7")), qPrintable(said));
        // One that changed nothing offers nothing to put back: its pair goes.
        QVERIFY(write(nothing, QString()));
        QCOMPARE(job(update), 0);
        QCOMPARE(did(), QStringLiteral("snapper create pre\npacman -Syu alone\nsnapper create post\nsnapper status \nsnapper delete 7\n"));
        QVERIFY2(!said.contains(QStringLiteral("split-rock-post=")), qPrintable(said));
        QFile::remove(nothing);
        // The one after can't be taken, as on a full drive: the one before
        // says the change ended, so What changed never reads it as cut off.
        QVERIFY(write(broken + QStringLiteral(".post"), QString()));
        QCOMPARE(job(update), 0);
        QCOMPARE(did(), QStringLiteral("snapper create pre\npacman -Syu alone\nsnapper create post\nsnapper modify split-rock-ended=yes\n"));
        QCOMPARE(job(space), 0);
        QVERIFY2(did().endsWith(QStringLiteral("snapper create post\nsnapper modify split-rock-ended=yes\n")), qPrintable(did()));
        QFile::remove(broken + QStringLiteral(".post"));
        // On inputOS the start-up menu is asked to start the point should the
        // power go, and let go only once pacman has ended; where it can't be
        // asked, nothing is changed and the point goes.
        const QString guard = dir.filePath(QStringLiteral("update-guard"));
        const QString menuFull = dir.filePath(QStringLiteral("menu-full"));
        QVERIFY(write(guard, QStringLiteral("#!/bin/sh\necho \"guard $*\" >> '%1'\n"
                                            "[ \"$1\" != open ] || [ ! -e '%2' ] || { echo 'no entry for restore point 7'; exit 1; }\n"
                                            "[ \"$1\" != open ] || echo 'update-guard: a start before this update ends starts restore point 7 (x)'\n")
                                 .arg(ran, menuFull)));
        QVERIFY(QFile::setPermissions(guard, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        qputenv("SPLIT_ROCK_ADMIN_GUARD", guard.toUtf8());
        QCOMPARE(job(update), 0);
        QCOMPARE(did(), QStringLiteral("snapper create pre\nguard open 7\npacman -Syu alone\nguard close\nsnapper create post\nsnapper status \n"));
        // What it asked of the menu heads the update's own log.
        QVERIFY2(said.contains(QStringLiteral("update-guard: a start before this update ends starts restore point 7 (x)")), qPrintable(said));
        QVERIFY(write(menuFull, QString()));
        QCOMPARE(job(update), 2);
        QCOMPARE(did(), QStringLiteral("snapper create pre\nguard open 7\nsnapper delete \n"));
        QVERIFY2(said.contains(QStringLiteral("refused: no restore point (broken): the start-up menu can't start it")), qPrintable(said));
        // Like any restore point that can't be taken: the person may go on without.
        QVERIFY(QFile::exists(failed));
        QCOMPARE(job({QStringLiteral("update"), name, QStringLiteral("0")}), 0);
        QCOMPARE(did(), QStringLiteral("pacman -Syu\n"));
        QFile::remove(menuFull);
        qunsetenv("SPLIT_ROCK_ADMIN_GUARD");
        // The parts' own is taken once the rest is cleared.
        QCOMPARE(job(space), 0);
        QCOMPARE(did(), QStringLiteral("snapper create single\nsnapper delete \njournal\nsnapper create pre\npacman -Rn alone\nsnapper create post\n"));
        // And its number after is said, so What changed can put it back.
        QVERIFY2(said.contains(QStringLiteral("split-rock-post=7")), qPrintable(said));

        // No room: said as that, and no repair makes room.
        QVERIFY(write(broken, QString()));
        QCOMPARE(job(update), 2);
        QVERIFY(Chore::whyFailed(said, 2, QString()).contains(QStringLiteral("too full for a restore point")));
        QCOMPARE(job({QStringLiteral("restore-repair")}), 2);
        QVERIFY2(said.contains(QStringLiteral("still can't be taken (full)")), qPrintable(said));
        // Not even room to remember it: it is remembered in memory instead.
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("run"))));
        QVERIFY(QDir(dir.filePath(QStringLiteral("state"))).removeRecursively() && write(dir.filePath(QStringLiteral("state")), QString()));
        QCOMPARE(job(update), 2);
        QFile inMemory(dir.filePath(QStringLiteral("run/no-restore-point")));
        QVERIFY(inMemory.open(QIODevice::ReadOnly));
        QCOMPARE(inMemory.readAll(), QByteArray("full\n"));
        // Anyone may read it there: Health check runs as the person.
        QVERIFY(inMemory.permissions().testFlag(QFileDevice::ReadOther));
        const auto folder = QFileInfo(dir.filePath(QStringLiteral("run"))).permissions();
        QVERIFY(folder.testFlag(QFileDevice::ReadOther) && folder.testFlag(QFileDevice::ExeOther));
        QVERIFY(QFile::remove(dir.filePath(QStringLiteral("state"))));
        // Free up space clears the rest first, which may make the room for
        // the parts' own; still none, and the parts stay.
        QCOMPARE(job(space), 0);
        QCOMPARE(did(), QStringLiteral("journal\n"));
        QVERIFY2(said.contains(QStringLiteral("split-rock-parts-left=full")), qPrintable(said));
        QVERIFY(standIns.add(QStringLiteral("journalctl"), QStringLiteral("echo journal >> '%1'; rm -f '%2'\n").arg(ran, broken)));
        QCOMPARE(job(space), 0);
        QCOMPARE(did(), QStringLiteral("journal\nsnapper create pre\npacman -Rn alone\nsnapper create post\n"));
        QVERIFY(!QFile::exists(failed) && !QFile::exists(inMemory.fileName()));
        QVERIFY(write(broken, QString()));
        QCOMPARE(job(space.mid(0, 3) + space.mid(4)), 2);
        QCOMPARE(did(), QString());

        // A drive that can't have them, or no snapper set up: never asked.
        QVERIFY(QFile::remove(failed));
        QVERIFY(write(drive, QStringLiteral("ext2/ext3\n")));
        QCOMPARE(job(update), 0);
        QCOMPARE(did(), QStringLiteral("pacman -Syu\n"));
        QVERIFY(write(drive, QStringLiteral("btrfs\n")));
        QVERIFY(QFile::remove(config));
        QCOMPARE(job(update), 0);
        QCOMPARE(did(), QStringLiteral("pacman -Syu\n"));
        QVERIFY(!QFile::exists(failed));
        QCOMPARE(job({QStringLiteral("restore-repair")}), 2);
    }

    // A test runs the administrator's job with places of its own, so a place
    // named only for tests would stop the real one: both name the same.
    void theAdministratorNamesEveryPlaceATestDoes()
    {
        QFile script(adminInSource().first());
        QVERIFY(script.open(QIODevice::ReadOnly));
        const QStringList lines = QString::fromUtf8(script.readAll()).split(QLatin1Char('\n'));
        const auto start = lines.indexOf(QStringLiteral("else"), lines.indexOf(QStringLiteral("    logs=/var/log")));
        const auto namesFrom = [&lines](qsizetype from, const QString &until) {
            QSet<QString> names;
            const QRegularExpression name(QStringLiteral("^ {4}([a-z]+)="));
            for (qsizetype i = from; i < lines.size() && lines.at(i) != until; ++i) {
                const auto match = name.match(lines.at(i));
                if (match.hasMatch())
                    names.insert(match.captured(1));
            }
            return names;
        };
        const QSet<QString> real = namesFrom(lines.indexOf(QStringLiteral("    logs=/var/log")), QStringLiteral("else"));
        QVERIFY(real.contains(QStringLiteral("state")));
        QCOMPARE(real, namesFrom(start + 1, QStringLiteral("fi")));
    }

    // The source rule: a Helper installs only from the sources the system
    // names, the package and everything it brings; elsewhere there is no rule.
    void anInstallComesOnlyFromTheSystemsOwnSources()
    {
        StandIns standIns;
        const QString ran = standIns.path() + QStringLiteral("/ran");
        QVERIFY(standIns.add(QStringLiteral("pacman"), QStringLiteral(
            "case $1 in\n"
            "-Sp) eval last=\\${$#}\n"
            "  case $last in\n"
            "  vlc) printf 'extra vlc\\nextra libvlc\\n' ;;\n"
            "  spotify) printf 'chaotic-aur spotify\\nextra libfoo\\n' ;;\n"
            "  *) exit 1 ;;\n"
            "  esac ;;\n"
            "*) echo \"pacman $*\" >> '%1' ;;\n"
            "esac\n").arg(ran)));
        for (const char *tool : {"snapper", "systemd-inhibit"})
            QVERIFY(standIns.add(QString::fromLatin1(tool), QStringLiteral("exit 1\n")));
        QTemporaryDir etc;
        QTemporaryDir logs;
        QString said;
        const auto install = [&](const QString &package) {
            QProcess p;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_LOGS"), logs.path());
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_ETC"), etc.path());
            p.setProcessEnvironment(env);
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(adminInSource().first(), {QStringLiteral("install"), QStringLiteral("Split Rock"), QStringLiteral("0"), package});
            p.closeWriteChannel();
            if (!p.waitForFinished(20000))
                return -1;
            said = QString::fromUtf8(p.readAll());
            return p.exitCode();
        };
        // No rule here: anything the shelf has.
        QCOMPARE(install(QStringLiteral("spotify")), 0);
        QFile::remove(ran);
        // inputOS: its own sources, without a line saying so.
        QVERIFY(write(etc.filePath(QStringLiteral("os-release")), QStringLiteral("NAME=\"inputOS\"\nID=inputos\n")));
        QCOMPARE(install(QStringLiteral("spotify")), 2);
        QVERIFY2(said.contains(QStringLiteral("this needs spotify (from chaotic-aur)")), qPrintable(said));
        QVERIFY(!said.contains(QStringLiteral("libfoo")));
        QCOMPARE(Chore::whyFailed(said, 2, QStringLiteral("Installing Spotify")),
                 QStringLiteral("Only inputOS's own shelf and Flathub install from here, and this needs spotify (from "
                                "chaotic-aur), so nothing was installed."));
        QCOMPARE(install(QStringLiteral("unknown")), 2);
        QVERIFY(!QFile::exists(ran));
        QCOMPARE(install(QStringLiteral("vlc")), 0);
        QVERIFY(QFile::exists(ran));
        // A [Sources] that names only Flatpak keeps inputOS's own shelf.
        QVERIFY(write(etc.filePath(QStringLiteral("split-rock/register.conf")),
                      QStringLiteral("[Sources]\nFlatpak=https://dl.flathub.org/repo/\n")));
        QCOMPARE(install(QStringLiteral("spotify")), 2);
        // register.conf names them where it says, however its header is
        // spaced.
        QVERIFY(write(etc.filePath(QStringLiteral("split-rock/register.conf")),
                      QStringLiteral("[Register]\nJobs=\n[Sources] \nRepos = extra, chaotic-aur\n")));
        QCOMPARE(install(QStringLiteral("spotify")), 0);
        QVERIFY(write(etc.filePath(QStringLiteral("split-rock/register.conf")), QStringLiteral(" [Sources]\nRepos=core extra\n")));
        QCOMPARE(install(QStringLiteral("spotify")), 2);
        QVERIFY(write(etc.filePath(QStringLiteral("split-rock/register.conf")), QStringLiteral("[Sources]\nRepos=core\n")));
        QCOMPARE(install(QStringLiteral("vlc")), 2);
        QVERIFY2(said.contains(QStringLiteral("vlc (from extra) libvlc (from extra)")), qPrintable(said));

        // Flathub's apps: only from Flathub where the rule is.
        QVERIFY(standIns.add(QStringLiteral("flatpak"), QStringLiteral(
            "case $1 in\n"
            "remotes) [ \"$2\" = --user ] || exit 0\n"
            "  case $3 in --columns=name) printf 'flathub\\nother\\n' ;;\n"
            "  *) printf 'flathub\\thttps://dl.flathub.org/repo/\\nother\\thttps://example.com/repo/\\n' ;; esac ;;\n"
            "install) echo \"flatpak $*\" >> '%1' ;;\n"
            "esac\n").arg(ran)));
        QFile::remove(ran);
        const auto flatpak = [&](const QString &remote, const QString &conf, const QString &release) {
            QProcess p;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("SPLIT_ROCK_SETTINGS"), conf);
            env.insert(QStringLiteral("SPLIT_ROCK_OS_RELEASE"), release);
            p.setProcessEnvironment(env);
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), AppInstall::flathubInstallScript(), QStringLiteral("sh"), remote,
                                               QStringLiteral("org.example.App")});
            p.waitForFinished(20000);
            said = QString::fromUtf8(p.readAll());
            return p.exitCode();
        };
        const QString none = etc.filePath(QStringLiteral("none"));
        QCOMPARE(flatpak(QStringLiteral("other"), none, none), 0);
        QCOMPARE(flatpak(QStringLiteral("other"), none, etc.filePath(QStringLiteral("os-release"))), 2);
        QVERIFY2(said.contains(QStringLiteral("this needs org.example.App (from other)")), qPrintable(said));
        QCOMPARE(flatpak(QStringLiteral("flathub"), none, etc.filePath(QStringLiteral("os-release"))), 0);
        QVERIFY(write(etc.filePath(QStringLiteral("split-rock/register.conf")),
                      QStringLiteral("[Sources ]\nFlatpak=https://example.com/repo/\n")));
        QCOMPARE(flatpak(QStringLiteral("other"), etc.filePath(QStringLiteral("split-rock/register.conf")), none), 0);
        // A [Sources] that names only the shelf keeps Flathub alone on inputOS.
        QVERIFY(write(etc.filePath(QStringLiteral("split-rock/register.conf")), QStringLiteral("[Sources]\nRepos=core\n")));
        QCOMPARE(flatpak(QStringLiteral("other"), etc.filePath(QStringLiteral("split-rock/register.conf")),
                         etc.filePath(QStringLiteral("os-release"))), 2);
        QFile file(ran);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(file.readAll()).count(QStringLiteral("flatpak install --user")), 3);
    }

    // What building software needs is never a part nothing uses: not listed,
    // and not removed even when named; and what is removed goes by name,
    // with nothing else alongside.
    void buildToolsAreNeverUnused()
    {
        StandIns standIns;
        const QString ran = standIns.path() + QStringLiteral("/ran");
        QVERIFY(standIns.add(QStringLiteral("snapper"), QStringLiteral("exit 1\n")));
        QVERIFY(standIns.add(QStringLiteral("pacman"), QStringLiteral(
            "case $1 in\n"
            "-Qdtq) printf '%s\\n' cmake extra-cmake-modules vulkan-headers wayland-protocols opencv qt5-tools electron ;;\n"
            "-Qlq) case $3 in\n"
            "    opencv) echo /usr/include/opencv4/opencv2/core.hpp ;;\n"
            "    qt5-tools) echo /usr/lib/cmake/Qt5Help/Qt5HelpConfig.cmake ;;\n"
            "    electron) echo /usr/lib/electron/electron ;;\n"
            "    esac ;;\n"
            "-Qi) shift; for p in \"$@\"; do echo 'Installed Size  : 300.00 MiB'; done ;;\n"
            "*) echo \"pacman $*\" >> '%1' ;;\n"
            "esac\n").arg(ran)));
        const auto job = [](const QStringList &arguments, QString *output) {
            QProcess p;
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(adminInSource().first(), arguments);
            p.closeWriteChannel();
            if (!p.waitForFinished(20000))
                return -1;
            *output = QString::fromUtf8(p.readAll());
            return p.exitCode();
        };
        QString output;
        QCOMPARE(job({QStringLiteral("unused")}, &output), 0);
        const SpaceCleanup::Look look = SpaceCleanup::readLook(output);
        QCOMPARE(look.items.size(), 1);
        QCOMPARE(look.items.first().list, QStringList{QStringLiteral("electron")});
        QCOMPARE(look.items.first().kb, qint64(300 * 1024));

        QCOMPARE(job({QStringLiteral("free-space"), QStringLiteral("Split Rock"), QStringLiteral("1"), QStringLiteral("--"),
                      QStringLiteral("cmake"), QStringLiteral("opencv"), QStringLiteral("electron"), QStringLiteral("vulkan-headers")},
                     &output),
                 0);
        QFile file(ran);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(file.readAll()), QStringLiteral("pacman -Rn --noconfirm --noprogressbar --color never -- electron\n"));
        QVERIFY2(output.contains(QStringLiteral("split-rock-removed= electron")), qPrintable(output));
    }

    void installFindsAppsBestFirst()
    {
        const QList<AppInstall::App> apps = AppInstall::readSearch(fixture(QStringLiteral("install-search.txt")),
                                                                   QStringLiteral("pdf editor"));
        QStringList keys;
        for (const AppInstall::App &a : apps)
            keys.append(a.key);
        // The library is no app; Okular is on the shelf, so Flathub's copy
        // isn't listed again. It is installed already, so it comes last.
        QCOMPARE(keys, (QStringList{QStringLiteral("flathub:net.code_industry.MasterPDFEditor"), QStringLiteral("shelf:pdfarranger"),
                                    QStringLiteral("flathub:com.github.xournalpp.xournalpp"), QStringLiteral("shelf:okular")}));
        QVERIFY(apps.at(3).installed);
        QVERIFY(!apps.at(1).installed);
    }

    // The system's own apps show at once; Flathub's go under them when they
    // come, and nothing already shown moves.
    void installShowsFlathubsAppsUnderTheFirstOnes()
    {
        QTemporaryDir dir;
        const QString go = dir.filePath(QStringLiteral("go"));
        const QString asked = dir.filePath(QStringLiteral("asked"));
        const QString shelf = QStringLiteral("cat <<'EOF'\n@@ shelf\nIdentifier: org.kde.okular [desktop-application]\nName: Okular\n"
                                             "Summary: Document viewer\nPackage: okular\n---\n@@ installed\n@@ owned\n@@ more\n@@ end\nEOF");
        const QString flathub = QStringLiteral("echo \"$1\" >> '%1'; while [ ! -e '%2' ]; do sleep 0.05; done\n"
                                               "printf 'org.kde.okular\\tOkular\\tViewer\\tflathub\\n@@ installed\\norg.example.Pdf\\n@@ flathub\\norg.example.Pdf\\tPDF Best\\tA PDF editor\\tflathub\\n'")
                                    .arg(asked, go);
        const auto keys = [](const AppInstall &install) {
            QStringList list;
            for (const AppInstall::App &a : install.results())
                list.append(a.key);
            return list;
        };
        const auto askedFor = [&asked] {
            QFile f(asked);
            return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts) : QStringList();
        };
        AppInstall install;
        install.setSearchScript(shelf);
        install.setFlathubSearchScript(flathub);
        install.search(QStringLiteral("pdf"));
        QTRY_COMPARE(install.stage(), QStringLiteral("results"));
        QCOMPARE(install.flathub(), QStringLiteral("looking"));
        QCOMPARE(keys(install), QStringList{QStringLiteral("shelf:okular")});
        // Nothing is being changed, so the window can close and another search
        // can start; the look that runs is let finish, and only the newest
        // words are looked for after it.
        QVERIFY(install.canClose() && !install.busy());
        QTRY_COMPARE(askedFor().size(), 1);
        for (const char *words : {"viewer", "pdf editor"}) {
            install.search(QString::fromLatin1(words));
            QTRY_COMPARE(install.stage(), QStringLiteral("results"));
        }
        QCOMPARE(install.flathub(), QStringLiteral("looking"));
        QVERIFY(write(go, QString()));
        QTRY_COMPARE(install.flathub(), QStringLiteral("done"));
        QCOMPARE(askedFor(), (QStringList{QStringLiteral("pdf"), QStringLiteral("pdf editor")}));
        // The better fit goes under what was there, which the shelf has too.
        QCOMPARE(keys(install), (QStringList{QStringLiteral("shelf:okular"), QStringLiteral("flathub:org.example.Pdf")}));
        QCOMPARE(install.first(), 1);
        QVERIFY(!install.results().last().installed);

        // With nothing from the shelf the card keeps looking.
        QVERIFY(QFile::remove(go));
        install.setSearchScript(QStringLiteral("printf '@@ shelf\\n@@ more\\n@@ end\\n'"));
        install.search(QStringLiteral("pdf"));
        QTRY_COMPARE(install.flathub(), QStringLiteral("looking"));
        QCOMPARE(install.stage(), QStringLiteral("searching"));
        // Other words can be asked for meanwhile.
        QVERIFY(!install.busy());
        install.search(QStringLiteral("viewer"));
        QCOMPARE(install.query(), QStringLiteral("viewer"));
        QVERIFY(install.busy());
        QTRY_COMPARE(install.flathub(), QStringLiteral("looking"));
        QVERIFY(write(go, QString()));
        QTRY_COMPARE(install.stage(), QStringLiteral("results"));
        QCOMPARE(install.first(), 0);
        QCOMPARE(install.results().size(), 2);

        // One that fails or takes too long says so, and what was found stays.
        install.setSearchScript(shelf);
        install.setFlathubSearchScript(QStringLiteral("exit 3"));
        install.search(QStringLiteral("pdf"));
        QTRY_COMPARE(install.flathub(), QStringLiteral("failed"));
        QCOMPARE(keys(install), QStringList{QStringLiteral("shelf:okular")});
        install.setFlathubSearchScript(QStringLiteral("sleep 30"), 300);
        install.search(QStringLiteral("pdf"));
        QTRY_COMPARE(install.flathub(), QStringLiteral("looking"));
        QTRY_COMPARE(install.flathub(), QStringLiteral("failed"));

        // Closing ends the look with all it started.
        const QString left = dir.filePath(QStringLiteral("left"));
        const QString began = dir.filePath(QStringLiteral("began"));
        install.setFlathubSearchScript(QStringLiteral("(sleep 1; touch '%1') & touch '%2'; sleep 30").arg(left, began));
        install.search(QStringLiteral("pdf"));
        QTRY_VERIFY(QFile::exists(began));
        install.close();
        QCOMPARE(install.stage(), QString());
        QTest::qWait(1500);
        QVERIFY(!QFile::exists(left));
    }

    // Opening the card brings Flathub's list up to date, and a search made
    // meanwhile waits for that one look instead of starting another.
    void openingInstallLoadsFlathubsList()
    {
        QTemporaryDir dir;
        const QString marks = dir.filePath(QStringLiteral("marks"));
        AppInstall install;
        install.setSearchScript(QStringLiteral("printf '@@ shelf\\n@@ more\\n@@ end\\n'"));
        install.setFlathubListScript(QStringLiteral("echo began >> '%1'; sleep 1; echo ended >> '%1'").arg(marks));
        install.setFlathubSearchScript(QStringLiteral("echo searched >> '%1'").arg(marks));
        install.ask();
        QTest::qWait(200);
        QVERIFY(!QFile::exists(marks));
        install.setLoadsAhead(true);
        install.ask();
        QCOMPARE(install.stage(), QStringLiteral("asking"));
        QVERIFY(install.canClose());
        install.search(QStringLiteral("pdf"));
        QTRY_COMPARE(install.stage(), QStringLiteral("results"));
        QFile f(marks);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("began\nended\nsearched\n"));
    }

    // Flatpak says all is well when it never got Flathub's list.
    void aFlathubSearchWithoutItsListFails()
    {
        QTemporaryDir data;
        const QByteArray old = qgetenv("XDG_DATA_HOME");
        qputenv("XDG_DATA_HOME", data.path().toUtf8());
        const auto restore = qScopeGuard([&] { old.isNull() ? qunsetenv("XDG_DATA_HOME") : qputenv("XDG_DATA_HOME", old); });
        if (!QDir(QStringLiteral("/var/lib/flatpak/appstream")).isEmpty())
            QSKIP("this computer has a list of its own");
        StandIns standIns;
        QVERIFY(standIns.add(QStringLiteral("flatpak"), QStringLiteral("echo 'No matches found'\n")));
        AppInstall install;
        install.setSearchScript(QStringLiteral("printf '@@ shelf\\n@@ more\\n@@ end\\n'"));
        install.search(QStringLiteral("pdf"));
        QTRY_COMPARE(install.flathub(), QStringLiteral("failed"));
        QVERIFY(write(data.filePath(QStringLiteral("flatpak/appstream/flathub/x86_64/active/appstream.xml.gz")), QStringLiteral("list")));
        install.search(QStringLiteral("pdf"));
        QTRY_COMPARE(install.flathub(), QStringLiteral("done"));
    }

    // An app installed already is named as its launcher names it, not by its
    // package; one made for GNOME goes after the rest, unless GNOME is asked
    // for; each comes with the names its icon goes by.
    void installNamesAppsAsPeopleKnowThem()
    {
        const QString output = QStringLiteral(
            "@@ shelf\n"
            "Identifier: org.gnome.Kooha.desktop [desktop-application]\nName: Kooha Screen Recorder\n"
            "Summary: Screen recorder for GNOME\nPackage: kooha\nIcon: kooha_io.github.seadve.Kooha.png\n---\n"
            "Identifier: simplescreenrecorder [desktop-application]\nName: SimpleScreenRecorder\n"
            "Summary: A feature-rich screen recorder\nPackage: simplescreenrecorder\n---\n"
            "@@ flathub\n"
            "com.dec05eba.gpu_screen_recorder\tGPU Screen Recorder\tRecord your screen with almost no slowdown\tflathub\n"
            "@@ installed\ncachyos-packageinstaller\n"
            "@@ owned\ncachyos-packageinstaller\n"
            "@@ menu\norg.cachyos.packageinstaller.desktop\tPackage Installer for screen recorder apps\tpackage-installer\n"
            "@@ owners\n/usr/share/applications/org.cachyos.packageinstaller.desktop is owned by cachyos-packageinstaller 1.0-1\n"
            "@@ local\n@@ end\n");
        const QList<AppInstall::App> apps = AppInstall::readSearch(output, QStringLiteral("screen recorder"));
        QStringList names;
        for (const AppInstall::App &a : apps)
            names.append(a.name);
        QCOMPARE(names, (QStringList{QStringLiteral("SimpleScreenRecorder"), QStringLiteral("GPU Screen Recorder"),
                                     QStringLiteral("Package Installer for screen recorder apps"), QStringLiteral("Kooha Screen Recorder")}));
        QCOMPARE(apps.at(2).icons, (QStringList{QStringLiteral("package-installer"), QStringLiteral("org.cachyos.packageinstaller"),
                                                QStringLiteral("cachyos-packageinstaller")}));
        QCOMPARE(apps.at(3).icons, (QStringList{QStringLiteral("kooha_io.github.seadve.Kooha.png"), QStringLiteral("org.gnome.Kooha"),
                                                QStringLiteral("kooha")}));
        QCOMPARE(apps.at(1).icons, QStringList{QStringLiteral("com.dec05eba.gpu_screen_recorder")});
        QVERIFY(AppInstall::madeForGnome(apps.at(3)));
        // Asked for by GNOME's name, it isn't put last.
        QCOMPARE(AppInstall::readSearch(output, QStringLiteral("gnome screen recorder")).first().name,
                 QStringLiteral("Kooha Screen Recorder"));
    }

    // What is on the computer already comes after what could be installed,
    // unless it was asked for by its name.
    void appsAlreadyHereComeAfterTheRest()
    {
        const QString output = QStringLiteral(
            "@@ shelf\n"
            "Identifier: org.kde.krita.desktop [desktop-application]\nName: Krita\n"
            "Summary: Photo editor and digital painting\nPackage: krita\n---\n"
            "Identifier: gimp.desktop [desktop-application]\nName: GIMP\n"
            "Summary: Photo editor\nPackage: gimp\n"
            "@@ installed\nkrita\n");
        const QList<AppInstall::App> photo = AppInstall::readSearch(output, QStringLiteral("photo editor"));
        QCOMPARE(photo.size(), 2);
        QCOMPARE(photo.first().name, QStringLiteral("GIMP"));
        QVERIFY(photo.last().installed);
        QCOMPARE(AppInstall::readSearch(output, QStringLiteral("krita")).first().name, QStringLiteral("Krita"));
    }

    // A package asked for by its exact name, such as the engine Ask runs its
    // model with, is found though no app description lists it.
    void installFindsAPackageByItsName()
    {
        const QString output = QStringLiteral("@@ shelf\nIdentifier: llama-cpp\nName: llama-cpp\n"
                                              "Summary: Port of LLaMA in C/C++\nPackage: llama-cpp\n---\n"
                                              "@@ flathub\n@@ installed\n@@ owned\n@@ end\n");
        const QList<AppInstall::App> apps = AppInstall::readSearch(output, QStringLiteral("llama.cpp"));
        QCOMPARE(apps.size(), 1);
        QCOMPARE(apps.first().key, QStringLiteral("shelf:llama-cpp"));
        QVERIFY(!apps.first().installed);
    }

    // One package with several apps is one row, named by the words they
    // share (0.2.test5 D4: "LibreOffice Base" once, "LibreOffice Impress" once).
    void installNamesAPackageOfSeveralAppsByWhatTheyShare()
    {
        QString output = QStringLiteral("@@ shelf\n");
        for (const char *app : {"Base", "Impress", "Writer"})
            output += QStringLiteral("Identifier: libreoffice-%1.desktop [desktop-application]\nName: LibreOffice %2\n"
                                     "Summary: Office\nPackage: libreoffice-fresh\n---\n")
                          .arg(QString::fromLatin1(app).toLower(), QString::fromLatin1(app));
        output += QStringLiteral("@@ flathub\n@@ installed\n@@ owned\n@@ end\n");
        const QList<AppInstall::App> apps = AppInstall::readSearch(output, QStringLiteral("libreoffice"));
        QCOMPARE(apps.size(), 1);
        QCOMPARE(apps.first().name, QStringLiteral("LibreOffice"));

        // A general first word alone keeps the first app's name.
        QString qt = QStringLiteral("@@ shelf\n");
        for (const char *app : {"Assistant", "Designer"})
            qt += QStringLiteral("Identifier: %1.desktop [desktop-application]\nName: Qt %1\nSummary: Qt\nPackage: qt6-tools\n---\n")
                      .arg(QString::fromLatin1(app));
        qt += QStringLiteral("@@ flathub\n@@ installed\n@@ owned\n@@ end\n");
        QCOMPARE(AppInstall::readSearch(qt, QStringLiteral("qt")).first().name, QStringLiteral("Qt Assistant"));
    }

    void theAppStoreIsAddedThroughTheTransaction()
    {
        // The real transaction, with pacman and flatpak stood in for.
        StandIns standIns;
        QVERIFY(standIns.add(QStringLiteral("pacman"), QStringLiteral(
            "echo \"pacman $*\"\necho 'Packages (2) discover-6.5-1 flatpak-1.16-1'\necho 'installing discover...'\n")));
        QVERIFY(standIns.add(QStringLiteral("flatpak"), QStringLiteral("echo \"flatpak $*\"\n")));
        QTemporaryDir logs;
        AppInstall install;
        install.setElevate({});
        install.setAdmin(adminInSource());
        install.setLogFolder(logs.path());
        bool missing = true;
        install.setStoreProbe([&missing] { return missing; });
        QString title;
        install.setWriteDown([&title](const QString &, const QString &t, const QString &, QString *) {
            title = t;
            return true;
        });
        // A search without the app store offers it.
        install.setSearchScript(printing(QStringLiteral("install-search.txt")));
        install.search(QStringLiteral("pdf"));
        QTRY_COMPARE(install.stage(), QStringLiteral("results"));
        QVERIFY(install.storeMissing());
        QVERIFY(!install.store());
        install.askStore();
        QCOMPARE(install.stage(), QStringLiteral("store"));
        QVERIFY(install.store());
        install.addStore();
        QCOMPARE(install.stage(), QStringLiteral("adding"));
        QVERIFY(install.busy());
        missing = false;
        QTRY_COMPARE(install.stage(), QStringLiteral("added"));
        QCOMPARE(title, QStringLiteral("Added the app store"));
        QVERIFY(install.log().contains(QStringLiteral("pacman -S --needed --noconfirm --noprogressbar --color never -- discover flatpak")));
        QVERIFY(install.log().contains(QStringLiteral("flatpak remote-add --system --if-not-exists flathub")));
        QVERIFY(!install.storeMissing());
        // Where it is here already, the card says so and adds nothing.
        install.askStore();
        QCOMPARE(install.stage(), QStringLiteral("store"));
        install.addStore();
        QCOMPARE(install.stage(), QStringLiteral("store"));
        // Another way in leaves Add the app store.
        install.ask();
        QVERIFY(!install.store());
    }

    void installRunsThroughTheTransaction()
    {
        // The real transaction, with pacman stood in for.
        StandIns standIns;
        QVERIFY(standIns.add(QStringLiteral("pacman"), QStringLiteral(
            "echo \"pacman $*\"\necho 'Packages (1) pdfarranger-1.11-1'\necho 'installing pdfarranger...'\n"
            "echo ':: Running post-transaction hooks...'\n")));
        QTemporaryDir logs;
        AppInstall install;
        install.setElevate({});
        install.setAdmin(adminInSource());
        install.setLogFolder(logs.path());
        install.setSearchScript(printing(QStringLiteral("install-search.txt")));
        QString title;
        install.setWriteDown([&title](const QString &, const QString &t, const QString &, QString *) {
            title = t;
            return true;
        });
        install.search(QStringLiteral("pdf"));
        QCOMPARE(install.stage(), QStringLiteral("searching"));
        QTRY_COMPARE(install.stage(), QStringLiteral("results"));
        // One already installed isn't installed again.
        install.install(QStringLiteral("shelf:okular"));
        QCOMPARE(install.stage(), QStringLiteral("results"));
        install.install(QStringLiteral("shelf:pdfarranger"));
        QCOMPARE(install.stage(), QStringLiteral("installing"));
        QTRY_COMPARE(install.stage(), QStringLiteral("done"));
        QCOMPARE(title, QStringLiteral("Installed PDF Arranger"));
        QVERIFY(install.log().contains(QStringLiteral("pacman -S --needed --noconfirm --noprogressbar --color never -- pdfarranger")));
        QVERIFY(install.pickedMap().value(QStringLiteral("installed")).toBool());
        QVERIFY(QFile::exists(logs.filePath(QStringLiteral("split-rock-install.log"))));
    }

    void theHelpersOwnNameIsNoSearch()
    {
        // Typing the Helper's name opens it asking; only words after it search.
        QCOMPARE(AppInstall::withoutInstallWords(QStringLiteral("install an app")), QString());
        QCOMPARE(AppInstall::withoutInstallWords(QStringLiteral("Install a new app")), QString());
        QCOMPARE(AppInstall::withoutInstallWords(QStringLiteral("install an app spotify")), QStringLiteral("spotify"));
        QCOMPARE(AppInstall::withoutInstallWords(QStringLiteral("install spotify")), QStringLiteral("spotify"));
        QCOMPARE(AppInstall::withoutInstallWords(QStringLiteral("add an app: Krita")), QStringLiteral("Krita"));
        // A name that only starts like one of those words stays whole.
        QCOMPARE(AppInstall::withoutInstallWords(QStringLiteral("address book")), QStringLiteral("address book"));
        QCOMPARE(AppInstall::withoutInstallWords(QStringLiteral("a pdf editor")), QStringLiteral("a pdf editor"));
        QCOMPARE(AppInstall::withoutInstallWords(QStringLiteral("getting things gnome")), QStringLiteral("getting things gnome"));
        AppInstall install;
        install.setElevate({});
        install.setSearchScript(QStringLiteral("echo searched"));
        install.setReport({});
        install.search(QStringLiteral("install an app"));
        QCOMPARE(install.stage(), QStringLiteral("asking"));
    }

    void anAppIsRemovedAfterAYes()
    {
        QCOMPARE(AppInstall::withoutRemoveWords(QStringLiteral("Please uninstall the MaiN Keyboard app")),
                 QStringLiteral("MaiN Keyboard"));
        // The polite words around the name go.
        QCOMPARE(AppInstall::withoutRemoveWords(QStringLiteral("Can you uninstall MaiN keyboard for me?")),
                 QStringLiteral("MaiN keyboard"));
        QCOMPARE(AppInstall::withoutRemoveWords(QStringLiteral("Could you just remove VLC from my laptop now, thanks")),
                 QStringLiteral("VLC"));
        QVERIFY(AppInstall::asksToRemove(QStringLiteral("uninstall MaiN keyboard")));
        QVERIFY(!AppInstall::asksToRemove(QStringLiteral("a pdf editor")));
        QVERIFY(AppInstall::keptBySystem(QStringLiteral("linux-cachyos")));
        QVERIFY(AppInstall::keptBySystem(QStringLiteral("plasma-workspace")));
        QVERIFY(!AppInstall::keptBySystem(QStringLiteral("main-keyboard-git")));
        // inputOS's own parts, such as its starting settings, stay.
        QVERIFY(AppInstall::keptBySystem(QStringLiteral("inputos-defaults")));
        // Its Ghostty entry, which inputos-defaults brings, stands for Ghostty.
        QCOMPARE(AppInstall::entryPackage(QStringLiteral("co.goodinput.inputos.terminal.desktop"),
                                          QStringLiteral("inputos-defaults")),
                 QStringLiteral("ghostty"));
        QCOMPARE(AppInstall::entryPackage(QStringLiteral("org.kde.okular.desktop"), QStringLiteral("okular")),
                 QStringLiteral("okular"));
        {
            const QList<AppInstall::App> yours = AppInstall::readYours(QStringLiteral(
                "@@ explicit\nghostty\ninputos-defaults\n"
                "@@ menu\nco.goodinput.inputos.terminal.desktop\tGhostty\tcom.mitchellh.ghostty\n"
                "@@ owners\n/usr/share/applications/co.goodinput.inputos.terminal.desktop is owned by inputos-defaults 0.1-1\n"
                "@@ sizes\nName            : ghostty\nInstalled Size  : 40.00 MiB\n"));
            QCOMPARE(yours.size(), 1);
            QCOMPARE(yours.first().package, QStringLiteral("ghostty"));
            QCOMPARE(yours.first().key, QStringLiteral("shelf:ghostty"));
        }

        // An app from outside the shelf is found by its own name.
        const QList<AppInstall::App> found = AppInstall::readSearch(fixture(QStringLiteral("remove-search.txt")),
                                                                    QStringLiteral("MaiN Keyboard"));
        QVERIFY(std::any_of(found.cbegin(), found.cend(), [](const AppInstall::App &a) {
            return a.key == QLatin1String("shelf:main-keyboard-git") && a.installed;
        }));

        StandIns standIns;
        QVERIFY(standIns.add(QStringLiteral("pacman"), QStringLiteral(
            "echo \"pacman $*\"\necho 'removing main-keyboard-git...'\n")));
        QTemporaryDir logs;
        AppInstall install;
        install.setElevate({});
        install.setAdmin(adminInSource());
        install.setLogFolder(logs.path());
        install.setSearchScript(printing(QStringLiteral("remove-search.txt")));
        QString title;
        install.setWriteDown([&title](const QString &, const QString &t, const QString &, QString *) {
            title = t;
            return true;
        });
        install.search(QStringLiteral("uninstall MaiN Keyboard"));
        QVERIFY(install.removing());
        QCOMPARE(install.query(), QStringLiteral("MaiN Keyboard"));
        QTRY_COMPARE(install.stage(), QStringLiteral("results"));
        // Only what is installed, and never the system's own.
        for (const AppInstall::App &a : install.results()) {
            QVERIFY(a.installed);
            QVERIFY(!AppInstall::keptBySystem(a.package));
        }
        // Nothing is removed before the yes.
        install.remove(QStringLiteral("shelf:main-keyboard-git"));
        QTRY_COMPARE(install.stage(), QStringLiteral("confirm"));
        QVERIFY(title.isEmpty());
        install.back();
        QCOMPARE(install.stage(), QStringLiteral("results"));
        install.remove(QStringLiteral("shelf:main-keyboard-git"));
        QTRY_COMPARE(install.stage(), QStringLiteral("confirm"));
        install.confirmRemove();
        QCOMPARE(install.stage(), QStringLiteral("removing"));
        QTRY_COMPARE(install.stage(), QStringLiteral("removed"));
        QCOMPARE(title, QStringLiteral("Removed main-keyboard-git"));
        QVERIFY(install.log().contains(QStringLiteral("pacman -Rn --noconfirm --noprogressbar --color never -- main-keyboard-git")));
    }

    void yourAppsListsWhatThePersonAddedBiggestFirst()
    {
        QTemporaryDir logs;
        AppInstall install;
        install.setElevate({});
        install.setLogFolder(logs.path());
        install.setYoursScript(printing(QStringLiteral("yours-look.txt")));
        install.setWriteDown([](const QString &, const QString &, const QString &, QString *) { return true; });
        install.listYours();
        QVERIFY(install.yours());
        QVERIFY(install.removing());
        QTRY_COMPARE(install.stage(), QStringLiteral("results"));
        // Apps in the menu installed on purpose, and Flathub's; never a
        // package that came with another, one the menu hides, or what the
        // system runs on.
        QStringList keys;
        for (const AppInstall::App &a : install.results())
            keys.append(a.key);
        QCOMPARE(keys, (QStringList{QStringLiteral("flathub:com.valvesoftware.Steam"), QStringLiteral("flathub:us.zoom.Zoom"),
                                    QStringLiteral("shelf:obs-studio"), QStringLiteral("shelf:blender"),
                                    QStringLiteral("shelf:okular"), QStringLiteral("flathub:org.example.Tiny"),
                                    // Web apps and Android apps, size unknown, by name; never Android's own.
                                    QStringLiteral("android:com.whatsapp"),
                                    QStringLiteral("web:chrome-abcdefghijklmnopabcdefghijklmnop-Profile_1.desktop")}));
        QCOMPARE(install.resultList().value(7).toMap().value(QStringLiteral("sourceName")).toString(), QStringLiteral("Web app"));
        QCOMPARE(install.resultList().value(6).toMap().value(QStringLiteral("sourceName")).toString(), QStringLiteral("Android app"));
        const QVariantMap steam = install.resultList().value(0).toMap();
        QCOMPARE(steam.value(QStringLiteral("name")).toString(), QStringLiteral("Steam"));
        QCOMPARE(steam.value(QStringLiteral("size")).toString(), QStringLiteral("9.8 GB"));
        QCOMPARE(install.resultList().value(1).toMap().value(QStringLiteral("size")).toString(), QStringLiteral("1.9 GB"));
        QCOMPARE(install.resultList().value(3).toMap().value(QStringLiteral("size")).toString(), QStringLiteral("412 MB"));
        QCOMPARE(install.yoursSize(), QStringLiteral("13 GB"));
        // Each by its own icon: its launcher's, then its launcher's id and its
        // package; a Flatpak by its id.
        QCOMPARE(install.results().at(4).icons, (QStringList{QStringLiteral("okular"), QStringLiteral("org.kde.okular")}));
        QCOMPARE(install.results().at(2).icons, (QStringList{QStringLiteral("com.obsproject.Studio"), QStringLiteral("obs-studio")}));
        QCOMPARE(install.results().at(0).icons, QStringList{QStringLiteral("com.valvesoftware.Steam")});
        QCOMPARE(steam.value(QStringLiteral("icon")).toString(), QStringLiteral("image://appicon/com.valvesoftware.Steam"));
        // A yes before one goes, and back to the list without it.
        install.remove(QStringLiteral("flathub:us.zoom.Zoom"));
        QTRY_COMPARE(install.stage(), QStringLiteral("confirm"));
        QCOMPARE(install.pickedMap().value(QStringLiteral("size")).toString(), QStringLiteral("1.9 GB"));
        install.back();
        QCOMPARE(install.stage(), QStringLiteral("results"));
        QVERIFY(install.yours());
        install.remove(QStringLiteral("shelf:linux"));
        QCOMPARE(install.stage(), QStringLiteral("results"));
        // Asking for an app afterwards is Install an app again.
        install.ask();
        QVERIFY(!install.yours());
        QVERIFY(!install.removing());
    }

    void searchRemovesAnAppByItsMenuEntry()
    {
        // The app menu's entries, the person's own over the system's.
        QTemporaryDir data;
        const QString mine = data.filePath(QStringLiteral("home"));
        const QString system = data.filePath(QStringLiteral("system"));
        QVERIFY(write(system + QStringLiteral("/applications/vlc.desktop"),
                      QStringLiteral("[Desktop Entry]\nName=VLC media player\nName[de]=VLC\nIcon=vlc-cone\nExec=vlc\n")));
        QVERIFY(write(system + QStringLiteral("/applications/org.kde.plasmashell.desktop"),
                      QStringLiteral("[Desktop Entry]\nName=Plasma\n")));
        QVERIFY(write(system + QStringLiteral("/applications/org.kde.konsole.desktop"),
                      QStringLiteral("[Desktop Entry]\nName=Konsole\n")));
        QVERIFY(write(system + QStringLiteral("/applications/org.kde.ksystemlog.desktop"),
                      QStringLiteral("[Desktop Entry]\nName=KSystemLog\n")));
        QVERIFY(write(system + QStringLiteral("/applications/org.example.viewer.desktop"),
                      QStringLiteral("[Desktop Entry]\nName=Viewer\n")));
        // An entry the person edited, which no package owns.
        QVERIFY(write(mine + QStringLiteral("/applications/vlc.desktop"),
                      QStringLiteral("[Desktop Entry]\nName=My VLC\n")));
        const QByteArray oldHome = qgetenv("XDG_DATA_HOME");
        const QByteArray oldDirs = qgetenv("XDG_DATA_DIRS");
        qputenv("XDG_DATA_HOME", mine.toUtf8());
        qputenv("XDG_DATA_DIRS", (data.filePath(QStringLiteral("none")) + QLatin1Char(':') + system).toUtf8());
        const auto restore = qScopeGuard([&] {
            oldHome.isNull() ? qunsetenv("XDG_DATA_HOME") : qputenv("XDG_DATA_HOME", oldHome);
            oldDirs.isNull() ? qunsetenv("XDG_DATA_DIRS") : qputenv("XDG_DATA_DIRS", oldDirs);
        });
        StandIns standIns;
        QVERIFY(standIns.add(QStringLiteral("pacman"), QStringLiteral(
            "case \"$*\" in\n"
            "*-Qqo*/system/applications/vlc.desktop) echo vlc ;;\n"
            "*-Qqo*/system/applications/org.kde.plasmashell.desktop) echo plasma-workspace ;;\n"
            "*-Qqo*/system/applications/org.kde.konsole.desktop) echo konsole ;;\n"
            "*-Qqo*/system/applications/org.kde.ksystemlog.desktop) echo ksystemlog ;;\n"
            "*-Qqo*/system/applications/org.example.viewer.desktop) echo viewer ;;\n"
            "*-Qqo*) exit 1 ;;\n"
            "*-Qi*ksystemlog*) printf 'Name            : ksystemlog\\nGroups          : kde-applications kde-system\\nRequired By     : None\\n' ;;\n"
            "*-Qi*viewer*) printf 'Name            : viewer\\nGroups          : None\\nRequired By     : some-suite\\n' ;;\n"
            "*-Qi*) printf 'Groups          : None\\nRequired By     : None\\n' ;;\n"
            "*) echo \"pacman $*\" ;;\n"
            "esac\n")));
        QTemporaryDir logs;
        AppInstall install;
        install.setElevate({});
        install.setAdmin(adminInSource());
        install.setLogFolder(logs.path());
        install.setWriteDown([](const QString &, const QString &, const QString &, QString *) { return true; });

        // Straight to the yes, with the package that owns the entry.
        install.removeApp(QStringLiteral("vlc.desktop"));
        QVERIFY(install.removing());
        QTRY_COMPARE(install.stage(), QStringLiteral("confirm"));
        QCOMPARE(install.pickedMap().value(QStringLiteral("package")).toString(), QStringLiteral("vlc"));
        QCOMPARE(install.pickedMap().value(QStringLiteral("name")).toString(), QStringLiteral("VLC media player"));
        // Its launcher's icon, as the menu shows it.
        QCOMPARE(install.pickedMap().value(QStringLiteral("icon")).toString(), QStringLiteral("image://appicon/vlc-cone%7Cvlc"));
        install.confirmRemove();
        QTRY_COMPARE(install.stage(), QStringLiteral("removed"));
        QVERIFY(install.log().contains(QStringLiteral("pacman -Rn --noconfirm --noprogressbar --color never -- vlc")));

        // What the system runs on stays, and so does what nothing owns.
        install.removeApp(QStringLiteral("org.kde.plasmashell.desktop"));
        QTRY_COMPARE(install.stage(), QStringLiteral("failed"));
        QVERIFY(install.why().contains(QStringLiteral("Plasma is part of what the system runs on")));
        // Konsole, Plasma's own apps by their group, and what another
        // package needs, all stay, before any password is asked.
        for (const char *entry : {"org.kde.konsole.desktop", "org.kde.ksystemlog.desktop", "org.example.viewer.desktop"}) {
            install.removeApp(QString::fromLatin1(entry));
            QTRY_COMPARE(install.stage(), QStringLiteral("failed"));
            QVERIFY2(install.why().contains(QStringLiteral("is part of what the system runs on")), entry);
        }
        install.removeApp(QStringLiteral("nowhere.desktop"));
        QTRY_COMPARE(install.stage(), QStringLiteral("failed"));
        QVERIFY(install.why().startsWith(QStringLiteral("No package on this computer owns")));
        // Nothing shaped otherwise is looked for.
        install.removeApp(QStringLiteral("../../etc/passwd"));
        QCOMPARE(install.stage(), QStringLiteral("asking"));
        QVERIFY(install.removing());
    }

    void webAppsBrowserIsReadByTheEntrysQuoting()
    {
        // Chromium's own line: the quote opens before the flag.
        QCOMPARE(AppInstall::webUninstall(QStringLiteral(
                     "/usr/bin/chromium \"--profile-directory=Profile 1\" --app-id=fklnhlgfamfeknafaldenkmoeccpkmmf")),
                 (QStringList{QStringLiteral("/usr/bin/chromium"), QStringLiteral("--profile-directory=Profile 1"),
                              QStringLiteral("--app-id=fklnhlgfamfeknafaldenkmoeccpkmmf")}));
        // Quoted after the flag, unquoted, and a browser path with a space.
        QCOMPARE(AppInstall::webUninstall(QStringLiteral(
                     "chromium --profile-directory=\"Profile 2\" --app-id=fklnhlgfamfeknafaldenkmoeccpkmmf %U")),
                 (QStringList{QStringLiteral("chromium"), QStringLiteral("--profile-directory=Profile 2"),
                              QStringLiteral("--app-id=fklnhlgfamfeknafaldenkmoeccpkmmf")}));
        QCOMPARE(AppInstall::webUninstall(QStringLiteral(
                     "\"/opt/My Browser/brave\" --profile-directory=Default --app-id=fklnhlgfamfeknafaldenkmoeccpkmmf")),
                 (QStringList{QStringLiteral("/opt/My Browser/brave"), QStringLiteral("--profile-directory=Default"),
                              QStringLiteral("--app-id=fklnhlgfamfeknafaldenkmoeccpkmmf")}));
        // A Flatpak browser keeps its run command, without file forwarding.
        QCOMPARE(AppInstall::webUninstall(QStringLiteral(
                     "/usr/bin/flatpak run --command=chromium org.chromium.Chromium @@u %U @@ "
                     "--profile-directory=Default --app-id=fklnhlgfamfeknafaldenkmoeccpkmmf")),
                 (QStringList{QStringLiteral("/usr/bin/flatpak"), QStringLiteral("run"), QStringLiteral("--command=chromium"),
                              QStringLiteral("org.chromium.Chromium"), QStringLiteral("--profile-directory=Default"),
                              QStringLiteral("--app-id=fklnhlgfamfeknafaldenkmoeccpkmmf")}));
        // No app id, no browser, or an open quote: nothing to run.
        QVERIFY(AppInstall::webUninstall(QStringLiteral("chromium --profile-directory=Default")).isEmpty());
        QVERIFY(AppInstall::webUninstall(QStringLiteral("--app-id=fklnhlgfamfeknafaldenkmoeccpkmmf")).isEmpty());
        QVERIFY(AppInstall::webUninstall(QStringLiteral("chromium \"--app-id=fklnhlgfamfeknafaldenkmoeccpkmmf")).isEmpty());
    }

    void webAndAndroidAppsAreRemovedByWhatInstalledThem()
    {
        QTemporaryDir data;
        const QString mine = data.filePath(QStringLiteral("home"));
        const QString web = QStringLiteral("chrome-abcdefghijklmnopabcdefghijklmnop-Profile_1.desktop");
        QVERIFY(write(mine + QStringLiteral("/applications/") + web,
                      QStringLiteral("[Desktop Entry]\nName=YouTube\n"
                                     "Exec=chromium \"--profile-directory=Profile 1\" --app-id=abcdefghijklmnopabcdefghijklmnop\n")));
        QVERIFY(write(mine + QStringLiteral("/applications/waydroid.com.whatsapp.desktop"),
                      QStringLiteral("[Desktop Entry]\nName=WhatsApp\nExec=waydroid app launch com.whatsapp\n")));
        QVERIFY(write(mine + QStringLiteral("/applications/waydroid.com.android.settings.desktop"),
                      QStringLiteral("[Desktop Entry]\nName=Settings\nExec=waydroid app launch com.android.settings\n")));
        const QByteArray oldHome = qgetenv("XDG_DATA_HOME");
        const QByteArray oldDirs = qgetenv("XDG_DATA_DIRS");
        qputenv("XDG_DATA_HOME", mine.toUtf8());
        qputenv("XDG_DATA_DIRS", data.filePath(QStringLiteral("none")).toUtf8());
        const auto restore = qScopeGuard([&] {
            oldHome.isNull() ? qunsetenv("XDG_DATA_HOME") : qputenv("XDG_DATA_HOME", oldHome);
            oldDirs.isNull() ? qunsetenv("XDG_DATA_DIRS") : qputenv("XDG_DATA_DIRS", oldDirs);
        });
        // The browser removes its own entry, as Chromium does; Waydroid
        // removes the app only while Android runs.
        const QString marks = data.path();
        StandIns standIns;
        QVERIFY(standIns.add(QStringLiteral("chromium"), QStringLiteral(
            "echo \"$*\" > '%1/browser'\nrm -f \"$XDG_DATA_HOME/applications/%2\"\n").arg(marks, web)));
        QVERIFY(standIns.add(QStringLiteral("waydroid"), QStringLiteral(
            "case \"$1 $2\" in\n"
            "'status ') [ -f '%1/running' ] && echo 'Session:\tRUNNING' || echo 'Session:\tSTOPPED' ;;\n"
            "'session start') touch '%1/running' ;;\n"
            "'session stop') rm -f '%1/running'; touch '%1/stopped' ;;\n"
            "'app list') [ -f '%1/removed' ] || echo 'packageName: com.whatsapp' ;;\n"
            "'app remove') [ -f '%1/running' ] && touch '%1/removed' ;;\n"
            "esac\n").arg(marks)));
        QTemporaryDir logs;
        AppInstall install;
        install.setElevate({});
        install.setLogFolder(logs.path());
        install.setWriteDown([](const QString &, const QString &, const QString &, QString *) { return true; });

        install.removeApp(web);
        QTRY_COMPARE(install.stage(), QStringLiteral("confirm"));
        QCOMPARE(install.pickedMap().value(QStringLiteral("source")).toString(), QStringLiteral("web"));
        QCOMPARE(install.pickedMap().value(QStringLiteral("name")).toString(), QStringLiteral("YouTube"));
        install.confirmRemove();
        QTRY_COMPARE_WITH_TIMEOUT(install.stage(), QStringLiteral("removed"), 15000);
        QFile browser(marks + QStringLiteral("/browser"));
        QVERIFY(browser.open(QIODevice::ReadOnly));
        QCOMPARE(browser.readAll().trimmed(),
                 QByteArray("--profile-directory=Profile 1 --app-id=abcdefghijklmnopabcdefghijklmnop"));

        install.removeApp(QStringLiteral("waydroid.com.whatsapp.desktop"));
        QTRY_COMPARE(install.stage(), QStringLiteral("confirm"));
        QCOMPARE(install.pickedMap().value(QStringLiteral("package")).toString(), QStringLiteral("com.whatsapp"));
        install.confirmRemove();
        QTRY_COMPARE_WITH_TIMEOUT(install.stage(), QStringLiteral("removed"), 20000);
        // Android was started for it, and stopped again after.
        QVERIFY(QFile::exists(marks + QStringLiteral("/stopped")));
        QVERIFY(!QFile::exists(mine + QStringLiteral("/applications/waydroid.com.whatsapp.desktop")));

        // Android's own apps stay.
        install.removeApp(QStringLiteral("waydroid.com.android.settings.desktop"));
        QTRY_COMPARE(install.stage(), QStringLiteral("failed"));
        QVERIFY(install.why().contains(QStringLiteral("is part of Android")));
    }

    // A Flathub app is said by the name its launcher shows, and one no longer
    // here by its id.
    void flathubAppsBearTheirOwnNames()
    {
        const QString apps = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/applications");
        QVERIFY(QDir().mkpath(apps));
        QFile launcher(apps + QStringLiteral("/org.example.kpat.desktop"));
        QVERIFY(launcher.open(QIODevice::WriteOnly));
        launcher.write("[Desktop Entry]\nType=Application\nName=KPatience\nExec=kpat\n");
        launcher.close();
        QCOMPARE(SettingRows::flatpakName(QStringLiteral("org.example.kpat")), QStringLiteral("KPatience"));
        QVERIFY(launcher.remove());
        QCOMPARE(SettingRows::flatpakName(QStringLiteral("org.example.kpat")), QStringLiteral("Kpat"));
        QCOMPARE(SettingRows::flatpakName(QStringLiteral("com.example.Client")), QStringLiteral("Example"));
    }

    // Restore points and What changed keep one clock, so a time in the one can
    // be found in the other.
    void restorePointsKeepWhatChangedsClock()
    {
        RestorePoints::Look look = RestorePoints::readLook(fixture(QStringLiteral("restore-look.txt")));
        const QDateTime afternoon(QDate::currentDate(), QTime(15, 5));
        look.points.first().date = afternoon;
        const QString when = look.points.first().toMap().value(QStringLiteral("when")).toString();
        QCOMPARE(when, QStringLiteral("Today, ") + SettingRows::timeWords(afternoon));
        QVERIFY2(when.endsWith(QStringLiteral("3:05 pm")), qPrintable(when));
    }

    void whatAGoneBrowserLeftIsClearedAndNothingElse()
    {
        QTemporaryDir data;
        const QString mine = data.filePath(QStringLiteral("home"));
        const QString config = data.filePath(QStringLiteral("config"));
        const QString apps = mine + QStringLiteral("/applications/");
        const QString icons = mine + QStringLiteral("/icons/hicolor/");
        const QString id = QStringLiteral("abcdefghijklmnopabcdefghijklmnop");
        const QString stem = QStringLiteral("chrome-%1-Default").arg(id);
        const QString other = QStringLiteral("chrome-%1-Default").arg(QStringLiteral("bacdefghijklmnopabcdefghijklmnop"));
        const auto entry = [](const QString &name, const QString &browser, const QString &app) {
            return QStringLiteral("[Desktop Entry]\nName=%1\nIcon=chrome\nExec=%2 --profile-directory=Default --app-id=%3\n").arg(name, browser, app);
        };
        const QString gone = data.filePath(QStringLiteral("it's gone/chrome"));
        const QString quoted = QLatin1Char('"') + gone + QLatin1Char('"');
        QVERIFY(write(apps + stem + QStringLiteral(".desktop"), entry(QStringLiteral("Vault"), quoted, id)));
        QVERIFY(write(icons + QStringLiteral("48x48/apps/") + stem + QStringLiteral(".png"), QStringLiteral("small")));
        QVERIFY(write(icons + QStringLiteral("256x256/apps/") + stem + QStringLiteral(".png"), QStringLiteral("big")));
        QVERIFY(write(config + QStringLiteral("/autostart/") + stem + QStringLiteral(".desktop"), entry(QStringLiteral("Vault"), quoted, id)));
        // Never its own: another web app of the same browser, a picture the
        // person keeps under the same name, an icon that is a link, and the
        // icon another app's entry names.
        const QStringList kept{apps + other + QStringLiteral(".desktop"), icons + QStringLiteral("48x48/apps/") + other + QStringLiteral(".png"),
                               icons + QStringLiteral("mine/apps/") + stem + QStringLiteral(".png"),
                               icons + QStringLiteral("48x48/apps/chrome.png"), data.filePath(QStringLiteral("linked.png"))};
        QVERIFY(write(kept.at(0), entry(QStringLiteral("Other"), quoted, QStringLiteral("bacdefghijklmnopabcdefghijklmnop"))));
        for (const QString &file : kept.mid(1))
            QVERIFY(write(file, QStringLiteral("kept")));
        const QString link = icons + QStringLiteral("64x64/apps/") + stem + QStringLiteral(".png");
        QVERIFY(QDir().mkpath(QFileInfo(link).path()) && QFile::link(kept.last(), link));

        const QByteArray oldHome = qgetenv("XDG_DATA_HOME");
        const QByteArray oldConfig = qgetenv("XDG_CONFIG_HOME");
        qputenv("XDG_DATA_HOME", mine.toUtf8());
        qputenv("XDG_CONFIG_HOME", config.toUtf8());
        const auto restore = qScopeGuard([&] {
            oldHome.isNull() ? qunsetenv("XDG_DATA_HOME") : qputenv("XDG_DATA_HOME", oldHome);
            oldConfig.isNull() ? qunsetenv("XDG_CONFIG_HOME") : qputenv("XDG_CONFIG_HOME", oldConfig);
        });
        ChangeRunner runner(data.filePath(QStringLiteral("changes")));
        QString title;
        AppInstall install;
        install.setElevate({});
        install.setWriteDown([](const QString &, const QString &, const QString &, QString *) { return true; });
        install.setMakeChange([&](const ChangeProposal &change) {
            title = change.title;
            return runner.make(change);
        });
        connect(&runner, &ChangeRunner::made, &install,
                [&install](const ChangeRunner::Record &record) { install.changeMade(record.id, record.output); });

        // Said before anything is tried, and nothing goes before the yes.
        install.removeApp(stem + QStringLiteral(".desktop"));
        QTRY_COMPARE(install.stage(), QStringLiteral("confirm"));
        QVERIFY(install.pickedMap().value(QStringLiteral("leftover")).toBool());
        const QStringList went{apps + stem + QStringLiteral(".desktop"), icons + QStringLiteral("256x256/apps/") + stem + QStringLiteral(".png"),
                               icons + QStringLiteral("48x48/apps/") + stem + QStringLiteral(".png"),
                               config + QStringLiteral("/autostart/") + stem + QStringLiteral(".desktop")};
        QStringList listed = install.results().isEmpty() ? QStringList() : AppInstall::leftovers(install.results().constFirst());
        QStringList expected = went;
        listed.sort();
        expected.sort();
        QCOMPARE(listed, expected);
        QVERIFY(QFile::exists(went.first()));
        if (ChangeRunner::bubblewrap().isEmpty())
            QSKIP("needs bubblewrap");
        QFile::setPermissions(went.first(), QFile::permissions(went.first()) | QFile::ExeOwner);
        install.confirmRemove();
        QTRY_VERIFY(install.stage() != QLatin1String("removing"));
        const QList<ChangeRunner::Record> records = runner.records();
        QVERIFY(!records.isEmpty());
        if (records.constFirst().output.contains(QLatin1String("bwrap:")))
            QSKIP("bubblewrap can't run here");
        QCOMPARE(install.stage(), QStringLiteral("removed"));
        QCOMPARE(title, QStringLiteral("Cleared what was left of Vault"));
        for (const QString &file : went)
            QVERIFY2(!QFileInfo::exists(file), qPrintable(file));
        for (const QString &file : kept)
            QVERIFY2(QFileInfo::exists(file), qPrintable(file));
        QVERIFY(QFileInfo(link).isSymLink());

        // Undo brings every one back as it was.
        QVERIFY(records.constFirst().canUndo());
        QSignalSpy undone(&runner, &ChangeRunner::undone);
        QVERIFY(runner.undo(records.constFirst().id));
        QTRY_COMPARE(undone.size(), 1);
        for (const QString &file : went)
            QVERIFY2(QFileInfo::exists(file), qPrintable(file));
        QVERIFY(QFileInfo(went.first()).isExecutable());

        // With no way back there is no clearing.
        install.setMakeChange({});
        install.removeApp(stem + QStringLiteral(".desktop"));
        QTRY_COMPARE(install.stage(), QStringLiteral("confirm"));
        install.confirmRemove();
        QCOMPARE(install.stage(), QStringLiteral("failed"));
        QVERIFY(install.why().contains(QStringLiteral("couldn't be started with a way back")));
        QVERIFY(QFile::exists(went.first()));

        // An entry that is a link is somebody else's file.
        QVERIFY(QFile::rename(went.first(), data.filePath(QStringLiteral("elsewhere.desktop"))));
        QVERIFY(QFile::link(data.filePath(QStringLiteral("elsewhere.desktop")), went.first()));
        install.removeApp(stem + QStringLiteral(".desktop"));
        QTRY_COMPARE(install.stage(), QStringLiteral("failed"));
        QVERIFY(install.why().contains(QStringLiteral("left as it is")));
        QVERIFY(QFileInfo(went.first()).isSymLink());
    }

    void aRemovalThatFailsSaysWhy()
    {
        QTemporaryDir data;
        const QString mine = data.filePath(QStringLiteral("home"));
        const QString web = QStringLiteral("chrome-abcdefghijklmnopabcdefghijklmnop-Default.desktop");
        const QString flatpak = QStringLiteral("org.chromium.Chromium.flextop.") + web;
        const QString android = QStringLiteral("waydroid.com.whatsapp.desktop");
        const QByteArray oldHome = qgetenv("XDG_DATA_HOME");
        const QByteArray oldDirs = qgetenv("XDG_DATA_DIRS");
        qputenv("XDG_DATA_HOME", mine.toUtf8());
        qputenv("XDG_DATA_DIRS", data.filePath(QStringLiteral("none")).toUtf8());
        const auto restore = qScopeGuard([&] {
            oldHome.isNull() ? qunsetenv("XDG_DATA_HOME") : qputenv("XDG_DATA_HOME", oldHome);
            oldDirs.isNull() ? qunsetenv("XDG_DATA_DIRS") : qputenv("XDG_DATA_DIRS", oldDirs);
        });
        QVERIFY(write(mine + QStringLiteral("/applications/") + web,
                      QStringLiteral("[Desktop Entry]\nName=YouTube\nExec=split-rock-test-browser --app-id=abcdefghijklmnopabcdefghijklmnop\n")));
        QVERIFY(write(mine + QStringLiteral("/applications/") + flatpak,
                      QStringLiteral("[Desktop Entry]\nName=Maps\nExec=/usr/bin/env\n")));
        QVERIFY(write(mine + QStringLiteral("/applications/") + android,
                      QStringLiteral("[Desktop Entry]\nName=WhatsApp\nExec=waydroid app launch com.whatsapp\n")));
        QTemporaryDir logs;
        AppInstall install;
        install.setElevate({});
        install.setLogFolder(logs.path());
        install.setWriteDown([](const QString &, const QString &, const QString &, QString *) { return true; });
        const auto fails = [&install](const QString &entry, const QString &words) {
            install.removeApp(entry);
            const bool asked = QTest::qWaitFor([&] { return install.stage() == QLatin1String("confirm"); }, 5000);
            if (!asked || install.pickedMap().value(QStringLiteral("leftover")).toBool())
                return QStringLiteral("not asked: ") + install.stage() + QLatin1Char(' ') + install.why();
            install.confirmRemove();
            if (!QTest::qWaitFor([&] { return install.stage() == QLatin1String("failed"); }, 15000))
                return QStringLiteral("didn't fail");
            return install.why().contains(words) && !install.why().contains(QStringLiteral("system's log")) ? QString() : install.why();
        };

        // The browser that ends at once, as when its window is closed.
        StandIns standIns;
        QVERIFY(standIns.add(QStringLiteral("split-rock-test-browser"), QStringLiteral("exit 0\n")));
        QCOMPARE(fails(web, QStringLiteral("closed before Uninstall was picked")), QString());
        // Gone between the look and the yes.
        install.setMakerScript(QStringLiteral("true"));
        install.setWebRemoveScript(QStringLiteral("echo 'refused: the browser is gone'; exit 1"));
        QCOMPARE(fails(web, QStringLiteral("isn't on this computer any more. Pick YouTube again")), QString());

        // Android that is gone is a shortcut to clear.
        install.setMakerScript(QStringLiteral("echo gone"));
        install.removeApp(android);
        QTRY_COMPARE(install.stage(), QStringLiteral("confirm"));
        QVERIFY(install.pickedMap().value(QStringLiteral("leftover")).toBool());
        QCOMPARE(AppInstall::leftovers(install.results().constFirst()), QStringList{mine + QStringLiteral("/applications/") + android});
        install.setMakerScript(QStringLiteral("true"));
        install.setAndroidRemoveScript(QStringLiteral("echo \"refused: Android didn't start\"; exit 1"));
        QCOMPARE(fails(android, QStringLiteral("it didn't start")), QString());

        // An entry already gone, and one whose browser can't be told.
        install.setOwnerScript(QStringLiteral("printf 'web\\t%s\\tGone\\t\\n' \"$1\""));
        install.removeApp(QStringLiteral("nothing-here.desktop"));
        QTRY_COMPARE(install.stage(), QStringLiteral("failed"));
        QVERIFY(install.pickedMap().value(QStringLiteral("gone")).toBool());
        install.removeApp(flatpak);
        QTRY_COMPARE(install.stage(), QStringLiteral("failed"));
        QVERIFY(install.why().contains(QStringLiteral("couldn't be told")));

        // Flathub's: in both the person's and the system's apps, and a
        // password prompt that was closed.
        const QString marks = data.filePath(QStringLiteral("marks"));
        QVERIFY(standIns.add(QStringLiteral("flatpak"), QStringLiteral(
            "case \"$*\" in\n"
            "'list --user --app'*|'list --system --app'*) echo org.example.App ;;\n"
            "'uninstall --user -y'*) echo \"$*\" >> '%1' ;;\n"
            "'uninstall --system -y'*) echo \"$*\" >> '%1'; [ -f '%1.closed' ] || exit 0\n"
            "    echo 'error: Flatpak system operation Uninstall not allowed for user'; exit 1 ;;\n"
            "'info org.chromium.Chromium') echo 'error: org.chromium.Chromium/*unspecified*/*unspecified* not installed' >&2; exit 1 ;;\n"
            "esac\n").arg(marks)));
        install.setOwnerScript(QStringLiteral("printf 'flathub\\torg.example.App\\tExample\\t\\n'"));
        install.removeApp(QStringLiteral("org.example.App.desktop"));
        QTRY_COMPARE(install.stage(), QStringLiteral("confirm"));
        install.confirmRemove();
        QTRY_COMPARE(install.stage(), QStringLiteral("removed"));
        QFile made(marks);
        QVERIFY(made.open(QIODevice::ReadOnly));
        QCOMPARE(made.readAll(), QByteArray("uninstall --user -y --noninteractive org.example.App\n"
                                            "uninstall --system -y --noninteractive org.example.App\n"));
        QVERIFY(write(marks + QStringLiteral(".closed"), QString()));
        QCOMPARE(fails(QStringLiteral("org.example.App.desktop"), QStringLiteral("Your own copy of Example is removed")), QString());
        install.setFlathubRemoveScript(QStringLiteral("echo 'error: Flatpak system operation Uninstall not allowed for user'; exit 1"));
        QCOMPARE(fails(QStringLiteral("org.example.App.desktop"), QStringLiteral("password prompt was closed")), QString());

        // A browser from Flathub that was removed: Flatpak itself is still
        // here, so the browser is asked after.
        QVERIFY(write(mine + QStringLiteral("/applications/") + flatpak,
                      QStringLiteral("[Desktop Entry]\nName=Maps\nExec=flatpak run --command=chromium org.chromium.Chromium "
                                     "--app-id=abcdefghijklmnopabcdefghijklmnop\n")));
        AppInstall fresh;
        fresh.removeApp(flatpak);
        QTRY_COMPARE(fresh.stage(), QStringLiteral("confirm"));
        QVERIFY(fresh.pickedMap().value(QStringLiteral("leftover")).toBool());
    }

    void restorePointsSayWhatCameNext()
    {
        const RestorePoints::Look look = RestorePoints::readLook(fixture(QStringLiteral("restore-look.txt")));
        QVERIFY(look.configured);
        QCOMPARE(look.menu, QStringLiteral("limine"));
        QCOMPARE(look.keepTool, QStringLiteral("btrfs-assistant-launcher"));
        // Limine's own tool, where it is there, puts the matching kernel back.
        QString limine = fixture(QStringLiteral("restore-look.txt"));
        limine.replace(QStringLiteral("@@ tools\n"), QStringLiteral("@@ tools\nlimine-snapper-restore\n"));
        QCOMPARE(RestorePoints::readLook(limine).keepTool, QStringLiteral("limine-snapper-restore"));
        QCOMPARE(look.bootedFrom, -1);
        QVERIFY(look.homeSeparate);
        // Pairs are one point; the one after is left out, newest first.
        QCOMPARE(look.points.size(), 3);
        QCOMPARE(look.points.at(0).number, 313);
        QCOMPARE(look.points.at(0).what, QStringLiteral("Before updating the computer"));
        QCOMPARE(look.points.at(1).what, QStringLiteral("Before installing okular"));
        QCOMPARE(look.points.at(2).kind, QStringLiteral("timeline"));
        // Which are Split Rock's own, and how many the system keeps.
        QVERIFY(look.points.at(0).own);
        QVERIFY(!look.points.at(1).own);
        QVERIFY(look.cleanup);
        QCOMPARE(look.limit, 50);
        QCOMPARE(look.limitImportant, 15);

        QCOMPARE(RestorePoints::describe(QStringLiteral("pacman -Rns qt5-tools python-pip"), QStringLiteral("number")),
                 QStringLiteral("Before removing qt5-tools, python-pip"));
        QCOMPARE(RestorePoints::describe(QStringLiteral("pacman -Syu"), QStringLiteral("number")),
                 QStringLiteral("Before updating the computer"));
        QCOMPARE(RestorePoints::describe(QStringLiteral("Split Rock: Install okular"), QStringLiteral("number")),
                 QStringLiteral("Before installing okular"));
        QCOMPARE(RestorePoints::describe(QStringLiteral("Genie: Remove main-keyboard-git"), QStringLiteral("number")),
                 QStringLiteral("Before removing main-keyboard-git"));
        // A helper's long words, and the package files it built, read plainly.
        QCOMPARE(RestorePoints::describe(QStringLiteral("pacman --upgrade --color=always --noconfirm -- "
                                                        "/home/user/.cache/paru/clone/thing/thing-1-1-x86_64.pkg.tar.zst"),
                                         QStringLiteral("number")),
                 QStringLiteral("Before installing a community app"));
        QCOMPARE(RestorePoints::describe(QStringLiteral("pacman --sync --needed vlc"), QStringLiteral("number")),
                 QStringLiteral("Before installing vlc"));
        // An option's value after it, as Install an app's own job writes it,
        // is no app.
        QCOMPARE(RestorePoints::describe(QStringLiteral("pacman -S --needed --noconfirm --noprogressbar --color never -- discover"),
                                         QStringLiteral("number")),
                 QStringLiteral("Before installing discover"));
        QVERIFY(RestorePoints::isOwn(QStringLiteral("Genie: Update")));
        QVERIFY(RestorePoints::isOwn(QStringLiteral("Shuffle Core: Update")));
        QVERIFY(!RestorePoints::isOwn(QStringLiteral("pacman -Syu")));

        // Started from one: the computer runs on its snapshot.
        QString booted = fixture(QStringLiteral("restore-look.txt"));
        booted.replace(QStringLiteral("rootflags=subvol=/@"), QStringLiteral("rootflags=subvol=/@/.snapshots/313/snapshot"));
        QCOMPARE(RestorePoints::readLook(booted).bootedFrom, 313);
        // The same with restore points in a folder of another name, and / laid
        // over with a scratch layer, which snapper can't be asked about.
        QTemporaryDir dir;
        const QString inside = dir.filePath(QStringLiteral("inside.txt"));
        QFile look2(inside);
        QVERIFY(look2.open(QIODevice::WriteOnly));
        look2.write("@@ snapper\n@@ stopped\n@@ list\n@@ menu\nlimine\n@@ root\nrw,relatime,lowerdir=/sysroot,upperdir=/cowspace/upper\n"
                    "quiet root=UUID=1 rw rootflags=noatime,subvol=/@snapshots/7/snapshot splash\n@@ inside\n7\n@@ home\nrw,subvol=/@home\n"
                    "@@ limits\n@@ free\n@@ tools\nlimine-snapper-restore\n@@ end\n");
        look2.close();
        RestorePoints running;
        running.setLookScript(QStringLiteral("cat '%1'").arg(inside));
        running.check();
        QTRY_COMPARE(running.stage(), QStringLiteral("booted"));
        QCOMPARE(running.bootedFrom(), 7);
        QCOMPARE(running.keepTool(), QStringLiteral("limine-snapper-restore"));
        // One kept for good that still starts by its number is the system now;
        // only its own number stays guarded.
        booted.replace(QStringLiteral("@@ home\n"), QStringLiteral("@@ inside\n@@ home\n"));
        QFile kept(inside);
        QVERIFY(kept.open(QIODevice::WriteOnly | QIODevice::Truncate) && kept.write(booted.toUtf8()) > 0);
        kept.close();
        running.check();
        QTRY_COMPARE(running.stage(), QStringLiteral("ready"));
        QCOMPARE(running.bootedFrom(), 313);

        // Listing needs the password where the person may not.
        QCOMPARE(RestorePoints::readLook(QStringLiteral("@@ snapper\nyes\n@@ list\nNo permissions.\n@@ end\n")).denied, true);
        // A snapper that can't start, or says anything but its list, is not
        // one with no restore points.
        const auto said = [](const char *list) {
            return RestorePoints::readLook(QStringLiteral("@@ snapper\nyes\n@@ list\n%1\n@@ end\n").arg(QLatin1String(list)));
        };
        QVERIFY(said("snapper: error while loading shared libraries: libboost_thread.so.1.92.0: cannot open shared object file: "
                     "No such file or directory").unreadable);
        QVERIFY(said("").unreadable);
        QVERIFY(!said("{\"root\": []}").unreadable && !said("No permissions.").unreadable);
        // None set up here at all: that is none.
        QVERIFY(!RestorePoints::readLook(QStringLiteral("@@ snapper\n@@ list\n@@ end\n")).unreadable);
    }

    void goingBackSaysWhereToTap()
    {
        RestorePoints restore;
        restore.setLookScript(printing(QStringLiteral("restore-look.txt")));
        restore.check();
        QTRY_COMPARE(restore.stage(), QStringLiteral("ready"));
        restore.choose(311);
        QCOMPARE(restore.stage(), QStringLiteral("chosen"));
        const QStringList steps = restore.steps();
        QVERIFY(steps.join(QLatin1Char(' ')).contains(QStringLiteral("open Snapshots")));
        QVERIFY(steps.join(QLatin1Char(' ')).contains(QStringLiteral("number 311")));
        QVERIFY(steps.last().contains(QStringLiteral("press Keep this")));
        restore.back();
        QCOMPARE(restore.stage(), QStringLiteral("ready"));

        // inputOS's menu has its own name for them.
        QString named = fixture(QStringLiteral("restore-look.txt"));
        QVERIFY(named.contains(QStringLiteral("@@ menu\n")));
        named.replace(QStringLiteral("@@ menu\n"), QStringLiteral("@@ menu\ninputos\n"));
        restore.setLookScript(QStringLiteral("cat <<'EOF'\n") + named + QStringLiteral("\nEOF"));
        restore.check();
        QTRY_COMPARE(restore.stage(), QStringLiteral("ready"));
        restore.choose(311);
        QVERIFY(restore.steps().join(QLatin1Char(' ')).contains(QStringLiteral("open Restore points")));

        // And it can start one by itself, where the menu needs no visit.
        QVERIFY(!restore.starts());
        named.replace(QStringLiteral("@@ menu\n"), QStringLiteral("@@ menu\ninto\n"));
        restore.setLookScript(QStringLiteral("cat <<'EOF'\n") + named + QStringLiteral("\nEOF"));
        restore.check();
        QTRY_COMPARE(restore.stage(), QStringLiteral("ready"));
        restore.choose(311);
        QVERIFY(restore.starts());
        QVERIFY(restore.steps().first().contains(QStringLiteral("Press Start it")));
        QVERIFY(!restore.steps().join(QLatin1Char(' ')).contains(QStringLiteral("startup menu")));
        QVERIFY(restore.steps().last().contains(QStringLiteral("press Keep this")));

        // With no tool to keep one, there is no Keep this to tap.
        const QString look = fixture(QStringLiteral("restore-look.txt"));
        restore.setLookScript(QStringLiteral("cat <<'EOF'\n") + look.section(QStringLiteral("@@ tools"), 0, 0) + QStringLiteral("@@ end\nEOF"));
        restore.check();
        QTRY_COMPARE(restore.stage(), QStringLiteral("ready"));
        restore.choose(311);
        QVERIFY(restore.keepTool().isEmpty());
        QVERIFY(!restore.steps().last().contains(QStringLiteral("Keep this")));
        QVERIFY(restore.steps().last().contains(QStringLiteral("install Btrfs Assistant")));
    }

    void eachAdministratorJobHasAPromptOfItsOwn()
    {
        // pkexec picks the polkit action by the program and its first
        // argument, the job; a job without one would show the raw command
        // line, and one matching the program alone could be picked for any.
        QFile admin(QStringLiteral(PROJECT_DIR "/src/admin/split-rock-admin"));
        QVERIFY(admin.open(QIODevice::ReadOnly));
        const QString script = QString::fromUtf8(admin.readAll());
        QFile policy(QStringLiteral(PROJECT_DIR "/data/io.github.carlsonjm.splitrock.admin.policy.in"));
        QVERIFY(policy.open(QIODevice::ReadOnly));
        QString actions = QString::fromUtf8(policy.readAll());
        // Protector's switches are the administrator's jobs too, asked under
        // Protector's own prompts.
        QFile protector(QStringLiteral(PROJECT_DIR "/data/io.github.carlsonjm.splitrock.protector.policy.in"));
        QVERIFY(protector.open(QIODevice::ReadOnly));
        const QString protectorActions = QString::fromUtf8(protector.readAll());
        const QStringList protectorJobs{QStringLiteral("remote-login"), QStringLiteral("tightening"), QStringLiteral("firewall"), QStringLiteral("home-network")};
        // The jobs that run as the person need no prompt.
        const QStringList asPerson{QStringLiteral("unused"), QStringLiteral("kept"), QStringLiteral("package-versions"),
                                   QStringLiteral("package-changed"), QStringLiteral("servers-look")};
        static const QRegularExpression job(QStringLiteral(R"(^([a-z|-]+)\)$)"), QRegularExpression::MultilineOption);
        const qsizetype from = script.indexOf(QStringLiteral("case $job in"));
        QVERIFY(from > 0);
        QStringList jobs;
        for (auto it = job.globalMatch(script, from); it.hasNext();)
            jobs += it.next().captured(1).split(QLatin1Char('|'));
        QVERIFY(jobs.contains(QStringLiteral("restore-list")));
        QVERIFY(jobs.contains(QStringLiteral("appstore")));
        for (const QString &name : jobs) {
            if (asPerson.contains(name))
                continue;
            if (protectorJobs.contains(name)) {
                QVERIFY2(protectorActions.contains(QStringLiteral("<action id=\"io.github.carlsonjm.splitrock.protector.%1\">").arg(name)),
                         qPrintable(name));
                continue;
            }
            QVERIFY2(actions.contains(QStringLiteral("<action id=\"io.github.carlsonjm.splitrock.admin.%1\">").arg(name)),
                     qPrintable(name));
            QVERIFY2(actions.contains(QStringLiteral("exec.argv1\">%1</annotate>").arg(name)), qPrintable(name));
        }
        QCOMPARE(actions.count(QStringLiteral("exec.path")), actions.count(QStringLiteral("exec.argv1")));
        // Reading the restore points is the only one without the password, and
        // only in the person's own session at the computer.
        QCOMPARE(actions.count(QStringLiteral("<allow_active>yes</allow_active>")), 1);
        QCOMPARE(actions.count(QStringLiteral("<allow_any>auth_admin</allow_any>")), actions.count(QStringLiteral("<action ")));
        QCOMPARE(actions.count(QStringLiteral("<allow_inactive>auth_admin</allow_inactive>")), actions.count(QStringLiteral("<action ")));
        const qsizetype list = actions.indexOf(QStringLiteral("admin.restore-list\""));
        QVERIFY(actions.indexOf(QStringLiteral("<allow_active>yes</allow_active>")) > list);
        QVERIFY(actions.indexOf(QStringLiteral("<allow_active>yes</allow_active>")) < actions.indexOf(QStringLiteral("</action>"), list));
    }

    // Deleting restore points: each with the one taken after it, and never
    // the one the computer runs on or starts from.
    void theAdministratorDeletesOnlyRestorePointsThatMayGo()
    {
        StandIns standIns;
        const QString ran = standIns.path() + QStringLiteral("/ran");
        QVERIFY(standIns.add(QStringLiteral("snapper"), QStringLiteral(
            "case \"$*\" in\n"
            "*--csvout*) printf '%s\\n' number,type,pre-number,default,active 0,single,,no,no 4,pre,,no,no 5,post,4,no,no "
            "6,single,,no,no 7,pre,,no,no 8,post,7,yes,yes ;;\n"
            "*) echo \"snapper $*\" >> '%1' ;;\n"
            "esac\n").arg(ran)));
        const auto job = [](const QStringList &arguments) {
            QProcess p;
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(adminInSource().first(), arguments);
            p.closeWriteChannel();
            if (!p.waitForFinished(20000))
                return -1;
            return p.exitCode();
        };
        const auto said = [&ran] {
            QFile file(ran);
            const QString text = file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
            file.remove();
            return text;
        };
        QCOMPARE(job({QStringLiteral("restore-delete"), QStringLiteral("4"), QStringLiteral("6")}), 0);
        QCOMPARE(said(), QStringLiteral("snapper -c root delete --sync 4 5 6\n"));
        // The pair the computer starts from, a post alone, a number not
        // there, and anything that isn't a number are refused, with nothing
        // deleted.
        for (const QStringList &refused : QList<QStringList>{{QStringLiteral("7")},
                                                              {QStringLiteral("5")},
                                                              {QStringLiteral("9")},
                                                              {QStringLiteral("4"), QStringLiteral("0")},
                                                              {QStringLiteral("4;reboot")},
                                                              {}}) {
            QCOMPARE(job(QStringList{QStringLiteral("restore-delete")} + refused), 2);
            QCOMPARE(said(), QString());
        }
        // Nor the one the computer was started from in the startup menu, which
        // only the kernel's own line tells, whatever folder they are kept in.
        const QString line = standIns.path() + QStringLiteral("/cmdline");
        qputenv("SPLIT_ROCK_ADMIN_CMDLINE", line.toUtf8());
        const auto startedFrom = [&line](const char *text) {
            QFile file(line);
            return file.open(QIODevice::WriteOnly) && file.write(text) > 0;
        };
        const QStringList sixth{QStringLiteral("restore-delete"), QStringLiteral("6")};
        for (const char *from : {"quiet rw rootflags=noatime,subvol=/@snapshots/6/snapshot splash\n",
                                 "quiet rw rootflags=subvol=/@/.snapshots/6/snapshot\n"}) {
            QVERIFY(startedFrom(from));
            QCOMPARE(job(sixth), 2);
            QCOMPARE(said(), QString());
        }
        QVERIFY(startedFrom("quiet rw rootflags=subvol=/@\n"));
        QCOMPARE(job(sixth), 0);
        QCOMPARE(said(), QStringLiteral("snapper -c root delete --sync 6\n"));
        qunsetenv("SPLIT_ROCK_ADMIN_CMDLINE");
    }

    void freeUpSpaceOffersOlderRestorePointsUnticked()
    {
        QTemporaryDir dir;
        const QString asked = dir.filePath(QStringLiteral("asked"));
        const QString many = QStringLiteral(FIXTURES_DIR "/chores/restore-look-many.txt");
        SpaceCleanup space;
        space.setElevate({});
        space.setAdmin(adminStandIn(QStringLiteral(
            "case $1 in\n"
            "restore-list) cat '%1' ;;\n"
            "free-space) echo \"$*\" > '%2'; echo '@@ step restores' ;;\n"
            "unused) echo '@@ orphans'; echo '@@ end' ;;\n"
            "esac\n").arg(many, asked)));
        space.setLookScript(printing(QStringLiteral("space-look-restores.txt")));
        space.setYoursScript(QStringLiteral("true"));
        space.setPersonScript(QStringLiteral("true"));
        space.setFreeScript(QStringLiteral("echo 49048576"));
        space.setWriteDown([](const QString &, const QString &, const QString &, QString *) { return true; });
        space.setReport({});
        space.check();
        QTRY_COMPARE(space.stage(), QStringLiteral("ready"));
        const QList<SpaceCleanup::Item> items = space.items();
        const auto older = std::find_if(items.cbegin(), items.cend(),
                                        [](const SpaceCleanup::Item &i) { return i.id == QLatin1String("restores"); });
        QVERIFY(older != items.cend());
        // Six restore points: the newest 3 stay, and the row starts unticked
        // with no size, since that shows only once they're gone.
        QCOMPARE(older->count, 3);
        QVERIFY(!older->chosen);
        QVERIFY(older->admin);
        QVERIFY2(older->detail.startsWith(QStringLiteral("3 of 6. The newest 3 always stay")), qPrintable(older->detail));
        const QVariantMap row = space.itemList().at(int(older - items.cbegin())).toMap();
        QCOMPARE(row.value(QStringLiteral("size")).toString(), QString());

        for (const SpaceCleanup::Item &item : items)
            space.choose(item.id, item.id == QLatin1String("restores"));
        QVERIFY(space.needsPassword());
        space.start();
        QTRY_COMPARE(space.stage(), QStringLiteral("done"));
        QFile file(asked);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString job = QString::fromUtf8(file.readAll()).trimmed();
        QVERIFY2(job.startsWith(QStringLiteral("free-space ")) && job.endsWith(QStringLiteral(" restores --")), qPrintable(job));
        QCOMPARE(space.heldBack(), QString());
    }

    void freeingUpSpaceClearsAllButTheNewestThreeRestorePoints()
    {
        StandIns standIns;
        const QString ran = standIns.path() + QStringLiteral("/ran");
        const QString rows = standIns.path() + QStringLiteral("/rows");
        QVERIFY(standIns.add(QStringLiteral("snapper"), QStringLiteral(
            "case \"$*\" in\n"
            "*--csvout*) echo number,type,pre-number,default,active; tr ' ' '\\n' < '%2' ;;\n"
            "*) echo \"snapper $*\" >> '%1' ;;\n"
            "esac\n").arg(ran, rows)));
        const auto clears = [&](const QString &list) {
            QFile r(rows);
            if (!r.open(QIODevice::WriteOnly) || r.write(list.toUtf8()) < 0)
                return QStringLiteral("(not written)");
            r.close();
            QProcess p;
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(adminInSource().first(),
                    {QStringLiteral("free-space"), QStringLiteral("Split Rock"), QStringLiteral("0"), QStringLiteral("restores")});
            p.closeWriteChannel();
            if (!p.waitForFinished(20000) || p.exitCode() != 0)
                return QStringLiteral("(failed) ") + QString::fromUtf8(p.readAll());
            QFile file(ran);
            const QString text = file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
            file.remove();
            return text;
        };
        // A pair goes whole; the newest 3 and the pair the computer starts
        // from stay.
        QCOMPARE(clears(QStringLiteral("0,single,,no,no 2,single,,no,no 3,pre,,no,no 4,post,3,no,no 6,single,,no,no "
                                       "7,pre,,no,no 8,post,7,yes,yes 9,single,,no,no 10,single,,no,no")),
                 QStringLiteral("snapper -c root delete --sync 2 3 4 6\n"));
        // An older pair the computer starts from stays, and then nothing is
        // left to clear.
        QCOMPARE(clears(QStringLiteral("0,single,,no,no 2,pre,,no,no 3,post,2,yes,yes 5,single,,no,no "
                                       "6,single,,no,no 7,single,,no,no")),
                 QString());
        // Three or fewer: nothing goes.
        QCOMPARE(clears(QStringLiteral("0,single,,no,no 5,single,,no,no 6,single,,no,no 7,single,,no,no")), QString());
    }

    void clearingOlderRestorePointsAsksFirstAndKeepsTheNewest()
    {
        QTemporaryDir dir;
        const QString look = dir.filePath(QStringLiteral("look"));
        const QString asked = dir.filePath(QStringLiteral("asked"));
        const QString free = dir.filePath(QStringLiteral("free"));
        QVERIFY(write(free, QStringLiteral("1000000\n")));
        RestorePoints restore;
        restore.setElevate({});
        restore.setLookScript(printing(QStringLiteral("restore-look.txt")));
        // Each look at the free space after a delete finds 2 GB more.
        restore.setFreeScript(QStringLiteral("cat '%1'").arg(free));
        restore.setAdmin({QStringLiteral("sh"), QStringLiteral("-c"),
                          QStringLiteral("echo \"$*\" > '%1'; echo 3097152 > '%2'").arg(asked, free), QStringLiteral("admin")});
        QStringList written;
        restore.setWriteDown([&written](const QString &id, const QString &title, const QString &undo, QString *) {
            written << id << title << undo;
            return true;
        });
        restore.check();
        QTRY_COMPARE(restore.stage(), QStringLiteral("ready"));
        // Three in the fixture: all are among the newest three.
        QCOMPARE(restore.olderCount(), 0);
        restore.askClearOlder();
        QCOMPARE(restore.stage(), QStringLiteral("ready"));

        // One chosen: Delete asks first, and Cancel goes back with nothing done.
        restore.choose(310);
        restore.askDelete();
        QCOMPARE(restore.stage(), QStringLiteral("confirmDelete"));
        QCOMPARE(restore.deletingCount(), 1);
        restore.cancelDelete();
        QCOMPARE(restore.stage(), QStringLiteral("chosen"));
        QVERIFY(!QFile::exists(asked));
        QVERIFY(written.isEmpty());

        restore.askDelete();
        restore.confirmDelete();
        QCOMPARE(restore.stage(), QStringLiteral("deleting"));
        QVERIFY(restore.busy());
        QTRY_COMPARE(restore.stage(), QStringLiteral("ready"));
        QFile said(asked);
        QVERIFY(said.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(said.readAll()).trimmed(), QStringLiteral("restore-delete 310"));
        QCOMPARE(written.value(1), QStringLiteral("Deleted restore point 310"));
        QCOMPARE(written.value(2), QString());
        QCOMPARE(restore.points().size(), 2);
        QVERIFY2(restore.note().contains(QStringLiteral("2.0 GB came free")), qPrintable(restore.note()));
    }

    // Keep this: Limine's own tool, its questions answered one by one, and
    // never one that isn't there word for word.
    void keepingAnswersOnlyTheQuestionsItKnows()
    {
        StandIns standIns;
        QTemporaryDir dir;
        const QString at = dir.path();
        QVERIFY(write(at + QStringLiteral("/cmdline"), QStringLiteral("quiet rootflags=subvol=/@snapshots/7/snapshot splash\n")));
        QVERIFY(standIns.add(QStringLiteral("btrfs"), QStringLiteral("exit 1\n")));
        QVERIFY(standIns.add(QStringLiteral("systemd-inhibit"), QStringLiteral("exit 1\n")));
        // As the real one: each question waits with no end to its line, and
        // what was typed ahead of it is lost.
        QVERIFY(standIns.add(QStringLiteral("limine-snapper-restore"), QStringLiteral(
            "how=$(cat '%1/how')\n"
            "ask() { printf '\\033[0;33m%s\\033[0m' \"$1\"; read -r answer; printf '\\r%s%s\\033[K\\n' \"$1\" \"$answer\"; echo \"$answer\" >> '%1/answers'; }\n"
            "n=7; [ \"$how\" = other ] && n=8\n"
            "[ \"$how\" = unlisted ] && { ask 'Choice: '; exit 0; }\n"
            "[ \"$how\" = unknown ] && { ask 'Erase everything? [y/N]: '; exit 0; }\n"
            "m=replace; [ \"$how\" = rollback ] && m=snapper\n"
            "printf '\\n Restore snapshot %s (method: %s)?\\n [r] restore | [l] list | [c] cancel\\n\\n' $n $m\n"
            "ask 'Choice [r/l/c]: '; [ \"$answer\" = r ] || exit 0\n"
            "[ \"$how\" = gone ] && exit 0\n"
            "[ \"$how\" = stubborn ] && { trap '' TERM; while :; do sleep 1; done; }\n"
            "[ \"$how\" = damaged ] && { ask 'Choice [s/r/c]: '; exit 0; }\n"
            "[ \"$how\" = full ] && { echo 'Stopping restore: Not enough space'; ask 'Close the terminal when ready? [y/N]: '; exit 1; }\n"
            "ask 'Description for backup subvolume @: '\n"
            "[ \"$how\" = breaks ] && { ask 'Close the terminal when ready? [y/N]: '; exit 1; }\n"
            "[ \"$how\" = asksmore ] && { ask 'Something new? [y/N]: '; exit 0; }\n"
            "[ \"$how\" = trouble ] && printf '\\033[1;31mFailed to move\\033[0m\\n'\n"
            "ask 'Restore complete. Reboot now? [Y/n]: '\n").arg(at)));
        const auto keep = [&](const QString &how, QString *said, QStringList *answers, const QString &number = QStringLiteral("7")) {
            QFile::remove(at + QStringLiteral("/answers"));
            write(at + QStringLiteral("/how"), how);
            QProcess p;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_CMDLINE"), at + QStringLiteral("/cmdline"));
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_RUN"), at + QStringLiteral("/run"));
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_PATIENCE"), QStringLiteral("2"));
            p.setProcessEnvironment(env);
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(adminInSource().first(), {QStringLiteral("restore-keep"), number});
            p.closeWriteChannel();
            const bool ended = p.waitForFinished(30000);
            *said = QString::fromUtf8(p.readAll());
            QFile file(at + QStringLiteral("/answers"));
            *answers = file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).split(QLatin1Char('\n')).mid(0) : QStringList();
            if (!answers->isEmpty())
                answers->removeLast();
            return ended ? p.exitCode() : -1;
        };
        QString said;
        QStringList answers;
        // Another than the one the computer was started from: nothing runs.
        QCOMPARE(keep(QStringLiteral("works"), &said, &answers, QStringLiteral("8")), 2);
        QVERIFY(answers.isEmpty());
        // Whatever stops it before it is under way changes nothing.
        const QList<std::tuple<const char *, QStringList, const char *>> stops{
            {"other", {QStringLiteral("c")}, "asked about another restore point"},
            {"rollback", {QStringLiteral("c")}, "puts restore points back another way"},
            {"unlisted", {QStringLiteral("c")}, "no longer lists it"},
            {"unknown", {}, "asked something unknown"},
            {"damaged", {QStringLiteral("r"), QStringLiteral("c")}, "missing or damaged"},
            {"full", {QStringLiteral("r"), QStringLiteral("y")}, "the start-up partition is too full"},
        };
        for (const auto &[how, expected, why] : stops) {
            QVERIFY2(keep(QString::fromLatin1(how), &said, &answers) == 2, qPrintable(said));
            QCOMPARE(answers, expected);
            QVERIFY2(said.contains(QLatin1String(why)), qPrintable(said));
            QVERIFY(!QFile::exists(at + QStringLiteral("/run/kept")));
        }
        const QString described = QStringLiteral("Split Rock: Go back to 7");
        // Told to go on, and then gone, silent or asking something new: never
        // said to have changed nothing.
        for (const char *how : {"gone", "stubborn", "asksmore"}) {
            QVERIFY2(keep(QString::fromLatin1(how), &said, &answers) == 3, qPrintable(QString::fromLatin1(how) + said));
            QCOMPARE(answers, how == QByteArray("asksmore") ? (QStringList{QStringLiteral("r"), described}) : QStringList{QStringLiteral("r")});
            QVERIFY(!QFile::exists(at + QStringLiteral("/run/kept")));
        }
        QVERIFY2(keep(QStringLiteral("breaks"), &said, &answers) == 3, qPrintable(said));
        QCOMPARE(answers, (QStringList{QStringLiteral("r"), described, QStringLiteral("y")}));
        QVERIFY(!QFile::exists(at + QStringLiteral("/run/kept")));
        // Kept, with no restart of its own, and never twice.
        QVERIFY2(keep(QStringLiteral("trouble"), &said, &answers) == 0, qPrintable(said));
        QVERIFY2(said.contains(QStringLiteral("\nsplit-rock-kept=7\nsplit-rock-kept-with-trouble\n")), qPrintable(said));
        QVERIFY(QFile::remove(at + QStringLiteral("/run/kept")));
        QVERIFY2(keep(QStringLiteral("works"), &said, &answers) == 0, qPrintable(said));
        QCOMPARE(answers, (QStringList{QStringLiteral("r"), described, QStringLiteral("n")}));
        QVERIFY2(said.endsWith(QStringLiteral("\nsplit-rock-kept=7\n")), qPrintable(said));
        QCOMPARE(keep(QStringLiteral("works"), &said, &answers), 2);
        QVERIFY(answers.isEmpty());
        // Nothing of its own is left behind.
        QCOMPARE(QDir(at + QStringLiteral("/run")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList{QStringLiteral("kept")});
        QCOMPARE(RestorePoints::describe(described, QString()), QStringLiteral("Before going back to number 7"));
    }

    // inputOS's own program does it there, and its last line says how it went.
    void keepingOnInputOSIsItsOwnProgram()
    {
        StandIns standIns;
        QTemporaryDir dir;
        const QString at = dir.path();
        QVERIFY(write(at + QStringLiteral("/cmdline"), QStringLiteral("quiet rootflags=subvol=/@snapshots/7/snapshot splash\n")));
        QVERIFY(standIns.add(QStringLiteral("btrfs"), QStringLiteral("exit 1\n")));
        QVERIFY(standIns.add(QStringLiteral("systemd-inhibit"), QStringLiteral("exit 1\n")));
        QVERIFY(standIns.add(QStringLiteral("limine-snapper-restore"), QStringLiteral("touch '%1/wrong'\n").arg(at)));
        const QString program = at + QStringLiteral("/bring-back");
        QVERIFY(write(program, QStringLiteral("#!/bin/sh\ncat '%1/how'\ngrep -qx done '%1/how'\n").arg(at)));
        QVERIFY(QFile::setPermissions(program, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const auto keep = [&](const char *how, QString *said) {
            write(at + QStringLiteral("/how"), QString::fromLatin1(how));
            QProcess p;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_CMDLINE"), at + QStringLiteral("/cmdline"));
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_RUN"), at + QStringLiteral("/run"));
            env.insert(QStringLiteral("SPLIT_ROCK_ADMIN_BRINGBACK"), program);
            p.setProcessEnvironment(env);
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(adminInSource().first(), {QStringLiteral("restore-keep"), QStringLiteral("7")});
            p.waitForFinished(30000);
            *said = QString::fromUtf8(p.readAll());
            return p.exitCode();
        };
        QString said;
        QCOMPARE(keep("failed files-missing\n", &said), 2);
        QVERIFY2(said.contains(QStringLiteral("start-up files are missing or damaged")), qPrintable(said));
        QCOMPARE(keep("failed another-restore-point\n", &said), 2);
        // What it did isn't known: never said to have changed nothing.
        for (const char *how : {"failed it-said-no\n", "failed asked-something-else\n", "", "done\nand more\n"})
            QVERIFY2(keep(how, &said) == 3, how);
        QVERIFY(!QFile::exists(at + QStringLiteral("/run/kept")));
        QCOMPARE(keep("done\n", &said), 0);
        QVERIFY2(said.endsWith(QStringLiteral("\nsplit-rock-kept=7\n")), qPrintable(said));
        // Never twice, and never by the other way.
        QCOMPARE(keep("done\n", &said), 2);
        QVERIFY(said.contains(QStringLiteral("waits for a restart")));
        QVERIFY(!QFile::exists(at + QStringLiteral("/wrong")));
    }

    void keepingIsOnePressAndARestart()
    {
        QTemporaryDir dir;
        const QString look = QStringLiteral("printf '@@ snapper\\n@@ list\\n@@ menu\\nlimine\\n@@ root\\nsubvol=/@snapshots/7/snapshot\\n@@ inside\\n7\\n"
                                            "@@ kept\\n%1@@ home\\n@@ tools\\nlimine-snapper-restore\\n@@ end\\n'");
        const auto admin = [](const QString &script) {
            return QStringList{QStringLiteral("sh"), QStringLiteral("-c"), script, QStringLiteral("admin")};
        };
        RestorePoints restore;
        restore.setElevate({});
        restore.setLookScript(look.arg(QString()));
        QStringList written;
        restore.setWriteDown([&written](const QString &, const QString &title, const QString &, QString *) {
            written << title;
            return true;
        });
        restore.check();
        QTRY_COMPARE(restore.stage(), QStringLiteral("booted"));

        restore.setAdmin(admin(QStringLiteral("exit 126")));
        restore.keepThis();
        QCOMPARE(restore.stage(), QStringLiteral("keeping"));
        QVERIFY(restore.busy() && !restore.canClose());
        QTRY_COMPARE(restore.stage(), QStringLiteral("booted"));
        QVERIFY(!restore.keepFailed());
        QVERIFY2(restore.note().contains(QStringLiteral("password box was closed")), qPrintable(restore.note()));

        // What couldn't be kept offers the computer's own tool instead.
        restore.setAdmin(admin(QStringLiteral("exit 3")));
        restore.keepThis();
        QTRY_COMPARE(restore.stage(), QStringLiteral("booted"));
        QVERIFY(restore.keepFailed());
        QVERIFY2(restore.note().contains(QStringLiteral("didn't finish")), qPrintable(restore.note()));

        restore.setAdmin(admin(QStringLiteral("echo \"$*\" > '%1'; echo; echo split-rock-kept=7").arg(dir.filePath(QStringLiteral("asked")))));
        restore.check();
        QTRY_COMPARE(restore.stage(), QStringLiteral("booted"));
        QVERIFY(!restore.keepFailed());
        restore.keepThis();
        QTRY_COMPARE(restore.stage(), QStringLiteral("kept"));
        QCOMPARE(restore.note(), QString());
        QFile asked(dir.filePath(QStringLiteral("asked")));
        QVERIFY(asked.open(QIODevice::ReadOnly));
        QCOMPARE(asked.readAll().trimmed(), QByteArray("restore-keep 7"));
        QCOMPARE(written.last(), QStringLiteral("Kept restore point 7"));

        // Opened again before the restart, it isn't offered twice.
        restore.setLookScript(look.arg(QStringLiteral("7\\n")));
        restore.check();
        QTRY_COMPARE(restore.stage(), QStringLiteral("kept"));
        restore.keepThis();
        QCOMPARE(restore.stage(), QStringLiteral("kept"));
    }

    void aClosedPasswordBoxDeletesNothing()
    {
        QTemporaryDir dir;
        RestorePoints restore;
        restore.setElevate({});
        restore.setLookScript(printing(QStringLiteral("restore-look.txt")));
        restore.setFreeScript(QStringLiteral("echo 1000000"));
        restore.setAdmin({QStringLiteral("sh"), QStringLiteral("-c"), QStringLiteral("exit 126"), QStringLiteral("admin")});
        restore.check();
        QTRY_COMPARE(restore.stage(), QStringLiteral("ready"));
        restore.choose(313);
        restore.askDelete();
        restore.confirmDelete();
        QTRY_COMPARE(restore.stage(), QStringLiteral("chosen"));
        QVERIFY(restore.note().contains(QStringLiteral("password box was closed")));
        QCOMPARE(restore.points().size(), 3);
    }

    void restorePointsAreReadWithoutAPasswordWhereTheSystemAllows()
    {
        // The person's own look is refused by snapper, but the system lets
        // them read the list through split-rock-admin: it is read at once.
        QTemporaryDir dir;
        const QString look = dir.filePath(QStringLiteral("look"));
        const QString listed = dir.filePath(QStringLiteral("listed"));
        QVERIFY(write(look, QStringLiteral("@@ snapper\nyes\n@@ list\nNo permissions.\n@@ free\nyes\n@@ end\n")));
        RestorePoints restore;
        restore.setElevate({});
        restore.setAdmin({QStringLiteral("sh"), QStringLiteral("-c"),
                          QStringLiteral("touch '%1'; cat '" FIXTURES_DIR "/chores/restore-look.txt'").arg(listed),
                          QStringLiteral("admin")});
        restore.setLookScript(QStringLiteral("cat '%1'").arg(look));
        restore.check();
        QTRY_COMPARE(restore.stage(), QStringLiteral("ready"));
        QVERIFY(QFile::exists(listed));
        QCOMPARE(restore.points().size(), 3);
        QCOMPARE(restore.notShown(), QString());
    }

    void aClosedPasswordBoxLeavesRestorePointsAskingAgain()
    {
        QTemporaryDir dir;
        const QString look = dir.filePath(QStringLiteral("look"));
        QVERIFY(write(look, QStringLiteral("@@ snapper\nyes\n@@ list\nNo permissions.\n@@ end\n")));
        RestorePoints restore;
        restore.setElevate({});
        // pkexec's own answer when its prompt is closed.
        restore.setAdmin({QStringLiteral("sh"), QStringLiteral("-c"), QStringLiteral("exit 126"), QStringLiteral("admin")});
        restore.setLookScript(QStringLiteral("cat '%1'").arg(look));
        restore.check();
        QTRY_COMPARE(restore.stage(), QStringLiteral("denied"));
        QCOMPARE(restore.notShown(), QString());
        restore.checkAsAdmin();
        QCOMPARE(restore.stage(), QStringLiteral("looking"));
        QTRY_COMPARE(restore.stage(), QStringLiteral("denied"));
        QVERIFY(restore.notShown().contains(QStringLiteral("password box was closed")));
        QVERIFY(restore.points().isEmpty());
        // Shown at the second try.
        restore.setAdmin({QStringLiteral("sh"), QStringLiteral("-c"),
                          QStringLiteral("cat '" FIXTURES_DIR "/chores/restore-look.txt'"), QStringLiteral("admin")});
        restore.checkAsAdmin();
        QTRY_COMPARE(restore.stage(), QStringLiteral("ready"));
        QCOMPARE(restore.notShown(), QString());
    }

    void theHealthCheckReadsEachPart()
    {
        // Looking around in a restore point: what is only how it is laid over,
        // and the lock that came with it, are no fault.
        const QList<HealthCheck::Item> inside = HealthCheck::readLook(
            QStringLiteral("@@ failed\nsystemd-remount-fs.service|Remount Root and Kernel File Systems\n@@ snapper\n@@ inside\n7\n"
                           "@@ lock\nstuck\n@@ halfway\nkcalc-26.12.0-1\n@@ disk\n1480000 1400000\n@@ end\n"), Now);
        for (const HealthCheck::Item &i : inside) {
            QVERIFY2(i.state != QLatin1String("bad"), qPrintable(i.detail));
            QVERIFY(i.id != QLatin1String("packages") && i.id != QLatin1String("space"));
            if (i.id == QLatin1String("restore"))
                QVERIFY(i.detail.contains(QStringLiteral("restore point 7")) && i.action == QLatin1String("restore"));
        }
        // Without start-up files it never asks for the restart that finishes an update.
        {
            QTemporaryDir boot;
            setStartFolders({boot.path()});
            const auto putBack = qScopeGuard([] {
                forgetStartFilesMissing();
                setStartFolders({QStringLiteral("/boot"), QStringLiteral("/efi")});
            });
            const auto rows = [] {
                QStringList ids;
                for (const HealthCheck::Item &i : HealthCheck::readLook(QStringLiteral("@@ kernel\n7.3.7\nmissing\n@@ end\n"), Now))
                    ids.append(i.id);
                return ids;
            };
            QVERIFY(rows().contains(QStringLiteral("restart")) && !rows().contains(QStringLiteral("startfiles")));
            noteStartFilesMissing();
            QVERIFY(!rows().contains(QStringLiteral("restart")) && rows().contains(QStringLiteral("startfiles")));
        }
        const QList<HealthCheck::Item> items = HealthCheck::readLook(fixture(QStringLiteral("health-look.txt")), Now);
        QMap<QString, HealthCheck::Item> byId;
        for (const HealthCheck::Item &i : items)
            byId.insert(i.id, i);
        // A problem first.
        QCOMPARE(items.first().id, QStringLiteral("services"));
        QCOMPARE(byId.value(QStringLiteral("services")).state, QStringLiteral("bad"));
        QVERIFY(byId.value(QStringLiteral("services")).question.contains(QStringLiteral("bluetooth-autoconnect.service")));
        // Services and crashes are named as a person knows them: an app by
        // its launcher, any other service by its description, the desktop's
        // own parts by what they are. The question keeps the raw names.
        QCOMPARE(byId.value(QStringLiteral("services")).detail,
                 QStringLiteral("2 didn't start: Bluetooth autoconnect, ONLYOFFICE."));
        QVERIFY(byId.value(QStringLiteral("services")).question.contains(
            QStringLiteral("ONLYOFFICE (app-org.onlyoffice.desktopeditors@4ae561bd5944c4812c024a6f3629bb.service)")));
        QCOMPARE(byId.value(QStringLiteral("crashes")).detail,
                 QStringLiteral("6 this week: ONLYOFFICE (2), the desktop (2), Unknown tool."));
        QVERIFY(byId.value(QStringLiteral("crashes")).question.contains(QStringLiteral("the desktop (plasmashell) (2 times)")));
        QVERIFY(byId.value(QStringLiteral("crashes")).question.contains(QStringLiteral("plasmashell is the desktop itself")));
        QCOMPARE(byId.value(QStringLiteral("space")).state, QStringLiteral("warn"));
        QCOMPARE(byId.value(QStringLiteral("space")).action, QStringLiteral("space"));
        QCOMPARE(byId.value(QStringLiteral("drive")).state, QStringLiteral("good"));
        // A drive that never gave a report is not called healthy.
        const auto drives = [](const QString &lines) {
            QStringList ids;
            for (const HealthCheck::Item &item : HealthCheck::readLook(QStringLiteral("@@ drive\n") + lines + QStringLiteral("@@ end\n")))
                ids.append(item.id);
            return ids.contains(QStringLiteral("drive"));
        };
        QVERIFY(!drives(QStringLiteral("    SmartFailing:  false\n    SmartUpdated:  0\n")));
        QVERIFY(drives(QStringLiteral("    SmartFailing:  false\n    SmartUpdated:  1798126000\n")));
        QVERIFY(drives(QStringLiteral("    SmartFailing:  true\n    SmartUpdated:  0\n")));
        QVERIFY(byId.value(QStringLiteral("battery")).detail.contains(QStringLiteral("86%")));
        QCOMPARE(byId.value(QStringLiteral("updates")).state, QStringLiteral("warn"));
        QCOMPARE(byId.value(QStringLiteral("updates")).action, QStringLiteral("update"));
        QCOMPARE(byId.value(QStringLiteral("restore")).state, QStringLiteral("good"));
        // Newer settings files from updates are listed, never counted as
        // something to look at, and can still be copied for help.
        QCOMPARE(byId.value(QStringLiteral("settings")).state, QStringLiteral("good"));
        QVERIFY(byId.value(QStringLiteral("settings")).detail.contains(QStringLiteral("Yours stay in use")));
        QVERIFY(!byId.value(QStringLiteral("settings")).question.isEmpty());
        QCOMPARE(byId.value(QStringLiteral("pkgcache")).action, QStringLiteral("space"));

        // The Space row turns worth a look where Core's Storage speaks: at
        // 50 GB free, or a quarter of a smaller drive, or where the person
        // chose.
        const auto space = [](qint64 totalKb, qint64 freeKb, int warnBelow) {
            QString look = fixture(QStringLiteral("health-look.txt"));
            look.replace(QStringLiteral("@@ disk\n500000000 48000000"),
                         QStringLiteral("@@ disk\n%1 %2").arg(totalKb).arg(freeKb));
            for (const HealthCheck::Item &i : HealthCheck::readLook(look, Now, warnBelow)) {
                if (i.id == QLatin1String("space"))
                    return i.state;
            }
            return QString();
        };
        constexpr qint64 Gb = 1024 * 1024;
        QCOMPARE(space(100 * Gb, 30 * Gb, 0), QStringLiteral("good"));
        QCOMPARE(space(100 * Gb, 20 * Gb, 0), QStringLiteral("warn"));
        QCOMPARE(space(100 * Gb, 4 * Gb, 0), QStringLiteral("bad"));
        QCOMPARE(space(298 * Gb, 72 * Gb, 0), QStringLiteral("good"));
        QCOMPARE(space(2000 * Gb, 60 * Gb, 0), QStringLiteral("good"));
        QCOMPARE(space(298 * Gb, 49 * Gb, 0), QStringLiteral("warn"));
        QCOMPARE(space(298 * Gb, 72 * Gb, 100), QStringLiteral("warn"));
        QCOMPARE(space(298 * Gb, 49 * Gb, 20), QStringLiteral("good"));
        QCOMPARE(space(298 * Gb, 1 * Gb, 10), QStringLiteral("bad"));

        // Without restore points, it says so.
        QString none = fixture(QStringLiteral("health-look.txt"));
        none.replace(QStringLiteral("@@ snapper\nyes\n"), QStringLiteral("@@ snapper\n"));
        const QList<HealthCheck::Item> without = HealthCheck::readLook(none, Now);
        QVERIFY(std::any_of(without.cbegin(), without.cend(), [](const auto &i) {
            return i.id == QLatin1String("restore") && i.state == QLatin1String("warn");
        }));

        // The last one couldn't be taken, or the place they are kept is
        // gone: never "taken before each change", with the repair at hand.
        const auto restore = [](const QString &stopped) {
            const QString look = fixture(QStringLiteral("health-look.txt"))
                                     .replace(QStringLiteral("@@ snapper\nyes\n"), QStringLiteral("@@ snapper\nyes\n@@ stopped\n") + stopped);
            for (const HealthCheck::Item &i : HealthCheck::readLook(look, Now)) {
                if (i.id == QLatin1String("restore"))
                    return i;
            }
            return HealthCheck::Item();
        };
        const QString at = QString::number(Now.addDays(-2).toSecsSinceEpoch());
        QCOMPARE(restore(at + QStringLiteral(" broken\n")).detail,
                 QStringLiteral("The last one couldn't be taken (2 days ago). Updates and installs stop before changing anything until one can be."));
        QVERIFY(restore(at + QStringLiteral(" full\n")).detail.contains(QStringLiteral("the drive was too full")));
        // Too full to write why.
        QVERIFY(restore(at + QStringLiteral(" \n")).detail.contains(QStringLiteral("the drive was too full")));
        QVERIFY(restore(QStringLiteral("gone\n")).detail.startsWith(QStringLiteral("The place they are kept is gone")));
        QCOMPARE(restore(QStringLiteral("gone\n")).state, QStringLiteral("warn"));
        QCOMPARE(restore(QStringLiteral("gone\n")).action, QStringLiteral("restore"));
        QCOMPARE(restore(QString()).state, QStringLiteral("good"));
    }

    // Raw unit and program names become the names a person knows.
    void theHealthCheckNamesAppsAsAPersonKnowsThem()
    {
        const QString launchers = QStringLiteral(
            "@@ launchers\n"
            "org.example.my-app\t0\tMy App\t\t\tmyapp\n"
            "org.example.Viewer\t0\tViewer\t\t\tflatpak run org.example.Viewer\n"
            "org.kde.discover.notifier\t1\tDiscover Notifier\t\t\tdiscover-notifier\n"
            "org.kde.kate\t0\tKate\t\t\tenv QT_X=1 /usr/bin/kate -b %U\n"
            "one.reader\t0\tOne Reader\t\t\tone\n"
            "two.reader\t0\tTwo Reader\t\t\ttwo\n"
            "org.kde.gwenview_importer\t1\tGwenview Importer\tgwenview\t\tgwenview_importer\n"
            "org.kde.gwenview\t0\tGwenview\t\t\tgwenview %U\n"
            "org.example.notes\t0\tNotes\t\t\t\"/opt/a/My Apps/notes-app\" %U\n"
            "output-browser-gecko\t0\tOutput Browser\toutput-browser-gecko\t\t\"/opt/a/kit/run.sh\" %u\n");
        const auto item = [&launchers](const QString &id, const QString &section) {
            for (const HealthCheck::Item &i : HealthCheck::readLook(launchers + section + QStringLiteral("@@ end\n"), Now)) {
                if (i.id == id)
                    return i;
            }
            return HealthCheck::Item{};
        };
        const auto service = [&item](const QString &failed) {
            return item(QStringLiteral("services"), QStringLiteral("@@ failed\n") + failed + QLatin1Char('\n')).detail;
        };
        // An escaped "-" in the launcher's id, an autostart entry, a scope
        // the launching program named, and an older look with no description.
        QCOMPARE(service(QStringLiteral(R"(app-org.example.my\x2dapp@1a2b.service|Something)")),
                 QStringLiteral("One didn't start: My App."));
        QCOMPARE(service(QStringLiteral("app-org.kde.discover.notifier@autostart.service|")),
                 QStringLiteral("One didn't start: Discover Notifier."));
        QCOMPARE(service(QStringLiteral("app-flatpak-org.example.Viewer-4021.scope|")),
                 QStringLiteral("One didn't start: Viewer."));
        QCOMPARE(service(QStringLiteral("app-gone.thing@3f.service|Gone Thing - helper")),
                 QStringLiteral("One didn't start: Gone Thing - helper."));
        QCOMPARE(service(QStringLiteral("cups.service")), QStringLiteral("One didn't start: cups."));
        // KDE's crash reporter, stopped at its own time limit, is no fault; one
        // that failed any other way is, and it hides no other service.
        const QString reporter = QStringLiteral("drkonqi-coredump-pickup.service|Consume pending crashes using DrKonqi");
        const QString waited = QStringLiteral("\n@@ waited\ndrkonqi-coredump-pickup.service");
        QCOMPARE(service(reporter + waited), QStringLiteral("Everything that runs in the background started."));
        QVERIFY(service(reporter).startsWith(QStringLiteral("One didn't start: ")));
        QCOMPARE(service(reporter + QStringLiteral("\ncups.service") + waited), QStringLiteral("One didn't start: cups."));

        const auto crash = [&item](const QString &exe) {
            return item(QStringLiteral("crashes"),
                        QStringLiteral("@@ crashes\nread\n%1\t%2\n").arg(Now.toMSecsSinceEpoch() * 1000).arg(exe)).detail;
        };
        QCOMPARE(crash(QStringLiteral("/usr/bin/kate")), QStringLiteral("1 this week: Kate."));
        QCOMPARE(crash(QStringLiteral("/usr/bin/plasmashell")), QStringLiteral("1 this week: the desktop."));
        // A hidden helper never names a crash; the visible app does.
        QCOMPARE(crash(QStringLiteral("/usr/bin/gwenview")), QStringLiteral("1 this week: Gwenview."));
        // By the id's last part, but not where two launchers could be meant.
        QCOMPARE(crash(QStringLiteral("/app/bin/Viewer")), QStringLiteral("1 this week: Viewer."));
        QCOMPARE(crash(QStringLiteral("/usr/bin/reader")), QStringLiteral("1 this week: Reader."));
        QCOMPARE(crash(QStringLiteral("/usr/bin/mystery")), QStringLiteral("1 this week: Mystery."));
        QCOMPARE(crash(QStringLiteral("/opt/x/unknown_helper-tool")), QStringLiteral("1 this week: Unknown helper tool."));
        QCOMPARE(crash(QStringLiteral("/opt/x/ODDTool")), QStringLiteral("1 this week: ODDTool."));
        // A quoted path in Exec, and a launcher for a variant of the program.
        QCOMPARE(crash(QStringLiteral("/opt/a/My Apps/notes-app")), QStringLiteral("1 this week: Notes."));
        QCOMPARE(crash(QStringLiteral("/opt/a/build/output-browser")), QStringLiteral("1 this week: Output Browser."));
    }

    void theHealthCheckTellsHowTheBackupIs()
    {
        // The row for the backup to another drive, where one is set up.
        const auto row = [](const core::BackupFact &fact) {
            for (const HealthCheck::Item &item : HealthCheck::readLook(HealthCheck::backupSection(fact) + QStringLiteral("@@ end\n"))) {
                if (item.id == QLatin1String("backup"))
                    return QStringList{item.state, item.detail, item.action, HealthCheck::tile(item)};
            }
            return QStringList();
        };
        QVERIFY(row({}).isEmpty());
        core::BackupLook look;
        look.known = true;
        look.drive = QStringLiteral("Samsung T7");
        look.last = QDateTime(QDate(2026, 10, 15), QTime(9, 0));
        QCOMPARE(row(core::judge(look, look.last)),
                 (QStringList{QStringLiteral("good"), QStringLiteral("Backed up today, to Samsung T7."), QString(), QString()}));
        QCOMPARE(row(core::judge(look, look.last.addDays(9))),
                 (QStringList{QStringLiteral("warn"), QStringLiteral("9 days since the last one. Plug in Samsung T7 and it catches up by itself."),
                              QStringLiteral("backup"), QStringLiteral("The backup needs a look")}));
        look.damaged = true;
        QCOMPARE(row(core::judge(look, look.last)).value(0), QStringLiteral("bad"));
    }

    // Crashes that stopped days ago are told, with when, and are nothing to
    // look at; none read at all says nothing.
    void crashesThatStoppedAreNothingToLookAt()
    {
        const auto crashes = [](int daysAgo, int count, const QString &head = QStringLiteral("read")) {
            QString look = QStringLiteral("@@ crashes\n") + head + QLatin1Char('\n');
            for (int i = 0; i < count; ++i)
                look += QStringLiteral("%1\t/usr/bin/kate\n").arg(Now.addDays(-daysAgo).toMSecsSinceEpoch() * 1000 - i);
            for (const HealthCheck::Item &i : HealthCheck::readLook(look + QStringLiteral("@@ end\n"), Now)) {
                if (i.id == QLatin1String("crashes"))
                    return i;
            }
            return HealthCheck::Item{};
        };
        QCOMPARE(crashes(0, 3).state, QStringLiteral("warn"));
        QCOMPARE(crashes(0, 3).detail, QStringLiteral("3 this week: Kate (3)."));
        QCOMPARE(crashes(1, 3).state, QStringLiteral("warn"));
        QCOMPARE(crashes(1, 3).detail, QStringLiteral("3 this week: Kate (3). The last was yesterday."));
        QCOMPARE(crashes(2, 3).state, QStringLiteral("good"));
        QCOMPARE(crashes(2, 3).detail, QStringLiteral("None since Wednesday. 3 this week: Kate (3)."));
        QCOMPARE(crashes(2, 3).action, QString());
        QCOMPARE(crashes(0, 2).state, QStringLiteral("good"));
        QCOMPARE(crashes(0, 0).detail, QStringLiteral("Nothing crashed this week."));
        QVERIFY(crashes(0, 0, QString()).id.isEmpty());
    }

    // "Got it" on crashes: those are news no more, new ones count by
    // themselves, and Undo brings them back.
    void crashesSeenCountNoMoreUntilThereAreNewOnes()
    {
        const auto at = [](int hoursAgo) { return Now.addSecs(-3600 * hoursAgo).toMSecsSinceEpoch() * 1000; };
        const auto only = [](const QList<qint64> &times, const QMap<QString, QString> &seen = {}) {
            QString look = QStringLiteral("@@ crashes\nread\n");
            for (qint64 time : times)
                look += QStringLiteral("%1\t/usr/bin/kate\n").arg(time);
            for (const HealthCheck::Item &i : HealthCheck::readLook(look + QStringLiteral("@@ end\n"), Now, 50, seen)) {
                if (i.id == QLatin1String("crashes"))
                    return i;
            }
            return HealthCheck::Item{};
        };
        const QList<qint64> before{at(5), at(4), at(3), at(3)};
        const HealthCheck::Item first = only(before);
        QCOMPARE(first.state, QStringLiteral("warn"));
        QVERIFY(!first.mark.isEmpty() && !first.seen);
        const QMap<QString, QString> seen{{QStringLiteral("crashes"), first.mark}};
        QCOMPARE(only(before, seen).state, QStringLiteral("good"));
        QVERIFY(only(before, seen).seen);
        QCOMPARE(only(before, seen).detail, QStringLiteral("4 this week: Kate (4). You've seen these."));
        // Two more are not enough; three are, and only those are counted.
        QCOMPARE(only(before + QList{at(2), at(1)}, seen).state, QStringLiteral("good"));
        QVERIFY(!only(before + QList{at(2), at(1)}, seen).detail.contains(QStringLiteral("seen")));
        const HealthCheck::Item more = only(before + QList{at(2), at(1), at(0)}, seen);
        QCOMPARE(more.state, QStringLiteral("warn"));
        QVERIFY(!more.seen);
        QCOMPARE(more.detail, QStringLiteral("3 since you last looked: Kate (3)."));
    }

    // Every row that is something to look at has a way to be done with: a
    // Helper that puts it right, or "Got it". Only a failing drive and a
    // battery that reports a fault have neither.
    void everythingToLookAtCanBeDoneWith()
    {
        const QList<const char *> looks{
            "@@ failed\na.service|A\n", "@@ failed\na.service|A\n@@ gone\na.service\n",
            "@@ disk\n100000000 1000000\n", "@@ drive\nSmartPercentUsed: 93\nSmartUpdated: 5\n",
            "@@ battery\n40 100 900\n", "@@ snapper\n",
            "@@ snapper\nyes\n@@ stopped\n5 full\n", "@@ pkgcache\n7340032\n", "@@ kernel\n6\nmissing\n",
            "@@ packages\nerror: a\n", "@@ snapper\nyes\n@@ halfway\na-1-1\n", "@@ lock\nstuck\n",
            "@@ security\n70 1 1\nA warning\n", "@@ security\n70 20 0\n", "@@ backup\nwarn\nNo room.\n",
            "@@ downloads\n2147483648\n", "@@ lastupdate\n[2026-01-01T10:00:00+0000]\n"};
        for (const char *look : looks) {
            const QString output = QString::fromLatin1(look) + QStringLiteral("@@ end\n");
            QMap<QString, QString> seen;
            int marked = 0;
            for (const HealthCheck::Item &item : HealthCheck::readLook(output, Now)) {
                if (item.state == QLatin1String("good"))
                    continue;
                const bool helper = !item.action.isEmpty() && item.action != QLatin1String("ask") && item.action != QLatin1String("downloads");
                QVERIFY2(helper != !item.mark.isEmpty(), qPrintable(item.id + item.detail));
                if (!item.mark.isEmpty()) {
                    seen.insert(item.id, item.mark);
                    ++marked;
                }
            }
            int now = 0;
            for (const HealthCheck::Item &item : HealthCheck::readLook(output, Now, 50, seen)) {
                QVERIFY(!item.seen || item.state == QLatin1String("good"));
                now += item.seen;
            }
            QCOMPARE(now, marked);
        }
        const QList<HealthCheck::Item> failing = HealthCheck::readLook(QStringLiteral("@@ drive\nSmartFailing: true\n@@ end\n"), Now, 50,
                                                                       {{QStringLiteral("drive"), QStringLiteral("18")}});
        QCOMPARE(failing.first().id, QStringLiteral("drive"));
        QCOMPARE(failing.first().state, QStringLiteral("bad"));
        QVERIFY(failing.first().mark.isEmpty());
        const QList<HealthCheck::Item> hot = HealthCheck::readLook(QStringLiteral("@@ battery\n90 100 10 Overheat\n@@ end\n"), Now);
        QCOMPARE(hot.first().id, QStringLiteral("battery"));
        QVERIFY(hot.first().mark.isEmpty());
        // Old downloads, seen: fewer are nothing new, many more are.
        const auto downloads = [](qint64 gigabytes, const QString &was) {
            for (const HealthCheck::Item &item : HealthCheck::readLook(QStringLiteral("@@ downloads\n%1\n@@ end\n").arg(gigabytes << 30), Now, 50,
                                                                       {{QStringLiteral("downloads"), was}}))
                if (item.id == QLatin1String("downloads"))
                    return item.seen;
            return false;
        };
        QVERIFY(downloads(6, QStringLiteral("1")) && downloads(3, QStringLiteral("1")));
        QVERIFY(!downloads(11, QStringLiteral("1")) && !downloads(3, QString()));
    }

    // Got it and Undo on the card itself: kept for the next look and for
    // Core's, told to Core at once, and forgotten once the thing changed.
    void gotItIsKeptUntilTheThingChanges()
    {
        QTemporaryDir dir;
        const QString found = dir.filePath(QStringLiteral("look"));
        const auto finds = [&found](const char *text) {
            QFile file(found);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(text);
        };
        const char one[] = "@@ failed\na.service|A\n@@ snapper\nyes\n@@ end\n";
        finds(one);
        HealthCheck health;
        health.setLookScript(QStringLiteral("cat '%1'").arg(found));
        health.setBatteryLook([] { return QString(); });
        health.setSecurityLook([] { return QString(); });
        health.setBackupLook([] { return QString(); });
        QSignalSpy told(&health, &HealthCheck::looked);
        const auto check = [&health] {
            health.check();
            QTRY_COMPARE(health.stage(), QStringLiteral("done"));
        };
        check();
        QCOMPARE(health.attention(), 1);
        health.see(QStringLiteral("restore"));
        QVERIFY2(HealthCheck::seen().isEmpty(), qPrintable(HealthCheck::seen().keys().join(QLatin1Char(' '))));
        health.see(QStringLiteral("services"));
        QCOMPARE(health.attention(), 0);
        QVERIFY(told.last().first().toString().contains(QStringLiteral("good\tservices\t")));
        QCOMPARE(HealthCheck().attention(), 0);
        check();
        QCOMPARE(health.attention(), 0);
        health.unsee(QStringLiteral("services"));
        QCOMPARE(health.attention(), 1);
        health.see(QStringLiteral("services"));
        // Another one failed: worth a look again.
        finds("@@ failed\na.service|A\nb.service|B\n@@ snapper\nyes\n@@ end\n");
        check();
        QCOMPARE(health.attention(), 1);
        QVERIFY(HealthCheck::seen().isEmpty());
        health.see(QStringLiteral("services"));
        // Put right, then failed once more: that is news.
        finds("@@ failed\n@@ snapper\nyes\n@@ end\n");
        check();
        QVERIFY(HealthCheck::seen().isEmpty());
        finds(one);
        check();
        QCOMPARE(health.attention(), 1);
    }

    // Old copies counts what Free up space clears, never the copies it keeps.
    void oldCopiesCountsOnlyWhatCanBeCleared()
    {
        const QString script = HealthCheck::defaultLookScript();
        const qsizetype from = script.indexOf(QStringLiteral("echo \"@@ pkgcache\""));
        QString part = script.mid(from, script.indexOf(QStringLiteral("echo \"@@ kernel\"")) - from);
        QTemporaryDir dir;
        part.replace(QStringLiteral("/var/cache/pacman/pkg"), dir.path());
        const auto put = [&dir](const QString &name, const QByteArray &text, bool runs = false) {
            QFile file(dir.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(text);
            if (runs)
                QVERIFY(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        };
        put(QStringLiteral("foo-1-1-x86_64.pkg.tar.zst"), QByteArray(2048, 'a'));
        put(QStringLiteral("foo-1:2-1-x86_64.pkg.tar.zst"), QByteArray(8192, 'a'));
        put(QStringLiteral("gone-lib-3-1-any.pkg.tar.zst"), QByteArray(3072, 'a'));
        put(QStringLiteral("pacman"), "#!/bin/sh\necho 'foo 1:2-1'\n", true);
        put(QStringLiteral("paccache"), "#!/bin/sh\necho\necho '==> Candidate packages:'\ncase $1 in\n"
                                        "-dvk1) echo foo-1-1-x86_64.pkg.tar.zst; echo foo-1:2-1-x86_64.pkg.tar.zst;;\n"
                                        "*) echo gone-lib-3-1-any.pkg.tar.zst; echo foo-1-1-x86_64.pkg.tar.zst;;\nesac\n"
                                        "echo '==> finished dry run: 2 candidates (disk space saved: 1 GiB)'\n", true);
        QProcess run;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("PATH"), dir.path() + QLatin1Char(':') + environment.value(QStringLiteral("PATH")));
        run.setProcessEnvironment(environment);
        run.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), part});
        QVERIFY(run.waitForFinished());
        QCOMPARE(QString::fromUtf8(run.readAllStandardOutput()), QStringLiteral("@@ pkgcache\n5\n"));
    }

    // The look's own script on made-up records: a test desktop's crash, on a
    // message bus of its own, and another person's are not this person's.
    void onlyThePersonsOwnCrashesAreRead()
    {
        QTemporaryDir bin;
        const QString me = QString::number(::getuid());
        const auto entry = [](int at, const QString &exe, const QString &uid, const QByteArray &environ, int signal = 11,
                              const QByteArray &unit = "app-x.scope") {
            QByteArray out = "__CURSOR=s=1;i=" + QByteArray::number(at) + "\n__REALTIME_TIMESTAMP=" + QByteArray::number(at) + "\n";
            out += "COREDUMP_EXE=" + exe.toUtf8() + "\n";
            // More than one line goes out as its length, then as it is.
            QByteArray size(8, '\0');
            size[0] = char(environ.size() & 0xff);
            size[1] = char(environ.size() >> 8);
            out += "COREDUMP_ENVIRON\n" + size + environ + "\n";
            return out + "COREDUMP_SIGNAL=" + QByteArray::number(signal) + "\nCOREDUMP_USER_UNIT=" + unit + "\nCOREDUMP_UID=" + uid.toUtf8() + "\n\n";
        };
        const QByteArray own = "HOME=/nowhere\nDBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/" + me.toUtf8() + "/bus\nTERM=x\n\nB=1";
        QFile records(bin.filePath(QStringLiteral("records")));
        QVERIFY(records.open(QIODevice::WriteOnly));
        records.write(entry(1, QStringLiteral("/usr/bin/own"), me, own)
                      + entry(2, QStringLiteral("/usr/bin/test"), me, "DBUS_SESSION_BUS_ADDRESS=unix:path=/tmp/dbus-Ab1,guid=2\nHOME=/tmp/h")
                      + entry(3, QStringLiteral("/app/bin/flatpak"), me, "A=1\nDBUS_SESSION_BUS_ADDRESS=unix:path=/run/flatpak/bus")
                      + entry(4, QStringLiteral("/usr/bin/daemon"), QStringLiteral("0"), "PATH=/usr/bin")
                      + entry(5, QStringLiteral("/usr/bin/theirs"), QStringLiteral("4321"), "PATH=/usr/bin")
                      + entry(6, QStringLiteral("/usr/bin/late"), me, "PATH=/usr/bin\nSECRET=hush")
                      // Stopped itself with no screen to open on: left out,
                      // but not what makes the screen, an app that had one, or
                      // one that wrote over what it was started with.
                      + entry(7, QStringLiteral("/usr/bin/kscreen-doctor"), me, own, 6)
                      + entry(8, QStringLiteral("/usr/bin/kwin_wayland"), me, own, 6)
                      + entry(9, QStringLiteral("/usr/bin/kate"), me, own + "\nWAYLAND_DISPLAY=wayland-0", 6)
                      + entry(10, QStringLiteral("/opt/discord/Discord"), me, "--url", 6)
                      + entry(11, QStringLiteral("/usr/bin/daemon"), QStringLiteral("5"), "PATH=/usr/bin", 6)
                      // The sound itself counts; a tool some service ran doesn't.
                      + entry(12, QStringLiteral("/usr/bin/pipewire"), me, own, 6, "pipewire-pulse.service")
                      + entry(13, QStringLiteral("/usr/bin/kscreen-doctor"), me, own, 6, "z13ctl-plus.service"));
        records.close();
        QFile journal(bin.filePath(QStringLiteral("journalctl")));
        QVERIFY(journal.open(QIODevice::WriteOnly));
        journal.write("#!/bin/sh\ncat '" + records.fileName().toUtf8() + "'\n");
        journal.close();
        QVERIFY(journal.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QString script = HealthCheck::defaultLookScript();
        const qsizetype from = script.indexOf(QStringLiteral("echo \"@@ crashes\""));
        const QString part = script.mid(from, script.indexOf(QStringLiteral("echo \"@@ pkgcache\"")) - from);
        QProcess run;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("PATH"), bin.path() + QLatin1Char(':') + environment.value(QStringLiteral("PATH")));
        run.setProcessEnvironment(environment);
        run.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), QStringLiteral("export LC_ALL=C\n") + part});
        QVERIFY(run.waitForFinished());
        QCOMPARE(QString::fromUtf8(run.readAllStandardOutput()),
                 QStringLiteral("@@ crashes\nread\n1\t/usr/bin/own\n3\t/app/bin/flatpak\n4\t/usr/bin/daemon\n6\t/usr/bin/late\n"
                                "8\t/usr/bin/kwin_wayland\n9\t/usr/bin/kate\n10\t/opt/discord/Discord\n11\t/usr/bin/daemon\n12\t/usr/bin/pipewire\n"));
    }

    // The window says as many updates wait as Core does, while Core's count
    // is fresh, and that a removed app still starts.
    void theHealthCheckSaysWhatCoreCountsAndWhatIsGone()
    {
        QTemporaryDir dir;
        const QString kept = dir.filePath(QStringLiteral("attention.ini"));
        {
            QSettings saved(kept, QSettings::IniFormat);
            saved.setValue(QStringLiteral("Updates/LookedAt"), Now.addSecs(-3600).toString(Qt::ISODate));
            saved.setValue(QStringLiteral("Updates/Waiting"), 217);
        }
        QCOMPARE(HealthCheck::waitingLook(kept, Now), QStringLiteral("@@ waiting\n217\n"));
        QCOMPARE(HealthCheck::waitingLook(kept, Now.addDays(3)), QString());
        QCOMPARE(HealthCheck::waitingLook(dir.filePath(QStringLiteral("none")), Now), QString());
        const QString look = QStringLiteral("@@ failed\ngsr-ui.service|GPU Screen Recorder (Alt+Z menu, Alt+F9 record)\n@@ gone\n%1\n"
                                            "@@ lastupdate\n[2026-10-02T20:00:00+0000] [PACMAN] starting full system upgrade\n@@ end\n");
        const auto item = [](const QString &look, const QString &id) {
            for (const HealthCheck::Item &i : HealthCheck::readLook(look, Now)) {
                if (i.id == id)
                    return i;
            }
            return HealthCheck::Item{};
        };
        const QString all = look.arg(QStringLiteral("gsr-ui.service")) + HealthCheck::waitingLook(kept, Now);
        QCOMPARE(item(all, QStringLiteral("updates")).detail, QStringLiteral("217 waiting. Last updated 7 days ago."));
        QCOMPARE(item(all, QStringLiteral("updates")).state, QStringLiteral("good"));
        QCOMPARE(item(all, QStringLiteral("updates")).action, QStringLiteral("update"));
        QCOMPARE(item(all, QStringLiteral("services")).detail, QStringLiteral("“GPU Screen Recorder” is gone, but still starts at sign-in."));
        QCOMPARE(item(all, QStringLiteral("services")).state, QStringLiteral("bad"));
        QCOMPARE(item(all, QStringLiteral("services")).actionLabel, QStringLiteral("Turn it off"));
        QVERIFY(HealthCheck::facts(HealthCheck::readLook(all, Now)).contains(QStringLiteral("at sign-in.\tgsr-ui.service\n")));
        QCOMPARE(item(look.arg(QString()), QStringLiteral("services")).action, QStringLiteral("ask"));
        QVERIFY(item(look.arg(QString()), QStringLiteral("services")).detail.startsWith(QStringLiteral("One didn't start: ")));
    }

    // "Turn it off" turns off only what the look found, says how it went, and
    // looks again. Tapped in Core's corner, the look comes first.
    void theHealthCheckTurnsOffWhatIsGone()
    {
        QTemporaryDir dir;
        const QString found = dir.filePath(QStringLiteral("look"));
        const auto finds = [&found](const char *text) {
            QFile file(found);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(text);
        };
        const char gone[] = "@@ failed\ngsr-ui.service|GPU Screen Recorder\n@@ gone\ngsr-ui.service\n@@ end\n";
        finds(gone);
        HealthCheck health;
        health.setLookScript(QStringLiteral("cat '%1'").arg(found));
        QStringList asked;
        bool goes = false;
        health.setTurnOff([&](const QString &entry, const std::function<void(bool, const QString &)> &done) {
            asked.append(entry);
            QCOMPARE(health.stage(), QStringLiteral("turning"));
            QVERIFY(health.busy());
            if (goes)
                finds("@@ failed\n@@ end\n");
            done(goes, QStringLiteral("What it starts is still here."));
        });
        health.check();
        QTRY_COMPARE(health.stage(), QStringLiteral("done"));
        health.turnOff(QStringLiteral("other.service"));
        QVERIFY(asked.isEmpty());
        health.turnOff(QStringLiteral("gsr-ui.service"));
        QTRY_COMPARE(health.stage(), QStringLiteral("done"));
        QCOMPARE(asked.size(), 1);
        QCOMPARE(health.said(), QStringLiteral("What it starts is still here."));
        goes = true;
        // Another entry than the one the person tapped is left alone.
        health.check();
        health.thenTurnOff(QStringLiteral("other.service"));
        QTRY_COMPARE(health.stage(), QStringLiteral("done"));
        QCOMPARE(asked.size(), 1);
        health.check();
        health.thenTurnOff(QStringLiteral("gsr-ui.service"));
        QTRY_COMPARE(asked.size(), 2);
        QTRY_COMPARE(health.stage(), QStringLiteral("done"));
        QVERIFY(health.said().startsWith(QStringLiteral("Turned off.")));
        QVERIFY(std::none_of(health.items().cbegin(), health.items().cend(), [](const HealthCheck::Item &item) { return item.action == HealthCheck::StartOff; }));
        // Nothing left to turn off: asked again, it only looks.
        health.check();
        health.thenTurnOff(QStringLiteral("gsr-ui.service"));
        QTRY_COMPARE(health.stage(), QStringLiteral("done"));
        QCOMPARE(asked.size(), 2);
        QCOMPARE(health.said(), QString());
    }

    void theHealthCheckRunsQuietlyOnceAWeek()
    {
        QSettings(QStringLiteral("split-rock"), QStringLiteral("upkeep")).remove(QStringLiteral("health"));
        HealthCheck health;
        health.setLookScript(printing(QStringLiteral("health-look.txt")));
        health.checkIfDue();
        QTRY_VERIFY(!health.lastChecked().isEmpty());
        QVERIFY(health.attention() > 0);
        // Quietly: the card stays closed.
        QCOMPARE(health.stage(), QString());
        QCOMPARE(health.lastChecked(), QStringLiteral("Today"));
        // Not again within the week.
        HealthCheck again;
        again.setLookScript(QStringLiteral("exit 1"));
        again.checkIfDue();
        QVERIFY(!again.busy());
        // Asked for, it opens.
        health.check();
        QCOMPARE(health.stage(), QStringLiteral("looking"));
        QTRY_COMPARE(health.stage(), QStringLiteral("done"));
    }

    void theBatteryIsReadAfterTheLookEnds()
    {
        // The look's own output comes back trimmed, ending "@@ end" with no
        // line after it; the battery, read apart, still makes its own row.
        QSettings(QStringLiteral("split-rock"), QStringLiteral("upkeep")).remove(QStringLiteral("health"));
        HealthCheck health;
        health.setLookScript(QStringLiteral("sed '/^@@ battery$/,/^@@ /{/^@@ battery$/d;/^[0-9]/d}' '")
                             + QStringLiteral(FIXTURES_DIR "/chores/health-look.txt'"));
        health.setBatteryLook([] { return QStringLiteral("@@ battery\n59927000 70003000 0\n"); });
        health.check();
        QTRY_COMPARE(health.stage(), QStringLiteral("done"));
        const QList<HealthCheck::Item> items = health.items();
        const auto battery = std::find_if(items.cbegin(), items.cend(), [](const auto &i) { return i.id == QLatin1String("battery"); });
        QVERIFY(battery != items.cend());
        QCOMPARE(battery->detail, QStringLiteral("Holds 86% of its original charge."));
    }

    // The register's weekly security check makes one row: good, warnings to
    // ask about, or worth a look when it stopped running.
    void theWeeklySecurityCheckIsARow()
    {
        const QDateTime now = QDateTime::fromString(QStringLiteral("2026-12-18T12:00:00Z"), Qt::ISODate);
        const auto row = [&](const QString &state) {
            for (const HealthCheck::Item &i : HealthCheck::readLook(HealthCheck::securitySection(state, now)
                                                                        + QStringLiteral("@@ end\n"), Now))
                if (i.id == QLatin1String("security"))
                    return i;
            return HealthCheck::Item{};
        };
        QVERIFY(row(QString()).id.isEmpty());
        QVERIFY(row(QStringLiteral(R"({"protector":{"weekly":{}}})")).id.isEmpty());
        const HealthCheck::Item good = row(QStringLiteral(R"({"protector":{"weekly":{"read":true,"index":71,"warnings":[],"time":"2026-12-16T03:00:00Z"}}})"));
        QCOMPARE(good.state, QStringLiteral("good"));
        QCOMPARE(good.detail, QStringLiteral("Checked 2 days ago; nothing to fix."));
        const HealthCheck::Item warned = row(QStringLiteral(
            R"({"protector":{"weekly":{"read":true,"index":64,"warnings":["SSH-7408|PermitRootLogin|"],"time":"2026-12-18T03:00:00Z"}}})"));
        QCOMPARE(warned.state, QStringLiteral("warn"));
        QCOMPARE(warned.action, QStringLiteral("ask"));
        QVERIFY(warned.question.contains(QStringLiteral("SSH-7408")));
        const HealthCheck::Item stale = row(QStringLiteral(R"({"protector":{"weekly":{"read":true,"index":70,"warnings":[],"time":"2026-11-20T03:00:00Z"}}})"));
        QCOMPARE(stale.state, QStringLiteral("warn"));
        QCOMPARE(stale.action, QStringLiteral("protector"));
        QCOMPARE(stale.detail, QStringLiteral("The weekly security check last ran 28 days ago."));
    }

    void theHealthReportSaysWhatTheLookFound()
    {
        const QString look = fixture(QStringLiteral("health-look.txt"));
        QVERIFY(HealthCheck::lookFinished(look));
        QVERIFY(!HealthCheck::lookFinished(look.section(QStringLiteral("@@ end"), 0, 0)));
        const QList<HealthCheck::Item> items = HealthCheck::readLook(look, Now);
        const QStringList lines = HealthCheck::report(items).trimmed().split(QLatin1Char('\n'));
        QCOMPARE(lines.size(), items.size() + 1);
        QVERIFY(lines.first().startsWith(QStringLiteral("Health check: ")));
        QVERIFY(lines.at(1).startsWith(QStringLiteral("problem  Services: ")));
        QVERIFY(lines.at(1).contains(QStringLiteral("Bluetooth autoconnect")));
        QVERIFY(lines.last().startsWith(QStringLiteral("good")));
        QCOMPARE(HealthCheck::report({}).trimmed(), QStringLiteral("Health check: nothing needs a look."));
    }

    // The same look for Core: state, id, title and detail, between tabs.
    void theHealthFactsAreOneLineAnItem()
    {
        const QList<HealthCheck::Item> items = HealthCheck::readLook(fixture(QStringLiteral("health-look.txt")), Now);
        const QStringList lines = HealthCheck::facts(items).trimmed().split(QLatin1Char('\n'));
        QCOMPARE(lines.size(), items.size());
        const QStringList services = lines.first().split(QLatin1Char('\t'));
        QCOMPARE(services.size(), 4);
        QCOMPARE(services.at(0), QStringLiteral("problem"));
        QCOMPARE(services.at(1), QStringLiteral("services"));
        QVERIFY(services.at(3).contains(QStringLiteral("ONLYOFFICE")));
        for (const QString &line : lines)
            QCOMPARE(line.count(QLatin1Char('\t')), 3);
        HealthCheck::Item odd{QStringLiteral("x"), QStringLiteral("A\ttitle"), QStringLiteral("bad"),
                              QStringLiteral("Two\nlines"), {}, {}, {}};
        QCOMPARE(HealthCheck::facts({odd}), QStringLiteral("problem\tx\tA title\tTwo lines\n"));
    }

    // A problem no card fixes is copied with what this computer is, to ask
    // someone; the card says it runs weekly only while Core looks.
    void aProblemIsCopiedForHelp()
    {
        QCOMPARE(HealthCheck::helpText(QStringLiteral("Why?"), QStringLiteral("System: Arch Linux")),
                 QStringLiteral("Why?\n\nAbout my computer:\nSystem: Arch Linux"));
        QCOMPARE(HealthCheck::helpText(QStringLiteral("Why?"), QString()), QStringLiteral("Why?"));
        const QString about = HealthCheck::aboutThisComputer();
        QVERIFY(about.contains(QStringLiteral("System: ")));
        QVERIFY(about.contains(QStringLiteral("Linux kernel: ")));

        QTemporaryDir dir;
        HealthCheck health;
        health.setCoreSettings(dir.filePath(QStringLiteral("corerc")));
        QVERIFY(health.watched());
        QSettings(dir.filePath(QStringLiteral("corerc")), QSettings::IniFormat).setValue(QStringLiteral("Health/Enabled"), false);
        QVERIFY(!health.watched());
    }

    // The real look, on whatever computer runs the tests: it only reads, needs
    // no assistant, and comes through to its end.
    void theRealLookRunsToItsEnd()
    {
        QProcess look;
        look.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), HealthCheck::defaultLookScript()});
        QVERIFY(look.waitForFinished(60000));
        QVERIFY(HealthCheck::lookFinished(QString::fromUtf8(look.readAllStandardOutput())));
    }

    // What changed: a day at a time, newest first, each with its way back.
    // An install whose restore point before it has none after it, taken
    // before this start, was cut off: told though pacman's log kept nothing
    // of it (0.2.test4 D4). One taken since this start may still be running.
    void whatChangedTellsACutOffChange()
    {
        const QDateTime pre = QDateTime(QDate(2026, 10, 9), QTime(10, 2, 30));
        const QString points = QStringLiteral(
            "{\"root\":[{\"number\":0,\"type\":\"single\",\"pre-number\":null,\"date\":\"\",\"description\":\"current\"},"
            "{\"number\":4,\"type\":\"pre\",\"pre-number\":null,\"date\":\"%1\",\"description\":\"Shuffle Core: Install libreoffice-fresh\"}"
            "%2]}").arg(pre.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
        const QString look = QStringLiteral("@@ snapper\nyes\n@@ points\n%1\n@@ boot\n%2\n@@ pacman\n@@ end\n");
        const qint64 after = pre.toSecsSinceEpoch() + 600;

        const RecentChanges::Look cut = RecentChanges::readLook(look.arg(points.arg(QString())).arg(after), {}, Now);
        QCOMPARE(cut.items.size(), 1);
        QCOMPARE(cut.items.at(0).kind, QStringLiteral("cut"));
        QCOMPARE(cut.items.at(0).title, QStringLiteral("Cut off: installing libreoffice-fresh"));
        QVERIFY(cut.items.at(0).help.contains(QLatin1String("restore point 4")));

        // Still running: taken since this start.
        QVERIFY(RecentChanges::readLook(look.arg(points.arg(QString())).arg(pre.toSecsSinceEpoch() - 600), {}, Now).items.isEmpty());
        // Finished: it has its partner.
        const QString post = QStringLiteral(",{\"number\":5,\"type\":\"post\",\"pre-number\":4,\"date\":\"%1\",\"description\":\"\"}")
                                 .arg(pre.addSecs(60).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
        QVERIFY(RecentChanges::readLook(look.arg(points.arg(post)).arg(after), {}, Now).items.isEmpty());
        // Ended with no restore point after it, as on a full drive.
        QString ended = points.arg(QString());
        ended.replace(QStringLiteral("\"description\":\"Shuffle Core: Install libreoffice-fresh\""),
                      QStringLiteral("\"description\":\"Shuffle Core: Install libreoffice-fresh\",\"userdata\":{\"split-rock-ended\":\"yes\"}"));
        QVERIFY(ended != points.arg(QString()));
        QVERIFY(RecentChanges::readLook(look.arg(ended).arg(after), {}, Now).items.isEmpty());
        // Not one of ours, or no start known: nothing said.
        QString theirs = points.arg(QString());
        theirs.replace(QStringLiteral("Shuffle Core: Install libreoffice-fresh"), QStringLiteral("pacman -S vlc"));
        QVERIFY(RecentChanges::readLook(look.arg(theirs).arg(after), {}, Now).items.isEmpty());
        QVERIFY(RecentChanges::readLook(look.arg(points.arg(QString())).arg(QString()), {}, Now).items.isEmpty());
    }

    // 0.2.test5 D4: inside the restore point a cut sent the PC to, snapper
    // lists nothing (the root is no btrfs subvolume); inputOS's record of the
    // update kept open, and pacman's last command, still tell it.
    void whatChangedTellsACutOffInsideTheRestorePoint()
    {
        const QDateTime opened = QDateTime(QDate(2026, 10, 9), QTime(10, 2, 30));
        const QString look = QStringLiteral("@@ snapper\nyes\n@@ points\n@@ boot\n%1\n@@ guard\n%2\n@@ last-run\n%3\n@@ pacman\n@@ end\n");
        const QString guard = QStringLiteral("{\"pre\": 4, \"entry\": \"x\", \"opened\": %1}").arg(opened.toSecsSinceEpoch());
        const qint64 after = opened.toSecsSinceEpoch() + 600;
        auto line = [](const QString &when, const QString &cmd) {
            return QStringLiteral("[%1] [PACMAN] Running '%2'").arg(when, cmd);
        };
        // The time as pacman writes it, with its offset and no colons.
        QString when = opened.addSecs(3).toOffsetFromUtc(-6 * 3600).toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss"))
            + QStringLiteral("-0600");

        RecentChanges::Look cut = RecentChanges::readLook(
            look.arg(after).arg(guard, line(when, QStringLiteral("pacman -S --noconfirm --needed -- extra/libreoffice-fresh"))), {}, Now);
        QCOMPARE(cut.items.size(), 1);
        QCOMPARE(cut.items.at(0).kind, QStringLiteral("cut"));
        QCOMPARE(cut.items.at(0).title, QStringLiteral("Cut off: installing libreoffice-fresh"));
        QVERIFY(cut.items.at(0).help.contains(QLatin1String("restore point 4")));

        cut = RecentChanges::readLook(look.arg(after).arg(guard, line(when, QStringLiteral("pacman -S --overwrite usr/lib/x --ignore linux vlc"))), {}, Now);
        QCOMPARE(cut.items.at(0).title, QStringLiteral("Cut off: installing vlc"));
        cut = RecentChanges::readLook(look.arg(after).arg(guard, line(when, QStringLiteral("pacman -S a b c d e"))), {}, Now);
        QCOMPARE(cut.items.at(0).title, QStringLiteral("Cut off: installing a, b, 3 more"));
        cut = RecentChanges::readLook(look.arg(after).arg(guard, line(when, QStringLiteral("pacman -Rns vlc"))), {}, Now);
        QCOMPARE(cut.items.at(0).title, QStringLiteral("Cut off: removing vlc"));
        cut = RecentChanges::readLook(look.arg(after).arg(guard, line(when, QStringLiteral("pacman -Syu --noconfirm"))), {}, Now);
        QCOMPARE(cut.items.at(0).title, QStringLiteral("Cut off: updating the computer"));

        // pacman's last command is older than the update: it says nothing of it.
        const QString old = opened.addDays(-1).toOffsetFromUtc(-6 * 3600).toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss")) + QStringLiteral("-0600");
        cut = RecentChanges::readLook(look.arg(after).arg(guard, line(old, QStringLiteral("pacman -S vlc"))), {}, Now);
        QCOMPARE(cut.items.at(0).title, QStringLiteral("Cut off: a change to the system"));

        // Opened since this start: still running.
        QVERIFY(RecentChanges::readLook(look.arg(opened.toSecsSinceEpoch() - 60).arg(guard, QString()), {}, Now).items.isEmpty());
        // No record: nothing.
        QVERIFY(RecentChanges::readLook(look.arg(after).arg(QString(), QString()), {}, Now).items.isEmpty());

        // Where snapper lists it too, one row.
        const QString points = QStringLiteral(
            "{\"root\":[{\"number\":4,\"type\":\"pre\",\"pre-number\":null,\"date\":\"%1\",\"description\":\"Split Rock: Update\"}]}")
                                   .arg(opened.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
        QString both = look.arg(after).arg(guard, QString());
        both.replace(QStringLiteral("@@ points\n"), QStringLiteral("@@ points\n") + points + QLatin1Char('\n'));
        cut = RecentChanges::readLook(both, {}, Now);
        QCOMPARE(cut.items.size(), 1);
        QCOMPARE(cut.items.at(0).title, QStringLiteral("Cut off: updating the computer"));
        // A mark left behind by one that finished (snapper lists its after): nothing.
        const QString post = QStringLiteral(",{\"number\":5,\"type\":\"post\",\"pre-number\":4,\"date\":\"%1\",\"description\":\"\"}]}")
                                 .arg(opened.addSecs(60).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
        QString done = both;
        done.replace(QStringLiteral("\"Split Rock: Update\"}]}"), QStringLiteral("\"Split Rock: Update\"}") + post);
        QVERIFY(done != both);
        QVERIFY(RecentChanges::readLook(done, {}, Now).items.isEmpty());
    }

    void whatChangedReadsEachDay()
    {
        QList<ChangeRunner::Record> records;
        ChangeRunner::Record pointer;
        pointer.id = QStringLiteral("c1");
        pointer.made = QDateTime(QDate(2026, 10, 9), QTime(11, 30));
        pointer.proposal.title = QStringLiteral("Use the Bibata pointer");
        pointer.proposal.undo = QStringLiteral("plasma-apply-cursortheme breeze_cursors");
        pointer.status = QStringLiteral("done");
        records.append(pointer);
        ChangeRunner::Record fans = pointer;
        fans.id = QStringLiteral("c0");
        fans.made = QDateTime(QDate(2026, 10, 8), QTime(20, 0));
        fans.proposal.title = QStringLiteral("Set the fans to Quiet");
        fans.status = QStringLiteral("undone");
        fans.undone = QDateTime(QDate(2026, 10, 9), QTime(9, 0));
        records.append(fans);
        ChangeRunner::Record old = pointer;
        old.id = QStringLiteral("c-old");
        old.made = QDateTime(QDate(2026, 9, 1), QTime(9, 0));
        records.append(old);

        const RecentChanges::Look look = RecentChanges::readLook(fixture(QStringLiteral("recent-look.txt")), records, Now);
        QMap<QString, RecentChanges::Item> byId;
        QStringList order;
        for (const RecentChanges::Item &item : look.items) {
            byId.insert(item.id, item);
            order.append(item.id);
        }
        QVERIFY(look.restorePoints);
        // Today first: the restart the update waits for, then everything by
        // its time, a change made from a card too.
        QCOMPARE(order.constFirst(), QStringLiteral("restart"));
        QVERIFY(order.contains(QStringLiteral("own-c1")));
        for (qsizetype i = 2; i < look.items.size(); ++i)
            QVERIFY2(look.items.at(i).day < look.items.at(i - 1).day || look.items.at(i).when <= look.items.at(i - 1).when, qPrintable(order.at(i)));
        QCOMPARE(byId.value(QStringLiteral("own-c1")).action, QStringLiteral("undo"));
        QCOMPARE(byId.value(QStringLiteral("own-c1")).change, QStringLiteral("c1"));
        // Put back already: nothing to undo.
        QCOMPARE(byId.value(QStringLiteral("own-c0")).action, QString());
        QVERIFY(byId.value(QStringLiteral("own-c0")).detail.startsWith(QLatin1String("Put back")));
        // Older than two weeks is left out.
        QVERIFY(!byId.contains(QStringLiteral("own-c-old")));
        QVERIFY(!byId.contains(QStringLiteral("update-2026-09-20")));

        const RecentChanges::Item update = byId.value(QStringLiteral("update-2026-10-08"));
        QCOMPARE(update.title, QStringLiteral("5 parts of the system updated"));
        QVERIFY2(update.detail.contains(QLatin1String("the Plasma desktop 6.7.4")), qPrintable(update.detail));
        QVERIFY(update.detail.contains(QLatin1String("the Linux kernel 6.17.2")));
        QVERIFY(update.detail.contains(QLatin1String("the graphics drivers")));
        QCOMPARE(update.action, QStringLiteral("restore"));
        QVERIFY(update.question.contains(QLatin1String("parts of the system yesterday, including")));
        QVERIFY(byId.value(QStringLiteral("update-2026-10-01")).detail.startsWith(QStringLiteral("Nothing a person would notice by name · ")));
        // What a helper needs to act: every version, old to new, where the old
        // ones are, and what went wrong since.
        QVERIFY2(update.help.contains(QLatin1String("- plasma-workspace 6.7.3-1 to 6.7.4-1")), qPrintable(update.help));
        QVERIFY(update.help.contains(QLatin1String("- mesa 1:25.2.3-1 to 1:25.2.4-1")));
        QVERIFY2(update.help.contains(QLatin1String("2 of 5 are still in the package cache")), qPrintable(update.help));
        QVERIFY(update.help.contains(QLatin1String("restore point from before can put it all back")));
        QVERIFY(update.help.contains(QLatin1String("- kwin_wayland: Failed to load the screen's colour profile")));

        // An install or removal is said by the app's name; a package with no
        // app is only counted, as a part of the system, and named for help.
        QCOMPARE(byId.value(QStringLiteral("install-2026-10-09")).title, QStringLiteral("Installed VLC media player"));
        QVERIFY2(byId.value(QStringLiteral("install-2026-10-09")).detail.startsWith(QStringLiteral("And 1 part of the system · ")), qPrintable(byId.value(QStringLiteral("install-2026-10-09")).detail));
        QCOMPARE(byId.value(QStringLiteral("remove-2026-10-09")).title, QStringLiteral("Removed Okular"));
        const RecentChanges::Item elisa = byId.value(QStringLiteral("install-2026-10-07"));
        QCOMPARE(elisa.title, QStringLiteral("Installed Elisa"));
        QVERIFY2(elisa.detail.startsWith(QStringLiteral("And 3 parts of the system · ")), qPrintable(elisa.detail));
        QVERIFY2(elisa.help.contains(QLatin1String("- dovecot 2.4.1-1")) && elisa.help.contains(QLatin1String("- shuffle-plasma 1.1.0-1")), qPrintable(elisa.help));
        QCOMPARE(byId.value(QStringLiteral("install-2026-10-06")).title, QStringLiteral("2 parts of the system installed"));
        QCOMPARE(byId.value(QStringLiteral("remove-2026-10-07")).title, QStringLiteral("1 part of the system removed"));
        for (const RecentChanges::Item &item : look.items)
            QVERIFY2(!item.title.contains(QLatin1String("dovecot")) && !item.title.contains(QLatin1String("shuffle-plasma")), qPrintable(item.title));

        // Flathub apps, without the parts that come with them.
        // One updated from a commit Flathub keeps goes back to it on its own row.
        const RecentChanges::Item firefox = byId.value(byId.keys().filter(QStringLiteral("app-org.mozilla.firefox-")).value(0));
        QCOMPARE(firefox.title, QStringLiteral("Firefox updated"));
        QCOMPARE(firefox.action, QStringLiteral("goback"));
        QCOMPARE(firefox.installation, QStringLiteral("system"));
        QCOMPARE(firefox.commit, QString(64, QLatin1Char('b')));
        QVERIFY(firefox.password);
        QVERIFY(!byId.contains(QStringLiteral("apps-2026-10-09")));
        QVERIFY2(byId.value(QStringLiteral("apps-2026-10-07")).detail.startsWith(QStringLiteral("Installed Spotify") + QStringLiteral(" · ")), qPrintable(byId.value(QStringLiteral("apps-2026-10-07")).detail));

        // Settings by what they hold; a file a person wouldn't know is left out.
        QCOMPARE(byId.value(QStringLiteral("settings-2026-10-09")).detail, QStringLiteral("Look, colors and fonts · Windows and effects"));
        QCOMPARE(byId.value(QStringLiteral("settings-2026-10-08")).detail, QStringLiteral("Displays · Mouse, touchpad and pointer"));

        const RecentChanges::Item bluetooth = byId.value(QStringLiteral("service-bluetooth.service"));
        QCOMPARE(bluetooth.title, QStringLiteral("Stopped working: Bluetooth service"));
        // What it said last, and the way back on the row.
        QVERIFY2(bluetooth.detail.startsWith(QLatin1String("Said \"Failed to set mode: Blocked through rfkill (0x12)\"")),
                 qPrintable(bluetooth.detail));
        QCOMPARE(bluetooth.action, QStringLiteral("start"));
        QCOMPARE(bluetooth.actionLabel, QStringLiteral("Start it again"));
        QVERIFY(bluetooth.systemUnit);
        QVERIFY(bluetooth.password);
        QVERIFY(bluetooth.help.contains(QLatin1String("Starting Bluetooth service...\nFailed to set mode")));
        const RecentChanges::Item syncthing = byId.value(QStringLiteral("service-syncthing.service"));
        QVERIFY(syncthing.detail.contains(QLatin1String("of yours")));
        QVERIFY(!syncthing.password);
        QCOMPARE(byId.value(QStringLiteral("restart")).action, QStringLiteral("restart"));

        // Without restore points, going back is asked about.
        QString none = fixture(QStringLiteral("recent-look.txt"));
        none.replace(QStringLiteral("@@ snapper\nyes\n"), QStringLiteral("@@ snapper\n"));
        const RecentChanges::Look without = RecentChanges::readLook(none, {}, Now);
        for (const RecentChanges::Item &item : without.items) {
            if (item.kind == QLatin1String("update"))
                QCOMPARE(item.action, QStringLiteral("ask"));
        }
        // An app that was updated is said by its name, and one changed twice in
        // a day is counted once.
        const QString day = QStringLiteral("@@ pacman\n[2026-10-09T08:00:00-0500] [ALPM] upgraded kcalc (26.11-1 -> 26.12-1)\n%1"
                                           "@@ apps\nkcalc|org.kde.kcalc.desktop|KCalc\n@@ end\n");
        QCOMPARE(RecentChanges::readLook(day.arg(QString()), {}, Now).items.value(0).title, QStringLiteral("Updated KCalc"));
        // One package with several launchers is named by the words they share.
        const QString office = QStringLiteral("@@ pacman\n[2026-10-09T08:00:00-0500] [ALPM] installed libreoffice-fresh (26.2.0-1)\n"
                                              "@@ apps\nlibreoffice-fresh|libreoffice-base.desktop|LibreOffice Base\n"
                                              "libreoffice-fresh|libreoffice-writer.desktop|LibreOffice Writer\n"
                                              "libreoffice-fresh|libreoffice-calc.desktop|LibreOffice Calc\n@@ end\n");
        QCOMPARE(RecentChanges::readLook(office, {}, Now).items.value(0).title, QStringLiteral("Installed LibreOffice"));
        const RecentChanges::Look mixed = RecentChanges::readLook(
            day.arg(QStringLiteral("[2026-10-09T08:00:01-0500] [ALPM] upgraded libfoo (1-1 -> 2-1)\n"
                                   "[2026-10-09T09:00:00-0500] [ALPM] removed nano (9-1)\n"
                                   "[2026-10-09T10:00:00-0500] [ALPM] removed nano (9-1)\n")), {}, Now);
        QMap<QString, RecentChanges::Item> twice;
        for (const RecentChanges::Item &item : mixed.items)
            twice.insert(item.kind, item);
        QCOMPARE(twice.value(QStringLiteral("update")).title, QStringLiteral("2 parts of the system updated"));
        QVERIFY(twice.value(QStringLiteral("update")).detail.startsWith(QStringLiteral("Including KCalc · ")));
        // Each at its own time, the last of the day.
        QVERIFY(twice.value(QStringLiteral("update")).when != twice.value(QStringLiteral("remove")).when);
        QCOMPARE(twice.value(QStringLiteral("remove")).when.toUTC().time(), QTime(15, 0));
        QCOMPARE(twice.value(QStringLiteral("remove")).title, QStringLiteral("1 part of the system removed"));
        // Nothing at all: nothing to show.
        QVERIFY(RecentChanges::readLook(QStringLiteral("@@ kernel\n6.1\npresent\n@@ end\n"), {}, Now).items.isEmpty());
    }

    // A look cut short on a busy computer says so, never that nothing
    // changed or that there is no way back.
    void aLookCutShortSaysSo()
    {
        RecentChanges recent;
        recent.setLookScript(QStringLiteral("printf '@@ snapper\\nyes\\n@@ pacman\\n'"));
        recent.setRegisterEntries([] { return QStringLiteral("[]"); });
        recent.check();
        QTRY_COMPARE(recent.stage(), QStringLiteral("nothing"));
        QVERIFY(!recent.whole());
        QVERIFY2(recent.notice().contains(QLatin1String("too busy to look at everything")), qPrintable(recent.notice()));
        recent.setLookScript(QStringLiteral("printf '@@ snapper\\nyes\\n@@ pacman\\n@@ end\\n'"));
        recent.check();
        QTRY_VERIFY(!recent.busy() && recent.stage() == QLatin1String("nothing") && recent.whole());
        QVERIFY(recent.notice().isEmpty());

        // Nor that there are no restore points, nothing to clear or nothing to
        // tidy up.
        const QString cut = QStringLiteral("printf '@@ snapper\\nyes\\n@@ list\\n{\\n'");
        RestorePoints restore;
        restore.setLookScript(cut);
        restore.check();
        QTRY_COMPARE(restore.stage(), QStringLiteral("denied"));
        QVERIFY(restore.notShown().contains(QLatin1String("too busy")));
        SpaceCleanup space;
        space.setLookScript(cut);
        space.check();
        QTRY_COMPARE(space.stage(), QStringLiteral("nothing"));
        QVERIFY(!space.whole());
        TidyUp tidy;
        tidy.setLookScript(cut);
        tidy.check();
        QTRY_COMPARE(tidy.stage(), QStringLiteral("nothing"));
        QVERIFY(!tidy.whole());

        // Half a line is no line: "notes.txt" isn't "notes.txt.bak".
        tidy.setLookScript(QStringLiteral("printf '@@ files\\n9\\t1\\t1\\t/h/old.txt\\n9\\t1\\t1\\t/h/notes.txt'; sleep 9"));
        tidy.setLookLimit(1500);
        tidy.check();
        QTRY_COMPARE(tidy.stage(), QStringLiteral("ready"));
        QCOMPARE(tidy.groups().size(), 1);
        QCOMPARE(tidy.groups().first().files.size(), 1);
        QCOMPARE(tidy.groups().first().files.first().name, QStringLiteral("old.txt"));

        // The copy in use can't be told from the rest: none is offered.
        const QString copies = QStringLiteral("@@ pkgcache\nfile 900000 foo-1-1-x86_64.pkg.tar.zst\n"
                                              "==> finished dry run: 1 candidates (disk space saved: 1.2 GiB)\n");
        QVERIFY(SpaceCleanup::readLook(copies).items.isEmpty());
        QCOMPARE(SpaceCleanup::readLook(copies + QStringLiteral("@@ installed\nfoo 2-1\n@@ launchers\n")).items.size(), 1);
    }

    // What the register did that no other log shows comes from its record:
    // Protector's changes and its warnings. Its updates are the package
    // manager's rows already, and what never ran isn't a change.
    void whatChangedReadsTheRegistersRecord()
    {
        const QString entries = QStringLiteral(R"([
            {"id":"a1","kind":"change","job":"remote-login","title":"Remote login on","step":"done","time":"2026-10-09T18:00:00Z"},
            {"id":"a2","kind":"change","job":"update","title":"Update","step":"done","time":"2026-10-09T17:00:00Z"},
            {"id":"a3","kind":"change","job":"firewall","title":"Firewall off","step":"refused","time":"2026-10-09T16:00:00Z"},
            {"id":"a4","kind":"protector","step":"alert","level":"island","title":"Protector set a harmful download aside","body":"setup.exe carried Win.Test.EICAR.","time":"2026-10-08T12:00:00Z"},
            {"id":"a5","kind":"protector","step":"alert","level":"noted","title":"Checked","time":"2026-10-08T12:00:00Z"},
            {"id":"a6","kind":"change","job":"startup-off","title":"Protector: stop updater","step":"failed","time":"2026-10-08T11:00:00Z"},
            {"id":"a7","kind":"change","job":"firewall","title":"Firewall on","step":"done","time":"2026-09-01T11:00:00Z"}])");
        const RecentChanges::Look sent = RecentChanges::readLook(RecentChanges::registerSection(QStringLiteral(
            R"([{"id":"b1","kind":"note","job":"pc-report","arguments":["sent"],"title":"Sent a Check this PC report","step":"done","time":"2026-10-09T18:00:00Z"}])"))
            + QStringLiteral("@@ end\n"), {}, Now);
        QCOMPARE(sent.items.size(), 1);
        QCOMPARE(sent.items.first().action, QStringLiteral("pc"));
        QVERIFY(sent.items.first().detail.startsWith(QStringLiteral("To Good Input, at ")));
        const QString section = RecentChanges::registerSection(entries);
        QCOMPARE(section.count(QLatin1Char('\n')), 8);
        const RecentChanges::Look look = RecentChanges::readLook(section + QStringLiteral("@@ end\n"), {}, Now);
        QStringList ids;
        for (const RecentChanges::Item &item : look.items) {
            ids.append(item.id);
            QCOMPARE(item.kind, QStringLiteral("protector"));
            QCOMPARE(item.action, QStringLiteral("protector"));
        }
        QCOMPARE(ids, (QStringList{QStringLiteral("register-a1"), QStringLiteral("register-a4"), QStringLiteral("register-a6")}));
        QVERIFY(look.items.first().detail.startsWith(QStringLiteral("Through Protector, at ")));
        QCOMPARE(look.items.at(1).detail, QStringLiteral("setup.exe carried Win.Test.EICAR."));
        QCOMPARE(look.items.at(2).detail, QStringLiteral("Tried through Protector, and it didn't work"));
        QCOMPARE(RecentChanges::registerSection(QString()), QStringLiteral("@@ register\n"));
    }

    // Core keeps copies of the settings What changed reads, so each row says
    // the change itself, old to new, with its way back.
    void whatChangedSaysEachSettingExactly()
    {
        QTemporaryDir config;
        QTemporaryDir folder;
        const auto write = [&config](const QString &file, const QByteArray &text) {
            QFile out(config.filePath(file));
            QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
            out.write(text);
        };
        const QString applets = QStringLiteral("plasma-org.kde.plasma.desktop-appletsrc");
        const QByteArray outputs = R"([{"name":"outputs","data":[{"connectorName":"eDP-1","edidIdentifier":"ABC 1","scale":1.75,)"
                                   R"("mode":{"width":2560,"height":1600,"refreshRate":180000},"transform":"Normal"}]},)"
                                   R"({"name":"setups","data":[{"lidClosed":false,"outputs":[{"enabled":true,"outputIndex":0,)"
                                   R"("position":{"x":0,"y":0}}]}]}])";
        write(QStringLiteral("kwinoutputconfig.json"), outputs);
        write(QStringLiteral("kglobalshortcutsrc"), "[kwin]\n_k_friendly_name=KWin\nTile windows=Meta+T,Meta+T,Tile windows\n");
        write(QStringLiteral("kwinrc"), "[Plugins]\nblurEnabled=true\n\n[Windows]\nBorderlessMaximizedWindows=false\n");
        write(applets, "[Containments][1][Applets][5]\nplugin=org.kde.plasma.digitalclock\n\n"
                       "[Containments][1][Applets][5][Configuration]\npopupWidth=300\n");
        write(QStringLiteral("kdeglobals"), "[General]\nColorScheme=BreezeDark\n");

        SettingsHistory history(folder.path(), config.path());
        const QDateTime morning(QDate(2026, 10, 21), QTime(9, 0));
        // The first look only takes the copies.
        QVERIFY(history.look(morning).isEmpty());
        QVERIFY(history.keptSince().isValid());
        // The desktop writing the same values again, or keeping its own: no
        // change.
        write(QStringLiteral("kdeglobals"), "[General]\nColorScheme=BreezeDark\n\n");
        write(applets, "[Containments][1][Applets][5]\nplugin=org.kde.plasma.digitalclock\n\n"
                       "[Containments][1][Applets][5][Configuration]\npopupWidth=320\n");
        write(QStringLiteral("kglobalshortcutsrc"), "[kwin]\n_k_friendly_name=KWin Window Manager\nTile windows=Meta+T,Meta+T,Tile windows\n");
        QVERIFY(history.look(morning.addSecs(60)).isEmpty());

        // What a person changed.
        QByteArray scaled = outputs;
        scaled.replace("\"scale\":1.75", "\"scale\":1.5");
        write(QStringLiteral("kwinoutputconfig.json"), scaled);
        write(QStringLiteral("kglobalshortcutsrc"), "[kwin]\n_k_friendly_name=KWin Window Manager\nTile windows=none,Meta+T,Tile windows\n");
        write(QStringLiteral("kwinrc"), "[Plugins]\nblurEnabled=false\n\n[Windows]\nBorderlessMaximizedWindows=false\n");
        write(QStringLiteral("kdeglobals"), "[General]\nColorScheme=BreezeLight\n");
        const QDateTime at(QDate(2026, 10, 21), QTime(9, 14));
        QCOMPARE(history.look(at).size(), 4);
        QCOMPARE(history.changes().size(), 4);
        // A settings file made since the copies were taken: what it was made
        // with is a change too.
        {
            SettingsHistory fresh(folder.path() + QStringLiteral("/fresh"), config.path());
            QVERIFY(fresh.look(morning).isEmpty());
            QVERIFY(!QFile::exists(config.filePath(QStringLiteral("kxkbrc"))));
            write(QStringLiteral("kxkbrc"), "[Layout]\nShowSingle=true\n");
            const QList<SettingsChange> made = fresh.look(at);
            QCOMPARE(made.size(), 1);
            QCOMPARE(made.first().key, QStringLiteral("ShowSingle"));
            QVERIFY(!made.first().wasSet);
            QFile::remove(config.filePath(QStringLiteral("kxkbrc")));
        }

        const QString program = QStringLiteral("/usr/bin/split-rock");
        QMap<QString, SettingRow> byArea;
        for (const SettingRow &row : SettingRows::rows(history.changes(), program))
            byArea.insert(row.area, row);
        QCOMPARE(byArea.size(), 4);

        const SettingRow screen = byArea.value(QStringLiteral("Displays"));
        QCOMPARE(screen.title, QStringLiteral("Built-in screen: scale 175% to 150%"));
        QCOMPARE(screen.detail, QStringLiteral("Displays · ") + SettingRows::timeWords(at));
        QCOMPARE(screen.way, QStringLiteral("putback"));
        QCOMPARE(screen.putBack.command, QStringLiteral("kscreen-doctor 'output.eDP-1.scale.1.75'"));
        QCOMPARE(screen.putBack.undo, QStringLiteral("kscreen-doctor 'output.eDP-1.scale.1.5'"));
        QVERIFY(screen.putBack.files.isEmpty());
        QCOMPARE(screen.exact, (QStringList{QStringLiteral("kwinoutputconfig.json [eDP-1] scale: 1.75 to 1.5")}));
        QVERIFY(screen.putBack.elevation().isEmpty());

        const SettingRow keys = byArea.value(QStringLiteral("Keyboard shortcuts"));
        QCOMPARE(keys.title, QStringLiteral("Shortcut for Tile windows removed"));
        QVERIFY2(keys.detail.startsWith(QStringLiteral("Was Meta+T · Keyboard shortcuts · ")), qPrintable(keys.detail));
        QCOMPARE(keys.way, QStringLiteral("putback"));
        QCOMPARE(keys.putBack.command,
                 QStringLiteral("'/usr/bin/split-rock' --set-shortcut 'kwin' 'Tile windows' 'Meta+T' 'Tile windows'"));
        QCOMPARE(keys.putBack.undo, QStringLiteral("'/usr/bin/split-rock' --set-shortcut 'kwin' 'Tile windows' '' 'Tile windows'"));

        const SettingRow effects = byArea.value(QStringLiteral("Windows and effects"));
        QCOMPARE(effects.title, QStringLiteral("Blur effect turned off"));
        QCOMPARE(effects.putBack.command,
                 QStringLiteral("kwriteconfig6 --file 'kwinrc' --group 'Plugins' --key 'blurEnabled' --notify -- 'true' && "
                                "[ \"$(kreadconfig6 --file 'kwinrc' --group 'Plugins' --key 'blurEnabled')\" = 'true' ]"));
        QCOMPARE(effects.page, QStringLiteral("kcm_kwin_effects"));
        QCOMPARE(effects.putBack.files.size(), 1);

        // A colour scheme goes back with Plasma's own tool; its help says
        // exactly what changed.
        const SettingRow look = byArea.value(QStringLiteral("Look, colors and fonts"));
        QCOMPARE(look.title, QStringLiteral("Colors changed from Breeze Dark to Breeze Light"));
        QCOMPARE(look.way, QStringLiteral("putback"));
        QCOMPARE(look.page, QStringLiteral("kcm_colors"));
        QVERIFY(look.question.contains(QLatin1String("Colors changed from Breeze Dark to Breeze Light")));

        // A color scheme set for the first time says so, by its name.
        SettingsChange scheme{at, QStringLiteral("kdeglobals"), QStringLiteral("General"), QStringLiteral("ColorScheme"),
                              QString(), QStringLiteral("ShuffleDark"), false, true};
        QCOMPARE(SettingRows::words(scheme).title, QStringLiteral("Colors set to Shuffle Dark"));

        // An app's own shortcut at its own keys coming or going, as KWin's
        // do when an effect is loaded or unloaded, is nobody's change; one
        // set away from its keys is.
        SettingsChange arrives{at, QStringLiteral("kglobalshortcutsrc"), QStringLiteral("kwin"), QStringLiteral("Cycle Overview"),
                               QString(), QStringLiteral("Meta+Tab,Meta+Tab,"), false, true};
        QVERIFY(!SettingRows::words(arrives).meaningful);
        SettingsChange leaves{at, QStringLiteral("kglobalshortcutsrc"), QStringLiteral("kwin"), QStringLiteral("MoveZoomDown"),
                              QStringLiteral("Meta+Down,Meta+Down,"), QString(), true, false};
        QVERIFY(!SettingRows::words(leaves).meaningful);
        SettingsChange set{at, QStringLiteral("kglobalshortcutsrc"), QStringLiteral("kwin"), QStringLiteral("MoveZoomDown"),
                           QStringLiteral("none,none,"), QStringLiteral("Meta+Down,none,"), true, true};
        QCOMPARE(SettingRows::words(set).title, QStringLiteral("Shortcut added for Move zoom down"));

        // KWin's list of which action undoes which, swapped at every start,
        // is no key binding at all.
        SettingsChange inverse{at, QStringLiteral("kglobalshortcutsrc"), QStringLiteral("kwin][$InverseAction"),
                               QStringLiteral("MoveZoomDown"), QStringLiteral("MoveZoomUp"), QString(), true, false};
        QVERIFY(!SettingRows::words(inverse).meaningful);
        SettingsChange inverseIn{at, QStringLiteral("kglobalshortcutsrc"), QStringLiteral("kwin][$InverseAction"),
                                 QStringLiteral("Cycle Overview"), QString(), QStringLiteral("Cycle Overview Opposite"), false, true};
        QVERIFY(SettingRows::rows({inverse, inverseIn}, QStringLiteral("split-rock")).isEmpty());

        // A shortcut of one's own taken out at a restart and written back as
        // it was makes no row.
        SettingsChange out{at, QStringLiteral("kglobalshortcutsrc"), QStringLiteral("kwin"), QStringLiteral("Tile windows"),
                           QStringLiteral("Meta+T,none,Tile windows"), QString(), true, false};
        SettingsChange in{at.addSecs(600), QStringLiteral("kglobalshortcutsrc"), QStringLiteral("kwin"), QStringLiteral("Tile windows"),
                          QString(), QStringLiteral("Meta+T,none,Tile windows"), false, true};
        QVERIFY(SettingRows::rows({out, in}, QStringLiteral("split-rock")).isEmpty());
        QCOMPARE(SettingRows::rows({out}, QStringLiteral("split-rock")).size(), 1);

        // The screen lock's 0 minutes is never.
        // A wallpaper goes back by its file's own name, not by the address KDE
        // keeps it as; one the tool can't show isn't offered.
        const auto paper = [&at](const QString &image) {
            return SettingsChange{at, QStringLiteral("plasma-org.kde.plasma.desktop-appletsrc"),
                                  QStringLiteral("Containments][1][Wallpaper][org.kde.image][General"), QStringLiteral("Image"),
                                  image, QStringLiteral("file:///p/new.png"), true, true};
        };
        QCOMPARE(SettingRows::command(paper(QStringLiteral("file:///p/a b, caf\u00e9.png")), true, QStringLiteral("split-rock")),
                 QStringLiteral("plasma-apply-wallpaperimage '/p/a b, caf\u00e9.png'"));
        QCOMPARE(SettingRows::command(paper(QStringLiteral("file:///p/a%20b.png")), true, QStringLiteral("split-rock")),
                 QStringLiteral("plasma-apply-wallpaperimage '/p/a b.png'"));
        QCOMPARE(SettingRows::command(paper(QStringLiteral("/usr/share/wallpapers/Next/")), true, QStringLiteral("split-rock")),
                 QStringLiteral("plasma-apply-wallpaperimage '/usr/share/wallpapers/Next/'"));
        for (const QString &image : {QStringLiteral("file:///p/beach %232.png"), QStringLiteral("file:///p/50%25.png"),
                                     QStringLiteral("file:///p/mum's.png"), QStringLiteral("file:///usr/share/wallpapers/Next#dark")})
            QVERIFY2(SettingRows::command(paper(image), true, QStringLiteral("split-rock")).isEmpty(), qPrintable(image));

        SettingsChange lock{at, QStringLiteral("kscreenlockerrc"), QStringLiteral("Daemon"), QStringLiteral("Timeout"),
                            QStringLiteral("0"), QStringLiteral("7"), true, true};
        QCOMPARE(SettingRows::words(lock).title, QStringLiteral("Screen locks after 7 minutes"));
        QCOMPARE(SettingRows::words(lock).wasNow, QStringLiteral("Was: never"));
        std::swap(lock.before, lock.after);
        QCOMPARE(SettingRows::words(lock).title, QStringLiteral("Screen no longer locks by itself"));
        QCOMPARE(SettingRows::words(lock).wasNow, QStringLiteral("Was after 7 minutes"));

        // A value such as -1 is written as a value, never read as an option;
        // a key that wasn't there before goes again.
        SettingsChange never{at, QStringLiteral("powerdevilrc"), QStringLiteral("AC][Display"),
                             QStringLiteral("TurnOffDisplayIdleTimeoutSec"), QStringLiteral("-1"), QStringLiteral("900"), true, true};
        QVERIFY2(SettingRows::command(never, true, program)
                     .startsWith(QStringLiteral("kwriteconfig6 --file 'powerdevilrc' --group 'AC' --group 'Display' "
                                                "--key 'TurnOffDisplayIdleTimeoutSec' --notify -- '-1' && ")),
                 qPrintable(SettingRows::command(never, true, program)));
        never.wasSet = false;
        QCOMPARE(SettingRows::command(never, true, program),
                 QStringLiteral("kwriteconfig6 --file 'powerdevilrc' --group 'AC' --group 'Display' "
                                "--key 'TurnOffDisplayIdleTimeoutSec' --notify --delete"));

        // Plasma reads its notification settings again on KConfig's notice
        // alone, so that is sent as a step of its own, naming each key.
        SettingsChange popups{at, QStringLiteral("plasmanotifyrc"), QStringLiteral("Applications][it's"), QStringLiteral("Show"),
                              QStringLiteral("true"), QStringLiteral("false"), true, true};
        const QList<SettingRow> told = SettingRows::rows({popups}, program);
        QCOMPARE(told.size(), 1);
        for (const QString &line : {told.constFirst().putBack.command, told.constFirst().putBack.undo})
            QVERIFY2(line.endsWith(QStringLiteral(" ; wrote=$? ; gdbus emit --session --object-path /plasmanotifyrc --signal "
                                                  "org.kde.kconfig.notify.ConfigChanged ")
                                   + SettingRows::quoted(QStringLiteral("{'Applications\\u001dit\\'s': [[byte 83, 104, 111, 119]]}"))
                                   + QStringLiteral(" >/dev/null 2>&1 || true ; ( exit $wrote )")),
                     qPrintable(line));
        // One that couldn't be written ends as failed, told or not.
        const QString line = told.constFirst().putBack.command;
        const QString unwritten = QStringLiteral("false") + line.mid(line.indexOf(QLatin1String(" ; wrote=")));
        QCOMPARE(QProcess::execute(QStringLiteral("sh"), {QStringLiteral("-c"), unwritten}), 1);
        popups.file = QStringLiteral("mimeapps.list");
        QVERIFY(SettingRows::told({popups}).isEmpty());

        // A second screen KWin knew on the same connector is put back on the
        // screen in that connector now.
        SettingsChange monitor{at, QStringLiteral("kwinoutputconfig.json"), QStringLiteral("DP-1 (DEL A123)"), QStringLiteral("scale"),
                               QStringLiteral("1.5"), QStringLiteral("1"), true, true};
        QCOMPARE(SettingRows::command(monitor, true, program), QStringLiteral("kscreen-doctor 'output.DP-1.scale.1.5'"));
        QCOMPARE(SettingRows::words(monitor).title, QStringLiteral("Screen on DP-1: scale 150% to 100%"));

        // Put back by hand since: the row says so, and offers nothing.
        const auto before = [](const SettingsChange &change, bool *set) {
            *set = change.wasSet;
            return change.before;
        };
        for (const SettingRow &row : SettingRows::rows(history.changes(), program, before))
            QVERIFY2(row.alreadyBack, qPrintable(row.title));

        // Changed and changed back within two minutes: no row.
        SettingsChange on = history.changes().constFirst();
        SettingsChange off = on;
        std::swap(off.before, off.after);
        off.when = on.when.addSecs(30);
        QVERIFY(SettingRows::rows({on, off}, program).isEmpty());

        // On the card, after a look: the row, its way back, and what it
        // copies for help.
        const QString look2 = QStringLiteral("@@ snapper\n@@ end\n");
        RecentChanges::Look card = RecentChanges::readLook(look2, {}, at.addSecs(600), SettingRows::rows(history.changes(), program),
                                                           history.keptSince());
        QMap<QString, RecentChanges::Item> items;
        for (const RecentChanges::Item &item : card.items)
            items.insert(item.title, item);
        const RecentChanges::Item scaleItem = items.value(QStringLiteral("Built-in screen: scale 175% to 150%"));
        QCOMPARE(scaleItem.action, QStringLiteral("putback"));
        QCOMPARE(scaleItem.actionLabel, QStringLiteral("Put back"));
        QCOMPARE(scaleItem.confirmTitle, QStringLiteral("Put it back as it was?"));
        QVERIFY(scaleItem.confirmSub.contains(QLatin1String("No password needed")));
        QVERIFY(scaleItem.help.contains(QLatin1String("kwinoutputconfig.json [eDP-1] scale: 1.75 to 1.5")));
        QCOMPARE(items.value(QStringLiteral("Colors changed from Breeze Dark to Breeze Light")).action, QStringLiteral("putback"));
        const QVariantMap scale = scaleItem.settings.value(0).toMap();
        QCOMPARE(scale.value(QStringLiteral("was")).toString(), QStringLiteral("175%"));
        QCOMPARE(scale.value(QStringLiteral("now")).toString(), QStringLiteral("150%"));
        QCOMPARE(scale.value(QStringLiteral("show")).toString(), QStringLiteral("scale"));
        QCOMPARE(scale.value(QStringLiteral("wasValue")).toString(), QStringLiteral("1.75"));
        QVERIFY(scale.value(QStringLiteral("putBack")).toBool());
        QVERIFY(!scale.value(QStringLiteral("back")).toBool());
        QCOMPARE(scale.value(QStringLiteral("name")).toString(), QStringLiteral("Built-in screen scale"));
    }

    // Put back from the place that shows Core's history: one setting or
    // several, and Undo brings back what each was a moment before.
    void settingsGoBackTogetherAndKeepWhatTheyWere()
    {
        const QString program = QStringLiteral("/usr/bin/split-rock");
        const QDateTime at(QDate(2026, 10, 21), QTime(9, 14));
        const auto setting = [&at](const char *file, const char *group, const char *key, const char *before, const char *after, int later) {
            return SettingsChange{at.addSecs(later), QLatin1String(file), QLatin1String(group), QLatin1String(key),
                                  QLatin1String(before), QLatin1String(after), true, true};
        };
        const SettingsChange first = setting("kscreenlockerrc", "Daemon", "Timeout", "5", "10", 0);
        const SettingsChange second = setting("kscreenlockerrc", "Daemon", "Timeout", "10", "15", 4000);
        const SettingsChange blur = setting("kwinrc", "Plugins", "blurEnabled", "true", "false", 60);
        const SettingsChange accent = setting("kdeglobals", "General", "AccentColor", "61,174,233", "224,85,154", 90);
        QMap<QString, QString> now{{QStringLiteral("Timeout"), QStringLiteral("30")}, {QStringLiteral("blurEnabled"), QStringLiteral("false")},
                                   {QStringLiteral("AccentColor"), QStringLiteral("224,85,154")}};
        const auto current = [&now](const SettingsChange &change, bool *set) {
            *set = now.contains(change.key);
            return now.value(change.key);
        };
        QString why;
        // The same setting twice goes back to the oldest value, and Undo is
        // to the value it has now, which neither change knew.
        const auto lock = SettingRows::putBack({second, first}, program, current, &why);
        QVERIFY2(lock, qPrintable(why));
        QVERIFY(lock->command.contains(QLatin1String("-- '5'")));
        QVERIFY(!lock->command.contains(QLatin1String("-- '10'")));
        QVERIFY(lock->undo.contains(QLatin1String("-- '30'")));
        QVERIFY(lock->title.startsWith(QLatin1String("Put back: ")));

        const auto three = SettingRows::putBack({first, blur, accent}, program, current, &why);
        QVERIFY2(three, qPrintable(why));
        QCOMPARE(three->title, QStringLiteral("Put back 3 settings"));
        QVERIFY(three->command.contains(QLatin1String("plasma-apply-colorscheme --accent-color '#3daee9'")));
        QVERIFY(three->undo.contains(QLatin1String("'#e0559a'")));
        QCOMPARE(three->files.size(), 3);
        QVERIFY2(three->elevation().isEmpty(), qPrintable(three->elevation()));

        // Whatever fails, the rest is tried, and the whole says it failed.
        // Here one of KDE's tools always fails.
        QTemporaryDir home;
        for (const auto &[tool, body] : std::initializer_list<std::pair<const char *, const char *>>{
                 {"kwriteconfig6", "echo wrote >>trace; false"}, {"plasma-apply-colorscheme", "echo colored >>trace"}, {"qdbus6", "true"}}) {
            QFile file(home.filePath(QLatin1String(tool)));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(QByteArray("#!/bin/sh\n") + body + "\n");
            file.close();
            QVERIFY(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        }
        QProcess shell;
        shell.setWorkingDirectory(home.path());
        shell.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), QStringLiteral("PATH=%1:$PATH; ").arg(home.path()) + three->command});
        QVERIFY(shell.waitForFinished());
        QCOMPARE(shell.exitCode(), 1);
        QFile traced(home.filePath(QStringLiteral("trace")));
        QVERIFY(traced.open(QIODevice::ReadOnly));
        QCOMPARE(traced.readAll(), QByteArray("wrote\nwrote\nwrote\n"));

        // As it was already, not able to go back, or a wallpaper that is
        // gone: nothing, and why.
        now[QStringLiteral("Timeout")] = QStringLiteral("5");
        QVERIFY(!SettingRows::putBack({first}, program, current, &why));
        QCOMPARE(why, QStringLiteral("It is as it was already."));
        QVERIFY(!SettingRows::putBack({blur, setting("kcminputrc", "Libinput", "PointerAcceleration", "0.2", "0.4", 0)}, program, {}, &why));
        QVERIFY2(why.endsWith(QLatin1String("can't be put back from here.")), qPrintable(why));
        const SettingsChange wallpaper = setting("plasma-org.kde.plasma.desktop-appletsrc", "Containments][1][Wallpaper][org.kde.image][General",
                                                 "Image", "file:///nowhere/lake.jpg", "file:///nowhere/hills.jpg", 0);
        QVERIFY(!SettingRows::putBack({wallpaper}, program, {}, &why));
        QCOMPARE(why, QStringLiteral("The wallpaper from before, lake.jpg, isn't on this computer any more."));

        // By name alone, and each side in words.
        QCOMPARE(SettingRows::name(accent), QStringLiteral("Accent color"));
        QCOMPARE(SettingRows::name(wallpaper), QStringLiteral("Wallpaper"));
        QCOMPARE(SettingRows::name(first), QStringLiteral("Screen locks"));
        QCOMPARE(SettingRows::name(blur), QStringLiteral("Blur effect"));
        QCOMPARE(SettingRows::sides(accent).was, QStringLiteral("Blue"));
        QCOMPARE(SettingRows::sides(accent).now, QStringLiteral("Pink"));
        QCOMPARE(SettingRows::sides(blur).was, QStringLiteral("On"));
        QCOMPARE(SettingRows::sides(first).now, QStringLiteral("10 minutes"));
        // A picture that is gone is said by its name and not drawn.
        QCOMPARE(SettingRows::sides(wallpaper).wasValue, QString());
        // A scheme writes every colour out; only its name is a change.
        QVERIFY(!SettingRows::words(setting("kdeglobals", "Colors:Button", "BackgroundNormal", "1,2,3", "4,5,6", 0)).meaningful);
    }

    // Icon packs and pointers go back as other settings do, under the names
    // Shuffle's Settings gives them, and so do the screen's corners.
    void iconsPointersAndCornersGoBackByName()
    {
        QTemporaryDir place;
        const auto keep = [](const char *name) {
            const bool had = qEnvironmentVariableIsSet(name);
            const QByteArray was = qgetenv(name);
            return qScopeGuard([=] { had ? qputenv(name, was) : qunsetenv(name); });
        };
        const auto home = keep("HOME");
        const auto data = keep("XDG_DATA_HOME");
        const auto dirs = keep("XDG_DATA_DIRS");
        const auto path = keep("PATH");
        const auto file = [&place](const QString &name, const QByteArray &text) {
            QDir().mkpath(QFileInfo(place.filePath(name)).path());
            QFile out(place.filePath(name));
            QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
            out.write(text);
            out.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        };
        for (const auto &[id, name] : std::initializer_list<std::pair<const char *, const char *>>{
                 {"system/icons/Colloid", "Colloid"}, {"system/icons/Colloid-Dark", "Colloid-Dark"}, {"system/icons/oxygen", "Oxygen"},
                 {"own/icons/Papirus", "Papirus"}, {"own/icons/Papirus-Dark", "Papirus-Dark"},
                 {"home/.icons/Shuffle", "Shuffle"}, {"home/.icons/Shuffle-Ink", "Shuffle Ink"}}) {
            file(QLatin1String(id) + QStringLiteral("/index.theme"),
                 QByteArray("[Desktop Entry]\nName=Not this\n[Icon Theme]\nName=") + name + "\n[other]\nName=Nor this\n");
        }
        for (const char *id : {"home/.icons/Shuffle", "home/.icons/Shuffle-Ink"})
            QDir().mkpath(place.filePath(QLatin1String(id) + QStringLiteral("/cursors")));
        file(QStringLiteral("bin/shuffle-settings"), "#!/bin/sh\n");
        qputenv("HOME", place.filePath(QStringLiteral("home")).toLocal8Bit());
        qputenv("XDG_DATA_HOME", place.filePath(QStringLiteral("own")).toLocal8Bit());
        qputenv("XDG_DATA_DIRS", place.filePath(QStringLiteral("system")).toLocal8Bit());
        qputenv("PATH", place.filePath(QStringLiteral("bin")).toLocal8Bit() + ':' + qgetenv("PATH"));

        const QString program = QStringLiteral("/usr/bin/split-rock");
        const QDateTime at(QDate(2026, 12, 26), QTime(17, 5));
        const auto setting = [&at](const char *file, const char *group, const char *key, const QString &before, const QString &after) {
            return SettingsChange{at, QLatin1String(file), QLatin1String(group), QLatin1String(key), before, after, !before.isNull(), !after.isNull()};
        };
        const auto icons = [&setting](const char *before, const char *after) {
            return setting("kdeglobals", "Icons", "Theme", QString::fromUtf8(before), QString::fromUtf8(after));
        };
        const SettingsChange pack = icons("Colloid-Dark", "oxygen");
        QCOMPARE(SettingRows::words(pack).title, QStringLiteral("Icons changed from Colloid to Oxygen"));
        QCOMPARE(SettingRows::name(pack), QStringLiteral("Icons"));
        QCOMPARE(SettingRows::sides(pack).was, QStringLiteral("Colloid"));
        QCOMPARE(SettingRows::words(icons("oxygen", "Papirus-Dark")).title, QStringLiteral("Icons changed from Oxygen to Papirus"));
        QCOMPARE(SettingRows::words(icons("Colloid-Dark", "Colloid")).title,
                 QStringLiteral("Icons changed from Colloid, dark to Colloid, light"));
        // One no longer here goes by its folder.
        QCOMPARE(SettingRows::sides(icons("Gone-Pack", "oxygen")).was, QStringLiteral("Gone Pack"));

        const SettingsChange pointer = setting("kcminputrc", "Mouse", "cursorTheme", QStringLiteral("Shuffle"), QStringLiteral("Shuffle-Ink"));
        const SettingsChange size = setting("kcminputrc", "Mouse", "cursorSize", QStringLiteral("32"), QStringLiteral("48"));
        QCOMPARE(SettingRows::words(pointer).title, QStringLiteral("Pointer changed from Shuffle to Shuffle Ink"));
        QCOMPARE(SettingRows::name(pointer), QStringLiteral("Pointer"));
        QCOMPARE(SettingRows::name(size), QStringLiteral("Pointer size"));

        // On What changed and in Core's list alike: put back, not a page.
        QCOMPARE(SettingRows::rows({pack}, program).constFirst().way, QStringLiteral("putback"));
        QCOMPARE(SettingRows::rows({pointer, size}, program).constFirst().way, QStringLiteral("putback"));

        // What it runs, with KDE's own tools: the value written and read
        // back, then the desktop told.
        file(QStringLiteral("bin/kwriteconfig6"),
             "#!/bin/sh\necho \"write $*\" >>\"$HOME/trace\"\nfor last; do :; done; echo \"$last\" >\"$HOME/value\"\n");
        file(QStringLiteral("bin/kreadconfig6"), "#!/bin/sh\ncat \"$HOME/value\"\n");
        file(QStringLiteral("bin/dbus-send"), "#!/bin/sh\necho \"send $*\" >>\"$HOME/trace\"\n");
        file(QStringLiteral("bin/gdbus"), "#!/bin/sh\necho \"notice $*\" >>\"$HOME/trace\"\n");
        const auto ran = [&place](const QString &command) {
            QFile::remove(place.filePath(QStringLiteral("home/trace")));
            const int code = QProcess::execute(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), command});
            QFile traced(place.filePath(QStringLiteral("home/trace")));
            return code == 0 && traced.open(QIODevice::ReadOnly) ? QString::fromUtf8(traced.readAll()) : QStringLiteral("failed");
        };
        QString why;
        const auto backIcons = SettingRows::putBack({pack}, program, {}, &why);
        QVERIFY2(backIcons, qPrintable(why));
        QVERIFY2(backIcons->elevation().isEmpty(), qPrintable(backIcons->elevation()));
        QString said = ran(backIcons->command);
        QVERIFY2(said.startsWith(QLatin1String("write --file kdeglobals --group Icons --key Theme --notify -- Colloid-Dark\n")), qPrintable(said));
        QCOMPARE(said.count(QLatin1String("org.kde.KIconLoader.iconChanged")), 6);
        QVERIFY2(said.contains(QLatin1String("/kdeglobals")), qPrintable(said));
        QVERIFY(ran(backIcons->undo).contains(QLatin1String("-- oxygen\n")));

        const auto backPointer = SettingRows::putBack({pointer, size}, program, {}, &why);
        QVERIFY2(backPointer, qPrintable(why));
        said = ran(backPointer->command);
        QVERIFY2(said.contains(QLatin1String("--key cursorTheme --notify -- Shuffle\n")), qPrintable(said));
        QVERIFY2(said.contains(QLatin1String("--key cursorSize --notify -- 32\n")), qPrintable(said));
        QCOMPARE(said.count(QLatin1String("notifyChange int32:5")), 1);
        QVERIFY2(said.trimmed().endsWith(QLatin1String("notifyChange int32:5 int32:0")), qPrintable(said));
        // One that wasn't written is said to have failed.
        file(QStringLiteral("bin/kreadconfig6"), "#!/bin/sh\necho other\n");
        QCOMPARE(ran(backIcons->command), QStringLiteral("failed"));

        // A name that could lead elsewhere is never written, and one that is
        // gone from the computer is said so.
        for (const char *name : {"-x", "../up", ".hidden", ""})
            QVERIFY2(SettingRows::command(icons(name, "oxygen"), true, program).isEmpty(), name);
        QVERIFY(!SettingRows::putBack({icons("Gone-Pack", "oxygen")}, program, {}, &why));
        QCOMPARE(why, QStringLiteral("The icons from before, Gone Pack, aren't on this computer any more."));
        QVERIFY(!SettingRows::putBack({setting("kcminputrc", "Mouse", "cursorTheme", QStringLiteral("Bibata"), QStringLiteral("Shuffle"))},
                                      program, {}, &why));
        QCOMPARE(why, QStringLiteral("The pointer from before, Bibata, isn't on this computer any more."));

        // The corners, as Settings names them; what an effect lost to one
        // goes back with it and never leads the row.
        const SettingsChange right = setting("kwinrc", "ElectricBorders", "TopRight", QStringLiteral("None"), QStringLiteral("ShowDesktop"));
        QCOMPARE(SettingRows::words(right).title, QStringLiteral("Top right corner changed from Nothing to Show desktop"));
        QCOMPARE(SettingRows::name(right), QStringLiteral("Top right corner"));
        QCOMPARE(SettingRows::sides(right).now, QStringLiteral("Show desktop"));
        const SettingsChange left = setting("kwinrc", "ElectricBorders", "TopLeft", QString(), QStringLiteral("LockScreen"));
        QCOMPARE(SettingRows::words(left).title, QStringLiteral("Top left corner changed from Table to Lock the screen"));
        QCOMPARE(SettingRows::sides(left).was, QStringLiteral("Table"));
        const SettingsChange overview = setting("kwinrc", "Effect-overview", "BorderActivate", QString(), QStringLiteral("9"));
        QCOMPARE(SettingRows::words(overview).title, QStringLiteral("Corner for Overview changed from Top left corner to None"));
        QCOMPARE(SettingRows::name(overview), QStringLiteral("Corner for Overview"));
        const SettingRow corner = SettingRows::rows({overview, left}, program).constFirst();
        QCOMPARE(corner.title, QStringLiteral("Top left corner changed from Table to Lock the screen and 1 more"));
        QCOMPARE(corner.way, QStringLiteral("putback"));
        QCOMPARE(corner.page, QStringLiteral("kcm_kwinscreenedges"));
        QVERIFY(corner.putBack.command.contains(QLatin1String("--key 'BorderActivate'")));

        // Without Shuffle no corner has a Table.
        QFile::remove(place.filePath(QStringLiteral("bin/shuffle-settings")));
        if (QStandardPaths::findExecutable(QStringLiteral("shuffle-settings")).isEmpty()) {
            QCOMPARE(SettingRows::sides(left).was, QStringLiteral("Nothing"));
        }
    }

    // The list of changes has a limit, and past it only the oldest go: one
    // just under it, one just over and one far over all keep their newest. One
    // that can't be read is left as it is.
    void settingsListKeepsTheNewest()
    {
        constexpr qint64 limit = 2 * 1024 * 1024;
        const QDateTime now(QDate(2026, 12, 27), QTime(10, 0));
        QByteArray line = QJsonDocument(SettingsChange{now.addDays(-1), QStringLiteral("kwinrc"), QStringLiteral("Plugins"),
                                                       QStringLiteral("number00000"), QStringLiteral("true"), QStringLiteral("false")}
                                            .toJson())
                              .toJson(QJsonDocument::Compact)
            + '\n';
        const int full = int(limit / line.size());
        for (const int many : {full, full + 1, full * 5}) {
            QTemporaryDir folder;
            QTemporaryDir config;
            const QString list = folder.filePath(QStringLiteral("changes.jsonl"));
            const auto write = [](const QString &path, const QByteArray &text) {
                QFile file(path);
                QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
                file.write(text);
            };
            const auto choose = [&](const QByteArray &scheme) {
                write(config.filePath(QStringLiteral("kdeglobals")), "[General]\nColorScheme=" + scheme + '\n');
            };
            choose("One");
            SettingsHistory history(folder.path(), config.path());
            QVERIFY(history.look(now).isEmpty());
            QByteArray text;
            for (int i = 0; i < many; ++i) {
                QByteArray each = line;
                text += each.replace("number00000", "number" + QByteArray::number(i).rightJustified(5, '0'));
            }
            write(list, text);
            QCOMPARE(history.count(), std::min(many, full));

            choose("Two");
            QCOMPARE(history.look(now.addSecs(60)).size(), 1);
            const QList<SettingsChange> kept = history.changes();
            QVERIFY2(kept.size() >= full - 1, qPrintable(QString::number(kept.size())));
            QCOMPARE(kept.constLast().after, QStringLiteral("Two"));
            QCOMPARE(kept.at(kept.size() - 2).key, QStringLiteral("number%1").arg(many - 1, 5, 10, QLatin1Char('0')));
            QCOMPARE(history.count(), int(kept.size()));
            QVERIFY(QFileInfo(list).size() <= limit);

            // Older than 30 days goes, whatever room there is.
            choose("Three");
            history.look(now.addDays(30));
            QCOMPARE(history.changes().size(), 2);

            // One that can't be read is never written over, and what changed
            // meanwhile is found once it can be. A folder in its place can't
            // be read by anyone, the administrator either.
            QVERIFY(QFile::rename(list, list + QStringLiteral(".aside")));
            QVERIFY(QDir().mkpath(list));
            choose("Four");
            QVERIFY(history.look(now.addDays(30).addSecs(20)).isEmpty());
            QVERIFY(QFileInfo(list).isDir());
            QVERIFY(QDir().rmdir(list));
            QVERIFY(QFile::rename(list + QStringLiteral(".aside"), list));
            QCOMPARE(history.look(now.addDays(30).addSecs(30)).size(), 1);
            QCOMPARE(history.changes().size(), 3);
            QCOMPARE(history.changes().constLast().after, QStringLiteral("Four"));
        }
    }

    // A pointer put back and chosen again a moment later is a change of its
    // own, the newest, and what the put back wrote is no other row.
    void aSettingChosenAgainAfterAPutBackIsListed()
    {
        QTemporaryDir config;
        QTemporaryDir folder;
        const auto wear = [&config](const char *pointer) {
            QFile file(config.filePath(QStringLiteral("kcminputrc")));
            QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
            file.write(QByteArray("[Mouse]\ncursorTheme=") + pointer + "\n");
        };
        const QDateTime start(QDate::currentDate(), QTime(0, 0));
        const auto look = [&](int seconds) { SettingsHistory(folder.path(), config.path()).look(start.addSecs(seconds)); };
        wear("Shuffle");
        look(0);
        wear("Shuffle-Ink");
        look(10);
        QList<ChangeRunner::Record> records;
        RecentChanges recent;
        recent.setSettingsHistory(folder.path(), config.path());
        recent.setOnlyReads(true);
        recent.setLookScript(QStringLiteral("printf '@@ end\\n'"));
        recent.setRecords([&records] { return records; });
        const auto listed = [&recent] {
            recent.check();
            if (!QTest::qWaitFor([&recent] { return !recent.busy(); }))
                return QStringList{QStringLiteral("busy")};
            QStringList titles;
            for (const QVariant &item : recent.itemList())
                titles.append(item.toMap().value(QStringLiteral("title")).toString() + QLatin1Char('|')
                              + item.toMap().value(QStringLiteral("action")).toString());
            return titles;
        };
        const QString chosen = QStringLiteral("Pointer changed from %1 to %2|putback")
                                   .arg(SettingRows::sides(SettingsChange{start, QStringLiteral("kcminputrc"), QStringLiteral("Mouse"),
                                                                          QStringLiteral("cursorTheme"), QStringLiteral("Shuffle"),
                                                                          QStringLiteral("Shuffle-Ink"), true, true}).was,
                                        QStringLiteral("Shuffle Ink"));
        QCOMPARE(listed(), QStringList{chosen});

        // Put back five minutes later, as Core's corner does.
        ChangeRunner::Record back;
        back.id = QStringLiteral("p1");
        back.made = start.addSecs(300);
        back.status = QStringLiteral("done");
        back.proposal.title = QStringLiteral("Put back: Pointer");
        const SettingsChange first = SettingsHistory(folder.path(), config.path()).changes().constFirst();
        back.proposal.command = SettingRows::command(first, true, QStringLiteral("split-rock"));
        back.proposal.undo = SettingRows::command(first, false, QStringLiteral("split-rock"));
        records = {back};
        wear("Shuffle");
        look(301);
        const QString putBack = QStringLiteral("Put back: Pointer|undo");
        QCOMPARE(listed(), (QStringList{putBack, chosen.chopped(7)}));
        // Chosen again twenty seconds after that.
        wear("Shuffle-Ink");
        look(320);
        // The put back has no Undo any more, which would take that away.
        QVERIFY(!recent.undoLosesNewer(QStringLiteral("p0")));
        QCOMPARE(listed(), (QStringList{chosen, putBack.chopped(4), chosen}));
        QVERIFY(recent.undoLosesNewer(QStringLiteral("p1")));
        QCOMPARE(recent.notice(), RecentChanges::undoLosesNewerWords());
        QCOMPARE(recent.latestMap(), QVariantMap());
        QCOMPARE(recent.itemList().value(1).toMap().value(QStringLiteral("way")).toString(),
                 QStringLiteral("You chose something else since, so Undo is gone. The newer change has its own way back."));

        // An undone one says so, and leaves nothing blank.
        records.first().status = QStringLiteral("undone");
        records.first().undone = start.addSecs(900);
        listed();
        QCOMPARE(recent.itemList().value(1).toMap().value(QStringLiteral("way")).toString(),
                 QStringLiteral("You undid it, so there is nothing left to put back."));
    }

    // The same within two minutes of the first choice, as on the Tablet: the
    // put back stands between two choices and joins neither.
    void choicesAroundAPutBackStayApart()
    {
        const QDateTime start(QDate::currentDate(), QTime(0, 0));
        const auto pointer = [&start](int seconds) {
            return SettingsChange{start.addSecs(seconds), QStringLiteral("kcminputrc"), QStringLiteral("Mouse"), QStringLiteral("cursorTheme"),
                                  QStringLiteral("Shuffle-Ink"), QStringLiteral("capitaine"), true, true};
        };
        const QList<SettingRow> rows = SettingRows::rows({pointer(0), pointer(68)}, QString(), {}, {start.addSecs(23)});
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows.constFirst().when, start.addSecs(68));
    }

    // Another setting of the same file, changed within a minute of a put
    // back, is the person's own; the put back stays undoable, and is no longer
    // their last change once a minute has gone by.
    void aPutBackHidesNoOtherSetting()
    {
        QTemporaryDir config;
        QTemporaryDir folder;
        const auto write = [&config](const char *icons, const char *font) {
            QFile file(config.filePath(QStringLiteral("kdeglobals")));
            QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
            file.write(QByteArray("[General]\nfont=") + font + "\n[Icons]\nTheme=" + icons + "\n");
        };
        const QDateTime start(QDate::currentDate(), QTime(0, 0));
        const auto look = [&](int seconds) { SettingsHistory(folder.path(), config.path()).look(start.addSecs(seconds)); };
        write("One", "Noto Sans,10");
        look(0);
        write("Two", "Noto Sans,10");
        look(10);
        ChangeRunner::Record back;
        back.id = QStringLiteral("p1");
        back.made = start.addSecs(300);
        back.status = QStringLiteral("done");
        back.proposal.title = QStringLiteral("Put back: Icons");
        const SettingsChange first = SettingsHistory(folder.path(), config.path()).changes().constFirst();
        back.proposal.command = SettingRows::command(first, true, QStringLiteral("split-rock"));
        back.proposal.undo = SettingRows::command(first, false, QStringLiteral("split-rock"));
        write("One", "Noto Sans,10");
        look(301);
        write("One", "Inter,10");
        look(330);
        RecentChanges recent;
        recent.setSettingsHistory(folder.path(), config.path());
        recent.setOnlyReads(true);
        recent.setLookScript(QStringLiteral("printf '@@ end\\n'"));
        recent.setRecords([&back] { return QList<ChangeRunner::Record>{back}; });
        const auto titles = [&recent] {
            recent.check();
            QStringList list;
            if (QTest::qWaitFor([&recent] { return !recent.busy(); })) {
                for (const QVariant &item : recent.itemList())
                    list.append(item.toMap().value(QStringLiteral("title")).toString());
            }
            return list;
        };
        QCOMPARE(titles(), (QStringList{QStringLiteral("Font changed"), QStringLiteral("Put back: Icons"),
                                        QStringLiteral("Icons changed from One to Two")}));
        QVERIFY(!recent.undoLosesNewer(QStringLiteral("p1")));
        QCOMPARE(recent.latestMap().value(QStringLiteral("change")).toString(), QStringLiteral("p1"));
        write("One", "Hack,10");
        look(900);
        QCOMPARE(titles().size(), 4);
        QCOMPARE(recent.latestMap(), QVariantMap());
    }

    // Shuffle's colors go back with its whole look, by its own tool, where the
    // look is set up; the panels' style between dark and light is no setting
    // of its own.
    void shufflesColorsGoBackWithTheLook()
    {
        QTemporaryDir home;
        QTemporaryDir folder;
        const QByteArray path = qgetenv("PATH");
        const QByteArray state = qgetenv("XDG_STATE_HOME");
        const auto restore = qScopeGuard([&] {
            qputenv("PATH", path);
            if (state.isNull())
                qunsetenv("XDG_STATE_HOME");
            else
                qputenv("XDG_STATE_HOME", state);
        });
        qputenv("PATH", (home.path() + QLatin1Char(':')).toUtf8() + path);
        qputenv("XDG_STATE_HOME", home.path().toUtf8());
        const QDateTime start(QDate::currentDate(), QTime(0, 0));
        const SettingsChange colors{start.addSecs(10), QStringLiteral("kdeglobals"), QStringLiteral("General"), QStringLiteral("ColorScheme"),
                                    QStringLiteral("ShuffleDark"), QStringLiteral("ShuffleLight"), true, true};
        const auto to = [&colors](bool before) { return SettingRows::command(colors, before, QStringLiteral("split-rock")); };
        QCOMPARE(to(true), QStringLiteral("plasma-apply-colorscheme 'ShuffleDark'"));
        QFile tool(home.filePath(QStringLiteral("shuffle-setup")));
        QVERIFY(tool.open(QIODevice::WriteOnly));
        tool.write("#!/bin/sh\n");
        tool.close();
        QVERIFY(tool.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        // There, and not set up.
        QCOMPARE(to(true), QStringLiteral("plasma-apply-colorscheme 'ShuffleDark'"));
        QVERIFY(QDir(home.path()).mkpath(QStringLiteral("shuffle/appearance")));
        QFile kept(home.filePath(QStringLiteral("shuffle/appearance/backup.json")));
        QVERIFY(kept.open(QIODevice::WriteOnly));
        kept.close();
        QCOMPARE(to(true), QStringLiteral("shuffle-setup look dark"));
        QCOMPARE(to(false), QStringLiteral("shuffle-setup look light"));
        SettingsChange others = colors;
        others.before = QStringLiteral("BreezeDark");
        QCOMPARE(SettingRows::command(others, true, QString()), QStringLiteral("plasma-apply-colorscheme 'BreezeDark'"));

        const auto style = [&start](const char *before, const char *after) {
            return SettingRows::words(SettingsChange{start, QStringLiteral("plasmarc"), QStringLiteral("Theme"), QStringLiteral("name"),
                                                     QString::fromLatin1(before), QString::fromLatin1(after), true, true}).meaningful;
        };
        QVERIFY(!style("shuffle-color", "shuffle-light-color"));
        QVERIFY(!style("shuffle-light", "shuffle"));
        QVERIFY(style("shuffle", "shuffle-color"));
        QVERIFY(style("shuffle", "default"));

        // What the look wrote beside the colors is no row of its own, and an
        // icon pack chosen right after is one.
        const auto write = [&folder](const char *scheme, const char *icons) {
            QFile file(folder.filePath(QStringLiteral("kdeglobals")));
            QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
            file.write(QByteArray("[General]\nColorScheme=") + scheme + "\n[Icons]\nTheme=" + icons + "\n");
        };
        QTemporaryDir copies;
        const auto look = [&](int seconds) { SettingsHistory(copies.path(), folder.path()).look(start.addSecs(seconds)); };
        write("ShuffleLight", "Tela-light");
        look(0);
        write("ShuffleDark", "Tela-dark");
        look(301);
        ChangeRunner::Record back;
        back.id = QStringLiteral("p1");
        back.made = start.addSecs(300);
        back.status = QStringLiteral("done");
        back.proposal.title = QStringLiteral("Put back: Colors");
        back.proposal.command = to(true);
        back.proposal.undo = to(false);
        RecentChanges recent;
        recent.setSettingsHistory(copies.path(), folder.path());
        recent.setOnlyReads(true);
        recent.setLookScript(QStringLiteral("printf '@@ end\\n'"));
        recent.setRecords([&back] { return QList<ChangeRunner::Record>{back}; });
        recent.check();
        QTRY_VERIFY(!recent.busy());
        QCOMPARE(recent.itemList().size(), 1);
        write("ShuffleDark", "Two");
        look(320);
        recent.check();
        QTRY_VERIFY(!recent.busy());
        QCOMPARE(recent.itemList().size(), 2);
        QVERIFY(recent.itemList().constFirst().toMap().value(QStringLiteral("title")).toString().endsWith(QStringLiteral("to Two")));
        QVERIFY(!recent.undoLosesNewer(QStringLiteral("p1")));
        write("ShuffleLight", "Two");
        look(900);
        QVERIFY(recent.undoLosesNewer(QStringLiteral("p1")));
    }

    // What changed opens a setting in Shuffle's Settings where that is
    // installed, and in KDE's otherwise.
    void aSettingOpensInShufflesSettingsWhereItIs()
    {
        QTemporaryDir bin;
        const QByteArray was = qgetenv("PATH");
        const auto back = qScopeGuard([&was] { qputenv("PATH", was); });
        const QString trace = bin.filePath(QStringLiteral("trace"));
        for (const char *name : {"shuffle-settings", "systemsettings"}) {
            QFile tool(bin.filePath(QLatin1String(name)));
            QVERIFY(tool.open(QIODevice::WriteOnly));
            tool.write(QByteArray("#!/bin/sh\necho ") + name + " \"$@\" >'" + trace.toUtf8() + ".new' && mv '" + trace.toUtf8() + ".new' '"
                       + trace.toUtf8() + "'\n");
            tool.close();
            QVERIFY(tool.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        }
        qputenv("PATH", bin.path().toLocal8Bit() + ':' + was);
        const auto opened = [&trace] {
            QFile file(trace);
            return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
        };
        RecentChanges recent;
        recent.openSettings(QStringLiteral("kcm_fonts"));
        QTRY_COMPARE(opened(), QStringLiteral("shuffle-settings --module kcm_fonts"));
        QVERIFY(QFile::remove(trace));
        QVERIFY(QFile::remove(bin.filePath(QStringLiteral("shuffle-settings"))));
        recent.openSettings(QStringLiteral("kcm_fonts"));
        QTRY_COMPARE(opened(), QStringLiteral("systemsettings kcm_fonts"));
    }

    // A desktop's own set-up is no change of the person's: what they changed
    // before and after it is.
    void aSetUpIsNoChange()
    {
        QTemporaryDir folder;
        QTemporaryDir config;
        const auto write = [&config](const QByteArray &colors) {
            QFile file(config.filePath(QStringLiteral("kdeglobals")));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("[General]\nColorScheme=" + colors + '\n');
        };
        const QDateTime start(QDate(2026, 12, 26), QTime(9, 0));
        const auto after = [&start](int seconds) { return start.addSecs(seconds); };
        write("BreezeLight");
        SettingsHistory core(folder.path(), config.path());
        core.setStarted(start);
        core.look(start);

        // Changed by the person a moment before, not yet looked at.
        write("BreezeDark");
        core.beginSetUp(after(100));
        QCOMPARE(core.changes().size(), 1);
        write("Desk1");
        QVERIFY(core.look(after(105)).isEmpty());
        write("Desk2");
        core.endSetUp(after(120));
        // The desktop is still writing.
        write("Desk3");
        QVERIFY(core.look(after(150)).isEmpty());
        // Later in the same session a change is the person's again, from what
        // the set-up left.
        write("BreezeClassic");
        const QList<SettingsChange> own = core.look(after(400));
        QCOMPARE(own.size(), 1);
        QCOMPARE(own.constFirst().before, QStringLiteral("Desk3"));
        QCOMPARE(core.changes().size(), 2);

        // The next sign-in finishes the set-up, once.
        SettingsHistory next(folder.path(), config.path());
        next.setStarted(after(1000));
        write("Desk4");
        QVERIFY(next.look(after(1006)).isEmpty());
        write("Desk5");
        QVERIFY(next.look(after(1050)).isEmpty());
        write("BreezeLight");
        QCOMPARE(next.look(after(1100)).size(), 1);
        SettingsHistory third(folder.path(), config.path());
        third.setStarted(after(2000));
        write("BreezeDark");
        QCOMPARE(third.look(after(2006)).size(), 1);

        // One that switches Core off before it is done, and is only looked at
        // again days later.
        third.beginSetUp(after(3000));
        write("Desk6");
        SettingsHistory later(folder.path(), config.path());
        later.setStarted(after(300000));
        QVERIFY(later.look(after(300015)).isEmpty());
        write("BreezeLight");
        QCOMPARE(later.look(after(300100)).size(), 1);

        // The same with the clock set back meanwhile.
        later.beginSetUp(after(390000));
        write("Desk7");
        SettingsHistory back(folder.path(), config.path());
        back.setStarted(after(389000));
        QVERIFY(back.look(after(389015)).isEmpty());
        write("BreezeLight2");
        QCOMPARE(back.look(after(389100)).size(), 1);
        write("BreezeLight");
        back.look(after(389200));

        // One that never says it is over doesn't quiet the history for good.
        later.look(after(399000));
        later.beginSetUp(after(400000));
        write("BreezeDark");
        QCOMPARE(later.look(after(400000 + 16 * 60)).size(), 1);

        // Said again and again, it is no longer quiet than once, and four
        // times in a day is the most.
        SettingsHistory often(folder.path(), config.path());
        const int day = 900000;
        QVERIFY(often.beginSetUp(after(day)));
        QVERIFY(often.beginSetUp(after(day + 14 * 60)));
        write("Often1");
        QCOMPARE(often.look(after(day + 16 * 60)).size(), 1);
        for (int hour = 1; hour < 4; ++hour)
            QVERIFY(often.beginSetUp(after(day + hour * 3600)));
        QVERIFY(!often.beginSetUp(after(day + 4 * 3600)));
        write("Often2");
        QCOMPARE(often.look(after(day + 4 * 3600 + 5)).size(), 1);
        QVERIFY(!often.beginSetUp(after(day + 23 * 3600)));
        QVERIFY(often.beginSetUp(after(day + 25 * 3600)));

        // It is over once, however often that is said.
        SettingsHistory ends(folder.path(), config.path());
        const int late = 2000000;
        QVERIFY(ends.beginSetUp(after(late)));
        ends.endSetUp(after(late + 10));
        ends.endSetUp(after(late + 60));
        write("Often3");
        ends.endSetUp(after(late + 100));
        QCOMPARE(ends.look(after(late + 100)).size(), 1);

        // The clock is set back an hour while it runs.
        QVERIFY(ends.beginSetUp(after(late + 7200)));
        write("Desk8");
        QVERIFY(ends.look(after(late + 3600)).isEmpty());
        write("Desk9");
        ends.endSetUp(after(late + 3610));
        write("Desk10");
        QVERIFY(ends.look(after(late + 3650)).isEmpty());
        write("BreezeDark");
        QCOMPARE(ends.look(after(late + 3700)).size(), 1);

        // The end of none is nothing.
        SettingsHistory none(folder.path() + QStringLiteral("/none"), config.path());
        none.endSetUp(start);
        QVERIFY(!QFile::exists(folder.path() + QStringLiteral("/none/setting-up")));
    }

    // A surface draws the wallpaper from before, so only a file that can be
    // read to its end is named.
    void onlyAPictureInAFileIsDrawn()
    {
        QTemporaryDir dir;
        const auto was = [](const QString &path) {
            return SettingRows::sides({QDateTime::currentDateTime(), QStringLiteral("plasma-org.kde.plasma.desktop-appletsrc"),
                                       QStringLiteral("Containments][1][Wallpaper][org.kde.image][General"), QStringLiteral("Image"),
                                       path, QString(), true, true}).wasValue;
        };
        const QString picture = dir.filePath(QStringLiteral("lake.png"));
        QFile file(picture);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("png");
        file.close();
        QCOMPARE(was(QStringLiteral("file://") + picture), picture);
        const QString pipe = dir.filePath(QStringLiteral("pipe.png"));
        QCOMPARE(QProcess::execute(QStringLiteral("mkfifo"), {pipe}), 0);
        QFile::link(pipe, dir.filePath(QStringLiteral("link.png")));
        for (const QString &path : {pipe, dir.filePath(QStringLiteral("link.png")), QStringLiteral("/dev/zero"),
                                    QStringLiteral("/proc/self/environ"), dir.filePath(QStringLiteral("gone.png"))})
            QCOMPARE(was(path), QString());
    }

    // The ids alone say what goes back, read from Core's copies.
    void aSettingGoesBackByItsName()
    {
        QTemporaryDir folder;
        QTemporaryDir config;
        const auto write = [&config](const QByteArray &text) {
            QFile file(config.filePath(QStringLiteral("kwinrc")));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(text);
        };
        write("[Plugins]\nblurEnabled=true\nzoomEnabled=true\n");
        SettingsHistory history(folder.path(), config.path());
        const QDateTime now = QDateTime::currentDateTime();
        history.look(now.addSecs(-600));
        write("[Plugins]\nblurEnabled=false\nzoomEnabled=false\n");
        QCOMPARE(history.look(now.addSecs(-300)).size(), 2);

        RecentChanges recent;
        recent.setSettingsHistory(folder.path(), config.path());
        recent.setOnlyReads(true);
        recent.setProgram(QStringLiteral("/usr/bin/split-rock"));
        const QString row = SettingRows::rows(history.changes(), QStringLiteral("split-rock")).constFirst().id;
        const auto both = recent.putBackAll({row});
        QVERIFY(both);
        QCOMPARE(both->title, QStringLiteral("Put back 2 settings"));
        const auto one = recent.putBackAll({row + QStringLiteral("#Plugins/zoomEnabled")});
        QVERIFY(one);
        QVERIFY(one->command.contains(QLatin1String("zoomEnabled")) && !one->command.contains(QLatin1String("blurEnabled")));
        QString why;
        QVERIFY(!recent.putBackAll({row, QStringLiteral("setting-kwinrc-1; rm -r ~")}, &why));
        QCOMPARE(why, QStringLiteral("That change isn't in the list any more."));
    }

    // Everything an update brought is there to search, known parts first.
    void anUpdateSaysEveryPart()
    {
        const QDateTime now(QDate(2026, 10, 21), QTime(12, 0));
        const QString look = QStringLiteral("@@ pacman\n"
                                            "[2026-10-21T09:00:00+0000] [ALPM] upgraded bluez (5.84-1 -> 5.85-1)\n"
                                            "[2026-10-21T09:00:00+0000] [ALPM] upgraded aalib (1.4rc5-18 -> 1.4rc5-19)\n"
                                            "[2026-10-21T09:00:00+0000] [ALPM] upgraded mesa (1:26.3.1-1 -> 1:26.3.2-1)\n@@ end\n");
        const RecentChanges::Look read = RecentChanges::readLook(look, {}, now);
        QCOMPARE(read.items.size(), 1);
        QCOMPARE(read.items.constFirst().parts,
                 (QStringList{QStringLiteral("Bluetooth (bluez)\t5.84\t5.85"), QStringLiteral("Graphics drivers (mesa)\t26.3.1\t26.3.2"),
                              QStringLiteral("aalib\t1.4rc5-18\t1.4rc5-19")}));
    }

    void whatChangedOpensByNameAndUndoesFromTheCard()
    {
        RecentChanges recent;
        recent.setLookScript(printing(QStringLiteral("recent-look.txt")));
        QList<ChangeRunner::Record> records;
        ChangeRunner::Record pointer;
        pointer.id = QStringLiteral("c1");
        pointer.made = QDateTime::currentDateTime();
        pointer.proposal.title = QStringLiteral("Use the Bibata pointer");
        pointer.proposal.undo = QStringLiteral("plasma-apply-cursortheme breeze_cursors");
        pointer.status = QStringLiteral("done");
        records.append(pointer);
        recent.setRecords([&records] { return records; });
        recent.check();
        QCOMPARE(recent.stage(), QStringLiteral("looking"));
        QTRY_COMPARE(recent.stage(), QStringLiteral("ready"));
        QCOMPARE(recent.latestMap().value(QStringLiteral("change")).toString(), QStringLiteral("c1"));
        QVERIFY(recent.question().contains(QLatin1String("Use the Bibata pointer")));
        // Once undone, it has nothing more to undo, without looking again.
        records.first().status = QStringLiteral("undone");
        records.first().undone = QDateTime::currentDateTime();
        recent.refreshOwn();
        QVERIFY(recent.latestMap().isEmpty());
    }

    void theHealthCheckSeesRestartsPackagesAndDownloads()
    {
        const QString look = fixture(QStringLiteral("health-look.txt")).replace(
            QStringLiteral("@@ end"),
            QStringLiteral("@@ kernel\n6.17.1-2-cachyos\nmissing\n@@ packages\nerror: missing 'libfoo' dependency for 'bar'\n"
                           "@@ lock\n@@ downloads\n900000000\n400000000\n@@ end"));
        QMap<QString, HealthCheck::Item> byId;
        for (const HealthCheck::Item &i : HealthCheck::readLook(look, Now))
            byId.insert(i.id, i);
        QCOMPARE(byId.value(QStringLiteral("restart")).action, QStringLiteral("restart"));
        QCOMPARE(HealthCheck::tile(byId.value(QStringLiteral("restart"))), QStringLiteral("Restart to finish the update"));
        QCOMPARE(byId.value(QStringLiteral("packages")).state, QStringLiteral("bad"));
        QVERIFY(byId.value(QStringLiteral("packages")).question.contains(QLatin1String("libfoo")));
        QCOMPARE(byId.value(QStringLiteral("downloads")).action, QStringLiteral("downloads"));
        QVERIFY(byId.value(QStringLiteral("downloads")).detail.startsWith(QLatin1String("2 files")));

        // An install cut off is said before anything about the list.
        QString stuck = look;
        stuck.replace(QStringLiteral("@@ lock\n"), QStringLiteral("@@ lock\nstuck\n"));
        for (const HealthCheck::Item &i : HealthCheck::readLook(stuck, Now)) {
            if (i.id == QLatin1String("packages"))
                QCOMPARE(HealthCheck::tile(i), QStringLiteral("An update was cut off"));
        }
        // One that left a package half changed can't be finished: the row leads
        // back to before it.
        stuck.replace(QStringLiteral("@@ downloads\n"), QStringLiteral("@@ halfway\nkcalc-26.12.0-1\n@@ downloads\n"));
        const QList<HealthCheck::Item> half = HealthCheck::readLook(stuck, Now);
        const auto cut = std::find_if(half.cbegin(), half.cend(), [](const HealthCheck::Item &i) { return i.id == QLatin1String("packages"); });
        QVERIFY(cut != half.cend());
        QCOMPARE(cut->action, QStringLiteral("restore"));
        QCOMPARE(HealthCheck::tile(*cut), QStringLiteral("An update was cut off"));
        // On inputOS a restart goes back by itself, and the row restarts.
        stuck.replace(QStringLiteral("@@ downloads\n"), QStringLiteral("@@ returns\n8\n@@ downloads\n"));
        for (const HealthCheck::Item &i : HealthCheck::readLook(stuck, Now)) {
            if (i.id == QLatin1String("packages")) {
                QCOMPARE(i.action, QStringLiteral("restart"));
                QCOMPARE(HealthCheck::tile(i), QStringLiteral("An update was cut off"));
            }
        }
        // snapper that can't start is no list of none, and nothing good.
        for (const HealthCheck::Item &i :
             HealthCheck::readLook(QStringLiteral("@@ snapper\nyes\n@@ points\nunreadable\n@@ end\n"), Now)) {
            if (i.id == QLatin1String("restore")) {
                QCOMPARE(i.state, QStringLiteral("warn"));
                QCOMPARE(HealthCheck::tile(i), QStringLiteral("Restore points can't be read"));
            }
        }
        // Nothing found, nothing said.
        for (const HealthCheck::Item &i : HealthCheck::readLook(fixture(QStringLiteral("health-look.txt")), Now))
            QVERIFY(i.id != QLatin1String("restart") && i.id != QLatin1String("packages") && i.id != QLatin1String("downloads"));
    }

    void installersAreNamedForTheirApps()
    {
        QCOMPARE(TidyUp::installerFor(QStringLiteral("zoom-6.2.0-1-x86_64.pkg.tar.zst")), QStringLiteral("zoom"));
        QCOMPARE(TidyUp::installerFor(QStringLiteral("visual-studio-code-bin-1.95.0-1-x86_64.pkg.tar.zst")),
                 QStringLiteral("visual-studio-code-bin"));
        QCOMPARE(TidyUp::installerFor(QStringLiteral("zoom_x86_64.pkg.tar.xz")), QStringLiteral("zoom"));
        QCOMPARE(TidyUp::installerFor(QStringLiteral("steam_latest.deb")), QStringLiteral("steam"));
        QCOMPARE(TidyUp::installerFor(QStringLiteral("google-chrome-stable-131.0-1.x86_64.rpm")),
                 QStringLiteral("google-chrome-stable"));
        QCOMPARE(TidyUp::installerFor(QStringLiteral("com.spotify.Client.flatpakref")), QStringLiteral("com.spotify.client"));
        QCOMPARE(TidyUp::installerFor(QStringLiteral("report.pdf")), QString());
        QCOMPARE(TidyUp::installerFor(QStringLiteral("firefox-131.0.tar.bz2")), QString());
    }

    void tidyUpTicksOnlyWhatIsPlainlySafe()
    {
        const TidyUp::Look look = TidyUp::readLook(fixture(QStringLiteral("tidy-look.txt")), Now.toSecsSinceEpoch());
        QCOMPARE(look.heldKb, qint64(7864320));
        QStringList ids;
        QMap<QString, TidyUp::File> byName;
        QMap<QString, QString> groupOf;
        for (const TidyUp::Group &group : look.groups) {
            ids.append(group.id);
            for (const TidyUp::File &file : group.files) {
                byName.insert(file.name, file);
                groupOf.insert(file.name, group.id);
            }
        }
        QCOMPARE(ids, (QStringList{QStringLiteral("installers"), QStringLiteral("copies"), QStringLiteral("old"),
                                   QStringLiteral("screenshots"), QStringLiteral("folders")}));
        // Folders whole, biggest first, never ticked.
        QCOMPARE(look.groups.at(4).files.first().name, QStringLiteral("Games temp"));
        QCOMPARE(look.groups.at(4).files.first().kb, qint64(234567890));
        QVERIFY(!look.groups.at(4).files.first().chosen);
        QVERIFY(look.groups.at(4).files.first().detail.startsWith(QStringLiteral("Folder · changed ")));
        QCOMPARE(look.groups.at(4).detail, QStringLiteral("2 folders, each with all it holds. Look before you tick"));
        // Installers of what is installed, and Windows programs: ticked.
        QCOMPARE(byName.value(QStringLiteral("zoom-6.2.0-1-x86_64.pkg.tar.zst")).detail, QStringLiteral("Zoom is installed"));
        QVERIFY(byName.value(QStringLiteral("zoom-6.2.0-1-x86_64.pkg.tar.zst")).chosen);
        QCOMPARE(byName.value(QStringLiteral("ZoomInstaller.exe")).detail, QStringLiteral("Windows only"));
        QVERIFY(byName.value(QStringLiteral("ZoomInstaller.exe")).chosen);
        QCOMPARE(byName.value(QStringLiteral("steam_latest.deb")).detail, QStringLiteral("Steam is installed"));
        // An AppImage run lately is kept; one unused for months is only old.
        QVERIFY(byName.value(QStringLiteral("Obsidian-1.7.AppImage")).kept);
        QVERIFY(!byName.value(QStringLiteral("Obsidian-1.7.AppImage")).chosen);
        QCOMPARE(groupOf.value(QStringLiteral("Old-Thing-1.0.AppImage")), QStringLiteral("old"));
        // An installer for an app that isn't installed, recent: not offered.
        QVERIFY(!byName.contains(QStringLiteral("gimp-2.10.rpm")));
        // A copy the same as its original: ticked. A copy that isn't, recent: not offered.
        QCOMPARE(groupOf.value(QStringLiteral("report (1).pdf")), QStringLiteral("copies"));
        QVERIFY(byName.value(QStringLiteral("report (1).pdf")).chosen);
        QCOMPARE(byName.value(QStringLiteral("report (1).pdf")).detail, QStringLiteral("The same as report.pdf"));
        QVERIFY(!byName.contains(QStringLiteral("notes (2).txt")));
        // Old files and screenshots: listed, never ticked.
        QCOMPARE(groupOf.value(QStringLiteral("report.pdf")), QStringLiteral("old"));
        QCOMPARE(groupOf.value(QStringLiteral("firefox-131.0.tar.bz2")), QStringLiteral("old"));
        QVERIFY(!byName.value(QStringLiteral("holiday.mov")).chosen);
        QCOMPARE(groupOf.value(QStringLiteral("Screenshot_20261006_101500.png")), QStringLiteral("screenshots"));
        QVERIFY(!byName.value(QStringLiteral("Screenshot_20260801_090000.png")).chosen);
        // A download still arriving, and a fresh one: left alone.
        QVERIFY(!byName.contains(QStringLiteral("big.iso.part")));
        QVERIFY(!byName.contains(QStringLiteral("fresh.zip")));

        QCOMPARE(look.groups.at(0).detail, QStringLiteral("3 files for apps already installed, or for Windows"));
        QCOMPARE(look.groups.at(1).detail, QStringLiteral("\"report (1).pdf\", the same as the one it copies"));
        QCOMPARE(look.groups.at(2).detail, QStringLiteral("4 files. Look before you tick"));
        QCOMPARE(look.groups.at(3).detail, QStringLiteral("2 in Downloads and on the Desktop"));
        // Biggest first, what is kept last.
        QCOMPARE(look.groups.at(0).files.first().name, QStringLiteral("zoom-6.2.0-1-x86_64.pkg.tar.zst"));
        QCOMPARE(look.groups.at(0).files.last().name, QStringLiteral("Obsidian-1.7.AppImage"));
    }

    // The card and split-rock-bring itself, on a pretend locked drive.
    void bringingThingsOver()
    {
        OldComputer old;
        QVERIFY(old.make());
        QTemporaryDir store;
        Helpers h(store.path());
        BringOver *bring = h.bringOver();
        bring->setProgram(old.program());
        QStringList written;
        bring->setWriteDown([&written](const QString &, const QString &title, const QString &, QString *) {
            written.append(title);
            return true;
        });
        QVERIFY(h.openChore(QStringLiteral("bring")));
        QTRY_COMPARE(bring->stage(), QStringLiteral("drives"));
        QCOMPARE(bring->drives().size(), 1);
        bring->openDrive(QStringLiteral("/dev/old"));
        QCOMPARE(bring->stage(), QStringLiteral("unlock"));
        bring->unlock(QStringLiteral("wrong"));
        QTRY_COMPARE(bring->stage(), QStringLiteral("unlock"));
        QTRY_COMPARE(bring->problem(), QStringLiteral("That password didn't open the drive."));
        bring->unlock(QStringLiteral("right"));
        QTRY_COMPARE(bring->stage(), QStringLiteral("files"));
        QCOMPARE(bring->system(), QStringLiteral("CachyOS"));
        QCOMPARE(bring->stays().first().toMap().value(QStringLiteral("title")).toString(),
                 QStringLiteral("Wi-Fi and other passwords CachyOS kept for you"));
        QStringList asked;
        for (const QVariant &each : bring->files()) {
            const QVariantMap file = each.toMap();
            // Saved passwords come only when the person ticks them.
            QCOMPARE(file.value(QStringLiteral("chosen")).toBool(), !file.value(QStringLiteral("asked")).toBool());
            if (file.value(QStringLiteral("asked")).toBool())
                asked.append(file.value(QStringLiteral("title")).toString());
        }
        // The browser they used is the first they look for.
        QCOMPARE(asked, (QStringList{QStringLiteral("Output Browser"), QStringLiteral("Output Browser, opened in Firefox"),
                                     QStringLiteral("Firefox"), QStringLiteral("SSH and signing keys")}));
        // Back lets go of the drive, and it is locked again.
        bring->back();
        QTRY_COMPARE(bring->stage(), QStringLiteral("drives"));
        QVERIFY(bring->drives().first().toMap().value(QStringLiteral("locked")).toBool());
        bring->openDrive(QStringLiteral("/dev/old"));
        bring->unlock(QStringLiteral("right"));
        QTRY_COMPARE(bring->stage(), QStringLiteral("files"));
        bring->choose(QStringLiteral("videos"), false);
        bring->next();
        QCOMPARE(bring->stage(), QStringLiteral("setup"));
        bring->start();
        QVERIFY(bring->busy());
        QTRY_COMPARE_WITH_TIMEOUT(bring->stage(), QStringLiteral("done"), 15000);
        QCOMPARE(written, QStringList{QStringLiteral("Brought things over from CachyOS")});
        QCOMPARE(old.read(QStringLiteral("new/Documents/Budget.ods")), QByteArray("mine"));
        QCOMPARE(old.read(QStringLiteral("new/Documents/Budget (from CachyOS).ods")), QByteArray("theirs"));
        QVERIFY(!QFile::exists(old.path(QStringLiteral("new/Videos/lake.mkv"))));
        QVERIFY(bring->signInNeeded());
        QVERIFY(old.locked());
        // The password reached the program that opens the drive, and no log.
        QVERIFY(!old.read(QStringLiteral("asked")).contains("right"));
        QVERIFY(!bring->log().contains(QStringLiteral("right")));

        bring->undo();
        QTRY_COMPARE_WITH_TIMEOUT(bring->stage(), QStringLiteral("undone"), 15000);
        QVERIFY(!bring->signInNeeded());
        QCOMPARE(old.read(QStringLiteral("new/Documents/Budget.ods")), QByteArray("mine"));
        QVERIFY(!QFile::exists(old.path(QStringLiteral("new/Documents/letter.txt"))));
        bring->close();
        QVERIFY(bring->stage().isEmpty());
    }

    // A drive pulled out before the copying is asked for again, never gone on
    // with as if its things were missing.
    void aPulledOutDriveIsAskedForAgain()
    {
        OldComputer old;
        QVERIFY(old.make());
        Helpers h;
        BringOver *bring = h.bringOver();
        bring->setProgram(old.program());
        QVERIFY(h.openChore(QStringLiteral("bring")));
        QTRY_COMPARE(bring->stage(), QStringLiteral("drives"));
        const auto open = [bring] {
            bring->openDrive(QStringLiteral("/dev/old"));
            bring->unlock(QStringLiteral("right"));
        };
        open();
        QTRY_COMPARE(bring->stage(), QStringLiteral("files"));
        QVERIFY(QDir().rename(old.path(QStringLiteral("drive")), old.path(QStringLiteral("out"))));
        bring->start();
        QTRY_COMPARE_WITH_TIMEOUT(bring->stage(), QStringLiteral("drives"), 15000);
        QVERIFY2(bring->problem().contains(QStringLiteral("Connect it and start again")), qPrintable(bring->problem()));
        QVERIFY(QDir().rename(old.path(QStringLiteral("out")), old.path(QStringLiteral("drive"))));
        open();
        QTRY_COMPARE(bring->stage(), QStringLiteral("files"));
        QVERIFY(bring->problem().isEmpty());
        bring->start();
        QTRY_COMPARE_WITH_TIMEOUT(bring->stage(), QStringLiteral("done"), 15000);
        QCOMPARE(old.read(QStringLiteral("new/Documents/letter.txt")), QByteArray("a letter"));
    }

    // Another Linux's apps are offered by name and added before its setup comes.
    void anOldLinuxSystemsAppsAreAdded()
    {
        OldComputer old;
        QVERIFY(old.make() && old.makeApps());
        Helpers h;
        BringOver *bring = h.bringOver();
        bring->setProgram(old.program());
        bring->setAppScript(old.appScript());
        QVERIFY(h.openChore(QStringLiteral("bring")));
        QTRY_COMPARE(bring->stage(), QStringLiteral("drives"));
        bring->openDrive(QStringLiteral("/dev/old"));
        bring->unlock(QStringLiteral("right"));
        QTRY_COMPARE(bring->stage(), QStringLiteral("files"));
        QVERIFY(!bring->windows());
        bring->next();
        QCOMPARE(bring->stage(), QStringLiteral("programs"));
        QStringList named;
        QStringList ticked;
        for (const QVariant &each : bring->programs()) {
            const QVariantMap app = each.toMap();
            named.append(app.value(QStringLiteral("title")).toString());
            if (app.value(QStringLiteral("chosen")).toBool())
                ticked.append(named.last());
            // What is really added is named, whatever the old drive calls it.
            if (app.value(QStringLiteral("title")).toString() == QLatin1String("GIMP"))
                QCOMPARE(app.value(QStringLiteral("detail")).toString(), QStringLiteral("From Flathub: org.gimp.GIMP"));
            // One in the old dock that Flathub doesn't have says so.
            QCOMPARE(app.value(QStringLiteral("adds")).toBool(), named.last() != QLatin1String("Heroic"));
        }
        QCOMPARE(named, (QStringList{QStringLiteral("GIMP"), QStringLiteral("Spotify"), QStringLiteral("VLC"), QStringLiteral("Heroic")}));
        QCOMPARE(ticked, (QStringList{QStringLiteral("GIMP"), QStringLiteral("Spotify"), QStringLiteral("VLC")}));
        bring->chooseProgram(QStringLiteral("org.gimp.GIMP.desktop"), false);
        bring->next();
        QCOMPARE(bring->stage(), QStringLiteral("setup"));
        bring->start();
        QTRY_COMPARE_WITH_TIMEOUT(bring->stage(), QStringLiteral("done"), 15000);
        QCOMPARE(old.read(QStringLiteral("added")), QByteArray("flathub org.videolan.VLC\n"));
        QStringList said;
        for (const QVariant &each : bring->results())
            said.append(each.toMap().value(QStringLiteral("title")).toString());
        QVERIFY2(said.contains(QStringLiteral("One app was added")), qPrintable(said.join(QLatin1Char('\n'))));
        QVERIFY2(said.contains(QStringLiteral("One app couldn't be added")), qPrintable(said.join(QLatin1Char('\n'))));
    }

    // What an install saved from Windows, brought in from its USB drive, with
    // the apps that do its programs' jobs.
    void bringingThingsInFromAUsbDrive()
    {
        OldComputer old;
        QVERIFY(old.makeSaved());
        Helpers h;
        BringOver *bring = h.bringOver();
        bring->setProgram(old.program());
        bring->setAppScript(old.appScript());
        QVERIFY(h.openChore(QStringLiteral("bring")));
        QTRY_COMPARE(bring->stage(), QStringLiteral("drives"));
        QCOMPARE(bring->drives().size(), 1);
        QCOMPARE(bring->drives().first().toMap().value(QStringLiteral("title")).toString(), QStringLiteral("PAT"));
        QVERIFY(old.locked());
        bring->openDrive(QStringLiteral("/dev/usb1"));
        QTRY_COMPARE(bring->stage(), QStringLiteral("files"));
        QVERIFY(bring->windows());
        bring->next();
        QCOMPARE(bring->stage(), QStringLiteral("programs"));
        QMap<QString, QVariantMap> programs;
        for (const QVariant &each : bring->programs())
            programs.insert(each.toMap().value(QStringLiteral("id")).toString(), each.toMap());
        QCOMPARE(programs.size(), 6);
        QCOMPARE(programs[QStringLiteral("chrome")].value(QStringLiteral("detail")).toString(), QStringLiteral("The same app"));
        for (const char *ticked : {"chrome", "word", "spotify"})
            QVERIFY2(programs[QLatin1String(ticked)].value(QStringLiteral("chosen")).toBool(), ticked);
        for (const char *said : {"photos", "canva", "valorant"})
            QVERIFY2(!programs[QLatin1String(said)].value(QStringLiteral("adds")).toBool(), said);
        QCOMPARE(programs[QStringLiteral("photos")].value(QStringLiteral("detail")).toString(), QStringLiteral("Gwenview, already here"));
        bring->chooseProgram(QStringLiteral("valorant"), true);
        bring->chooseProgram(QStringLiteral("word"), false);
        bring->next();
        QCOMPARE(bring->stage(), QStringLiteral("setup"));
        bring->back();
        QCOMPARE(bring->stage(), QStringLiteral("programs"));
        bring->next();
        bring->start();
        QTRY_COMPARE_WITH_TIMEOUT(bring->stage(), QStringLiteral("done"), 15000);
        QCOMPARE(old.read(QStringLiteral("added")), QByteArray("flathub com.google.Chrome\n"));
        QStringList said;
        for (const QVariant &each : bring->results())
            said.append(each.toMap().value(QStringLiteral("title")).toString());
        QCOMPARE(said, (QStringList{QStringLiteral("Your desktop waits for your next sign-in"), QStringLiteral("One app was added"),
                                    QStringLiteral("One app couldn't be added"), QStringLiteral("One thing was never on the USB drive")}));
        QCOMPARE(old.read(QStringLiteral("new/Documents/letter.txt")), QByteArray("a letter"));
        QVERIFY(old.locked());
        // The dock is told of the app just added, not only of those here before.
        bool pinned = false;
        QDirIterator records(old.path(QStringLiteral("new/.local/share/split-rock/bring")), {QStringLiteral("plan.json")}, QDir::Files, QDirIterator::Subdirectories);
        while (records.hasNext()) {
            QFile plan(records.next());
            QVERIFY(plan.open(QIODevice::ReadOnly));
            pinned = plan.readAll().contains("com.google.Chrome.desktop");
        }
        QVERIFY(pinned);
        bring->undo();
        QTRY_COMPARE_WITH_TIMEOUT(bring->stage(), QStringLiteral("undone"), 15000);
        QVERIFY(!QFile::exists(old.path(QStringLiteral("new/Documents/letter.txt"))));
        QCOMPARE(bring->results().last().toMap().value(QStringLiteral("title")).toString(), QStringLiteral("The apps that were added stayed"));
    }

    void stoppingABringCarriesOnLater()
    {
        OldComputer old;
        QVERIFY(old.make(300));
        QTemporaryDir store;
        Helpers h(store.path());
        BringOver *bring = h.bringOver();
        bring->setProgram(old.program());
        QVERIFY(h.openChore(QStringLiteral("bring")));
        QTRY_COMPARE(bring->stage(), QStringLiteral("drives"));
        bring->openDrive(QStringLiteral("/dev/old"));
        bring->unlock(QStringLiteral("right"));
        QTRY_COMPARE(bring->stage(), QStringLiteral("files"));
        bring->next();
        bring->start();
        QTRY_VERIFY(bring->done() > 0);
        bring->stop();
        QTRY_COMPARE_WITH_TIMEOUT(bring->stage(), QStringLiteral("files"), 10000);
        QVERIFY(bring->problem().startsWith(QStringLiteral("Stopped.")));
        bring->next();
        bring->start();
        QTRY_COMPARE_WITH_TIMEOUT(bring->stage(), QStringLiteral("done"), 20000);
        QCOMPARE(QFileInfo(old.path(QStringLiteral("new/Videos/lake.mkv"))).size(), qint64(300) * 1024 * 1024);
        // Both runs, the one cut short too, can be taken back out.
        bring->undo();
        QTRY_COMPARE_WITH_TIMEOUT(bring->stage(), QStringLiteral("undone"), 15000);
        QVERIFY(!QFile::exists(old.path(QStringLiteral("new/Videos/lake.mkv"))));
    }

    void tidyUpMovesWhatIsTickedToTheTrash()
    {
        // Real files in folders of the test's own, looked at with the real look,
        // in the test's home, on the drive its Trash is on.
        QTemporaryDir home(QDir::homePath() + QStringLiteral("/tidy-XXXXXX"));
        const QString downloads = home.filePath(QStringLiteral("Downloads"));
        const QString desktop = home.filePath(QStringLiteral("Desktop"));
        QVERIFY(write(downloads + QStringLiteral("/report.pdf"), QStringLiteral("the report")));
        QVERIFY(write(downloads + QStringLiteral("/report (1).pdf"), QStringLiteral("the report")));
        QVERIFY(write(downloads + QStringLiteral("/report (2).pdf"), QStringLiteral("the report, changed")));
        QVERIFY(write(downloads + QStringLiteral("/ChromeSetup.exe"), QStringLiteral("MZ")));
        QVERIFY(write(downloads + QStringLiteral("/.hidden"), QStringLiteral("x")));
        QVERIFY(write(desktop + QStringLiteral("/old notes.txt"), QStringLiteral("notes")));
        QVERIFY(write(desktop + QStringLiteral("/Screenshot_20261001_120000.png"), QStringLiteral("png")));
        QVERIFY(write(desktop + QStringLiteral("/Games temp/save/slot1.dat"), QStringLiteral("save")));
        {
            QFile old(desktop + QStringLiteral("/old notes.txt"));
            QVERIFY(old.open(QIODevice::ReadWrite));
            const QDateTime then = QDateTime::currentDateTime().addDays(-45);
            QVERIFY(old.setFileTime(then, QFileDevice::FileModificationTime));
            QVERIFY(old.setFileTime(then, QFileDevice::FileAccessTime));
        }

        QTemporaryDir store;
        Helpers h(store.path());
        TidyUp *tidy = h.tidyUp();
        tidy->setFolders({downloads, desktop});
        QStringList reported;
        tidy->setReport([&reported](const QString &, bool ok, const QString &shown, const QString &) {
            reported.append(QStringLiteral("%1 %2").arg(ok).arg(shown));
        });
        QVERIFY(h.openChore(QStringLiteral("tidy")));
        QTRY_COMPARE(tidy->stage(), QStringLiteral("ready"));
        QStringList names;
        for (const TidyUp::Group &group : tidy->groups()) {
            for (const TidyUp::File &file : group.files)
                names.append(group.id + QLatin1Char(':') + file.name + (file.chosen ? QStringLiteral("+") : QString()));
        }
        names.sort();
        QCOMPARE(names, (QStringList{QStringLiteral("copies:report (1).pdf+"), QStringLiteral("folders:Games temp"),
                                     QStringLiteral("installers:ChromeSetup.exe+"), QStringLiteral("old:old notes.txt"),
                                     QStringLiteral("screenshots:Screenshot_20261001_120000.png")}));
        QCOMPARE(tidy->chosenCount(), 2);
        QVERIFY(tidy->heldWords().startsWith(QLatin1String("Downloads and Desktop hold ")));

        // A group ticked as a whole, and one file unticked again.
        tidy->choose(QStringLiteral("old"), true);
        QCOMPARE(tidy->chosenCount(), 3);
        tidy->chooseFile(downloads + QStringLiteral("/ChromeSetup.exe"), false);
        QCOMPARE(tidy->chosenCount(), 2);
        // A folder goes whole.
        tidy->choose(QStringLiteral("folders"), true);
        QCOMPARE(tidy->chosenCount(), 3);

        tidy->start();
        QCOMPARE(tidy->stage(), QStringLiteral("done"));
        QCOMPARE(tidy->moved(), 3);
        QVERIFY(!QFileInfo::exists(desktop + QStringLiteral("/Games temp")));
        QVERIFY(QFile::exists(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                              + QStringLiteral("/Trash/files/Games temp/save/slot1.dat")));
        QVERIFY(tidy->missed().isEmpty());
        QVERIFY(!QFile::exists(downloads + QStringLiteral("/report (1).pdf")));
        QVERIFY(!QFile::exists(desktop + QStringLiteral("/old notes.txt")));
        QVERIFY(QFile::exists(downloads + QStringLiteral("/report.pdf")));
        QVERIFY(QFile::exists(downloads + QStringLiteral("/report (2).pdf")));
        QVERIFY(QFile::exists(downloads + QStringLiteral("/ChromeSetup.exe")));
        // In the Trash, where it can be put back.
        const QString trash = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash");
        QVERIFY(QFile::exists(trash + QStringLiteral("/files/report (1).pdf")));
        QVERIFY(QFile::exists(trash + QStringLiteral("/info/report (1).pdf.trashinfo")));
        QCOMPARE(reported, QStringList{QStringLiteral("1 3 files in the Trash")});
        QVERIFY(tidy->log().contains(QStringLiteral("Moved to the Trash: ") + desktop + QStringLiteral("/old notes.txt")));

        // Looked at again, the copy is gone.
        QVERIFY(h.openChore(QStringLiteral("tidy")));
        QTRY_COMPARE(tidy->stage(), QStringLiteral("ready"));
        for (const TidyUp::Group &group : tidy->groups())
            QVERIFY(group.id != QLatin1String("copies"));
        QDir(trash).removeRecursively();
    }

    void theTrashOpensInTheFileManagerFirst()
    {
        // Stand-ins for dbus-send and xdg-open, each writing down its call.
        QTemporaryDir bin;
        const auto stub = [&bin](const QString &name, const QByteArray &body) {
            QFile file(bin.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("#!/bin/sh\necho " + name.toUtf8() + " >> \"$STUB_LOG\"\n" + body);
            file.close();
            file.setPermissions(file.permissions() | QFileDevice::ExeOwner);
        };
        stub(QStringLiteral("dbus-send"), "case $STUB_BUS in\n"
             "answered) exit 0;;\n"
             "slow) echo 'Error org.freedesktop.DBus.Error.NoReply: no reply'; exit 1;;\n"
             "*) echo 'Error org.freedesktop.DBus.Error.ServiceUnknown: not provided'; exit 1;;\nesac\n");
        stub(QStringLiteral("xdg-open"), "");
        const QStringList opener = TidyUp::trashOpener();
        const auto calls = [&](const QString &bus) {
            QFile::remove(bin.filePath(QStringLiteral("log")));
            QProcess run;
            QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
            environment.insert(QStringLiteral("PATH"), bin.path() + QLatin1Char(':') + environment.value(QStringLiteral("PATH")));
            environment.insert(QStringLiteral("STUB_LOG"), bin.filePath(QStringLiteral("log")));
            environment.insert(QStringLiteral("STUB_BUS"), bus);
            run.setProcessEnvironment(environment);
            run.start(opener.first(), opener.mid(1));
            run.waitForFinished();
            QFile log(bin.filePath(QStringLiteral("log")));
            return log.open(QIODevice::ReadOnly) ? QString::fromUtf8(log.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts)
                                                 : QStringList();
        };
        // A file manager that answers, or took the request and is still
        // starting, shows it; only none on the bus goes on to xdg-open.
        QCOMPARE(calls(QStringLiteral("answered")), QStringList{QStringLiteral("dbus-send")});
        QCOMPARE(calls(QStringLiteral("slow")), QStringList{QStringLiteral("dbus-send")});
        QCOMPARE(calls(QStringLiteral("none")), (QStringList{QStringLiteral("dbus-send"), QStringLiteral("xdg-open")}));
    }

    void aHelperIsOpenedByName()
    {
        QTemporaryDir store;
        Helpers h(store.path());
        h.spaceCleanup()->setLookScript(printing(QStringLiteral("space-look.txt")));
        h.spaceCleanup()->setYoursScript(printing(QStringLiteral("yours-look.txt")));
        h.healthCheck()->setLookScript(printing(QStringLiteral("health-look.txt")));
        QVERIFY(!h.openChore(QStringLiteral("dishes")));
        QVERIFY(h.openChore(QStringLiteral("space")));
        QCOMPARE(h.chore(), QStringLiteral("space"));
        QVERIFY(h.choreBusy());
        QTRY_COMPARE(h.spaceCleanup()->stage(), QStringLiteral("ready"));
        // Never two at once: one that changes nothing gives way, even while
        // it still looks.
        h.spaceCleanup()->check();
        QVERIFY(h.choreBusy());
        QVERIFY(h.openChore(QStringLiteral("health")));
        QCOMPARE(h.chore(), QStringLiteral("health"));
        QCOMPARE(h.spaceCleanup()->stage(), QString());
        QTRY_COMPARE(h.healthCheck()->stage(), QStringLiteral("done"));
    }

    void aProblemReportIsReadPartByPart()
    {
        QFile fixture(QStringLiteral(FIXTURES_DIR "/chores/problem-report.txt"));
        QVERIFY(fixture.open(QIODevice::ReadOnly));
        const QString printed = QString::fromUtf8(fixture.readAll());
        const ProblemReport::Printed report = ProblemReport::read(printed);
        QCOMPARE(report.made, QStringLiteral("Made 2026-12-26 05:20. Times are in UTC."));
        QStringList ids, details;
        for (const ProblemReport::Part &part : report.parts) {
            ids.append(part.id);
            details.append(part.detail);
        }
        QCOMPARE(ids, (QStringList{QStringLiteral("pc"), QStringLiteral("system"), QStringLiteral("drives"), QStringLiteral("updates"),
                                   QStringLiteral("failed"), QStringLiteral("errors"), QStringLiteral("before")}));
        QCOMPARE(details, (QStringList{QStringLiteral("LENOVO ThinkPad T14 Gen 3 · 16 GB of memory"), QStringLiteral("inputOS 0.2 · Linux 7.3.9-arch1-1"),
                                       QStringLiteral("1 drive · 48 GB of 510 GB free"), QStringLiteral("The last 6 changes to the system"),
                                       QStringLiteral("2 parts"), QStringLiteral("5 lines · 3 left out as private"), QStringLiteral("None")}));
        // A part this card doesn't know is shown too, by its own name.
        const auto more = ProblemReport::read(printed + QStringLiteral("\n== Printers ==\nnone"));
        QCOMPARE(more.parts.last().title, QStringLiteral("Printers"));
        QCOMPARE(more.parts.last().text, QStringLiteral("none"));
        // The same heading twice is two parts, told apart.
        const auto twice = ProblemReport::read(printed + QStringLiteral("\n== Drives ==\nanother"));
        QSet<QString> different;
        for (const ProblemReport::Part &part : twice.parts)
            different.insert(part.id);
        QCOMPARE(different.size(), twice.parts.size());
        // Anything that isn't a report is none.
        QVERIFY(ProblemReport::read(QStringLiteral("inputos-report: not found")).parts.isEmpty());
        QVERIFY(ProblemReport::read(QStringLiteral("Traceback\n== This PC ==\nx")).parts.isEmpty());
    }

    void aProblemReportSavesWhatWasReadAndNothingElse()
    {
        QTemporaryDir home;
        ProblemReport report;
        const QString tool = home.filePath(QStringLiteral("tool"));
        QFile script(tool);
        QVERIFY(script.open(QIODevice::WriteOnly));
        // What it says beside the report never gets in.
        script.write("#!/bin/sh\necho 'a warning naming robin' >&2\ncat '" FIXTURES_DIR "/chores/problem-report.txt'\n");
        script.close();
        QVERIFY(script.setPermissions(QFile::ReadOwner | QFile::ExeOwner));
        QVERIFY(ProblemReport::available(tool));
        QVERIFY(!ProblemReport::available(home.filePath(QStringLiteral("none"))));
        report.setProgram(tool);
        const QString folder = home.filePath(QStringLiteral("Home"));
        QVERIFY(QDir().mkpath(folder));
        report.setFolder(folder);
        report.check();
        report.setWords(QStringLiteral("  It froze.\n== Drives ==  "));
        report.write();
        QTRY_COMPARE(report.stage(), QStringLiteral("reading"));
        report.keep(QStringLiteral("pc"), false);
        report.keep(QStringLiteral("updates"), false);
        const QString text = report.text();
        QVERIFY(text.startsWith(QStringLiteral("inputOS problem report\nMade 2026-12-26 05:20. Times are in UTC.\n\n== What happened ==\nIt froze.")));
        QVERIFY(text.endsWith(QStringLiteral("\n\nLeft out by the person: This computer, Updates.\n")));
        // The two lines in no part are shown as well.
        QVERIFY(text.contains(report.made()) && text.contains(report.leftOut()));
        QVERIFY(!text.contains(QStringLiteral("LENOVO")) && !text.contains(QStringLiteral("upgraded linux")) && !text.contains(QStringLiteral("robin")));
        // Every part that is kept is there, word for word.
        for (const ProblemReport::Part &part : report.parts())
            QCOMPARE(text.contains(part.text), part.kept);
        // Never over a file, nor through a link, that is there already.
        const QString today = QStringLiteral("inputOS report %1").arg(QDate::currentDate().toString(Qt::ISODate));
        QVERIFY(QFile::link(home.filePath(QStringLiteral("elsewhere")), folder + QLatin1Char('/') + today + QStringLiteral(".txt")));
        report.save();
        QCOMPARE(report.stage(), QStringLiteral("saved"));
        QCOMPARE(report.fileName(), today + QStringLiteral(" (2).txt"));
        QVERIFY(!QFile::exists(home.filePath(QStringLiteral("elsewhere"))));
        QFile saved(folder + QLatin1Char('/') + report.fileName());
        QCOMPARE(saved.permissions() & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther), QFile::Permissions());
        QVERIFY(saved.open(QIODevice::ReadOnly));
        const QByteArray data = saved.readAll();
        QCOMPARE(QString::fromUtf8(data), text);
        QCOMPARE(report.fileSize(), data.size());
        // Saved is what was read: a tick no longer changes it. Read again,
        // the parts are as they were left, and it can be saved anew.
        report.keep(QStringLiteral("pc"), true);
        QCOMPARE(report.kept(), 5);
        report.readAgain();
        QCOMPARE(report.stage(), QStringLiteral("reading"));
        // Written again after the words change, what was left out stays out.
        report.back();
        QCOMPARE(report.stage(), QStringLiteral("asking"));
        report.write();
        QTRY_COMPARE(report.stage(), QStringLiteral("reading"));
        QCOMPARE(report.kept(), 5);
        // Nothing in it is nothing to save.
        for (const ProblemReport::Part &part : report.parts())
            report.keep(part.id, false);
        report.setWords(QStringLiteral(" "));
        report.save();
        QCOMPARE(report.stage(), QStringLiteral("reading"));
        // Closed and opened, it starts from nothing.
        report.close();
        report.check();
        QVERIFY(report.words().isEmpty() && report.parts().isEmpty() && report.fileName().isEmpty());
        report.setProgram(QStringLiteral("/bin/false"));
        report.write();
        QTRY_COMPARE(report.stage(), QStringLiteral("failed"));
    }
};

QTEST_MAIN(TestChores)
#include "test_chores.moc"
