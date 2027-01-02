// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Helpers' window, shown off screen with every program a Helper would run
// replaced by the test's own.
#include "app/ChangeRunner.h"
#include "app/Helpers.h"
#include "app/QmlContext.h"
#include "desktop/AppIcons.h"
#include "settings/SettingsHistory.h"
#include "SceneHost.h"

#include <QIcon>
#include <QElapsedTimer>
#include <QQmlEngine>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QClipboard>
#include <QGuiApplication>
#include <QPalette>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

#include "AdminStandIn.h"
#include "OldComputer.h"

#include <algorithm>
#include <functional>
#include <memory>

using namespace splitrock;

class TestSheet : public QObject
{
    Q_OBJECT

    // Searches what is on screen, including what Repeaters and Loaders made.
    static QQuickItem *find(QQuickItem *item, const QString &name)
    {
        if (item->objectName() == name)
            return item;
        for (QQuickItem *child : item->childItems()) {
            if (QQuickItem *found = find(child, name))
                return found;
        }
        return nullptr;
    }

    static QQuickItem *find(QQuickWindow *window, const QString &name)
    {
        return find(window->contentItem(), name);
    }

    // Whether it is there and on screen: a page's buttons are only there while
    // they are offered.
    static bool isShown(QQuickWindow *window, const QString &name)
    {
        QQuickItem *item = find(window, name);
        return item && item->isVisible();
    }

    // The column of a Helper's page that scrolls.
    static QQuickItem *scrollerOf(QQuickWindow *window, const QString &card)
    {
        QQuickItem *page = find(window, card);
        return page ? page->property("scroller").value<QQuickItem *>() : nullptr;
    }

    // The hour and the season outside a page's picture.
    static void setDay(QQmlEngine &engine, QQuickItem *page, int hour, const QString &season)
    {
        QQmlComponent component(&engine);
        component.setData("import QtQuick\nimport \"qrc:/goodinput/scene/Day.js\" as Day\n"
                          "QtObject { function at(clock, hour, season) { clock.day = Day.at(hour, season, false) } }", QUrl(QStringLiteral("qrc:/qml/ForTest.qml")));
        const std::unique_ptr<QObject> maker(component.create());
        QVERIFY(maker && page);
        QVERIFY(QMetaObject::invokeMethod(maker.get(), "at", Q_ARG(QVariant, page->property("clock")), Q_ARG(QVariant, hour), Q_ARG(QVariant, season)));
    }

    // With SPLIT_ROCK_SCREENSHOTS set to a folder, each screen is saved there,
    // for comparing against the mock-up by eye; with SPLIT_ROCK_SCREENSHOTS_SIZE
    // as well, such as 1040x720, at that size, and with SPLIT_ROCK_SCREENSHOTS_DAY,
    // such as 15-summer, at that hour of that season.
    static void shoot(QQuickWindow *window, const QString &name)
    {
        const QString dir = qEnvironmentVariable("SPLIT_ROCK_SCREENSHOTS");
        if (dir.isEmpty())
            return;
        const QRect was = window->geometry();
        const QStringList size = qEnvironmentVariable("SPLIT_ROCK_SCREENSHOTS_SIZE").split(QLatin1Char('x'));
        if (size.size() == 2)
            window->setGeometry(0, 0, size.at(0).toInt(), size.at(1).toInt());
        const QStringList day = qEnvironmentVariable("SPLIT_ROCK_SCREENSHOTS_DAY").split(QLatin1Char('-'));
        if (day.size() == 2) {
            const auto pages = window->findChildren<QQuickItem *>();
            for (QQuickItem *page : pages) {
                if (page->isVisible() && page->property("clock").isValid() && page->property("headingName").isValid())
                    setDay(*qmlEngine(window), page, day.at(0).toInt(), day.at(1));
            }
        }
        QTest::qWait(size.size() == 2 ? 700 : 150);
        QDir().mkpath(dir);
        window->grabWindow().save(dir + QLatin1Char('/') + name + QStringLiteral(".png"));
        if (size.size() == 2) {
            window->setGeometry(was);
            QTest::qWait(150);
        }
    }

    // The Helpers' window, made as Split Rock makes it, not yet shown.
    static QQuickWindow *open(QQmlApplicationEngine &engine, Helpers &helpers)
    {
        engine.addImageProvider(QStringLiteral("appicon"), new AppIconProvider);
        engine.rootContext()->setContextProperty(QStringLiteral("helpers"), &helpers);
        exposeProduct(engine.rootContext());
        QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/qml/ActionWindow.qml")));
        auto *window = qobject_cast<QQuickWindow *>(component.create(engine.rootContext()));
        if (!window)
            qWarning().noquote() << component.errorString();
        return window;
    }

    // Every piece of text drawn in the window that runs past either side of
    // it, by its name or its first words.
    static QStringList overflowing(QQuickWindow *window)
    {
        QStringList found;
        const std::function<void(QQuickItem *)> walk = [&](QQuickItem *item) {
            if (!item->isVisible() || item->opacity() <= 0.01)
                return;
            if (item->inherits("QQuickText") || item->inherits("QQuickTextInput")) {
                const QString text = item->property("text").toString();
                const qreal drawn = item->inherits("QQuickText") ? item->property("contentWidth").toReal()
                                                                  : item->width();
                const QRectF scene = item->mapRectToScene(QRectF(0, 0, std::min(drawn, item->width() > 0 ? std::max(drawn, item->width()) : drawn), item->height()));
                if (!text.isEmpty() && (scene.left() < -0.5 || scene.right() > window->width() + 0.5))
                    found.append(QStringLiteral("%1 [%2..%3]").arg(text.left(40)).arg(scene.left()).arg(scene.right()));
            }
            for (QQuickItem *child : item->childItems())
                walk(child);
        };
        walk(window->contentItem());
        return found;
    }

    // Waits for the card's motion to settle.
    static void settle() { QTest::qWait(400); }

private Q_SLOTS:
    void initTestCase()
    {
        // Only ever the test's own home: a test here empties its Trash.
        QVERIFY(!qEnvironmentVariable("SPLIT_ROCK_TEST_HOME").isEmpty());
        QCOMPARE(QDir::homePath(), qEnvironmentVariable("SPLIT_ROCK_TEST_HOME"));
        QVERIFY2(QTemporaryDir().isValid(), "No temporary folder could be made.");
        // Shuffle's own two palettes, for pictures of the screens.
        const QString look = qEnvironmentVariable("SPLIT_ROCK_SCREENSHOTS_THEME");
        if (!look.isEmpty()) {
            const bool dark = look == QLatin1String("dark");
            const QColor ink = dark ? QColor(0xF8, 0xF8, 0xFF) : QColor(0x14, 0x14, 0x14);
            QPalette palette;
            palette.setColor(QPalette::Window, dark ? QColor(0x1C, 0x1C, 0x1C) : QColor(0xEE, 0xEE, 0xF4));
            palette.setColor(QPalette::Base, dark ? QColor(0x14, 0x14, 0x14) : QColor(0xF8, 0xF8, 0xFF));
            palette.setColor(QPalette::Button, dark ? QColor(0x24, 0x24, 0x24) : QColor(0xFF, 0xFF, 0xFF));
            for (const QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
                palette.setColor(role, ink);
            palette.setColor(QPalette::Highlight, QColor(0x3D, 0xAE, 0xE9));
            QGuiApplication::setPalette(palette);
        }
        // Any warning from the sheet is a fault in it.
        QTest::failOnWarning(QRegularExpression(QStringLiteral("qrc:/")));
    }

    void anAppsOwnIconIsFoundByItsNames()
    {
        // Flathub's catalogue names a picture by the app's id; the system's
        // puts the package first.
        QTemporaryDir catalogue;
        QImage picture(64, 64, QImage::Format_ARGB32);
        picture.fill(Qt::red);
        QVERIFY(picture.save(catalogue.filePath(QStringLiteral("org.example.Viewer.png"))));
        QVERIFY(picture.save(catalogue.filePath(QStringLiteral("viewer-pkg_org.example.Other.png"))));
        AppIconProvider icons({catalogue.path()});
        QSize size;
        QCOMPARE(icons.requestPixmap(QStringLiteral("no-such-icon-anywhere|org.example.Viewer"), &size, QSize(32, 32)).size(),
                 QSize(32, 32));
        QCOMPARE(icons.requestPixmap(QStringLiteral("org.example.Other"), &size, QSize(32, 32)).size(), QSize(32, 32));
        // A picture file by its path, as Waydroid's launchers give one.
        QCOMPARE(icons.requestPixmap(QString::fromLatin1(QUrl::toPercentEncoding(catalogue.filePath(QStringLiteral("org.example.Viewer.png")))),
                                     &size, QSize(32, 32)).size(),
                 QSize(32, 32));
        // None found: one pixel, and the row keeps its glyph.
        QCOMPARE(icons.requestPixmap(QStringLiteral("no-such-icon-anywhere"), &size, QSize(32, 32)).size(), QSize(1, 1));
        QCOMPARE(size, QSize(1, 1));

        // The theme's, by its whole name and by a shorter one, but not before
        // a picture under a whole name.
        QTemporaryDir themes;
        const QString theme = themes.filePath(QStringLiteral("small"));
        QVERIFY(QDir().mkpath(theme + QStringLiteral("/apps")));
        QFile index(theme + QStringLiteral("/index.theme"));
        QVERIFY(index.open(QIODevice::WriteOnly));
        index.write("[Icon Theme]\nName=small\nDirectories=apps\n[apps]\nSize=64\nType=Scalable\nMinSize=8\nMaxSize=256\n");
        index.close();
        picture.fill(Qt::blue);
        QVERIFY(picture.save(theme + QStringLiteral("/apps/claude.png")));
        QVERIFY(picture.save(theme + QStringLiteral("/apps/kwrite.png")));
        QVERIFY(picture.save(theme + QStringLiteral("/apps/org.png")));
        const QStringList paths = QIcon::themeSearchPaths();
        const QString before = QIcon::themeName();
        QIcon::setThemeSearchPaths({themes.path()});
        QIcon::setThemeName(QStringLiteral("small"));
        const auto putBack = qScopeGuard([&] {
            QIcon::setThemeName(before);
            QIcon::setThemeSearchPaths(paths);
        });
        const auto colour = [&](const QString &id) { return icons.requestPixmap(id, &size, QSize(32, 32)).toImage().pixelColor(0, 0); };
        QCOMPARE(colour(QStringLiteral("org.kde.kwrite|kwrite")), QColor(Qt::blue));
        QCOMPARE(colour(QStringLiteral("claude-desktop")), QColor(Qt::blue));
        QCOMPARE(colour(QStringLiteral("claude-desktop|org.example.Viewer")), QColor(Qt::red));
    }

    void checkThisPcAsksThenShowsWhatItSends()
    {
        QTemporaryDir store;
        Helpers h(store.path());
        PcCheck *check = h.pcCheck();
        check->setLookScript(QStringLiteral("sleep 1; cat '" FIXTURES_DIR "/chores/pc-look.txt'"));
        check->setAttempt([](const QString &) {});
        check->setNote([](const QString &) {});
        // Nowhere, a port nothing listens on, or a service started by hand
        // to see the thanks.
        const QString service = qEnvironmentVariable("SPLIT_ROCK_PC_SERVICE");
        check->setService(QUrl(service.isEmpty() ? QStringLiteral("http://127.0.0.1:9/") : service));
        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, h));
        QVERIFY(window);
        QVERIFY(h.openChore(QStringLiteral("pc")));
        window->show();
        window->setGeometry(0, 0, 560, 680);
        QQuickWindow *full = window.get();
        QVERIFY(QTest::qWaitForWindowExposed(full));
        shoot(full, QStringLiteral("50-pc-looking"));
        QTRY_COMPARE(check->stage(), QStringLiteral("asking"));
        const int count = check->questionCount();
        for (int i = 0; i < count; ++i) {
            settle();
            QVERIFY(overflowing(full).isEmpty());
            shoot(full, QStringLiteral("51-pc-ask-%1").arg(check->question().value(QStringLiteral("id")).toString()));
            const QString id = check->question().value(QStringLiteral("id")).toString();
            QQuickItem *button = find(full, id == QLatin1String("camera") ? QStringLiteral("pcFails")
                                          : id == QLatin1String("pen") ? QStringLiteral("pcSkip") : QStringLiteral("pcWorks"));
            QVERIFY(button && button->isVisible());
            QMetaObject::invokeMethod(button, "clicked");
        }
        QCOMPARE(check->stage(), QStringLiteral("done"));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        QVERIFY(!isShown(full, QStringLiteral("pcTakeBack")));
        shoot(full, QStringLiteral("52-pc-done"));
        QMetaObject::invokeMethod(find(full, QStringLiteral("pcSend")), "clicked");
        QCOMPARE(check->stage(), QStringLiteral("preview"));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("53-pc-preview"));
        // Send, and where the report goes, show before any scroll however
        // short the window; Send stays in reach after one to the end.
        QQuickItem *send = find(full, QStringLiteral("pcSend"));
        QQuickItem *scroller = scrollerOf(full, QStringLiteral("pcCard"));
        QVERIFY(scroller);
        const auto inside = [full](const QQuickItem *item) {
            return QRectF(0, 0, full->width(), full->height()).contains(item->mapRectToScene(QRectF(0, 0, item->width(), item->height())));
        };
        for (const QSize size : {QSize(560, 680), QSize(420, 500), QSize(560, 1200), QSize(360, 360)}) {
            window->setGeometry(0, 0, size.width(), size.height());
            settle();
            scroller->setProperty("contentY", 0);
            QVERIFY(inside(send));
            QVERIFY(inside(find(full, QStringLiteral("pcGoes"))));
            scroller->setProperty("contentY", std::max(0.0, scroller->property("contentHeight").toReal() - size.height()));
            QVERIFY(inside(send));
            shoot(full, QStringLiteral("53b-pc-preview-%1x%2-end").arg(size.width()).arg(size.height()));
        }
        window->setGeometry(0, 0, 560, 680);
        settle();
        scroller->setProperty("contentY", std::max(0.0, scroller->property("contentHeight").toReal() - 680));
        QMetaObject::invokeMethod(find(full, QStringLiteral("pcSend")), "clicked");
        if (!service.isEmpty()) {
            QTRY_COMPARE(check->stage(), QStringLiteral("sent"));
            settle();
            shoot(full, QStringLiteral("56-pc-sent"));
            return;
        }
        QTRY_VERIFY(isShown(full, QStringLiteral("pcProblem")));
        QCOMPARE(check->stage(), QStringLiteral("preview"));
        settle();
        QVERIFY(inside(find(full, QStringLiteral("pcProblem"))));
        QVERIFY(inside(find(full, QStringLiteral("pcSend"))));
        shoot(full, QStringLiteral("54-pc-not-sent"));
        // On a card as narrow as a window gets, nothing runs past its side.
        window->setWidth(360);
        QMetaObject::invokeMethod(find(full, QStringLiteral("pcKeep")), "clicked");
        QCOMPARE(check->stage(), QStringLiteral("done"));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("55-pc-narrow"));
        window->setWidth(560);
        check->close();
        QTRY_VERIFY(!full->isVisible());
    }

    // What a first look can meet instead: a site that isn't taking reports, a
    // computer with nothing to send, and a look that stopped.
    void checkThisPcSaysWhyItGoesNoFurther()
    {
        QTemporaryDir store;
        Helpers h(store.path());
        PcCheck *check = h.pcCheck();
        check->setAttempt([](const QString &) {});
        check->setNote([](const QString &) { QFAIL("Nothing was taken, so nothing is noted"); });
        QTcpServer site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        connect(&site, &QTcpServer::newConnection, this, [&site] {
            QTcpSocket *socket = site.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [socket] {
                socket->readAll();
                socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                socket->disconnectFromHost();
            });
        });
        check->setService(QUrl(QStringLiteral("http://127.0.0.1:%1/").arg(site.serverPort())));
        const auto answerAll = [check] {
            QTRY_COMPARE(check->stage(), QStringLiteral("asking"));
            while (check->stage() == QLatin1String("asking"))
                check->answer(QStringLiteral("works"));
        };
        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, h));
        QVERIFY(window);
        const QString look = QStringLiteral("cat '" FIXTURES_DIR "/chores/pc-look.txt'");
        check->setLookScript(look);
        QVERIFY(h.openChore(QStringLiteral("pc")));
        window->show();
        window->setGeometry(0, 0, 560, 680);
        QQuickWindow *full = window.get();
        QVERIFY(QTest::qWaitForWindowExposed(full));
        answerAll();
        check->preview();
        check->send();
        QTRY_VERIFY(check->problem().contains(QStringLiteral("isn't taking reports yet")));
        settle();
        QVERIFY(isShown(full, QStringLiteral("pcProblem")));
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("57-pc-not-yet"));

        check->setLookScript(look + QStringLiteral(" | sed 's/^id=.*/id=arch/; s/^shuffle=.*/shuffle=/'"));
        check->back();
        check->check();
        answerAll();
        settle();
        QVERIFY(!isShown(full, QStringLiteral("pcSend")));
        QVERIFY(isShown(full, QStringLiteral("pcClose")));
        shoot(full, QStringLiteral("58-pc-nothing-to-send"));

        check->setLookScript(QStringLiteral("echo '@@ dmi'"));
        check->check();
        QTRY_COMPARE(check->stage(), QStringLiteral("done"));
        settle();
        QVERIFY(isShown(full, QStringLiteral("pcProblem")));
        QVERIFY(isShown(full, QStringLiteral("pcAgain")));
        shoot(full, QStringLiteral("59-pc-stopped"));
        check->close();
        QTRY_VERIFY(!full->isVisible());
    }

    // Report a problem, from the question to the saved file, as somebody
    // meets it: in a window beside others, a wide one, a phone's width and a
    // big screen.
    void reportAProblemShowsAllItSaves()
    {
        QTemporaryDir store, home;
        QFile tool(store.filePath(QStringLiteral("inputos-report")));
        QVERIFY(tool.open(QIODevice::WriteOnly));
        tool.write("#!/bin/sh\nsleep 1\ncat '" FIXTURES_DIR "/chores/problem-report.txt'\n");
        tool.close();
        QVERIFY(tool.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        Helpers h(store.path());
        ProblemReport *report = h.problemReport();
        report->setProgram(tool.fileName());
        report->setFolder(home.path());
        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, h));
        QVERIFY(window);
        QQuickWindow *full = window.get();
        QVERIFY(h.openChore(QStringLiteral("report")));
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(full));
        QCOMPARE(window->title(), QStringLiteral("Report a problem"));
        const QList<QSize> sizes{QSize(1040, 720), QSize(360, 640), QSize(560, 680), QSize(760, 560), QSize(1600, 1000)};
        const auto inside = [full](const QQuickItem *item) {
            return QRectF(0, 0, full->width(), full->height()).contains(item->mapRectToScene(QRectF(0, 0, item->width(), item->height())));
        };
        // Nothing past its side, and the main button in reach, at every size.
        const auto look = [&](const QString &name, const QString &main) {
            for (const QSize size : sizes) {
                window->setGeometry(0, 0, size.width(), size.height());
                QTest::qWait(qEnvironmentVariableIsSet("SPLIT_ROCK_SCREENSHOTS") ? 900 : 120);
                shoot(full, QStringLiteral("60-report-%1-%2x%3").arg(name).arg(size.width()).arg(size.height()));
                const QStringList past = overflowing(full);
                QVERIFY2(past.isEmpty(), qPrintable(name + QLatin1Char(' ') + QString::number(size.width()) + past.join(QLatin1Char('\n'))));
                QQuickItem *button = find(full, main);
                QVERIFY(button && button->isVisible());
                QVERIFY2(inside(button), qPrintable(name + QLatin1Char(' ') + QString::number(size.width())));
            }
            window->setGeometry(0, 0, 1040, 720);
            settle();
        };
        look(QStringLiteral("1-ask"), QStringLiteral("reportWrite"));
        // The words go in where the keyboard already is.
        QQuickItem *words = find(full, QStringLiteral("reportWords"));
        QVERIFY(words && words->hasActiveFocus());
        words->setProperty("text", QStringLiteral("After Thursday's update my headphones don't connect any more. They show up in the list, "
                                                  "I press Connect, and nothing happens."));
        QVERIFY(report->words().startsWith(QStringLiteral("After Thursday's")));
        look(QStringLiteral("2-said"), QStringLiteral("reportWrite"));
        // Stop goes back with the words still there; the next one is let run.
        QMetaObject::invokeMethod(find(full, QStringLiteral("reportWrite")), "clicked");
        QCOMPARE(report->stage(), QStringLiteral("writing"));
        QTest::qWait(500);
        shoot(full, QStringLiteral("60-report-3-write"));
        QMetaObject::invokeMethod(find(full, QStringLiteral("reportStop")), "clicked");
        QCOMPARE(report->stage(), QStringLiteral("asking"));
        QVERIFY(report->words().startsWith(QStringLiteral("After Thursday's")));
        QMetaObject::invokeMethod(find(full, QStringLiteral("reportWrite")), "clicked");
        QTRY_COMPARE(report->stage(), QStringLiteral("reading"));
        look(QStringLiteral("4-read"), QStringLiteral("reportSave"));
        // A part opens to its very words, and a tick leaves it out.
        QMetaObject::invokeMethod(find(full, QStringLiteral("report-errors")), "tapped");
        look(QStringLiteral("5-open"), QStringLiteral("reportSave"));
        QMetaObject::invokeMethod(find(full, QStringLiteral("report-pc")), "toggled");
        QMetaObject::invokeMethod(find(full, QStringLiteral("report-drives")), "toggled");
        QCOMPARE(report->kept(), 5);
        look(QStringLiteral("6-left-out"), QStringLiteral("reportSave"));
        const QString read = report->text();
        QVERIFY(!read.contains(QStringLiteral("ThinkPad")));
        QMetaObject::invokeMethod(find(full, QStringLiteral("reportCopy")), "clicked");
        QCOMPARE(QGuiApplication::clipboard()->text(), read);
        QCOMPARE(find(full, QStringLiteral("reportCopy"))->property("text").toString(), QStringLiteral("Copied"));
        // A folder that takes no file: said, with Copy it still there.
        report->setFolder(home.filePath(QStringLiteral("gone")));
        QMetaObject::invokeMethod(find(full, QStringLiteral("reportSave")), "clicked");
        QCOMPARE(report->problem(), QStringLiteral("other"));
        look(QStringLiteral("7-not-saved"), QStringLiteral("reportCopy"));
        report->setFolder(home.path());
        QMetaObject::invokeMethod(find(full, QStringLiteral("reportSave")), "clicked");
        QCOMPARE(report->stage(), QStringLiteral("saved"));
        look(QStringLiteral("8-saved"), QStringLiteral("reportShow"));
        QFile saved(home.filePath(report->fileName()));
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(saved.readAll()), read);
        // The same desk in the evening and at night.
        for (const int hour : {18, 23}) {
            setDay(engine, find(full, QStringLiteral("reportCard")), hour, hour == 18 ? QStringLiteral("summer") : QStringLiteral("winter"));
            QTest::qWait(600);
            shoot(full, QStringLiteral("60-report-9-hour-%1").arg(hour));
        }
        QMetaObject::invokeMethod(find(full, QStringLiteral("reportClose")), "clicked");
        QTRY_VERIFY(!full->isVisible());
    }

    // A backup takes hours, so it goes on with its page closed and another
    // Helper in its window, and is there again when it is asked for.
    void aBackupGoesOnBehindTheOthers()
    {
        QTemporaryDir folder;
        const auto put = [&folder](const char *name, const QByteArray &words) {
            QFile file(folder.filePath(QLatin1String(name)));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(words);
        };
        const auto asked = [&folder](const char *job) {
            QFile file(folder.filePath(QStringLiteral("asked")));
            return file.open(QIODevice::ReadOnly) ? file.readAll().count(QByteArray("[\"") + job + '"') : 0;
        };
        put("status.json", R"({"backup":"/run/media/pat/T7/Backups/pat","here":true,"running":false,"drive":"sda1","label":"Samsung T7","last":{"time":"2026-12-20T09:00:00Z","size":1000},"free":1000,"size":9000})");
        put("dates.json", R"({"dates":[],"room":1})");
        put("size.json", R"({"files":2,"size":1000,"parts":[]})");
        put("run.json", "{\"step\":\"copy\",\"done\":45,\"total\":261,\"now\":\"Pictures/one.jpg\"}\n{\"done\":true}\n");
        put("check.json", "{\"step\":\"check\"}\n{\"sound\":true}\n");
        put("run.hold", "");
        put("check.hold", "");

        QTemporaryDir store;
        Helpers h(store.path());
        Backup *backup = h.backup();
        RestorePoints *restore = h.restorePoints();
        backup->setProgram({QStringLiteral(FIXTURES_DIR "/chores/pretend-backup"), folder.path()});
        restore->setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/chores/restore-look.txt'"));
        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, h));
        QVERIFY(window);
        QVERIFY(h.openChore(QStringLiteral("backup")));
        window->show();
        window->setGeometry(0, 0, 1082, 900);
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
        QTRY_COMPARE(backup->stage(), QStringLiteral("home"));
        backup->backUp();
        QTRY_VERIFY(backup->share() > 0.1);
        QVERIFY(h.choreBusy() && !backup->behind());

        // Another Helper in its place, which says how far it is and what a
        // restart does to it.
        QVERIFY(h.openChore(QStringLiteral("restore")));
        QCOMPARE(h.chore(), QStringLiteral("restore"));
        QVERIFY(backup->behind());
        QCOMPARE(backup->behindWords(), QStringLiteral("17%"));
        QTRY_COMPARE(restore->stage(), QStringLiteral("ready"));
        QVERIFY(!h.choreBusy());
        QVERIFY(!isShown(window.get(), QStringLiteral("backupGoesOn")));
        restore->choose(restore->points().first().toMap().value(QStringLiteral("number")).toInt());
        QTRY_VERIFY(isShown(window.get(), QStringLiteral("backupGoesOn")));
        shoot(window.get(), QStringLiteral("63-behind-restart"));
        QMetaObject::invokeMethod(find(window.get(), QStringLiteral("helperMenu")), "show");
        QTRY_VERIFY(isShown(window.get(), QStringLiteral("going-backup")));
        QCOMPARE(find(window.get(), QStringLiteral("going-backup"))->property("text").toString(), QStringLiteral("17%"));
        shoot(window.get(), QStringLiteral("63-behind-menu"));

        // A second one leaves it alone, and so does closing the window.
        QVERIFY(h.openChore(QStringLiteral("restore")));
        QVERIFY(backup->behind());
        QVERIFY(h.openChore(QStringLiteral("backup")));
        QCOMPARE(backup->stage(), QStringLiteral("running"));
        QVERIFY(!backup->behind() && backup->share() > 0.1);
        QVERIFY(window->close());
        QTRY_VERIFY(!window->isVisible());
        QVERIFY(backup->behind());
        QCOMPARE(h.chore(), QString());
        QVERIFY(h.openChore(QStringLiteral("backup")));
        QCOMPARE(backup->stage(), QStringLiteral("running"));
        QCOMPARE(asked("run"), 1);

        // Stopped while it is shown, it says so there.
        window->show();
        backup->stop();
        QTRY_COMPARE(backup->stage(), QStringLiteral("home"));
        QVERIFY(backup->note().startsWith(QStringLiteral("Stopped.")));

        // One that ends behind its closed page opens nothing by itself.
        backup->backUp();
        QTRY_VERIFY(backup->share() > 0.1);
        backup->close();
        QVERIFY(backup->behind());
        QFile::remove(folder.filePath(QStringLiteral("run.hold")));
        QTRY_VERIFY(!backup->behind());
        QCOMPARE(h.chore(), QString());
        QCOMPARE(backup->behindWords(), QString());
        QVERIFY(h.openChore(QStringLiteral("backup")));
        QTRY_COMPARE(backup->stage(), QStringLiteral("home"));

        // Closed in its last moment, as the bar ends and how it went is
        // still being read: it is over, and nothing goes on behind.
        const auto closedAtTheEnd = [&](const char *job) {
            put("status.hold", "");
            const int before = asked("status");
            QFile::remove(folder.filePath(QLatin1String(job) + QStringLiteral(".hold")));
            QTRY_COMPARE(asked("status"), before + 1);
            QVERIFY(!backup->stage().isEmpty() && !backup->behind());
            QVERIFY(h.openChore(QStringLiteral("restore")));
            QVERIFY(!backup->behind());
            QCOMPARE(backup->behindWords(), QString());
            QFile::remove(folder.filePath(QStringLiteral("status.hold")));
            QTRY_COMPARE(restore->stage(), QStringLiteral("ready"));
            QTest::qWait(200);
            QCOMPARE(backup->stage(), QString());
            QCOMPARE(h.chore(), QStringLiteral("restore"));
            QVERIFY(h.openChore(QStringLiteral("backup")));
            QTRY_COMPARE(backup->stage(), QStringLiteral("home"));
        };
        put("run.hold", "");
        backup->backUp();
        QTRY_VERIFY(backup->share() > 0.1);
        closedAtTheEnd("run");
        backup->checkEveryFile();
        QCOMPARE(backup->stage(), QStringLiteral("checking"));
        closedAtTheEnd("check");

        // Checking every file takes as long.
        put("check.hold", "");
        backup->checkEveryFile();
        QCOMPARE(backup->stage(), QStringLiteral("checking"));
        QVERIFY(h.openChore(QStringLiteral("restore")));
        QCOMPARE(backup->behindWords(), QStringLiteral("Checking"));
        QFile::remove(folder.filePath(QStringLiteral("check.hold")));
        QTRY_VERIFY(!backup->behind());
        QTRY_COMPARE(restore->stage(), QStringLiteral("ready"));
        QCOMPARE(asked("check"), 2);
    }

    // Every step of Backup, at every size, against a stand-in for the program
    // that makes one (tests/test_backup.py runs the real one).
    void backupFromTheFirstDriveToFilesBack()
    {
        QTemporaryDir folder;
        const auto say = [&folder](const QString &job, const QList<QJsonObject> &lines) {
            QFile file(folder.filePath(job + QStringLiteral(".json")));
            QVERIFY(file.open(QIODevice::WriteOnly));
            for (const QJsonObject &line : lines)
                file.write(QJsonDocument(line).toJson(QJsonDocument::Compact) + '\n');
        };
        const auto put = [&folder](const QString &name, const QByteArray &words) {
            QFile file(folder.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(words);
        };
        const auto asked = [&folder] {
            QFile file(folder.filePath(QStringLiteral("asked")));
            return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
        };
        const auto ago = [](int days, int hour = 9) {
            return QDateTime(QDate::currentDate().addDays(-days), QTime(hour == 9 ? 0 : hour, 2)).toTimeSpec(Qt::OffsetFromUTC).toString(Qt::ISODate);
        };
        const double GB = 1024.0 * 1024 * 1024;
        const QString on = QStringLiteral("/run/media/pat/T7");
        const QString where = on + QStringLiteral("/Backups/pat on lakehouse");
        const auto part = [GB](const char *name, int files, double much, int fresh) {
            return QJsonObject{{QStringLiteral("name"), QLatin1String(name)}, {QStringLiteral("files"), files}, {QStringLiteral("size"), much * GB}, {QStringLiteral("new"), fresh}};
        };
        const QJsonArray parts{part("Pictures", 18240, 96, 38), part("Videos", 212, 61, 0), part(".", 40210, 26, 90), part("Documents", 3906, 14, 6),
                               part("Music", 1480, 9, 0), part("Downloads", 88, 4, 2), part("Desktop", 31, 2, 0)};
        say(QStringLiteral("size"), {{{QStringLiteral("files"), 64167}, {QStringLiteral("size"), 212 * GB}, {QStringLiteral("parts"), parts}}});
        const auto drive = [GB](const char *device, const char *label, double size, double free, const QString &at) {
            QJsonObject one{{QStringLiteral("device"), QLatin1String(device)}, {QStringLiteral("id"), QLatin1String(device + 5)}, {QStringLiteral("label"), QLatin1String(label)},
                            {QStringLiteral("model"), QString()}, {QStringLiteral("size"), size * GB}, {QStringLiteral("outside"), true}, {QStringLiteral("locked"), false},
                            {QStringLiteral("folder"), at}, {QStringLiteral("readOnly"), false}};
            if (!at.isEmpty()) {
                one.insert(QStringLiteral("free"), free * GB);
                one.insert(QStringLiteral("writable"), true);
                one.insert(QStringLiteral("backups"), QJsonArray());
            }
            return one;
        };
        QJsonObject t7 = drive("/dev/sda1", "Samsung T7", 931, 870, on);
        const QJsonObject shut = drive("/dev/sdb1", "Seagate Expansion", 3725, 0, QString()), small = drive("/dev/sdc1", "Kingston", 57, 57, QStringLiteral("/run/media/pat/K"));
        const auto drives = [&say](const QJsonArray &all) { say(QStringLiteral("drives"), {{{QStringLiteral("drives"), all}}}); };
        drives({t7, shut, small});
        say(QStringLiteral("status"), {{{QStringLiteral("backup"), QJsonValue()}}});

        QTemporaryDir store;
        Helpers h(store.path());
        Backup *backup = h.backup();
        backup->setProgram({QStringLiteral(FIXTURES_DIR "/chores/pretend-backup"), folder.path()});
        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, h));
        QVERIFY(window);
        QQuickWindow *full = window.get();
        QVERIFY(h.openChore(QStringLiteral("backup")));
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(full));
        QCOMPARE(window->title(), QStringLiteral("Backup"));
        const QList<QSize> sizes{QSize(1082, 678), QSize(360, 640), QSize(625, 704), QSize(2174, 1367)};
        // Nothing past its side, and the main button in reach, at every size.
        const auto look = [&](const QString &name, const QString &main) {
            for (const QSize size : sizes) {
                window->setGeometry(0, 0, size.width(), size.height());
                QTest::qWait(!qEnvironmentVariableIsSet("SPLIT_ROCK_SCREENSHOTS") ? 60 : size == sizes.first() ? 1700 : 400);
                shoot(full, QStringLiteral("61-backup-%1-%2x%3").arg(name).arg(size.width()).arg(size.height()));
                // A busy computer lays the page out later than that.
                const QString where = name + QLatin1Char(' ') + QString::number(size.width()) + QLatin1Char(' ');
                QTRY_VERIFY2(overflowing(full).isEmpty(), qPrintable(where + overflowing(full).join(QLatin1Char('\n'))));
                const auto inReach = [&] {
                    const QQuickItem *button = find(full, main);
                    return button && button->isVisible()
                        && QRectF(0, 0, full->width(), full->height()).contains(button->mapRectToScene(QRectF(0, 0, button->width(), button->height())));
                };
                QTRY_VERIFY2(inReach(), qPrintable(where + main));
            }
            window->setGeometry(0, 0, 1040, 720);
            QTest::qWait(60);
        };
        const auto press = [full](const char *name) {
            QQuickItem *button = find(full, QLatin1String(name));
            QVERIFY2(button, name);
            QVERIFY2(button->isEnabled(), name);
            QMetaObject::invokeMethod(button, "clicked");
        };
        const auto heading = [full] { return find(full, QStringLiteral("pageHeading"))->property("text").toString(); };

        // No backup yet: the drives, what goes in, and one too small.
        QTRY_COMPARE(backup->stage(), QStringLiteral("none"));
        QTRY_COMPARE(backup->needed(), QStringLiteral("212 GB"));
        QCOMPARE(backup->drive(), QStringLiteral("Seagate Expansion"));
        // The closed one stays closed until it is picked and looked at.
        QVERIFY(!asked().contains(QStringLiteral("[\"open\"")));
        QVERIFY(find(full, QStringLiteral("backupLook"))->isVisible());
        look(QStringLiteral("00-closed"), QStringLiteral("backupUse"));
        say(QStringLiteral("open"), {{{QStringLiteral("folder"), QStringLiteral("/run/media/pat/S")}}});
        press("backupLook");
        QTRY_COMPARE(backup->stage(), QStringLiteral("none"));
        QCOMPARE(asked().count(QStringLiteral("[\"open\", \"/dev/sdb1\"]")), 1);
        QCOMPARE(find(full, QStringLiteral("backupNote"))->property("title").toString(),
                 QStringLiteral("There's no backup on Seagate Expansion. The files on it are as they were."));
        QCOMPARE(backup->drives().at(2).toMap().value(QStringLiteral("ok")).toBool(), false);
        backup->pickDrive(QStringLiteral("/dev/sda1"));
        look(QStringLiteral("01-none"), QStringLiteral("backupUse"));

        // The password: twice the same, and long enough.
        press("backupUse");
        QTRY_COMPARE(backup->stage(), QStringLiteral("password"));
        QQuickItem *first = find(full, QStringLiteral("backupPassword")), *again = find(full, QStringLiteral("backupPasswordAgain"));
        QTRY_VERIFY(first->property("input").value<QQuickItem *>()->hasActiveFocus());
        first->setProperty("text", QStringLiteral("lake"));
        QCOMPARE(find(full, QStringLiteral("backupHint"))->property("text").toString(), QStringLiteral("4 more to go"));
        first->setProperty("text", QStringLiteral("lake house in winter"));
        again->setProperty("text", QStringLiteral("lake house in"));
        QVERIFY(!find(full, QStringLiteral("backupStart"))->isEnabled());
        again->setProperty("text", QStringLiteral("lake house in winter"));
        look(QStringLiteral("02-password"), QStringLiteral("backupStart"));

        // The first backup, stopped once.
        say(QStringLiteral("start"), {{{QStringLiteral("started"), true}, {QStringLiteral("backup"), where}}});
        say(QStringLiteral("run"), {{{QStringLiteral("step"), QStringLiteral("copy")}, {QStringLiteral("done"), 117 * GB}, {QStringLiteral("total"), 212 * GB}, {QStringLiteral("now"), QStringLiteral("Pictures/one.jpg")}},
                                    {{QStringLiteral("done"), true}}});
        put(QStringLiteral("run.hold"), "");
        const auto status = [&](const QJsonObject &more) {
            QJsonObject now{{QStringLiteral("backup"), where}, {QStringLiteral("here"), true}, {QStringLiteral("running"), false}, {QStringLiteral("drive"), QStringLiteral("sda1")},
                            {QStringLiteral("label"), QStringLiteral("Samsung T7")}, {QStringLiteral("made"), ago(60)}, {QStringLiteral("device"), QStringLiteral("/dev/sda1")},
                            {QStringLiteral("last"), QJsonObject{{QStringLiteral("time"), ago(0)}, {QStringLiteral("size"), 212 * GB}}}, {QStringLiteral("failed"), QString()},
                            {QStringLiteral("missed"), QJsonArray()}, {QStringLiteral("free"), 616 * GB}, {QStringLiteral("size"), 931 * GB}};
            for (auto it = more.begin(); it != more.end(); ++it)
                now.insert(it.key(), it.value());
            say(QStringLiteral("status"), {now});
        };
        status({});
        QJsonArray dates;
        const QList<std::pair<int, double>> made{{0, 1.4}, {1, 0.31}, {2, 2.1}, {3, 0.62}, {6, 5.8}, {13, 3.3}, {26, 11}, {56, 156}};
        for (const auto &[days, much] : made)
            dates.append(QJsonObject{{QStringLiteral("date"), QStringLiteral("%1aaaaaaa").arg(days)}, {QStringLiteral("time"), ago(days)}, {QStringLiteral("added"), much * GB}, {QStringLiteral("size"), 212 * GB}});
        say(QStringLiteral("dates"), {{{QStringLiteral("dates"), dates}, {QStringLiteral("room"), 184 * GB}}});
        press("backupStart");
        QTRY_COMPARE(backup->stage(), QStringLiteral("running"));
        QTRY_VERIFY(backup->share() > 0.5);
        QCOMPARE(backup->progressWords(), QStringLiteral("117 GB of 212 GB"));
        QVERIFY(h.choreBusy());
        QVERIFY(asked().contains(QStringLiteral("[\"start\", \"/run/media/pat/T7\", \"<lake house in winter\"]")));
        QCOMPARE(backup->parts().first().toMap().value(QStringLiteral("state")).toString(), QStringLiteral("now"));
        QCOMPARE(backup->parts().last().toMap().value(QStringLiteral("state")).toString(), QStringLiteral("done"));
        look(QStringLiteral("03-running"), QStringLiteral("backupStop"));
        press("backupStop");
        QTRY_COMPARE(backup->stage(), QStringLiteral("home"));
        QVERIFY(backup->note().startsWith(QStringLiteral("Stopped.")));
        QFile::remove(folder.filePath(QStringLiteral("run.hold")));
        press("backupNow");
        QTRY_COMPARE(backup->stage(), QStringLiteral("home"));
        QTRY_COMPARE(backup->dates().size(), 8);
        QCOMPARE(heading(), QStringLiteral("Backed up today"));
        look(QStringLiteral("04-home"), QStringLiteral("backupNow"));

        // Safe to unplug, unless something holds the drive.
        say(QStringLiteral("close"), {{{QStringLiteral("error"), QStringLiteral("in-use")}, {QStringLiteral("words"), QStringLiteral("Something is still using the drive. Close what is open from it, then try again.")}}});
        press("backupUnplug");
        QTRY_COMPARE(backup->stage(), QStringLiteral("home"));
        QVERIFY(backup->noteBad());
        say(QStringLiteral("close"), {{{QStringLiteral("closed"), true}}});
        press("backupUnplug");
        QTRY_COMPARE(backup->stage(), QStringLiteral("safe"));
        look(QStringLiteral("05-safe"), QStringLiteral("backupClose"));
        QVERIFY(find(full, QStringLiteral("pageSub"))->property("text").toString().startsWith(QStringLiteral("Your backup from today is on it. ")));
        QCOMPARE(find(full, QStringLiteral("backupNote"))->property("title").toString(), QString());

        // Away, for a while and for long.
        const auto reopen = [&](const QString &stage) {
            backup->close();
            QVERIFY(h.openChore(QStringLiteral("backup")));
            QTRY_COMPARE(backup->stage(), stage);
            QTest::qWait(120);
        };
        drives({});
        status({{QStringLiteral("here"), false}, {QStringLiteral("last"), QJsonObject{{QStringLiteral("time"), ago(3)}, {QStringLiteral("size"), 212 * GB}}}});
        reopen(QStringLiteral("away"));
        QCOMPARE(heading(), QStringLiteral("The drive is away"));
        look(QStringLiteral("06-away"), QStringLiteral("backupClose"));
        status({{QStringLiteral("here"), false}, {QStringLiteral("last"), QJsonObject{{QStringLiteral("time"), ago(19)}, {QStringLiteral("size"), 212 * GB}}}});
        reopen(QStringLiteral("away"));
        QCOMPARE(heading(), QStringLiteral("19 days without a backup"));
        look(QStringLiteral("07-away-long"), QStringLiteral("backupClose"));

        // Pulled out halfway, and back again to carry on.
        status({{QStringLiteral("here"), false}, {QStringLiteral("failed"), QStringLiteral("unplugged")}, {QStringLiteral("reached"), QJsonArray{98 * GB, 212 * GB}},
                {QStringLiteral("last"), QJsonObject{{QStringLiteral("time"), ago(1)}, {QStringLiteral("size"), 212 * GB}}}});
        reopen(QStringLiteral("cut"));
        look(QStringLiteral("08-cut"), QStringLiteral("backupClose"));
        status({{QStringLiteral("failed"), QStringLiteral("unplugged")}, {QStringLiteral("last"), QJsonValue()}});
        reopen(QStringLiteral("cut"));
        look(QStringLiteral("09-cut-here"), QStringLiteral("backupNow"));

        // The power went halfway.
        status({{QStringLiteral("failed"), QStringLiteral("cut")}, {QStringLiteral("last"), QJsonObject{{QStringLiteral("time"), ago(1)}, {QStringLiteral("size"), 212 * GB}}}});
        reopen(QStringLiteral("cut"));
        QCOMPARE(heading(), QStringLiteral("The last backup was cut short"));
        look(QStringLiteral("09b-cut-power"), QStringLiteral("backupNow"));

        // A first one stopped by hand, and the drive put away.
        status({{QStringLiteral("here"), false}, {QStringLiteral("failed"), QStringLiteral("stopped")}, {QStringLiteral("last"), QJsonValue()}});
        reopen(QStringLiteral("cut"));
        QCOMPARE(heading(), QStringLiteral("The first backup isn't finished"));

        // Full: the two oldest dates go, and it backs up.
        status({{QStringLiteral("failed"), QStringLiteral("full")}, {QStringLiteral("free"), 0.3 * GB}, {QStringLiteral("last"), QJsonObject{{QStringLiteral("time"), ago(1)}, {QStringLiteral("size"), 212 * GB}}}});
        reopen(QStringLiteral("full"));
        QTRY_COMPARE(backup->oldest().size(), 2);
        look(QStringLiteral("10-full"), QStringLiteral("backupRoom"));
        say(QStringLiteral("remove"), {{{QStringLiteral("removed"), 2}}});
        status({});
        press("backupRoom");
        QTRY_COMPARE(backup->stage(), QStringLiteral("home"));
        QVERIFY(asked().contains(QStringLiteral("[\"remove\", \"26aaaaaaa\", \"56aaaaaaa\"]")));

        // What stops the daily one and has no screen of its own is said, as it
        // is by the notice that opens the card. Health check's row opens it too.
        status({{QStringLiteral("failed"), QStringLiteral("read-only")}, {QStringLiteral("why"), QStringLiteral("The drive can only be read, not written to.")},
                {QStringLiteral("last"), QJsonObject{{QStringLiteral("time"), ago(2)}, {QStringLiteral("size"), 212 * GB}}}});
        backup->close();
        h.healthCheck()->setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/chores/health-look.txt'"));
        core::BackupLook kept;
        kept.known = true;
        kept.drive = QStringLiteral("Samsung T7");
        kept.last = QDateTime::currentDateTime().addDays(-2);
        kept.failed = QStringLiteral("read-only");
        h.healthCheck()->setBackupLook([kept] { return HealthCheck::backupSection(core::judge(kept, QDateTime::currentDateTime())); });
        QVERIFY(h.openChore(QStringLiteral("health")));
        window->show();
        QTRY_VERIFY(find(full, QStringLiteral("health-backup")));
        QTest::qWait(300);
        shoot(full, QStringLiteral("61-backup-in-health"));
        QMetaObject::invokeMethod(find(full, QStringLiteral("health-backup")), "clicked");
        QTRY_COMPARE(backup->stage(), QStringLiteral("home"));
        QCOMPARE(find(full, QStringLiteral("backupNote"))->property("title").toString(),
                 QStringLiteral("The last try didn't finish. The drive can only be read, not written to."));
        look(QStringLiteral("10b-read-only"), QStringLiteral("backupNow"));
        // Still said once the drive may come out, with the day of what is on it.
        press("backupUnplug");
        QTRY_COMPARE(backup->stage(), QStringLiteral("safe"));
        QCOMPARE(find(full, QStringLiteral("backupNote"))->property("title").toString(),
                 QStringLiteral("The last try didn't finish. The drive can only be read, not written to."));
        look(QStringLiteral("10c-safe-old"), QStringLiteral("backupClose"));
        reopen(QStringLiteral("home"));

        // Damaged: which files, and another drive in place of it.
        QJsonArray lost;
        for (int i = 1; i < 12; ++i)
            lost.append(QJsonObject{{QStringLiteral("path"), QStringLiteral("Pictures/Harbor/IMG_22%1.jpg").arg(i, 2, 10, QLatin1Char('0'))}, {QStringLiteral("time"), ago(26)}});
        say(QStringLiteral("check"), {{{QStringLiteral("error"), QStringLiteral("damaged")}, {QStringLiteral("words"), QStringLiteral("Part of the backup is damaged.")}}});
        status({{QStringLiteral("sound"), false}, {QStringLiteral("lost"), lost}});
        press("backupCheck");
        QTRY_COMPARE(backup->stage(), QStringLiteral("damaged"));
        look(QStringLiteral("11-damaged"), QStringLiteral("backupAnother"));
        drives({t7, shut, small});
        press("backupAnother");
        QTRY_COMPARE(backup->stage(), QStringLiteral("none"));
        QCOMPARE(backup->drives().size(), 2);
        look(QStringLiteral("12-another"), QStringLiteral("backupUse"));
        // Going back leaves the one there is.
        status({});
        press("backupBack");
        QTRY_COMPARE(backup->stage(), QStringLiteral("home"));
        QVERIFY(!asked().contains(QStringLiteral("instead")));

        // Stopping for good: back out of it, keep what is on the drive, or
        // delete it, which has to be picked first.
        press("backupEndHome");
        QTRY_COMPARE(backup->stage(), QStringLiteral("ending"));
        look(QStringLiteral("12b-ending"), QStringLiteral("backupEnd"));
        press("backupBack");
        QTRY_COMPARE(backup->stage(), QStringLiteral("home"));
        QVERIFY(!asked().contains(QStringLiteral("[\"stop\"")));
        const auto stopFor = [&](bool wipe) {
            say(QStringLiteral("stop"), {{{QStringLiteral("stopped"), true}}});
            backup->askToEnd();
            QTRY_COMPARE(backup->stage(), QStringLiteral("ending"));
            if (wipe) {
                QMetaObject::invokeMethod(find(full, QStringLiteral("backupEndDelete")), "clicked");
                look(QStringLiteral("12c-ending-delete"), QStringLiteral("backupEnd"));
            }
            press("backupEnd");
            QTRY_COMPARE(backup->stage(), QStringLiteral("none"));
            QCOMPARE(asked().contains(QStringLiteral("[\"stop\", \"delete\"]")), wipe);
            QVERIFY(backup->note().contains(wipe ? QStringLiteral("is deleted") : QStringLiteral("its password still opens it")));
        };
        stopFor(false);
        status({});
        backup->close();
        QVERIFY(h.openChore(QStringLiteral("backup")));
        QTRY_COMPARE(backup->stage(), QStringLiteral("home"));
        stopFor(true);
        look(QStringLiteral("12d-stopped"), QStringLiteral("backupUse"));
        status({});
        backup->close();
        QVERIFY(h.openChore(QStringLiteral("backup")));
        QTRY_COMPARE(backup->stage(), QStringLiteral("home"));

        // Files back: a folder opened, one thing in it left out.
        const auto item = [GB](const char *name, bool isFolder, double much = 0) {
            return QJsonObject{{QStringLiteral("name"), QLatin1String(name)}, {QStringLiteral("kind"), isFolder ? QStringLiteral("dir") : QStringLiteral("file")},
                               {QStringLiteral("size"), much * GB}, {QStringLiteral("changed"), QStringLiteral("2026-11-02T10:00:00.123456789+01:00")}};
        };
        say(QStringLiteral("look"), {{{QStringLiteral("items"), QJsonArray{item("Pictures", true), item("Videos", true), item("Documents", true), item("Music", true), item(".config", true), item(".ssh", true)}}}});
        say(QStringLiteral("look-inside"), {{{QStringLiteral("items"), QJsonArray{item("Lease.pdf", false, 0.0012), item("Taxes", true), item("letter.odt", false, 0.00005)}}}});
        QJsonArray weighed = parts;
        weighed.removeAt(2);
        weighed.append(part(".config", 900, 25, 0));
        weighed.append(part(".ssh", 3, 0.0001, 0));
        say(QStringLiteral("weigh"), {{{QStringLiteral("items"), weighed}}});
        QTRY_VERIFY(!backup->dates().isEmpty());
        QTest::qWait(50);
        press("date-0aaaaaaa");
        QTRY_COMPARE(backup->stage(), QStringLiteral("pick"));
        QTRY_COMPARE(backup->chosenSize(), QStringLiteral("180 GB"));
        backup->lookInside(QStringLiteral("Documents"));
        QTRY_COMPARE(backup->items().size(), 8);
        backup->toggle(QStringLiteral("Documents/Taxes"));
        QCOMPARE(backup->chosenSize(), QStringLiteral("166 GB"));
        look(QStringLiteral("13-pick"), QStringLiteral("backupBring"));
        backup->toggle(QStringLiteral("Documents/Taxes"));
        QCOMPARE(backup->chosenSize(), QStringLiteral("180 GB"));
        for (const char *one : {"Pictures", "Videos", "Music", "Documents/Taxes"})
            backup->toggle(QLatin1String(one));
        say(QStringLiteral("restore"), {{{QStringLiteral("step"), QStringLiteral("bring")}, {QStringLiteral("done"), 40 * GB}, {QStringLiteral("total"), 166 * GB}},
                                        {{QStringLiteral("done"), true}, {QStringLiteral("id"), QStringLiteral("one")}, {QStringLiteral("brought"), 2}, {QStringLiteral("aside"), QString()}, {QStringLiteral("missing"), QJsonArray()},
                                         {QStringLiteral("beside"), QJsonArray{QStringLiteral("Documents/letter (from backup 26 Dec 2026).odt")}}}});
        put(QStringLiteral("restore.hold"), "");
        press("backupBring");
        QTRY_VERIFY(backup->share() > 0.2);
        look(QStringLiteral("14-bringing"), QStringLiteral("backupStop"));
        QFile::remove(folder.filePath(QStringLiteral("restore.hold")));
        QTRY_COMPARE(backup->stage(), QStringLiteral("back"));
        QVERIFY(asked().contains(QStringLiteral("\"0aaaaaaa\", \"Documents/Lease.pdf\", \"Documents/letter.odt\"]")));
        look(QStringLiteral("15-back"), QStringLiteral("backupDone"));
        say(QStringLiteral("undo"), {{{QStringLiteral("undone"), 2}, {QStringLiteral("kept"), QJsonArray()}}});
        press("backupUndo");
        QTRY_COMPARE(backup->stage(), QStringLiteral("pick"));

        // A new computer: a wrong password, the right one, and the backup
        // carried on from here.
        t7.insert(QStringLiteral("backups"), QJsonArray{QStringLiteral("pat on lakehouse")});
        drives({t7});
        say(QStringLiteral("status"), {{{QStringLiteral("backup"), QJsonValue()}}});
        say(QStringLiteral("find"), {{{QStringLiteral("backups"), QJsonArray{QJsonObject{{QStringLiteral("person"), QStringLiteral("pat")}, {QStringLiteral("computer"), QStringLiteral("lakehouse")}, {QStringLiteral("last"), ago(0)}, {QStringLiteral("backup"), where}}}}}});
        put(QStringLiteral("dates.password"), "lake house in winter");
        reopen(QStringLiteral("found"));
        look(QStringLiteral("16-found"), QStringLiteral("backupGet"));
        QCOMPARE(backup->backups().size(), 1);

        // Two people's on one drive, and one on another: each can be picked,
        // the newest first.
        const auto backedUp = [&ago](const char *person, const char *computer, const QJsonValue &last, const QString &at) {
            return QJsonObject{{QStringLiteral("person"), QLatin1String(person)}, {QStringLiteral("computer"), QLatin1String(computer)},
                               {QStringLiteral("last"), last}, {QStringLiteral("backup"), at}};
        };
        const QString sams = on + QStringLiteral("/Backups/sam on oldpc");
        say(QStringLiteral("find"), {{{QStringLiteral("backups"), QJsonArray{backedUp("sam", "oldpc", ago(40), sams), backedUp("pat", "lakehouse", ago(0), where)}}}});
        reopen(QStringLiteral("found"));
        QCOMPARE(backup->foundName(), QStringLiteral("pat on lakehouse"));
        QCOMPARE(backup->backups().size(), 2);
        QCOMPARE(find(full, QStringLiteral("found-0"))->property("ticked").toInt(), 2);
        QMetaObject::invokeMethod(find(full, QStringLiteral("found-1")), "clicked");
        QCOMPARE(find(full, QStringLiteral("found-0"))->property("ticked").toInt(), 0);
        QCOMPARE(find(full, QStringLiteral("found-1"))->property("ticked").toInt(), 2);
        look(QStringLiteral("16b-found-two"), QStringLiteral("backupGet"));
        press("backupGet");
        QCOMPARE(backup->foundName(), QStringLiteral("sam on oldpc"));
        backup->open(QStringLiteral("not it"));
        QTRY_COMPARE(backup->wrong(), 1);
        QVERIFY2(asked().contains(QStringLiteral("sam on oldpc\", \"<not it\"]")), qPrintable(asked().right(400)));

        // With a backup of this computer's own, the others stay in reach.
        status({});
        reopen(QStringLiteral("home"));
        QTRY_COMPARE(backup->backups().size(), 1);
        QCOMPARE(backup->foundName(), QStringLiteral("sam on oldpc"));
        look(QStringLiteral("16c-home-another"), QStringLiteral("backupNow"));
        QMetaObject::invokeMethod(find(full, QStringLiteral("backupOthers")), "clicked");
        QTRY_COMPARE(backup->stage(), QStringLiteral("found"));
        look(QStringLiteral("16d-another"), QStringLiteral("backupGet"));
        press("backupGet");
        backup->open(QStringLiteral("lake house in winter"));
        QTRY_COMPARE(backup->stage(), QStringLiteral("pick"));
        // A folder here that can't be written to is named.
        say(QStringLiteral("restore"), {{{QStringLiteral("done"), true}, {QStringLiteral("id"), QStringLiteral("one")}, {QStringLiteral("brought"), 2}, {QStringLiteral("aside"), QString()},
                                         {QStringLiteral("missing"), QJsonArray()}, {QStringLiteral("beside"), QJsonArray()},
                                         {QStringLiteral("shut"), QJsonArray{QStringLiteral("Videos/a.mp4"), QStringLiteral("Videos/b.mp4"), QStringLiteral("Music/old/c.ogg")}}}});
        press("backupBring");
        QTRY_COMPARE(backup->stage(), QStringLiteral("back"));
        QCOMPARE(backup->shut(), (QStringList{QStringLiteral("Videos"), QStringLiteral("Music/old")}));
        QVERIFY(find(full, QStringLiteral("backupShut"))->isVisible());
        // It isn't asked to take the place of the one there is.
        QVERIFY(!find(full, QStringLiteral("backupKeep"))->isVisible());
        look(QStringLiteral("16e-back-locked"), QStringLiteral("backupDone"));
        say(QStringLiteral("restore"), {{{QStringLiteral("done"), true}, {QStringLiteral("id"), QStringLiteral("one")}, {QStringLiteral("brought"), 2}, {QStringLiteral("aside"), QString()},
                                         {QStringLiteral("missing"), QJsonArray()}, {QStringLiteral("beside"), QJsonArray{QStringLiteral("Documents/letter (from backup 26 Dec 2026).odt")}}}});

        say(QStringLiteral("status"), {{{QStringLiteral("backup"), QJsonValue()}}});
        say(QStringLiteral("find"), {{{QStringLiteral("backups"), QJsonArray{backedUp("pat", "lakehouse", ago(0), where)}}}});
        reopen(QStringLiteral("found"));
        press("backupGet");
        find(full, QStringLiteral("backupSecret"))->setProperty("text", QStringLiteral("lakehouse"));
        press("backupOpen");
        QTRY_COMPARE(backup->wrong(), 1);
        QCOMPARE(backup->stage(), QStringLiteral("open"));
        look(QStringLiteral("17-wrong"), QStringLiteral("backupOpen"));
        find(full, QStringLiteral("backupSecret"))->setProperty("text", QStringLiteral("lake house in winter"));
        press("backupOpen");
        QTRY_COMPARE(backup->stage(), QStringLiteral("pick"));
        // Everything, the apps' settings too, on a new computer.
        QCOMPARE(backup->items().last().toMap().value(QStringLiteral("ticked")).toInt(), 2);
        look(QStringLiteral("18-pick-new"), QStringLiteral("backupBring"));
        press("backupBring");
        QTRY_COMPARE(backup->stage(), QStringLiteral("back"));
        say(QStringLiteral("use"), {{{QStringLiteral("started"), true}}});
        press("backupKeep");
        QTRY_VERIFY(backup->kept());
        look(QStringLiteral("19-back-new"), QStringLiteral("backupDone"));
        press("backupDone");
        QTRY_VERIFY(h.chore().isEmpty());

        // Set up by the daily timer's own run: watched, not stopped.
        status({{QStringLiteral("running"), true}});
        reopen(QStringLiteral("running"));
        QVERIFY(!h.choreBusy());
        look(QStringLiteral("20-by-itself"), QStringLiteral("backupClose"));
        status({});
        QTRY_COMPARE_WITH_TIMEOUT(backup->stage(), QStringLiteral("home"), 5000);
        press("backupNewPassword");
        QCOMPARE(backup->stage(), QStringLiteral("change"));
        look(QStringLiteral("21-change"), QStringLiteral("backupChange"));

        // A look at a slow drive never holds the window.
        backup->back();
        QTRY_COMPARE(backup->stage(), QStringLiteral("home"));
        put(QStringLiteral("status.hold"), "");
        backup->close();
        QVERIFY(h.openChore(QStringLiteral("backup")));
        QCOMPARE(backup->stage(), QStringLiteral("looking"));
        QVERIFY(backup->canClose());
        backup->close();
        QCOMPARE(backup->stage(), QString());
    }

    void reportAProblemSaysWhenItCouldNotBeWritten()
    {
        QTemporaryDir store;
        Helpers h(store.path());
        ProblemReport *report = h.problemReport();
        report->setProgram(QStringLiteral("/bin/false"));
        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, h));
        QVERIFY(window);
        QVERIFY(h.openChore(QStringLiteral("report")));
        report->setWords(QStringLiteral("No sound"));
        window->show();
        window->setGeometry(0, 0, 560, 680);
        QQuickWindow *full = window.get();
        QVERIFY(QTest::qWaitForWindowExposed(full));
        report->write();
        QTRY_COMPARE(report->stage(), QStringLiteral("failed"));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        QCOMPARE(find(full, QStringLiteral("pageHeading"))->property("text").toString(), QStringLiteral("The report couldn't be written"));
        QCOMPARE(find(full, QStringLiteral("reportWords"))->property("text").toString(), QStringLiteral("No sound"));
        shoot(full, QStringLiteral("61-report-not-written"));
    }

    // A picture's file holds each of its parts by name, and what only stands
    // there in one season goes with that season alone.
    void aPictureIsMadeOfItsParts()
    {
        QTemporaryDir folder;
        QFile file(folder.filePath(QStringLiteral("room.svg")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("<svg viewBox=\"0 0 10 10\"><g id=\"back\"><rect fill=\"var(--s1)\"/><path class=\"winter\"/></g>"
                   "<g id=\"front\"><g><circle r=\"2\"/></g></g></svg>");
        file.close();
        SceneHost host;
        QCOMPARE(host.part(file.fileName(), QStringLiteral("back"), QStringLiteral("winter")), QStringLiteral("<rect fill=\"{s1}\"/><path />"));
        QCOMPARE(host.part(file.fileName(), QStringLiteral("back"), QStringLiteral("summer")),
                 QStringLiteral("<rect fill=\"{s1}\"/><path display=\"none\"/>"));
        QCOMPARE(host.part(file.fileName(), QStringLiteral("front"), QStringLiteral("summer")), QStringLiteral("<g><circle r=\"2\"/></g>"));
    }

    void theUpdateCardShowsEachStep()
    {
        QTemporaryDir store;
        Helpers h(store.path());
        SystemUpdate *update = h.systemUpdate();
        update->setElevate({});
        update->setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look.txt'"));
        // Slowed so the card can be seen partway.
        update->setAdmin(adminStandIn(QStringLiteral("echo split-rock-pre=41; head -n 22 '" FIXTURES_DIR "/update/update.out'; "
                                               "sleep 1.2; tail -n +23 '" FIXTURES_DIR "/update/update.out'; "
                                               "echo split-rock-post=42")));
        update->setAppsScript(QStringLiteral("echo Updating apps"));
        update->setAfterScript(QStringLiteral("printf '@@ kernel\\nrestart\\n@@ settings\\n/etc/pacman.conf.pacnew\\n@@ failed\\n@@ end\\n'"));
        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, h));
        QVERIFY(window);
        QVERIFY(h.openChore(QStringLiteral("update")));
        window->show();
        window->setGeometry(0, 0, 560, 800);
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
        QQuickWindow *full = window.get();
        QTRY_COMPARE(update->stage(), QStringLiteral("ready"));
        QTRY_VERIFY(find(full, QStringLiteral("updateCard")));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("21-update-ready"));
        QQuickItem *button = find(full, QStringLiteral("updateButton"));
        QVERIFY(button && button->isVisible() && button->isEnabled());

        // Every package is on the card before anything installs.
        QVERIFY(isShown(full, QStringLiteral("updateList")));

        QMetaObject::invokeMethod(button, "clicked");
        // Plasma moves a step under Shuffle: the card asks once more.
        QCOMPARE(update->stage(), QStringLiteral("confirming"));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("21b-update-confirming"));
        QQuickItem *anyway = find(full, QStringLiteral("updateAnyway"));
        QVERIFY(anyway && anyway->isVisible());
        // Whole and in reach whatever the window's height, before any scroll
        // and after one to the end.
        QQuickItem *scroller = scrollerOf(full, QStringLiteral("updateCard"));
        QVERIFY(scroller);
        for (const QSize size : {QSize(560, 800), QSize(560, 680), QSize(360, 360), QSize(420, 500), QSize(560, 1200)}) {
            window->setGeometry(0, 0, size.width(), size.height());
            settle();
            const qreal end = std::max(0.0, scroller->property("contentHeight").toReal() - size.height());
            for (const qreal at : {0.0, end}) {
                scroller->setProperty("contentY", at);
                const QRectF drawn = anyway->mapRectToScene(QRectF(0, 0, anyway->width(), anyway->height()));
                QVERIFY2(QRectF(QPointF(0, 0), size).contains(drawn),
                         qPrintable(QStringLiteral("%1x%2 at %3: %4..%5").arg(size.width()).arg(size.height())
                                        .arg(at).arg(drawn.top()).arg(drawn.bottom())));
                shoot(full, QStringLiteral("21c-update-confirming-%1x%2%3").arg(size.width()).arg(size.height())
                                .arg(at > 0 ? QStringLiteral("-end") : QString()));
            }
        }
        scroller->setProperty("contentY", 0);
        window->setGeometry(0, 0, 560, 800);
        settle();
        QMetaObject::invokeMethod(anyway, "clicked");
        QTRY_COMPARE(update->stage(), QStringLiteral("updating"));
        QTRY_VERIFY(update->done() >= 2);
        settle();
        QVERIFY(isShown(full, QStringLiteral("updateProgress")));
        shoot(full, QStringLiteral("22-update-running"));

        QTRY_COMPARE_WITH_TIMEOUT(update->stage(), QStringLiteral("done"), 10000);
        settle();
        QVERIFY(isShown(full, QStringLiteral("restartButton")));
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("23-update-done"));
        update->close();
        QTRY_VERIFY(!full->isVisible());
    }
    // The lists couldn't be fetched: the card says so and offers another
    // try, with no word that anything is up to date.
    void theUpdateCardSaysItCouldNotCheck()
    {
        QTemporaryDir store;
        Helpers h(store.path());
        SystemUpdate *update = h.systemUpdate();
        update->setElevate({});
        update->setLookScript(QStringLiteral("printf '@@ system\\n@@ unfetched\\n@@ community\\n@@ end\\n'"));
        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, h));
        QVERIFY(window);
        QVERIFY(h.openChore(QStringLiteral("update")));
        window->show();
        window->setGeometry(0, 0, 560, 800);
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
        QQuickWindow *full = window.get();
        QTRY_COMPARE(update->stage(), QStringLiteral("unfetched"));
        settle();
        QCOMPARE(find(full, QStringLiteral("updateHeading"))->property("text").toString(),
                 QStringLiteral("Couldn't check for updates"));
        QVERIFY(!isShown(full, QStringLiteral("updateButton")));
        QVERIFY(isShown(full, QStringLiteral("updateAgain")));
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("23c-update-unfetched"));
        update->setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look.txt'"));
        QMetaObject::invokeMethod(find(full, QStringLiteral("updateAgain")), "clicked");
        QTRY_COMPARE(update->stage(), QStringLiteral("ready"));
        update->close();
    }

    // The card stopped waiting but the update goes on in the register: said
    // calmly, with no Try again.
    // No restore point could be taken: nothing changed, and the card asks
    // whether to repair them or go on without one.
    void aCardAsksWhenNoRestorePointCanBeTaken()
    {
        QTemporaryDir store;
        const QString fixed = store.filePath(QStringLiteral("fixed"));
        const QString jobs = store.filePath(QStringLiteral("jobs"));
        Helpers h(store.path());
        SystemUpdate *update = h.systemUpdate();
        update->setElevate({});
        update->setTakesPoints(true);
        update->setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look.txt'"));
        update->setAdmin(adminStandIn(QStringLiteral(
            "echo \"$1 $3\" >> '%2'\n"
            "[ \"$1\" = restore-repair ] && { sleep 0.6; touch '%1'; exit 0; }\n"
            "[ \"$3\" = 0 ] || [ -e '%1' ] || { echo 'split-rock-admin: refused: no restore point (broken): IO Error'; exit 2; }\n"
            "echo 'upgrading firefox...'").arg(fixed, jobs)));
        update->setAppsScript(QStringLiteral("echo Updating apps"));
        update->setAfterScript(QStringLiteral("printf '@@ end\\n'"));
        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, h));
        QVERIFY(window);
        QVERIFY(h.openChore(QStringLiteral("update")));
        window->show();
        window->setGeometry(0, 0, 560, 800);
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
        QQuickWindow *full = window.get();
        const auto tap = [full](const char *name) {
            QQuickItem *pill = find(full, QString::fromLatin1(name));
            if (!pill || !pill->isVisible())
                return false;
            return QMetaObject::invokeMethod(pill, "clicked");
        };
        const auto shown = [full](const char *name) {
            QQuickItem *item = find(full, QString::fromLatin1(name));
            return item && item->isVisible();
        };
        const auto start = [&] {
            update->check();
            QTRY_COMPARE(update->stage(), QStringLiteral("ready"));
            update->start();
            update->confirm();
            QTRY_COMPARE_WITH_TIMEOUT(update->stage(), QStringLiteral("failed"), 10000);
        };
        start();
        QCOMPARE(update->pointsState(), QStringLiteral("failed"));
        QCOMPARE(find(full, QStringLiteral("updateHeading"))->property("text").toString(),
                 QStringLiteral("No restore point could be taken"));
        QVERIFY(!shown("updateAgain"));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("23c-update-no-restore-point"));

        // Without one: that update alone, and the next asks again.
        QVERIFY(tap("pointsWithout"));
        QTRY_COMPARE_WITH_TIMEOUT(update->stage(), QStringLiteral("done"), 10000);
        QCOMPARE(update->pointsState(), QString());
        start();
        QCOMPARE(update->pointsState(), QStringLiteral("failed"));

        // Repaired, then the same update with one.
        QVERIFY(tap("pointsRepair"));
        QVERIFY(update->busy());
        settle();
        shoot(full, QStringLiteral("23d-update-repairing"));
        QTRY_COMPARE_WITH_TIMEOUT(update->pointsState(), QStringLiteral("repaired"), 10000);
        QVERIFY(!shown("pointsWithout") && !shown("pointsRepair"));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("23e-update-repaired"));
        QVERIFY(tap("pointsAgain"));
        QTRY_COMPARE_WITH_TIMEOUT(update->stage(), QStringLiteral("done"), 10000);
        QFile log(jobs);
        QVERIFY(log.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(log.readAll()), QStringLiteral("update 1\nupdate 0\nupdate 1\nrestore-repair \nupdate 1\n"));
        update->close();

        // Restore points' own card offers the repair, with nothing to go on
        // with.
        QFile::remove(fixed);
        RestorePoints *restore = h.restorePoints();
        restore->setElevate({});
        restore->setAdmin(adminStandIn(QStringLiteral("exit 2")));
        restore->setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/chores/restore-look.txt'; printf '@@ stopped\\ngone\\n@@ end\\n'"));
        QVERIFY(h.openChore(QStringLiteral("restore")));
        QTRY_COMPARE(restore->stage(), QStringLiteral("ready"));
        QTRY_VERIFY(shown("restoreStopped"));
        QVERIFY(!shown("pointsWithout"));
        full->setGeometry(0, 0, 560, 1000);
        settle();
        shoot(full, QStringLiteral("23f-restore-stopped"));
        QVERIFY(tap("pointsRepair"));
        QTRY_COMPARE(restore->pointsState(), QStringLiteral("unrepaired"));
        restore->close();

        // inputOS starts one by itself: Start it in the place of Restart now.
        full->setGeometry(0, 0, 1000, 1000);
        restore->setLookScript(QStringLiteral("sed 's/^@@ menu$/@@ menu\\ninputos\\ninto/' '" FIXTURES_DIR "/chores/restore-look.txt'"));
        QVERIFY(h.openChore(QStringLiteral("restore")));
        QTRY_COMPARE(restore->stage(), QStringLiteral("ready"));
        restore->choose(311);
        settle();
        QVERIFY(shown("restoreStart") && !shown("restoreRestart"));
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("23o-restore-start"));
        restore->close();

        // Started from one: Keep this, then only the restart is left.
        restore->setLookScript(QStringLiteral("printf '@@ snapper\\n@@ list\\n@@ menu\\nlimine\\n@@ root\\nsubvol=/@snapshots/7/snapshot\\n"
                                              "@@ inside\\n7\\n@@ home\\n@@ tools\\nlimine-snapper-restore\\n@@ end\\n'"));
        restore->setAdmin(adminStandIn(QStringLiteral("sleep 3; exit 3")));
        QVERIFY(h.openChore(QStringLiteral("restore")));
        QTRY_COMPARE(restore->stage(), QStringLiteral("booted"));
        settle();
        shoot(full, QStringLiteral("23g-restore-booted"));
        QVERIFY(tap("restoreKeep"));
        QTRY_COMPARE(restore->stage(), QStringLiteral("keeping"));
        settle();
        shoot(full, QStringLiteral("23h-restore-keeping"));
        QTRY_VERIFY(shown("restoreKeepTool"));
        QVERIFY(!shown("restoreKeep"));
        settle();
        shoot(full, QStringLiteral("23i-restore-not-kept"));
        restore->close();
        restore->setAdmin(adminStandIn(QStringLiteral("echo split-rock-kept=7")));
        QVERIFY(h.openChore(QStringLiteral("restore")));
        QTRY_VERIFY(shown("restoreKeep"));
        QVERIFY(tap("restoreKeep"));
        QTRY_COMPARE(restore->stage(), QStringLiteral("kept"));
        QVERIFY(shown("restoreRestart"));
        settle();
        shoot(full, QStringLiteral("23j-restore-kept"));
        restore->close();

        // snapper itself broken: that is said, and never that there are none.
        const QString broken = QStringLiteral("printf '@@ snapper\\nyes\\n@@ list\\nsnapper: error while loading shared libraries\\n"
                                              "@@ menu\\nlimine\\n%1@@ end\\n'");
        restore->setLookScript(broken.arg(QString()));
        QVERIFY(h.openChore(QStringLiteral("restore")));
        QTRY_COMPARE(restore->stage(), QStringLiteral("unreadable"));
        QVERIFY(shown("restoreAgain"));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("23k-restore-unreadable"));
        restore->close();
        // After a power cut on inputOS: a restart goes back by itself.
        restore->setLookScript(broken.arg(QStringLiteral("@@ returns\\n8\\n")));
        QVERIFY(h.openChore(QStringLiteral("restore")));
        QTRY_COMPARE(restore->stage(), QStringLiteral("returns"));
        QVERIFY(shown("restoreRestart") && !shown("restoreAll"));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("23l-restore-returns"));
        restore->close();
        // The list still reads: it is a press away.
        restore->setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/chores/restore-look.txt'; printf '@@ returns\\n8\\n@@ end\\n'"));
        QVERIFY(h.openChore(QStringLiteral("restore")));
        QTRY_VERIFY(shown("restoreAll"));
        QVERIFY(tap("restoreAll"));
        QTRY_COMPARE(restore->stage(), QStringLiteral("ready"));
        restore->close();
        // And in it, nothing says a restart comes back to how it was.
        restore->setLookScript(QStringLiteral("printf '@@ snapper\\n@@ list\\n@@ menu\\nlimine\\n@@ root\\nsubvol=/@snapshots/8/snapshot\\n"
                                              "@@ inside\\n8\\n@@ returns\\n8\\n@@ tools\\nlimine-snapper-restore\\n@@ end\\n'"));
        QVERIFY(h.openChore(QStringLiteral("restore")));
        QTRY_COMPARE(restore->stage(), QStringLiteral("booted"));
        QVERIFY(shown("restoreKeep") && !shown("restoreNormally"));
        settle();
        shoot(full, QStringLiteral("23m-restore-booted-after-cut"));
        restore->close();
        // Update says the same.
        update->setLookScript(QStringLiteral("printf '@@ system\\n@@ snapshots\\nyes\\n@@ halfway\\nboost-libs-1.92.0-1\\n@@ returns\\n8\\n"
                                             "@@ community\\n@@ apps\\n@@ news\\n@@ end\\n'"));
        QVERIFY(h.openChore(QStringLiteral("update")));
        QTRY_COMPARE(update->stage(), QStringLiteral("cutoff"));
        QVERIFY(shown("restartButton") && !shown("updateCutOff"));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("23n-update-returns"));
        update->close();
    }

    void theUpdateCardSaysAChangeCarriesOn()
    {
        QTemporaryDir store;
        QTemporaryDir bin;
        const QString client = bin.filePath(QStringLiteral("split-rock-register"));
        QFile script(client);
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("#!/bin/sh\necho 'upgrading firefox...'\necho 'Still running: it carries on by itself.'\nexit 124\n");
        script.close();
        script.setPermissions(script.permissions() | QFileDevice::ExeOwner);
        Helpers h(store.path());
        SystemUpdate *update = h.systemUpdate();
        update->setElevate({});
        update->setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look.txt'"));
        // Two words: a stand-in the test owns, which the trust check would refuse alone.
        update->setRegister({client, QStringLiteral("--stand-in")}, {QStringLiteral("update")});
        update->setAppsScript(QStringLiteral("echo Updating apps"));
        update->setAfterScript(QStringLiteral("printf '@@ end\\n'"));
        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, h));
        QVERIFY(window);
        QVERIFY(h.openChore(QStringLiteral("update")));
        window->show();
        window->setGeometry(0, 0, 560, 800);
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
        QQuickWindow *full = window.get();
        QTRY_COMPARE(update->stage(), QStringLiteral("ready"));
        QMetaObject::invokeMethod(find(full, QStringLiteral("updateButton")), "clicked");
        if (update->stage() == QLatin1String("confirming"))
            QMetaObject::invokeMethod(find(full, QStringLiteral("updateAnyway")), "clicked");
        QTRY_COMPARE_WITH_TIMEOUT(update->stage(), QStringLiteral("failed"), 10000);
        QVERIFY2(update->carryingOn(), qPrintable(update->log()));
        QCOMPARE(find(full, QStringLiteral("updateHeading"))->property("text").toString(),
                 QStringLiteral("The update carries on by itself"));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("23b-update-carries-on"));
        update->close();
    }

    // Part of the update held back: what waits and what can go ahead, then
    // the rest, then what still waits.
    void theUpdateCardSaysWhatIsHeld()
    {
        for (const bool restOk : {true, false}) {
            QTemporaryDir store;
            Helpers h(store.path());
            SystemUpdate *update = h.systemUpdate();
            update->setElevate({});
            update->setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look-held.txt'"));
            update->setRestScript(restOk ? QStringLiteral("printf 'firefox 144.0-1 70254592\\nlinux-cachyos 6.17.2-1 157286400\\npython 3.13.8-1 0\\n'")
                                         : QStringLiteral("exit 1"));
            update->setAdmin(adminStandIn(QStringLiteral("echo split-rock-pre=41; echo 'upgrading firefox...'; echo split-rock-post=42")));
            update->setAppsScript(QStringLiteral("echo Updating apps"));
            update->setAfterScript(QStringLiteral("printf '@@ end\\n'"));
            QQmlApplicationEngine engine;
            std::unique_ptr<QQuickWindow> window(open(engine, h));
            QVERIFY(window);
            QVERIFY(h.openChore(QStringLiteral("update")));
            window->show();
            window->setGeometry(0, 0, 560, 800);
            QVERIFY(QTest::qWaitForWindowExposed(window.get()));
            QQuickWindow *full = window.get();
            QTRY_COMPARE(update->stage(), QStringLiteral("ready"));
            QTRY_VERIFY(find(full, QStringLiteral("updateCard")));
            settle();
            QVERIFY(overflowing(full).isEmpty());
            shoot(full, restOk ? QStringLiteral("24-update-held") : QStringLiteral("24b-update-held-apps"));
            QVERIFY(!isShown(full, QStringLiteral("updateButton")));
            QVERIFY(find(full, QStringLiteral("updateWaiting")));
            QVERIFY(isShown(full, QStringLiteral("updateHeldNote")));
            QCOMPARE(isShown(full, QStringLiteral("updateRest")), restOk);
            QQuickItem *apps = find(full, QStringLiteral("updateApps"));
            QVERIFY(apps && apps->isVisible());
            if (!restOk) {
                update->close();
                continue;
            }
            QMetaObject::invokeMethod(find(full, QStringLiteral("updateRest")), "clicked");
            QTRY_COMPARE_WITH_TIMEOUT(update->stage(), QStringLiteral("done"), 10000);
            settle();
            QVERIFY(isShown(full, QStringLiteral("updateStillWaiting")));
            QVERIFY(overflowing(full).isEmpty());
            shoot(full, QStringLiteral("25-update-held-done"));
            update->close();
        }
    }
    // Core opens Free up space on its own: an ordinary window with the
    // Helper in it.
    void aHelperOpensOnItsOwn()
    {
        QTemporaryDir store;
        Helpers c(store.path());
        const QString chores = QStringLiteral(FIXTURES_DIR "/chores/");
        SpaceCleanup *space = c.spaceCleanup();
        space->setElevate({});
        space->setLookScript(QStringLiteral("cat '") + chores + QStringLiteral("space-look.txt'"));
        space->setYoursScript(QStringLiteral("cat '") + chores + QStringLiteral("yours-look.txt'"));
        space->setReport({});

        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, c));
        QVERIFY(window);

        QVERIFY(c.openChore(QStringLiteral("space")));
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
        QCOMPARE(window->title(), QStringLiteral("Free up space"));
        QTRY_COMPARE(space->stage(), QStringLiteral("ready"));
        QTRY_VERIFY(isShown(window.get(), QStringLiteral("spaceCard")));
        // Once it has looked, the window's name carries the card's one fact,
        // which Shuffle's Context Bar shows beside the name.
        QCOMPARE(window->title(), QStringLiteral("Free up space · 46 GB free"));
        settle();
        QVERIFY(overflowing(window.get()).isEmpty());
        shoot(window.get(), QStringLiteral("60-space-on-its-own"));

        // Not now closes the card, and the window with it.
        QMetaObject::invokeMethod(find(window.get(), QStringLiteral("spaceClose")), "clicked");
        QTRY_VERIFY(!window->isVisible());
        QVERIFY(c.chore().isEmpty());

        // Every other card opens the same way, as Search opens it.
        const auto printing = [&chores](const QString &name) { return QStringLiteral("cat '") + chores + name + QLatin1Char('\''); };
        SystemUpdate *update = c.systemUpdate();
        update->setElevate({});
        update->setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look.txt'"));
        update->setReport({});
        AppInstall *install = c.appInstall();
        install->setElevate({});
        install->setSearchScript(printing(QStringLiteral("install-search.txt")));
        install->setReport({});
        c.healthCheck()->setLookScript(printing(QStringLiteral("health-look.txt")));
        c.healthCheck()->setReport({});
        c.restorePoints()->setLookScript(printing(QStringLiteral("restore-look.txt")));
        c.restorePoints()->setReport({});
        const struct { const char *name; const char *query; const char *card; const char *stage; const char *title; } each[] = {
            {"update", "", "updateCard", "ready", "Update"},
            {"install", "pdf editor", "installCard", "results", "Install a new app"},
            {"health", "", "healthCard", "done", "Health check"},
            {"restore", "", "restoreCard", "ready", "Restore points"},
        };
        for (const auto &card : each) {
            const QString name = QString::fromLatin1(card.name);
            QVERIFY2(c.openChore(name, QString::fromLatin1(card.query)), card.name);
            window->show();
            QVERIFY2(window->title().startsWith(QString::fromLatin1(card.title)), qPrintable(window->title()));
            QTRY_VERIFY2(find(window.get(), QString::fromLatin1(card.card)) && find(window.get(), QString::fromLatin1(card.card))->isVisible(), card.name);
            QObject *job = c.property(card.name).value<QObject *>();
            QTRY_COMPARE(job->property("stage").toString(), QString::fromLatin1(card.stage));
            QVERIFY2(window->title().startsWith(QString::fromLatin1(card.title)), card.name);
            settle();
            QVERIFY2(overflowing(window.get()).isEmpty(), card.name);
            shoot(window.get(), QStringLiteral("61-") + name + QStringLiteral("-on-its-own"));
            QMetaObject::invokeMethod(job, "close");
            QTRY_VERIFY2(!window->isVisible(), card.name);
        }

        // A card that hands over to another keeps the window: Health check's
        // Free up space opens in the same window rather than closing it.
        QVERIFY(c.openChore(QStringLiteral("health")));
        window->show();
        QTRY_COMPARE(c.healthCheck()->property("stage").toString(), QStringLiteral("done"));
        QVERIFY(c.openChore(QStringLiteral("space")));
        QTRY_COMPARE(space->stage(), QStringLiteral("ready"));
        settle();
        QVERIFY(window->isVisible());
        QCOMPARE(window->title(), QStringLiteral("Free up space · 46 GB free"));
        QVERIFY(isShown(window.get(), QStringLiteral("spaceCard")));
        QMetaObject::invokeMethod(space, "close");
        QTRY_VERIFY(!window->isVisible());

        // Update and Health check put their count after the name, and say
        // nothing more when there is nothing to count.
        QVERIFY(c.openChore(QStringLiteral("update")));
        window->show();
        QTRY_COMPARE(update->stage(), QStringLiteral("ready"));
        QVERIFY(update->waiting() > 0);
        QTRY_COMPARE(window->title(), QStringLiteral("Update · %1 waiting").arg(update->waiting()));
        QMetaObject::invokeMethod(update, "close");
        QTRY_VERIFY(!window->isVisible());
        QVERIFY(c.openChore(QStringLiteral("health")));
        window->show();
        QTRY_COMPARE(c.healthCheck()->property("stage").toString(), QStringLiteral("done"));
        const int attention = c.healthCheck()->attention();
        QTRY_COMPARE(window->title(), attention > 0 ? QStringLiteral("Health check · %1 to look at").arg(attention) : QStringLiteral("Health check"));
    }

    // Cells share the width evenly at every size, also while they are being
    // replaced.
    void aTileGridFitsItsWidth()
    {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData("import QtQuick\nimport \"qrc:/qml\"\n"
                          "TileGrid { id: g; property int n: 5; width: 900; least: 200\n"
                          "Repeater { model: g.n; Rectangle { objectName: 'cell'; implicitHeight: 40 + index * 10 } } }", QUrl());
        std::unique_ptr<QQuickItem> grid(qobject_cast<QQuickItem *>(component.create()));
        QVERIFY2(grid, qPrintable(component.errorString()));
        const auto across = [&] {
            int first = 0;
            for (QQuickItem *cell : grid->childItems())
                first += cell->objectName() == QLatin1String("cell") && cell->y() == 0;
            return first;
        };
        QTRY_COMPARE(across(), 4);
        QCOMPARE(grid->height(), 70. + 8 + 80);
        for (int width : {200, 420, 1260, 625, 900}) {
            grid->setWidth(width);
            QCOMPARE(across(), std::min(5, (width + 8) / 208));
        }
        for (int step = 0; step < 60; ++step) {
            grid->setProperty("n", step % 7);
            grid->setWidth(300 + step * 13);
            if (step % 5 == 0)
                QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
        grid->setProperty("n", 2);
        grid->setWidth(900);
        QTRY_COMPARE(across(), 2);
        for (QQuickItem *cell : grid->childItems())
            QVERIFY(cell->objectName() != QLatin1String("cell") || cell->width() == 446);
    }

    // A kind of fault is picked, looked at and mended; one that didn't help
    // says so and names the next; and it goes back.
    void fixAProblemGoesFromTheFaultToWhetherItHelped()
    {
        QTemporaryDir store;
        Helpers c(store.path());
        FixProblem *fix = c.fixProblem();
        fix->setShuffleHere(true);
        fix->setSearch(true);
        fix->setTakesPoints(true);
        fix->repairs()->setTakesPoints(true);
        fix->repairs()->setSettle(30);
        fix->repairs()->setElevate({});
        const QString mended = store.filePath(QStringLiteral("mended"));
        const auto file = [&store](const QString &name, const QString &text) {
            QFile out(store.filePath(name));
            if (!out.open(QIODevice::WriteOnly))
                return QString();
            out.write("#!/bin/sh\n" + text.toUtf8());
            out.close();
            out.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            return out.fileName();
        };
        fix->repairs()->setMend({file(QStringLiteral("mend"),
            QStringLiteral("if [ $1 = sound-on ]; then echo done > '%1.sound'; exit 0; fi\n"
                           "if [ $1 = back ]; then rm '%1.sound'; exit 0; fi\n"
                           "echo '@@ kernel'; echo here\n"
                           "case $2 in\n"
                           "sound) printf '@@ services\\nwireplumber.service active\\npipewire.service active\\n@@ hardware\\ncard\\n@@ outputs\\nalsa_output.pci-0\\n"
                           "@@ chosen\\nalsa_output.pci-0\\n@@ volume\\n'; [ -e '%1.sound' ] && echo 'Volume: 0.40' || echo 'Volume: 0.12 [MUTED]' ;;\n"
                           "printing) printf '@@ service\\nactive\\n@@ printers\\nOffice\\n@@ stopped\\nOffice\\n@@ waiting\\n3\\n' ;;\n"
                           "updates) [ -e '%1' ] && echo '@@ clock' && echo NTP=yes || printf '@@ clock\\nNTP=no\\n@@ before\\nyes\\n'; echo '@@ lock' ;;\n"
                           "bluetooth) printf '@@ service\\nactive\\n@@ starts\\nenabled\\n@@ radio\\n@@ adapters\\nhci0\\n@@ driver\\nbtusb\\n@@ powered\\nyes\\n' ;;\n"
                           "files) printf '@@ index\\n' ;;\n"
                           "esac\necho '@@ end'").arg(mended))});
        const QString asked = store.filePath(QStringLiteral("asked"));
        const QString today = QDate::currentDate().addDays(-1).toString(Qt::ISODate);
        fix->repairs()->setAdmin(adminStandIn(QStringLiteral(
            "echo \"$*\" >> '%1'\n"
            "case $1 in\n"
            "package-changed) printf '@@ changed\\nkrita\\t5.3.2-1\\t5.3.3-1\\t%3\\nkdenlive\\t28.12.0-1\\t28.12.1-1\\t%3\\nmesa\\t1:26.3.1-1\\t1:26.3.2-1\\t%3\\n@@ end\\n' ;;\n"
            "package-versions) printf '@@ now\\n5.3.3-1\\n@@ whole\\n@@ earlier\\n5.3.2-1\\n5.3.1-1\\n@@ end\\n' ;;\n"
            "clock) if [ \"$2\" = on ]; then touch '%2'; else rm -f '%2'; fi ;;\n"
            "package-back) echo 'split-rock-admin: refused: no restore point (failed): no'; exit 2 ;;\n"
            "esac").arg(asked, mended, today)));
        fix->setNamesScript(QStringLiteral("cat > /dev/null; printf 'krita\\tKrita\\tkrita\\nkdenlive\\tKdenlive\\tkdenlive\\n'"));
        QStringList tried;
        fix->setAttempt([&tried](const QString &area, const QString &package) { tried << area + package; });

        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, c));
        QVERIFY(window);
        QVERIFY(c.openChore(QStringLiteral("fix")));
        window->show();
        window->setGeometry(0, 0, 1240, 860);
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
        QCOMPARE(window->title(), QStringLiteral("Fix a problem"));
        const auto says = [&](const char *words) {
            const QString now = find(window.get(), QStringLiteral("fixHeading"))->property("text").toString();
            if (now != QString::fromUtf8(words))
                qWarning().noquote() << now;
            return now == QString::fromUtf8(words);
        };
        const auto look = [&](const char *name) {
            settle();
            const QStringList over = overflowing(window.get());
            if (!over.isEmpty())
                qWarning().noquote() << name << over;
            QTest::qWait(qEnvironmentVariableIsSet("SPLIT_ROCK_SCREENSHOTS") ? 900 : 0);
            shoot(window.get(), QStringLiteral("65-fix-") + QLatin1String(name));
            return over.isEmpty();
        };
        const auto press = [&](const char *name) {
            QTRY_VERIFY2(isShown(window.get(), QLatin1String(name)), name);
            // Past the moment a new button takes no tap.
            QTest::qWait(450);
            QMetaObject::invokeMethod(find(window.get(), QLatin1String(name)), "clicked");
        };
        const auto at = [&](const char *stage) { return fix->stage() == QLatin1String(stage); };

        QVERIFY(says("What's gone wrong?"));
        QCOMPARE(fix->areaList().size(), 11);
        for (const QVariant &kind : fix->areaList())
            QVERIFY2(isShown(window.get(), QStringLiteral("fix-") + kind.toMap().value(QStringLiteral("id")).toString()), qPrintable(kind.toMap().value(QStringLiteral("id")).toString()));
        QVERIFY(look("1-home"));

        // Muted: what it saw, what would be done, and the others.
        press("fix-sound");
        QTRY_VERIFY(at("found"));
        QVERIFY(says("Sound is muted"));
        QCOMPARE(fix->seenList().size(), 3);
        QCOMPARE(fix->repairMap().value(QStringLiteral("key")).toString(), QStringLiteral("sound-on"));
        QVERIFY(!fix->repairMap().value(QStringLiteral("password")).toBool());
        QCOMPARE(fix->otherList().size(), 2);
        QVERIFY(look("2-found"));
        press("other-sound-fresh");
        QTRY_VERIFY(at("next"));
        QVERIFY(says("Start sound afresh?"));
        QVERIFY(look("3-next"));
        // Turned up: heard or not is the person's to say, it is in What
        // changed, and it goes back.
        press("other-sound-on");
        QTRY_VERIFY(at("next"));
        press("fixMake");
        QTRY_VERIFY(at("done"));
        QCOMPARE(fix->verdict(), QStringLiteral("helped"));
        press("fixTry");
        QCOMPARE(tried, QStringList{QStringLiteral("sound")});
        QVERIFY(fix->recorded());
        QVERIFY(isShown(window.get(), QStringLiteral("fixKept")));
        QVERIFY(look("4-sound"));
        press("fixUndo");
        QTRY_VERIFY(at("undone"));
        QVERIFY(!QFile::exists(mended + QStringLiteral(".sound")));
        press("fixHome");
        QTRY_VERIFY(at("home"));

        // The clock: it helped, and goes back.
        press("fix-updates");
        QTRY_VERIFY(at("found"));
        QVERIFY(fix->repairMap().value(QStringLiteral("password")).toBool());
        press("fixMake");
        QTRY_VERIFY(at("done"));
        QCOMPARE(fix->verdict(), QStringLiteral("helped"));
        QVERIFY(says("That worked"));
        QVERIFY(look("4-helped"));
        press("fixUndo");
        QTRY_VERIFY(at("undone"));
        QVERIFY(!QFile::exists(mended));
        QVERIFY(says("It's back as it was"));
        press("fixHome");
        QTRY_VERIFY(at("home"));

        // The printer: it didn't help, so the next is named; then there are no more.
        press("fix-printing");
        QTRY_VERIFY(at("found"));
        press("fixMake");
        QTRY_VERIFY(at("done"));
        QCOMPARE(fix->verdict(), QStringLiteral("no"));
        QVERIFY(!fix->canUndo());
        QVERIFY(look("5-no"));
        press("fixNext");
        QTRY_VERIFY(at("next"));
        QVERIFY(fix->repairMap().value(QStringLiteral("oneWay")).toBool());
        QVERIFY(look("6-one-way"));
        press("fixMake");
        QTRY_VERIFY(at("done"));
        press("fixSpent");
        QTRY_VERIFY(at("spent"));
        QVERIFY(look("7-spent"));
        press("fixHome");

        // Nothing wrong before or after: only the person can tell.
        QTRY_VERIFY(at("home"));
        press("fix-bluetooth");
        QTRY_VERIFY(at("found"));
        QVERIFY(says("Nothing looks wrong from here"));
        press("fixMake");
        QTRY_VERIFY(at("done"));
        QCOMPARE(fix->verdict(), QStringLiteral("ask"));
        QVERIFY(look("8-ask"));

        // Something that isn't here has no repair, and says where to go.
        QVERIFY(c.openChore(QStringLiteral("fix"), QStringLiteral("files")));
        QTRY_VERIFY(at("found"));
        QVERIFY(fix->repairMap().isEmpty());
        QVERIFY(isShown(window.get(), QStringLiteral("fixWays")));
        QVERIFY(look("9-nothing-fits"));

        // An app from the last update, by its own name; no restore point stops
        // it, and going on without one is the person's to say.
        QVERIFY(c.openChore(QStringLiteral("fix"), QStringLiteral("Krita broke after the update")));
        QTRY_VERIFY(at("parts"));
        QCOMPARE(fix->partList().size(), 3);
        QCOMPARE(fix->partList().at(2).toMap().value(QStringLiteral("title")).toString(), QStringLiteral("Graphics drivers (Mesa)"));
        QVERIFY(look("10-parts"));
        press("part-krita");
        QTRY_VERIFY(at("found"));
        QVERIFY(says("Krita changed yesterday"));
        QCOMPARE(fix->repairMap().value(QStringLiteral("title")).toString(), QStringLiteral("Take Krita back to version 5.3.2-1"));
        QVERIFY(look("11-part"));
        press("fixMake");
        QTRY_VERIFY(at("done"));
        QVERIFY(says("Nothing was changed"));
        QVERIFY(fix->noPoint());
        QVERIFY(look("12-no-point"));
        press("fixWithout");
        QTRY_VERIFY(at("done"));
        QFile log(asked);
        QVERIFY(log.open(QIODevice::ReadOnly));
        const QString ran = QString::fromUtf8(log.readAll());
        QVERIFY2(ran.contains(QStringLiteral(" 1 krita 5.3.2-1\n")) && ran.contains(QStringLiteral(" 0 krita 5.3.2-1\n")), qPrintable(ran));
        press("fixHome");
        QTRY_VERIFY(at("home"));

        // Narrow, with everything still inside.
        window->setGeometry(0, 0, 400, 760);
        QVERIFY(look("13-narrow"));
        fix->pick(QStringLiteral("sound"));
        QTRY_VERIFY(at("found"));
        QVERIFY(look("14-narrow-found"));

        // Closed while it looks, nothing comes after.
        fix->pick(QStringLiteral("printing"));
        QVERIFY(at("looking"));
        fix->close();
        QTest::qWait(200);
        QVERIFY(fix->stage().isEmpty());
        // Without Shuffle, its cards aren't a kind of fault.
        fix->setShuffleHere(false);
        QCOMPARE(fix->areaList().size(), 10);
        QCOMPARE(FixProblem::areasFor(QStringLiteral("my sound's gone, no volume")).first(), QStringLiteral("sound"));
        QCOMPARE(FixProblem::areasFor(QStringLiteral("the wifi keeps dropping")).first(), QStringLiteral("network"));
        QVERIFY(FixProblem::areasFor(QStringLiteral("make me a sandwich")).isEmpty());
    }

    // Every Helper is under the window's name: by mouse, finger and keys, and
    // none while the one here changes something.
    void theNameOpensTheMenuOfEveryHelper()
    {
        QTemporaryDir store;
        Helpers c(store.path());
        const QString chores = QStringLiteral(FIXTURES_DIR "/chores/");
        const auto printing = [&chores](const QString &name) { return QStringLiteral("cat '") + chores + name + QLatin1Char('\''); };
        SpaceCleanup *space = c.spaceCleanup();
        space->setElevate({});
        space->setLookScript(printing(QStringLiteral("space-look.txt")));
        space->setYoursScript(printing(QStringLiteral("yours-look.txt")));
        space->setReport({});
        c.healthCheck()->setLookScript(printing(QStringLiteral("health-look.txt")));
        c.healthCheck()->setReport({});
        c.restorePoints()->setLookScript(printing(QStringLiteral("restore-look.txt")));
        c.restorePoints()->setReport({});
        bool protectorHere = false;
        c.protectorHelper()->setHere([&protectorHere] { return protectorHere; });

        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, c));
        QVERIFY(window);
        QVERIFY(c.openChore(QStringLiteral("space")));
        window->show();
        window->setGeometry(0, 0, 1082, 1367);
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window.get()));
        QTRY_COMPARE(space->stage(), QStringLiteral("ready"));
        QQuickItem *menu = find(window.get(), QStringLiteral("helperMenu"));
        QVERIFY(menu);
        const auto isOpen = [&] { return isShown(window.get(), QStringLiteral("helperMenuSheet")); };
        const auto middle = [&](const QString &name) {
            QQuickItem *item = find(window.get(), name);
            return item ? item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint() : QPoint();
        };

        // By mouse: open, closed by a press elsewhere, and a pick.
        const QPoint name = middle(QStringLiteral("helperMenu"));
        QTest::mouseClick(window.get(), Qt::LeftButton, {}, name);
        QTRY_VERIFY(isOpen());
        QStringList listed;
        // Protector and Report a problem only where they are set up, as in Search.
        QVERIFY(!isShown(window.get(), QStringLiteral("menu-protector")));
        for (const char *id : {"update", "health", "fix", "changes", "restore", "backup", "install", "apps", "space", "tidy", "bring", "pc"}) {
            if (isShown(window.get(), QLatin1String("menu-") + QLatin1String(id)))
                listed << QLatin1String(id);
        }
        QCOMPARE(listed.size(), 12);
        QCOMPARE(isShown(window.get(), QStringLiteral("menu-report")), c.problemReport()->here());
        QVERIFY(overflowing(window.get()).isEmpty());
        shoot(window.get(), QStringLiteral("62-menu"));
        QTest::mouseClick(window.get(), Qt::LeftButton, {}, QPoint(900, 1200));
        QTRY_VERIFY(!isOpen());
        QTest::mouseClick(window.get(), Qt::LeftButton, {}, name);
        QTRY_VERIFY(isOpen());
        QTest::mouseClick(window.get(), Qt::LeftButton, {}, middle(QStringLiteral("menu-health")));
        QTRY_COMPARE(c.chore(), QStringLiteral("health"));
        QVERIFY(!isOpen());
        QVERIFY(window->isVisible());
        QTRY_COMPARE(c.healthCheck()->property("stage").toString(), QStringLiteral("done"));

        // By finger, which opens it once and not through to what lies under.
        static QPointingDevice *touch = QTest::createTouchDevice();
        const auto tap = [&](const QPoint &at) {
            QTest::touchEvent(window.get(), touch).press(0, at, window.get());
            QTest::qWait(30);
            QTest::touchEvent(window.get(), touch).release(0, at, window.get());
            QTest::qWait(60);
        };
        tap(name);
        QTRY_VERIFY(isOpen());
        tap(QPoint(900, 1200));
        QTRY_VERIFY(!isOpen());
        protectorHere = true;
        Q_EMIT c.protectorHelper()->changed();
        tap(name);
        QTRY_VERIFY(isOpen());
        QTRY_VERIFY(isShown(window.get(), QStringLiteral("menu-protector")));
        tap(middle(QStringLiteral("menu-restore")));
        QTRY_COMPARE(c.chore(), QStringLiteral("restore"));
        QVERIFY(!isOpen());
        QTRY_COMPARE(c.restorePoints()->property("stage").toString(), QStringLiteral("ready"));

        // By keys: F10, the arrows, Escape, and Enter.
        QTest::keyClick(window.get(), Qt::Key_F10);
        QTRY_VERIFY(isOpen());
        QTest::keyClick(window.get(), Qt::Key_Escape);
        QTRY_VERIFY(!isOpen());
        QVERIFY(menu->hasActiveFocus());
        QTest::keyClick(window.get(), Qt::Key_Down);
        QTRY_VERIFY(isOpen());
        QTest::keyClick(window.get(), Qt::Key_Home);
        QTest::keyClick(window.get(), Qt::Key_Down);
        QTest::keyClick(window.get(), Qt::Key_Return);
        QTRY_COMPARE(c.chore(), QStringLiteral("health"));
        QTRY_COMPARE(c.healthCheck()->property("stage").toString(), QStringLiteral("done"));
        // The keys go to the page picked, and leave the closed menu.
        QQuickItem *picked = find(window.get(), QStringLiteral("healthCard"));
        QVERIFY(picked);
        const auto onPage = [&] {
            for (QQuickItem *at = window->activeFocusItem(); at; at = at->parentItem()) {
                if (at == picked)
                    return true;
            }
            return false;
        };
        QTRY_VERIFY(onPage());
        QTest::keyClick(window.get(), Qt::Key_Down);
        QVERIFY(onPage());

        // The picture is across the top at the sizes a card takes, and a
        // window too short for one has the headline first.
        QQuickItem *page = find(window.get(), QStringLiteral("healthCard"));
        for (const QSize &size : {QSize(2174, 1367), QSize(1440, 1367), QSize(1082, 1367), QSize(536, 1367), QSize(1082, 678), QSize(536, 678), QSize(1260, 704), QSize(625, 704), QSize(1260, 430)}) {
            window->resize(size);
            QTRY_COMPARE(window->width(), size.width());
            const auto tall = [page] { return page->property("pictureTall").toDouble(); };
            const auto fits = [&] {
                return size.height() < 450 ? tall() == 0 : tall() >= page->property("pageWidth").toDouble() / 5.5 && tall() <= size.height() / 2.;
            };
            // As wide as a web page on a monitor, and the window's own width up
            // to a tablet's.
            QTRY_COMPARE(page->property("pageWidth").toDouble(), size.width() > 1384 ? 1156. : size.width() - 20.);
            QVERIFY(size.width() <= 1384 || tall() <= size.height() / 3.);
            QTRY_VERIFY2(fits(), qPrintable(QStringLiteral("%1 x %2: %3").arg(size.width()).arg(size.height()).arg(tall())));
        }

        // The smallest window holds it whole.
        window->setGeometry(0, 0, 360, 360);
        QTRY_COMPARE(window->width(), 360);
        QTest::keyClick(window.get(), Qt::Key_F10);
        QTRY_VERIFY(isOpen());
        QQuickItem *sheet = find(window.get(), QStringLiteral("helperMenuSheet"));
        QTRY_VERIFY(sheet->x() + sheet->width() <= 360 && sheet->y() + sheet->height() <= 360);
        shoot(window.get(), QStringLiteral("62-menu-smallest"));
        QTest::keyClick(window.get(), Qt::Key_Escape);
        window->setGeometry(0, 0, 1082, 1367);

        // While something is changing, the others wait and the menu says why.
        QVERIFY(c.openChore(QStringLiteral("space")));
        QTRY_COMPARE(space->stage(), QStringLiteral("ready"));
        space->setAdmin(adminStandIn(QStringLiteral("sleep 2")));
        QMetaObject::invokeMethod(find(window.get(), QStringLiteral("spaceButton")), "clicked");
        QTRY_VERIFY(!space->canClose());
        QTest::keyClick(window.get(), Qt::Key_F10);
        QTRY_VERIFY(isOpen());
        QVERIFY(isShown(window.get(), QStringLiteral("helperMenuNote")));
        shoot(window.get(), QStringLiteral("62-menu-waits"));
        QTest::mouseClick(window.get(), Qt::LeftButton, {}, middle(QStringLiteral("menu-health")));
        QCOMPARE(c.chore(), QStringLiteral("space"));
        // The stand-in's wait is taken at each of its steps, so longer than
        // the usual five seconds.
        QTRY_VERIFY_WITH_TIMEOUT(space->canClose(), 20000);
        QTRY_VERIFY(!isShown(window.get(), QStringLiteral("helperMenuNote")));
    }

    // Flathub's apps come in under the first ones: a row being pressed stays
    // the same row, in the same place.
    void flathubsAppsComeInUnderTheFirstOnes()
    {
        QTemporaryDir store;
        const QString go = store.filePath(QStringLiteral("go"));
        Helpers c(store.path());
        AppInstall *install = c.appInstall();
        install->setElevate({});
        install->setStoreProbe([] { return false; });
        install->setSearchScript(QStringLiteral(
            "cat <<'EOF'\n@@ shelf\nIdentifier: org.libreoffice.LibreOffice [desktop-application]\nName: LibreOffice\n"
            "Summary: The office suite: documents, sheets and slides\nPackage: libreoffice-fresh\n---\n"
            "Identifier: org.kde.calligra [desktop-application]\nName: Calligra\nSummary: Office apps made by KDE\nPackage: calligra\n---\n"
            "@@ installed\n@@ owned\n@@ more\n@@ end\nEOF"));
        install->setFlathubSearchScript(QStringLiteral(
            "while [ ! -e '%1' ]; do sleep 0.05; done\n"
            "printf 'org.onlyoffice.desktopeditors\\tONLYOFFICE\\tOffice suite for documents, sheets and slides\\tflathub\\n"
            "org.libreoffice.LibreOffice\\tLibreOffice\\tThe office suite\\tflathub\\n"
            "com.example.Slides\\tOffice Slides\\tSlides for the office\\tflathub\\n'").arg(go));
        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, c));
        QVERIFY(window);
        QVERIFY(c.openChore(QStringLiteral("install"), QStringLiteral("office")));
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
        QTRY_COMPARE(install->stage(), QStringLiteral("results"));
        QTRY_VERIFY(isShown(window.get(), QStringLiteral("flathubLooking")));
        QPointer<QQuickItem> row = find(window.get(), QStringLiteral("install-1"));
        QVERIFY(row);
        QTest::qWait(300);
        const QRectF before(row->mapToScene(QPointF()), row->size());
        shoot(window.get(), QStringLiteral("33c-install-flathub-looking"));
        QFile file(go);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QTRY_VERIFY(isShown(window.get(), QStringLiteral("flathubResults")));
        QTest::qWait(300);
        QVERIFY(!isShown(window.get(), QStringLiteral("flathubLooking")));
        QVERIFY(row && row == find(window.get(), QStringLiteral("install-1")));
        QCOMPARE(QRectF(row->mapToScene(QPointF()), row->size()), before);
        QVERIFY(find(window.get(), QStringLiteral("install-3")));
        shoot(window.get(), QStringLiteral("33d-install-flathub-came"));

        // Nothing more there says so.
        install->setFlathubSearchScript(QStringLiteral("true"));
        install->search(QStringLiteral("office"));
        QTRY_VERIFY(isShown(window.get(), QStringLiteral("flathubNote")));
        shoot(window.get(), QStringLiteral("33e-install-flathub-nothing"));
        // With none from the shelf, the page says it is Flathub's turn.
        QVERIFY(QFile::remove(go));
        install->setSearchScript(QStringLiteral("printf '@@ shelf\\n@@ more\\n@@ end\\n'"));
        install->setFlathubSearchScript(QStringLiteral("sleep 30"));
        install->search(QStringLiteral("office"));
        QTRY_COMPARE(install->flathub(), QStringLiteral("looking"));
        QCOMPARE(install->stage(), QStringLiteral("searching"));
        QTRY_VERIFY(isShown(window.get(), QStringLiteral("stillLooking")));
        QVERIFY(isShown(window.get(), QStringLiteral("installField")));
        shoot(window.get(), QStringLiteral("33f-install-only-flathub"));
        c.appInstall()->close();
    }

    // A look can take minutes and changes nothing, so the window's own close
    // button works through it, at once, and the Helper opens again after.
    void aHelperClosesWhileItOnlyLooks()
    {
        QTemporaryDir store;
        Helpers c(store.path());
        // What a look starts ends with it too.
        const QString left = store.filePath(QStringLiteral("left"));
        const QString slow = QStringLiteral("(sleep 2; touch '%1') & sleep 30").arg(left);
        c.systemUpdate()->setElevate({});
        c.systemUpdate()->setLookScript(slow);
        c.spaceCleanup()->setElevate({});
        c.spaceCleanup()->setLookScript(slow);
        c.appInstall()->setElevate({});
        c.appInstall()->setSearchScript(slow);
        c.appInstall()->setYoursScript(slow);
        c.restorePoints()->setElevate({});
        c.restorePoints()->setLookScript(slow);
        c.healthCheck()->setLookScript(slow);
        c.pcCheck()->setLookScript(slow);
        c.recentChanges()->setLookScript(slow);
        c.tidyUp()->setLookScript(slow);
        QFile finder(store.filePath(QStringLiteral("finder")));
        QVERIFY(finder.open(QIODevice::WriteOnly));
        finder.write("#!/bin/sh\nsleep 3\n");
        finder.close();
        QVERIFY(finder.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        c.bringOver()->setProgram({finder.fileName()});
        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, c));
        QVERIFY(window);
        const struct { const char *name, *query; } each[] = {{"changes", ""}, {"update", ""}, {"space", ""}, {"install", "pdf"}, {"apps", ""},
                                                            {"restore", ""}, {"health", ""}, {"pc", ""}, {"tidy", ""}, {"bring", ""}};
        for (int round = 0; round < 2; ++round) {
            for (const auto &it : each) {
                QVERIFY2(c.openChore(QString::fromUtf8(it.name), QString::fromUtf8(it.query)), it.name);
                window->show();
                QVERIFY(QTest::qWaitForWindowExposed(window.get()));
                QVERIFY2(c.choreBusy(), it.name);
                QTest::qWait(60);
                QElapsedTimer taken;
                taken.start();
                window->close();
                QTRY_VERIFY2(!window->isVisible(), it.name);
                QVERIFY2(taken.elapsed() < 1000, it.name);
                QVERIFY2(!c.choreBusy() && c.chore().isEmpty(), it.name);
            }
        }
        // One Helper asked for while another only looks takes its place.
        QVERIFY(c.openChore(QStringLiteral("health")));
        QVERIFY(c.openChore(QStringLiteral("space")));
        QCOMPARE(c.chore(), QStringLiteral("space"));
        c.spaceCleanup()->close();
        QTest::qWait(2300);
        QVERIFY(!QFile::exists(left));

        // A change isn't cut off by it.
        SystemUpdate *update = c.systemUpdate();
        update->setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/update/look.txt'"));
        update->setAdmin(adminStandIn(QStringLiteral("echo 'upgrading firefox...'; sleep 1")));
        update->setAppsScript(QStringLiteral("true"));
        update->setAfterScript(QStringLiteral("printf '@@ end\\n'"));
        QVERIFY(c.openChore(QStringLiteral("update")));
        window->show();
        QTRY_COMPARE(update->stage(), QStringLiteral("ready"));
        update->start();
        update->confirm();
        QTRY_COMPARE(update->stage(), QStringLiteral("updating"));
        window->close();
        QVERIFY(window->isVisible());
        QVERIFY(!c.openChore(QStringLiteral("health")));
        QCOMPARE(update->stage(), QStringLiteral("updating"));
        QTRY_COMPARE_WITH_TIMEOUT(update->stage(), QStringLiteral("done"), 10000);
    }

    void theHelpersShowEachStep()
    {
        QTemporaryDir store;
        Helpers c(store.path());
        const QString chores = QStringLiteral(FIXTURES_DIR "/chores/");
        const auto printing = [&chores](const QString &name) { return QStringLiteral("cat '") + chores + name + QLatin1Char('\''); };
        // Everything the cards would run is the test's own.
        SpaceCleanup *space = c.spaceCleanup();
        space->setElevate({});
        space->setLookScript(printing(QStringLiteral("space-look.txt")));
        space->setYoursScript(printing(QStringLiteral("yours-look.txt")));
        space->setAdmin(adminStandIn(QStringLiteral("echo '@@ step pkgcache'; sleep 0.3; echo '@@ step journal'")));
        space->setPersonScript(QStringLiteral("echo '@@ step cache'"));
        space->setFreeScript(QStringLiteral("echo 52500000"));
        AppInstall *install = c.appInstall();
        install->setElevate({});
        install->setSearchScript(printing(QStringLiteral("install-search.txt")));
        install->setAdmin(adminStandIn(QStringLiteral("echo 'Packages (1) pdfarranger-1.11-1'; echo 'installing pdfarranger...'")));
        install->setOpenScript(QStringLiteral("true"));
        install->setYoursScript(printing(QStringLiteral("yours-look.txt")));
        RestorePoints *restore = c.restorePoints();
        restore->setLookScript(printing(QStringLiteral("restore-look.txt")));
        HealthCheck *health = c.healthCheck();
        health->setLookScript(printing(QStringLiteral("health-look.txt")));
        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, c));
        QVERIFY(window);
        QQuickWindow *full = window.get();
        const auto opens = [&](const QString &name, const QString &query = QString()) {
            if (!c.openChore(name, query))
                return false;
            full->show();
            return QTest::qWaitForWindowExposed(full);
        };
        full->setGeometry(0, 0, 560, 800);

        const auto shows = [&](const QString &card, const QString &shot) {
            QTRY_VERIFY2(find(full, card) && find(full, card)->isVisible(), qPrintable(shot + QLatin1Char(' ') + c.chore()));
            settle();
            const QStringList past = overflowing(full);
            if (!past.isEmpty())
                qWarning().noquote() << shot << past;
            QVERIFY(past.isEmpty());
            shoot(full, shot);
        };

        QVERIFY(opens(QStringLiteral("space")));
        QTRY_COMPARE(space->stage(), QStringLiteral("ready"));
        shows(QStringLiteral("spaceCard"), QStringLiteral("31-space-ready"));
        {
            // Show which, by the names people know.
            QQuickItem *fold = nullptr;
            std::function<void(QQuickItem *)> walk = [&](QQuickItem *item) {
                if (!fold && item->property("named").isValid() && item->property("named").toBool())
                    fold = item;
                for (QQuickItem *child : item->childItems())
                    walk(child);
            };
            walk(find(full, QStringLiteral("space-pkgcache")));
            QVERIFY(fold);
            fold->setProperty("open", true);
            shows(QStringLiteral("spaceCard"), QStringLiteral("31b-space-show-which"));
            fold->setProperty("open", false);
        }
        QMetaObject::invokeMethod(find(full, QStringLiteral("spaceButton")), "clicked");
        QTRY_COMPARE(space->stage(), QStringLiteral("done"));
        shows(QStringLiteral("spaceCard"), QStringLiteral("32-space-done"));
        // Where restore points can be counted, the older ones are a row of
        // their own, unticked, with no size until they're gone.
        space->setLookScript(printing(QStringLiteral("space-look-restores.txt")));
        space->setAdmin(adminStandIn(QStringLiteral("case $1 in restore-list) cat '%1' ;; *) echo '@@ step restores' ;; esac")
                                         .arg(chores + QStringLiteral("restore-look-many.txt"))));
        space->check();
        QTRY_COMPARE(space->stage(), QStringLiteral("ready"));
        QTRY_VERIFY(find(full, QStringLiteral("space-restores")));
        space->choose(QStringLiteral("restores"), true);
        full->setGeometry(0, 0, 560, 1500);
        shows(QStringLiteral("spaceCard"), QStringLiteral("32b-space-restores"));
        full->setGeometry(0, 0, 560, 800);
        space->close();
        space->setAdmin(adminStandIn(QStringLiteral("echo '@@ step pkgcache'; sleep 0.3; echo '@@ step journal'")));
        space->setLookScript(printing(QStringLiteral("space-look.txt")));

        QVERIFY(opens(QStringLiteral("install"), QStringLiteral("pdf editor")));
        QTRY_COMPARE(install->stage(), QStringLiteral("results"));
        shows(QStringLiteral("installCard"), QStringLiteral("33-install-results"));
        // A row's button stands off the row as clearly under the pointer as
        // at rest.
        QQuickItem *rowButton = nullptr;
        QTRY_VERIFY(isShown(full, QStringLiteral("installResults"))
                    && (rowButton = find(find(full, QStringLiteral("install-0")), QStringLiteral("rowButton"))) && rowButton->isVisible());
        const auto step = [&] {
            return std::abs(rowButton->property("color").value<QColor>().lightnessF()
                            - rowButton->parentItem()->property("color").value<QColor>().lightnessF());
        };
        const qreal atRest = step();
        QTest::mouseMove(full, rowButton->mapToScene(QPointF(-40, 10)).toPoint());
        settle();
        shoot(full, QStringLiteral("33b-install-row-hovered"));
        QVERIFY2(step() >= atRest, qPrintable(QStringLiteral("%1 at rest, %2 under the pointer").arg(atRest).arg(step())));
        QTest::mouseMove(full, QPoint(1, 1));
        // The keyboard on a row is seen there, as on a button.
        QQuickItem *ring = nullptr;
        for (QQuickItem *child : rowButton->parentItem()->childItems())
            if (child->objectName() == QLatin1String("focusRing"))
                ring = child;
        QVERIFY(ring && !ring->isVisible());
        rowButton->parentItem()->forceActiveFocus(Qt::TabFocusReason);
        QVERIFY(ring->isVisible());
        shoot(full, QStringLiteral("33c-install-row-focused"));
        install->install(QStringLiteral("shelf:pdfarranger"));
        QTRY_COMPARE(install->stage(), QStringLiteral("done"));
        shows(QStringLiteral("installCard"), QStringLiteral("34-install-done"));
        // Removing one: the installed apps the words fit, then a yes.
        install->setSearchScript(printing(QStringLiteral("remove-search.txt")));
        QVERIFY(opens(QStringLiteral("install"), QStringLiteral("uninstall MaiN Keyboard")));
        QTRY_COMPARE(install->stage(), QStringLiteral("results"));
        QVERIFY(install->removing());
        shows(QStringLiteral("installCard"), QStringLiteral("46-remove-results"));
        install->remove(QStringLiteral("shelf:main-keyboard-git"));
        QTRY_COMPARE(install->stage(), QStringLiteral("confirm"));
        shows(QStringLiteral("installCard"), QStringLiteral("47-remove-confirm"));
        install->confirmRemove();
        QTRY_COMPARE(install->stage(), QStringLiteral("removed"));
        shows(QStringLiteral("installCard"), QStringLiteral("48-remove-done"));
        install->setSearchScript(printing(QStringLiteral("install-search.txt")));
        // Your apps: what the person added, biggest first, from Free up
        // space's row; then a yes before one goes.
        QVERIFY(opens(QStringLiteral("space")));
        QTRY_COMPARE(space->stage(), QStringLiteral("ready"));
        QTRY_VERIFY(isShown(full, QStringLiteral("spaceYours")));
        full->setGeometry(0, 0, 560, 1500);
        shows(QStringLiteral("spaceCard"), QStringLiteral("49-space-your-apps-row"));
        full->setGeometry(0, 0, 560, 800);
        QMetaObject::invokeMethod(find(full, QStringLiteral("spaceYours")), "clicked");
        QTRY_COMPARE(install->stage(), QStringLiteral("results"));
        QVERIFY(install->yours());
        QCOMPARE(c.chore(), QStringLiteral("install"));
        QCOMPARE(full->title(), QStringLiteral("Your apps"));
        shows(QStringLiteral("installCard"), QStringLiteral("50-your-apps"));
        install->remove(QStringLiteral("flathub:com.valvesoftware.Steam"));
        QTRY_COMPARE(install->stage(), QStringLiteral("confirm"));
        QTRY_VERIFY(isShown(full, QStringLiteral("installResults")));
        shows(QStringLiteral("installCard"), QStringLiteral("51-your-apps-confirm"));
        install->back();
        QCOMPARE(install->stage(), QStringLiteral("results"));
        // A web app whose browser is gone: a yes clears what it left, and
        // What changed has its Undo.
        const QString web = QStringLiteral("chrome-abcdefghijklmnopabcdefghijklmnop-Profile_1");
        const QString left = AppInstall::entryPath(*std::find_if(install->results().cbegin(), install->results().cend(),
                                                                 [](const AppInstall::App &a) { return a.source == QLatin1String("web"); }));
        const QString icon = QFileInfo(left).path() + QStringLiteral("/../icons/hicolor/48x48/apps/%1.png").arg(web);
        QVERIFY(QDir().mkpath(QFileInfo(left).path()) && QDir().mkpath(QFileInfo(icon).path()));
        QFile entry(left), drawing(icon);
        QVERIFY(entry.open(QIODevice::WriteOnly) && drawing.open(QIODevice::WriteOnly));
        entry.write("[Desktop Entry]\nName=YouTube\nExec=split-rock-no-such-browser \"--profile-directory=Profile 1\" "
                    "--app-id=abcdefghijklmnopabcdefghijklmnop\n");
        drawing.write("png");
        entry.close();
        drawing.close();
        install->remove(QStringLiteral("web:%1.desktop").arg(web));
        QTRY_COMPARE(install->stage(), QStringLiteral("confirm"));
        QTRY_VERIFY(isShown(full, QStringLiteral("leftoverParts")));
        shows(QStringLiteral("installCard"), QStringLiteral("51b-your-apps-leftover"));
        install->confirmRemove();
        QTRY_COMPARE_WITH_TIMEOUT(install->stage(), QStringLiteral("removed"), 10000);
        QVERIFY(!QFile::exists(left) && !QFile::exists(icon));
        shows(QStringLiteral("installCard"), QStringLiteral("51c-your-apps-leftover-cleared"));
        // A failure that says what happened.
        install->listYours();
        QTRY_COMPARE(install->stage(), QStringLiteral("results"));
        install->remove(QStringLiteral("web:%1.desktop").arg(web));
        QTRY_COMPARE(install->stage(), QStringLiteral("failed"));
        QCOMPARE(find(full, QStringLiteral("installHeading"))->property("text").toString(), QStringLiteral("YouTube is already gone"));
        shows(QStringLiteral("installCard"), QStringLiteral("51d-your-apps-already-gone"));
        install->close();

        // Tidy up Downloads, from Free up space's last row: the groups, one
        // opened to its files, then what went to the Trash.
        QTemporaryDir tidyHome(QDir::homePath() + QStringLiteral("/sheet-tidy-XXXXXX"));
        const QString downloads = tidyHome.filePath(QStringLiteral("Downloads"));
        const auto put = [](const QString &path, const QByteArray &bytes, int daysAgo = 0) {
            QDir().mkpath(QFileInfo(path).absolutePath());
            QFile file(path);
            if (!file.open(QIODevice::WriteOnly))
                return false;
            file.write(bytes);
            if (daysAgo > 0) {
                const QDateTime then = QDateTime::currentDateTime().addDays(-daysAgo);
                file.setFileTime(then, QFileDevice::FileModificationTime);
                file.setFileTime(then, QFileDevice::FileAccessTime);
            }
            return true;
        };
        QVERIFY(put(downloads + QStringLiteral("/ZoomInstaller.exe"), QByteArray(180000, 'z')));
        QVERIFY(put(downloads + QStringLiteral("/report.pdf"), QByteArray(820000, 'r')));
        QVERIFY(put(downloads + QStringLiteral("/report (1).pdf"), QByteArray(820000, 'r')));
        QVERIFY(put(downloads + QStringLiteral("/budget (2).xlsx"), QByteArray(40000, 'b')));
        QVERIFY(put(downloads + QStringLiteral("/budget.xlsx"), QByteArray(40000, 'b')));
        QVERIFY(put(downloads + QStringLiteral("/Obsidian-1.7.AppImage"), QByteArray(98000, 'o')));
        QVERIFY(put(downloads + QStringLiteral("/holiday.mov"), QByteArray(3900000, 'h'), 60));
        QVERIFY(put(downloads + QStringLiteral("/Screenshot_20261006_101500.png"), QByteArray(54000, 's')));
        QVERIFY(put(downloads + QStringLiteral("/Games temp/data.bin"), QByteArray(2400000, 'g')));
        TidyUp *tidy = c.tidyUp();
        tidy->setFolders({downloads});
        tidy->setTrashOpener({});
        QVERIFY(opens(QStringLiteral("space")));
        QTRY_COMPARE(space->stage(), QStringLiteral("ready"));
        QTRY_VERIFY(isShown(full, QStringLiteral("spaceTidy")));
        QMetaObject::invokeMethod(find(full, QStringLiteral("spaceTidy")), "clicked");
        QTRY_COMPARE(tidy->stage(), QStringLiteral("ready"));
        QCOMPARE(c.chore(), QStringLiteral("tidy"));
        QCOMPARE(full->title(), QStringLiteral("Tidy up Downloads"));
        shows(QStringLiteral("tidyCard"), QStringLiteral("52-tidy-ready"));
        QQuickItem *installers = find(full, QStringLiteral("tidy-installers"));
        QVERIFY(installers);
        // Opening a group: a tap anywhere but its box.
        QTest::mouseClick(full, Qt::LeftButton, {}, installers->mapToScene(QPointF(installers->width() / 2, installers->height() / 2)).toPoint());
        QTRY_VERIFY(isShown(full, QStringLiteral("tidyFile-ZoomInstaller.exe")));
        shows(QStringLiteral("tidyCard"), QStringLiteral("53-tidy-group-open"));
        // Its box unticks the whole group, and a file's own row ticks it back.
        QQuickItem *box = find(full, QStringLiteral("tidyTick-installers"));
        QVERIFY(box);
        QTest::mouseClick(full, Qt::LeftButton, {}, box->mapToScene(QPointF(box->width() / 2, box->height() / 2)).toPoint());
        QTRY_COMPARE(tidy->chosenCount(), 2);
        QMetaObject::invokeMethod(find(full, QStringLiteral("tidyFile-ZoomInstaller.exe")), "clicked");
        QTRY_COMPARE(tidy->chosenCount(), 3);
        QMetaObject::invokeMethod(find(full, QStringLiteral("tidyButton")), "clicked");
        QTRY_COMPARE(tidy->stage(), QStringLiteral("done"));
        QCOMPARE(tidy->moved(), 3);
        shows(QStringLiteral("tidyCard"), QStringLiteral("54-tidy-done"));
        QVERIFY(QFile::exists(downloads + QStringLiteral("/report.pdf")));
        QVERIFY(!QFile::exists(downloads + QStringLiteral("/report (1).pdf")));
        QMetaObject::invokeMethod(find(full, QStringLiteral("tidyClose")), "clicked");
        QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash")).removeRecursively();
        // A narrow window, as a Bento column.
        full->setGeometry(0, 0, 420, 800);
        QVERIFY(opens(QStringLiteral("tidy")));
        QTRY_COMPARE(tidy->stage(), QStringLiteral("ready"));
        shows(QStringLiteral("tidyCard"), QStringLiteral("55-tidy-narrow"));
        tidy->close();
        full->setGeometry(0, 0, 560, 800);

        // Bring your things: each step, on a pretend locked drive.
        OldComputer old;
        QVERIFY(old.make());
        BringOver *bring = c.bringOver();
        bring->setProgram(old.program());
        full->setGeometry(0, 0, 560, 680);
        QVERIFY(opens(QStringLiteral("bring")));
        QTRY_COMPARE(bring->stage(), QStringLiteral("drives"));
        QCOMPARE(full->title(), QStringLiteral("Bring your things"));
        shows(QStringLiteral("bringCard"), QStringLiteral("60-bring-drives"));
        QMetaObject::invokeMethod(find(full, QStringLiteral("bringDrive-/dev/old")), "clicked");
        QTRY_COMPARE(bring->stage(), QStringLiteral("unlock"));
        shows(QStringLiteral("bringCard"), QStringLiteral("61-bring-unlock"));
        // Typed and sent with Enter; the field is empty again at once.
        QQuickItem *secret = find(full, QStringLiteral("bringSecret"));
        QVERIFY(secret && secret->isVisible());
        QVERIFY(secret->property("focus").toBool());
        secret->setProperty("text", QStringLiteral("wrong"));
        QMetaObject::invokeMethod(secret, "send");
        QVERIFY(secret->property("text").toString().isEmpty());
        QTRY_VERIFY(!bring->problem().isEmpty());
        shows(QStringLiteral("bringCard"), QStringLiteral("62-bring-wrong"));
        secret->setProperty("text", QStringLiteral("right"));
        QMetaObject::invokeMethod(secret, "send");
        QTRY_COMPARE(bring->stage(), QStringLiteral("files"));
        shows(QStringLiteral("bringCard"), QStringLiteral("63-bring-files"));
        // All of it at once: what is asked about, and what stays behind.
        QVERIFY(isShown(full, QStringLiteral("bringStays")));
        full->setGeometry(0, 0, 560, 1600);
        shows(QStringLiteral("bringCard"), QStringLiteral("63-bring-files-whole"));
        full->setGeometry(0, 0, 560, 680);
        QMetaObject::invokeMethod(find(full, QStringLiteral("bringNext")), "clicked");
        QTRY_COMPARE(bring->stage(), QStringLiteral("setup"));
        settle();
        shows(QStringLiteral("bringCard"), QStringLiteral("64-bring-setup"));
        full->setGeometry(0, 0, 420, 800);
        shows(QStringLiteral("bringCard"), QStringLiteral("65-bring-narrow"));
        full->setGeometry(0, 0, 560, 680);
        QMetaObject::invokeMethod(find(full, QStringLiteral("bringStart")), "clicked");
        QTRY_COMPARE_WITH_TIMEOUT(bring->stage(), QStringLiteral("done"), 15000);
        shows(QStringLiteral("bringCard"), QStringLiteral("66-bring-done"));
        bring->close();
        QVERIFY(opens(QStringLiteral("bring")));
        QTRY_COMPARE(bring->stage(), QStringLiteral("drives"));
        QCOMPARE(bring->earlier().size(), 2);
        shows(QStringLiteral("bringCard"), QStringLiteral("67-bring-earlier"));
        bring->close();
        // Another Linux with apps of its own.
        OldComputer apps;
        QVERIFY(apps.make() && apps.makeApps(40));
        bring->setProgram(apps.program());
        QVERIFY(opens(QStringLiteral("bring")));
        QTRY_COMPARE(bring->stage(), QStringLiteral("drives"));
        bring->openDrive(QStringLiteral("/dev/old"));
        bring->unlock(QStringLiteral("right"));
        QTRY_COMPARE(bring->stage(), QStringLiteral("files"));
        QMetaObject::invokeMethod(find(full, QStringLiteral("bringNext")), "clicked");
        QCOMPARE(bring->stage(), QStringLiteral("programs"));
        shows(QStringLiteral("bringCard"), QStringLiteral("67a-bring-apps"));
        // A long list goes by with the wheel, wherever the pointer is, and with
        // the keys, down to its last row.
        settle();
        QQuickItem *lastApp = find(full, QStringLiteral("bringProgram-gone.desktop"));
        QVERIFY(lastApp);
        const auto below = [&] { return lastApp->mapToScene(QPointF(0, 0)).y(); };
        for (const QPoint &at : {QPoint(280, 560), QPoint(280, 330), QPoint(280, 150)}) {
            const qreal was = below();
            QTest::wheelEvent(full, at, QPoint(0, -120));
            QTRY_VERIFY2(below() < was - 40, qPrintable(QStringLiteral("the wheel at %1").arg(at.y())));
            settle();
        }
        for (int n = 0; n < 12; ++n)
            QTest::keyClick(full, Qt::Key_PageDown);
        QTRY_VERIFY2(below() + lastApp->height() < 616, qPrintable(QString::number(below())));
        shows(QStringLiteral("bringCard"), QStringLiteral("67b-bring-apps-end"));
        bring->close();
        // From the USB drive an install saved Windows' things to.
        OldComputer saved;
        QVERIFY(saved.makeSaved());
        bring->setProgram(saved.program());
        bring->setAppScript(saved.appScript());
        QVERIFY(opens(QStringLiteral("bring")));
        QTRY_COMPARE(bring->stage(), QStringLiteral("drives"));
        shows(QStringLiteral("bringCard"), QStringLiteral("68-bring-usb"));
        // The buttons stand whole inside the window, below its own bar.
        QQuickItem *bringThem = find(full, QStringLiteral("bringSaved"));
        QVERIFY(bringThem->mapToScene(QPointF(0, bringThem->height())).y() <= full->height());
        QMetaObject::invokeMethod(find(full, QStringLiteral("bringSaved")), "clicked");
        QTRY_COMPARE(bring->stage(), QStringLiteral("files"));
        shows(QStringLiteral("bringCard"), QStringLiteral("69-bring-usb-files"));
        QMetaObject::invokeMethod(find(full, QStringLiteral("bringNext")), "clicked");
        QCOMPARE(bring->stage(), QStringLiteral("programs"));
        shows(QStringLiteral("bringCard"), QStringLiteral("70-bring-programs"));
        full->setGeometry(0, 0, 420, 800);
        shows(QStringLiteral("bringCard"), QStringLiteral("71-bring-programs-narrow"));
        full->setGeometry(0, 0, 560, 680);
        QMetaObject::invokeMethod(find(full, QStringLiteral("bringNext")), "clicked");
        QCOMPARE(bring->stage(), QStringLiteral("setup"));
        settle();
        shows(QStringLiteral("bringCard"), QStringLiteral("72-bring-usb-setup"));
        QMetaObject::invokeMethod(find(full, QStringLiteral("bringStart")), "clicked");
        QTRY_COMPARE_WITH_TIMEOUT(bring->stage(), QStringLiteral("done"), 15000);
        shows(QStringLiteral("bringCard"), QStringLiteral("73-bring-usb-done"));
        bring->close();
        // The same drive, still open in someone else's account.
        bring->setProgram({QStringLiteral("/bin/sh"), QStringLiteral("-c"),
                           QStringLiteral("echo '{\"brought\": [], \"drives\": [{\"device\": \"/dev/s1\", \"label\": \"KINGSTON\", "
                                          "\"filesystem\": \"exfat\", \"awaited\": true, \"elsewhere\": true}]}'")});
        QVERIFY(opens(QStringLiteral("bring")));
        QTRY_COMPARE(bring->stage(), QStringLiteral("drives"));
        QVERIFY(!isShown(full, QStringLiteral("bringSaved")));
        shows(QStringLiteral("bringCard"), QStringLiteral("74-bring-elsewhere"));
        bring->close();
        full->setGeometry(0, 0, 560, 800);

        QVERIFY(opens(QStringLiteral("restore")));
        QTRY_COMPARE(restore->stage(), QStringLiteral("ready"));
        shows(QStringLiteral("restoreCard"), QStringLiteral("35-restore-ready"));
        // Three restore points or fewer leave nothing to clear.
        QVERIFY(!isShown(full, QStringLiteral("restoreClearOlder")));
        restore->setLookScript(printing(QStringLiteral("restore-look-many.txt")));
        restore->check();
        QTRY_COMPARE(restore->stage(), QStringLiteral("ready"));
        QTRY_VERIFY(isShown(full, QStringLiteral("restoreClearOlder")));
        shows(QStringLiteral("restoreCard"), QStringLiteral("35a-restore-older"));
        restore->askClearOlder();
        QCOMPARE(restore->stage(), QStringLiteral("confirmClear"));
        QVERIFY(isShown(full, QStringLiteral("restoreCancelDelete")));
        shows(QStringLiteral("restoreCard"), QStringLiteral("35b-restore-confirm-clear"));
        restore->cancelDelete();
        QCOMPARE(restore->stage(), QStringLiteral("ready"));
        restore->choose(313);
        shows(QStringLiteral("restoreCard"), QStringLiteral("36-restore-chosen"));
        restore->askDelete();
        QCOMPARE(restore->stage(), QStringLiteral("confirmDelete"));
        QVERIFY(isShown(full, QStringLiteral("restoreCancelDelete")));
        shows(QStringLiteral("restoreCard"), QStringLiteral("36b-restore-confirm-delete"));
        restore->cancelDelete();
        QCOMPARE(restore->stage(), QStringLiteral("chosen"));

        QVERIFY(opens(QStringLiteral("health")));
        QTRY_COMPARE(health->stage(), QStringLiteral("done"));
        shows(QStringLiteral("healthCard"), QStringLiteral("37-health"));
        // A problem no card fixes is copied, to ask someone about.
        QQuickItem *services = find(full, QStringLiteral("health-services"));
        QVERIFY(services);
        QCOMPARE(services->property("button").toString(), QStringLiteral("Got it"));
        QCOMPARE(services->property("second").toString(), QStringLiteral("Copy for help"));
        QMetaObject::invokeMethod(services, "secondClicked");
        QTRY_COMPARE(services->property("second").toString(), QStringLiteral("Copied"));
        QVERIFY(QGuiApplication::clipboard()->text().contains(QStringLiteral("bluetooth-autoconnect.service")));
        QVERIFY(QGuiApplication::clipboard()->text().contains(QStringLiteral("About my computer:")));
        shows(QStringLiteral("healthCard"), QStringLiteral("37b-health-copied"));

        // Got it leaves it in the list, counted no more, and Undo brings it
        // back. With nothing left to look at, all is good.
        {
            const int before = health->attention();
            QMetaObject::invokeMethod(services, "clicked");
            QTRY_COMPARE(health->attention(), before - 1);
            const auto button = [&](const char *name) {
                QQuickItem *row = find(full, QString::fromLatin1(name));
                return row ? row->property("button").toString() : QString();
            };
            QTRY_COMPARE(button("health-services"), QStringLiteral("Undo"));
            QMetaObject::invokeMethod(find(full, QStringLiteral("health-services")), "clicked");
            QTRY_COMPARE(health->attention(), before);
            QTRY_COMPARE(button("health-services"), QStringLiteral("Got it"));

            const QString crashed = QDateTime::currentDateTime().addDays(-1).toString(QStringLiteral("yyyy-MM-dd"));
            const qint64 at = QDateTime::fromString(crashed + QStringLiteral("T12:00:00"), Qt::ISODate).toMSecsSinceEpoch() * 1000;
            QTemporaryDir plain;
            QFile look(plain.filePath(QStringLiteral("look")));
            QVERIFY(look.open(QIODevice::WriteOnly));
            look.write("@@ failed\n@@ disk\n975000000 520000000\n@@ drive\nSmartFailing: false\nSmartUpdated: 5\n@@ snapper\nyes\n"
                       "@@ launchers\n@@ crashes\nread\n");
            for (int i = 0; i < 4; ++i)
                look.write(QByteArray::number(at - i * 60000000LL) + "\t/opt/discord/Discord\n");
            look.write("@@ end\n");
            look.close();
            health->setLookScript(QStringLiteral("cat '%1'").arg(look.fileName()));
            health->check();
            QTRY_COMPARE(health->stage(), QStringLiteral("done"));
            QCOMPARE(health->attention(), 1);
            shows(QStringLiteral("healthCard"), QStringLiteral("37c-health-crashes"));
            QMetaObject::invokeMethod(find(full, QStringLiteral("health-crashes")), "clicked");
            QTRY_COMPARE(find(full, QStringLiteral("healthHeading"))->property("text").toString(), QStringLiteral("All good"));
            QTRY_COMPARE(button("health-crashes"), QStringLiteral("Undo"));
            shows(QStringLiteral("healthCard"), QStringLiteral("37d-health-seen"));
            QMetaObject::invokeMethod(find(full, QStringLiteral("health-crashes")), "clicked");
            QTRY_COMPARE(health->attention(), 1);
        }

        // Protector, the Security page, read from a register of the test's
        // own; its jobs run through a stand-in client.
        {
            ProtectorHelper *protector = c.protectorHelper();
            QTemporaryDir jobs;
            const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            const QString weekAgo = QDateTime::currentDateTimeUtc().addDays(-3).toString(Qt::ISODate);
            QString state = QStringLiteral(R"({"protector":{"downloads":{"on":true,"available":true},"startup":{"on":true,"available":true},)"
                                           R"("secrets":{"on":true,"available":true},"firewall":{"on":true,"available":true},)"
                                           R"("tightening":{"on":true,"available":true},"remoteLogin":{"on":false,"available":true},)"
                                           R"("checkedToday":4,"weekly":{"time":"%1","index":71,"warnings":[]},"setAside":[]}})").arg(weekAgo);
            QString alerts = QStringLiteral("[]");
            protector->setReader([&state, &alerts](const QString &method) { return method == QLatin1String("State") ? state : alerts; });
            QVERIFY(opens(QStringLiteral("protector")));
            QTRY_COMPARE(protector->stage(), QStringLiteral("done"));
            QCOMPARE(full->title(), QStringLiteral("Protector"));
            QCOMPARE(find(full, QStringLiteral("protectorHeading"))->property("text").toString(), QStringLiteral("Protected"));
            shows(QStringLiteral("protectorCard"), QStringLiteral("38-protector-protected"));

            // Something to decide, and a download set aside.
            alerts = QStringLiteral(R"([{"id":"a2","rule":"startup","level":"island","title":"A program you may not know will start when you sign in",)"
                                    R"("body":"“Update helper” runs a program from outside the app store and the system: /home/test/.cache/upd/run. If you didn't set this up, stop it; you can put it back from Protector.","actions":["keep","stop"]},)"
                                    R"({"id":"a1","rule":"malware","level":"island","title":"Protector set a harmful download aside",)"
                                    R"("body":"“free-vpn-setup.exe” matches Win.Trojan.Agent-1234, a known harmful program, so it was moved where it can't run. Nothing else was touched. You can put it back from Protector.","actions":["open"]}])");
            state.replace(QStringLiteral(R"("setAside":[])"),
                          QStringLiteral(R"("setAside":[{"id":"i1","kind":"download","name":"free-vpn-setup.exe","signature":"Win.Trojan.Agent-1234","when":"%1"}])").arg(now));
            protector->check();
            QTRY_COMPARE(protector->stage(), QStringLiteral("done"));
            QCOMPARE(find(full, QStringLiteral("protectorHeading"))->property("text").toString(), QStringLiteral("2 things to decide"));
            QCOMPARE(full->title(), QStringLiteral("Protector · 2 to decide"));
            QVERIFY(find(full, QStringLiteral("alert-startup")));
            shows(QStringLiteral("protectorCard"), QStringLiteral("38a-protector-decide"));

            // Stop goes through the register's client, and a closed password
            // prompt changes nothing and says so.
            protector->setClient({QStringLiteral("/bin/sh"), QStringLiteral("-c"), QStringLiteral("echo \"$@\" > '%1/protector-job'; exit 126").arg(jobs.path()),
                                  QStringLiteral("client")});
            QMetaObject::invokeMethod(find(full, QStringLiteral("alertStop")), "clicked");
            QTRY_COMPARE(protector->problem(), QStringLiteral("The password prompt was closed, so nothing was changed."));
            QTRY_VERIFY(!protector->busy());
            QFile ran(jobs.filePath(QStringLiteral("protector-job")));
            QVERIFY(ran.open(QIODevice::ReadOnly));
            QCOMPARE(QString::fromUtf8(ran.readAll()).trimmed(), QStringLiteral("call startup-off a2"));
            shows(QStringLiteral("protectorCard"), QStringLiteral("38b-protector-refused"));

            // Partly off, and a weekly check with something to fix.
            alerts = QStringLiteral("[]");
            state = QStringLiteral(R"({"protector":{"downloads":{"on":false,"available":true},"startup":{"on":true,"available":true},)"
                                   R"("secrets":{"on":true,"available":false,"why":"Needs the system's audit service, which isn't running."},"firewall":{"on":false,"available":true},)"
                                   R"("tightening":{"on":false,"available":true},"remoteLogin":{"on":true,"available":true},)"
                                   R"("weekly":{"time":"%1","index":58,"warnings":["No password set for the boot menu","Old kernel modules left behind"]},"setAside":[]}})").arg(weekAgo);
            protector->check();
            QTRY_COMPARE(protector->stage(), QStringLiteral("done"));
            QCOMPARE(find(full, QStringLiteral("protectorHeading"))->property("text").toString(), QStringLiteral("Protection is partly off"));
            QVERIFY(find(full, QStringLiteral("protector-firewall"))->property("switches").toBool());
            QVERIFY(!find(full, QStringLiteral("protector-firewall"))->property("checked").toBool());
            QCOMPARE(find(full, QStringLiteral("protectorAllOn"))->property("text").toString(), QStringLiteral("Turn everything on"));
            shows(QStringLiteral("protectorCard"), QStringLiteral("38c-protector-partly-off"));

            // The hourly copies of the person's files, and one brought back.
            const QDateTime hour = QDateTime::currentDateTime().addSecs(-1200);
            const auto at = [&hour](int hoursAgo) { return hour.addSecs(-3600 * hoursAgo).toUTC().toString(Qt::ISODate); };
            state = QStringLiteral(R"({"protector":{"downloads":{"on":true,"available":true},"startup":{"on":true,"available":true},)"
                                   R"("secrets":{"on":true,"available":true},"firewall":{"on":true,"available":true},)"
                                   R"("tightening":{"on":true,"available":true},"remoteLogin":{"on":false,"available":true},)"
                                   R"("weekly":{"time":"%1","index":71,"warnings":[]},"setAside":[],"copies":{"count":31,"newest":"%2"}}})")
                        .arg(weekAgo, at(0));
            protector->check();
            QTRY_COMPARE(protector->stage(), QStringLiteral("done"));
            QCOMPARE(find(full, QStringLiteral("protector-copies"))->property("button").toString(), QStringLiteral("Bring a file back"));
            shows(QStringLiteral("protectorCard"), QStringLiteral("38e-protector-copies"));
            const QString script = QStringLiteral(
                "case $2 in\n"
                "home-copies) echo '[{\"number\":31,\"time\":\"%1\"},{\"number\":30,\"time\":\"%2\"},{\"number\":29,\"time\":\"%3\"},{\"number\":12,\"time\":\"%4\"}]' ;;\n"
                "home-look) if [ -z \"$4\" ]; then echo '[{\"name\":\"Documents\",\"folder\":true,\"size\":0,\"time\":\"%2\"},{\"name\":\"Pictures\",\"folder\":true,\"size\":0,\"time\":\"%2\"}]';"
                " else echo '[{\"name\":\"Trip\",\"folder\":true,\"size\":0,\"time\":\"%3\"},{\"name\":\"Budget 2027.ods\",\"folder\":false,\"size\":48211,\"time\":\"%3\"},"
                "{\"name\":\"Cover letter.odt\",\"folder\":false,\"size\":20480,\"time\":\"%2\"}]'; fi ;;\n"
                "home-bring) echo \"brought back as /home/test/Documents/Cover letter (copy from 22 Dec 09:40).odt\" ;;\n"
                "esac\n").arg(at(0), at(1), at(2), at(26));
            protector->setClient({QStringLiteral("/bin/sh"), QStringLiteral("-c"), script, QStringLiteral("client")});
            QMetaObject::invokeMethod(find(full, QStringLiteral("protector-copies")), "clicked");
            QTRY_COMPARE(protector->copies().size(), 4);
            QTRY_VERIFY(!protector->busy());
            QCOMPARE(find(full, QStringLiteral("protectorHeading"))->property("text").toString(), QStringLiteral("Bring a file back"));
            shows(QStringLiteral("protectorCard"), QStringLiteral("38f-protector-pick-a-time"));
            QMetaObject::invokeMethod(find(full, QStringLiteral("copy-30")), "clicked");
            QTRY_COMPARE(protector->copy(), 30);
            QTRY_VERIFY(!protector->busy());
            QMetaObject::invokeMethod(find(full, QStringLiteral("entry-Documents")), "clicked");
            QTRY_COMPARE(protector->folder(), QStringLiteral("Documents"));
            QTRY_VERIFY(!protector->busy());
            shows(QStringLiteral("protectorCard"), QStringLiteral("38g-protector-folder"));
            QMetaObject::invokeMethod(find(full, QStringLiteral("entry-Cover letter.odt")), "clicked");
            QTRY_VERIFY(!protector->brought().isEmpty());
            QTRY_VERIFY(!protector->busy());
            QVERIFY(isShown(full, QStringLiteral("protectorBrought")));
            shows(QStringLiteral("protectorCard"), QStringLiteral("38h-protector-brought-back"));
            QMetaObject::invokeMethod(find(full, QStringLiteral("filesDone")), "clicked");
            QVERIFY(!protector->filesOpen());

            // Upkeep from the register, each with its Do it where one tap
            // mends it.
            alerts = QStringLiteral(R"([{"id":"u1","rule":"upkeep","key":"copies","level":"island","title":"The hourly copies of your files stopped",)"
                                    "\"body\":\"The newest is from 20 Dec, 08:00, so a file changed or deleted since then can\'t be brought back from Protector.\",\"actions\":[\"keep\"],"
                                    R"("fix":{"job":"start-service","arguments":["snapper-timeline.service"],"text":"Start it again"}},)"
                                    R"({"id":"u2","rule":"upkeep","key":"service:cups.service","level":"ticker","title":"“CUPS Scheduler” stopped working",)"
                                    "\"body\":\"A part of the system that runs in the background (cups.service) stopped. Starting it again usually brings it back; if it stops again, Health check shows what it said last.\",\"actions\":[\"keep\"],"
                                    R"("fix":{"job":"start-service","arguments":["cups.service"],"text":"Start it again"}}])");
            protector->check();
            QTRY_COMPARE(protector->stage(), QStringLiteral("done"));
            QCOMPARE(find(full, QStringLiteral("protectorHeading"))->property("text").toString(), QStringLiteral("2 things to decide"));
            QVERIFY(isShown(full, QStringLiteral("alertFix")));
            shows(QStringLiteral("protectorCard"), QStringLiteral("38i-protector-upkeep"));
            protector->setClient({QStringLiteral("/bin/sh"), QStringLiteral("-c"), QStringLiteral("echo \"$@\" > '%1/protector-fix'").arg(jobs.path()),
                                  QStringLiteral("client")});
            QMetaObject::invokeMethod(find(full, QStringLiteral("alertFix")), "clicked");
            QTRY_VERIFY(QFileInfo::exists(jobs.filePath(QStringLiteral("protector-fix"))));
            QTRY_VERIFY(!protector->busy());
            QFile fixed(jobs.filePath(QStringLiteral("protector-fix")));
            QVERIFY(fixed.open(QIODevice::ReadOnly));
            QCOMPARE(QString::fromUtf8(fixed.readAll()).trimmed(), QStringLiteral("call start-service snapper-timeline.service"));
            // Only the job a warning names, and only that one job.
            alerts = QStringLiteral(R"([{"id":"u3","rule":"upkeep","level":"island","title":"x","body":"y","actions":["keep"],)"
                                    R"("fix":{"job":"remove","arguments":["firefox"],"text":"Do it"}}])");
            protector->check();
            QTRY_VERIFY(!protector->busy());
            QFile::remove(jobs.filePath(QStringLiteral("protector-fix")));
            protector->fix(QStringLiteral("u3"));
            QVERIFY(!protector->busy());
            QVERIFY(!QFileInfo::exists(jobs.filePath(QStringLiteral("protector-fix"))));

            // Without the register: said, with the way out.
            state.clear();
            protector->check();
            QCOMPARE(protector->stage(), QStringLiteral("missing"));
            QVERIFY(isShown(full, QStringLiteral("protectorClose")));
            shows(QStringLiteral("protectorCard"), QStringLiteral("38d-protector-missing"));
            QMetaObject::invokeMethod(protector, "close");
        }

        // What changed, from a look written for today, so the days read as
        // they would on the computer.
        QTemporaryDir changesDir;
        {
            const QDateTime now = QDateTime::currentDateTime();
            const auto stamp = [&now](int daysAgo, const QString &time) {
                return QStringLiteral("[%1T%2+0000]").arg(now.date().addDays(-daysAgo).toString(Qt::ISODate), time);
            };
            const auto secs = [&now](int daysAgo) { return QString::number(now.addDays(-daysAgo).toSecsSinceEpoch()); };
            QFile look(changesDir.filePath(QStringLiteral("look.txt")));
            QVERIFY(look.open(QIODevice::WriteOnly));
            look.write(QStringLiteral(
                "@@ pacman\n"
                "%1 [ALPM] upgraded plasma-workspace (6.7.3-1 -> 6.7.4-1)\n"
                "%1 [ALPM] upgraded linux-cachyos (6.17.1-2 -> 6.17.2-1)\n"
                "%1 [ALPM] upgraded mesa (1:25.2.3-1 -> 1:25.2.4-1)\n"
                "%1 [ALPM] upgraded firefox (131.0-1 -> 132.0-1)\n"
                "%1 [ALPM] upgraded libfoo (1-1 -> 2-1)\n"
                "%2 [ALPM] installed vlc (3.0.21-1)\n"
                "%2 [ALPM] installed libvlc-dep (1-1)\n"
                "@@ explicit\nfirefox\nvlc\n"
                "@@ settings\n%3 kwinrc\n%3 kdeglobals\n%4 kcminputrc\n"
                "@@ failed\nsystem|bluetooth.service|%3|Starting Bluetooth service...\037Failed to set mode: Blocked through "
                "rfkill (0x12)|Bluetooth service\n"
                "@@ kernel\n6.17.1-2-cachyos\nmissing\n"
                "@@ snapper\nyes\n@@ end\n")
                           .arg(stamp(1, QStringLiteral("09:10:00")), stamp(3, QStringLiteral("08:00:00")), secs(0), secs(3))
                           .toUtf8());
        }
        // Core's copies of the settings, taken an hour ago; since then the
        // screen's scale, a shortcut and a widget changed.
        QTemporaryDir configDir;
        QTemporaryDir historyDir;
        const auto setting = [&configDir](const QString &file, const QByteArray &text) {
            QFile out(configDir.filePath(file));
            QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
            out.write(text);
        };
        const QByteArray outputs = R"([{"name":"outputs","data":[{"connectorName":"eDP-1","scale":1.75,"transform":"Normal"}]}])";
        const QString applets = QStringLiteral("plasma-org.kde.plasma.desktop-appletsrc");
        setting(QStringLiteral("kwinoutputconfig.json"), outputs);
        setting(QStringLiteral("kglobalshortcutsrc"), "[kwin]\nTile windows=Meta+T,Meta+T,Tile windows\n");
        setting(applets, "[Containments][1]\nplugin=org.kde.panel\n");
        const QDateTime changedAt = QDateTime::currentDateTime().addSecs(-1800);
        {
            SettingsHistory history(historyDir.path(), configDir.path());
            history.look(QDateTime::currentDateTime().addSecs(-3600));
            QByteArray scaled = outputs;
            scaled.replace("1.75", "1.5");
            setting(QStringLiteral("kwinoutputconfig.json"), scaled);
            setting(QStringLiteral("kglobalshortcutsrc"), "[kwin]\nTile windows=none,Meta+T,Tile windows\n");
            setting(applets, "[Containments][1]\nplugin=org.kde.panel\n\n[Containments][1][Applets][7]\n"
                             "plugin=org.kde.plasma.digitalclock\n");
            QCOMPARE(history.look(changedAt).size(), 3);
        }
        RecentChanges *recent = c.recentChanges();
        recent->setSettingsHistory(historyDir.path(), configDir.path());
        recent->setProgram(QStringLiteral("/usr/bin/split-rock"));
        recent->setLookScript(QStringLiteral("cat '") + changesDir.filePath(QStringLiteral("look.txt")) + QLatin1Char('\''));
        recent->setRecords([] {
            ChangeRunner::Record pointer;
            pointer.id = QStringLiteral("c1");
            pointer.made = QDateTime::currentDateTime().addSecs(-3600);
            pointer.proposal.title = QStringLiteral("Use the Bibata pointer");
            pointer.proposal.undo = QStringLiteral("plasma-apply-cursortheme breeze_cursors");
            pointer.status = QStringLiteral("done");
            return QList<ChangeRunner::Record>{pointer};
        });
        QVERIFY(opens(QStringLiteral("changes")));
        QTRY_COMPARE(recent->stage(), QStringLiteral("ready"));
        shows(QStringLiteral("changesCard"), QStringLiteral("42-changes-ready"));
        // Today's own tile, the last of its week, stands clear of the page's
        // shaded edge and its turned corner.
        {
            QQuickItem *today = find(full, QStringLiteral("day-") + QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd")));
            QVERIFY(today);
            QVERIFY(today->x() + today->width() <= 274 && today->y() + today->height() <= 256);
        }
        QQuickItem *changes = find(full, QStringLiteral("changesCard"));
        QVERIFY(changes);
        changes->setProperty("all", true);

        // Each row says what changed, with its way back on it.
        const QString secs = QString::number(changedAt.toSecsSinceEpoch());
        QQuickItem *scale = find(full, QStringLiteral("change-setting-kwinoutputconfig.json-%1-eDP-1").arg(secs));
        QVERIFY(scale);
        QCOMPARE(scale->property("title").toString(), QStringLiteral("Built-in screen: scale 175% to 150%"));
        QCOMPARE(scale->property("button").toString(), QStringLiteral("Put back"));
        QQuickItem *keys = find(full, QStringLiteral("change-setting-kglobalshortcutsrc-%1").arg(secs));
        QVERIFY(keys);
        QCOMPARE(keys->property("title").toString(), QStringLiteral("Shortcut for Tile windows removed"));
        QCOMPARE(keys->property("button").toString(), QStringLiteral("Put back"));
        // Put back asks first, as a change from a card.
        QMetaObject::invokeMethod(scale, "clicked");
        QTRY_VERIFY(changes->property("asking").toBool());
        QQuickItem *heading = find(full, QStringLiteral("changesHeading"));
        QVERIFY(heading);
        QCOMPARE(heading->property("text").toString(), QStringLiteral("Put it back as it was?"));
        QVERIFY(isShown(full, QStringLiteral("changesShowMe")));
        shows(QStringLiteral("changesCard"), QStringLiteral("42a-changes-put-back"));
        QMetaObject::invokeMethod(find(full, QStringLiteral("changesNotNow")), "clicked");
        QTRY_VERIFY(!changes->property("asking").toBool());

        // A service that stopped working starts again, with what it said.
        QQuickItem *stopped = find(full, QStringLiteral("change-service-bluetooth.service"));
        QVERIFY(stopped);
        QCOMPARE(stopped->property("button").toString(), QStringLiteral("Start it again"));
        QVERIFY(stopped->property("detail").toString().startsWith(QStringLiteral("Said \"Failed to set mode")));
        QMetaObject::invokeMethod(stopped, "clicked");
        QTRY_VERIFY(changes->property("asking").toBool());
        QCOMPARE(heading->property("text").toString(), QStringLiteral("Start Bluetooth service again?"));
        shows(QStringLiteral("changesCard"), QStringLiteral("42b-changes-start-again"));
        QMetaObject::invokeMethod(find(full, QStringLiteral("changesNotNow")), "clicked");
        QTRY_VERIFY(!changes->property("asking").toBool());

        // A widget has no safe way back yet: copied for help, exactly.
        QQuickItem *widget = find(full, QStringLiteral("change-setting-%1-%2").arg(applets, secs));
        QVERIFY(widget);
        QCOMPARE(widget->property("title").toString(), QStringLiteral("Added the Digital clock widget"));
        QCOMPARE(widget->property("button").toString(), QStringLiteral("Copy for help"));
        QMetaObject::invokeMethod(widget, "clicked");
        QTRY_COMPARE(widget->property("button").toString(), QStringLiteral("Copied"));
        const QString copied = QGuiApplication::clipboard()->text();
        QVERIFY2(copied.contains(QStringLiteral("Exactly, in ~/.config:")), qPrintable(copied));
        QVERIFY(copied.contains(QStringLiteral("plugin: not set to org.kde.plasma.digitalclock")));
        QVERIFY(copied.contains(QStringLiteral("About my computer:")));
        shows(QStringLiteral("changesCard"), QStringLiteral("42c-changes-copied"));
        // Opened at one change, as from Core's History: its question is asked
        // at once, and Not now leaves the list with its row marked, once.
        QVERIFY(c.openChore(QStringLiteral("changes"), QStringLiteral("setting-kwinoutputconfig.json-%1-eDP-1").arg(secs)));
        QTRY_COMPARE(recent->stage(), QStringLiteral("ready"));
        changes = find(full, QStringLiteral("changesCard"));
        QTRY_VERIFY(changes->property("asking").toBool());
        QMetaObject::invokeMethod(find(full, QStringLiteral("changesNotNow")), "clicked");
        QTRY_VERIFY(!changes->property("asking").toBool());
        QCOMPARE(changes->property("marked").toString(), QStringLiteral("setting-kwinoutputconfig.json-%1-eDP-1").arg(secs));
        QVERIFY(recent->openedAt().isEmpty());
        shows(QStringLiteral("changesCard"), QStringLiteral("42d-changes-opened-at"));
        // One with nothing to ask is only marked.
        QVERIFY(c.openChore(QStringLiteral("changes"), QStringLiteral("own-c1")));
        QTRY_COMPARE(changes->property("marked").toString(), QStringLiteral("own-c1"));
        QVERIFY(!changes->property("asking").toBool());
        changes->setProperty("all", true);
        // The whole card at once, for the screens.
        full->setGeometry(0, 0, 560, 1500);
        shows(QStringLiteral("changesCard"), QStringLiteral("45-changes-whole"));
        full->setGeometry(0, 0, 560, 800);
        recent->setRecords({});
        QVERIFY(opens(QStringLiteral("changes")));
        QTRY_COMPARE(recent->stage(), QStringLiteral("ready"));
        shows(QStringLiteral("changesCard"), QStringLiteral("43-changes-nothing-to-undo"));

        // A narrow window, as a Bento column: nothing runs past its edge.
        full->setGeometry(0, 0, 420, 800);
        QVERIFY(opens(QStringLiteral("changes")));
        QTRY_COMPARE(recent->stage(), QStringLiteral("ready"));
        shows(QStringLiteral("changesCard"), QStringLiteral("44-changes-narrow"));
        QVERIFY(opens(QStringLiteral("health")));
        QTRY_COMPARE(health->stage(), QStringLiteral("done"));
        shows(QStringLiteral("healthCard"), QStringLiteral("40-health-narrow"));
        QVERIFY(opens(QStringLiteral("space")));
        QTRY_COMPARE(space->stage(), QStringLiteral("ready"));
        shows(QStringLiteral("spaceCard"), QStringLiteral("41-space-narrow"));
        space->close();
        QTRY_VERIFY(!full->isVisible());
    }

    // Undo is one tap for one change. The next change never comes under the
    // finger: a second tap, however late, undoes nothing, and another
    // change's own Undo asks first.
    void aSecondTapNeverUndoesAnotherChange()
    {
        QTemporaryDir store;
        const auto made = [&store](const QString &id, const QString &title, int minutesAgo) {
            ChangeRunner::Record record;
            record.id = id;
            record.made = QDateTime::currentDateTime().addSecs(-60 * minutesAgo);
            record.status = QStringLiteral("done");
            record.proposal.title = title;
            record.proposal.what = title;
            record.proposal.why = QStringLiteral("You asked for it.");
            record.proposal.command = QStringLiteral("true");
            record.proposal.undo = QStringLiteral("true");
            QDir().mkpath(store.filePath(id));
            QFile file(store.filePath(id + QStringLiteral("/change.json")));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(QJsonDocument(record.toJson()).toJson());
        };
        made(QStringLiteral("newest"), QStringLiteral("Put back: Blur effect turned off"), 5);
        made(QStringLiteral("before"), QStringLiteral("Put back: Top left corner"), 6);
        made(QStringLiteral("first"), QStringLiteral("Put back: Wallpaper changed"), 7);
        Helpers c(store.path());
        c.recentChanges()->setLookScript(QStringLiteral("printf '@@ pacman\\n@@ end\\n'"));
        QTemporaryDir configDir;
        QTemporaryDir historyDir;
        c.recentChanges()->setSettingsHistory(historyDir.path(), configDir.path());
        const auto status = [&c](const QString &id) {
            for (const ChangeRunner::Record &record : c.changeRunner()->records()) {
                if (record.id == id)
                    return record.status;
            }
            return QString();
        };
        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, c));
        QVERIFY(window);
        QQuickWindow *full = window.get();
        full->setGeometry(0, 0, 560, 800);
        QVERIFY(c.openChore(QStringLiteral("changes")));
        full->show();
        QVERIFY(QTest::qWaitForWindowExposed(full));
        QTRY_VERIFY(isShown(full, QStringLiteral("changesUndoLatest")));
        QTRY_VERIFY(!find(full, QStringLiteral("changesUndoLatest"))->property("settling").toBool());
        settle();
        QQuickItem *button = find(full, QStringLiteral("changesUndoLatest"));
        const QPoint finger = button->mapToScene(QPointF(button->width() / 2, button->height() / 2)).toPoint();
        QTest::mouseClick(full, Qt::LeftButton, {}, finger);
        // Taps while it is being undone, right after, and well after.
        QTest::mouseClick(full, Qt::LeftButton, {}, finger);
        QTRY_COMPARE_WITH_TIMEOUT(status(QStringLiteral("newest")), QStringLiteral("undone"), 10000);
        QTRY_VERIFY(!c.changing());
        QQuickItem *heading = find(full, QStringLiteral("changesHeading"));
        QTRY_COMPARE(heading->property("text").toString(), QStringLiteral("Undone: Put back: Blur effect turned off"));
        QVERIFY(!isShown(full, QStringLiteral("changesUndoLatest")));
        settle();
        shoot(full, QStringLiteral("46-changes-undone"));
        // On every row too, wherever the list has moved to.
        QTest::mouseClick(full, Qt::LeftButton, {}, finger);
        QTRY_COMPARE(c.recentChanges()->stage(), QStringLiteral("ready"));
        QTest::qWait(600);
        QVERIFY(!c.changing());
        QCOMPARE(status(QStringLiteral("before")), QStringLiteral("done"));
        QCOMPARE(status(QStringLiteral("first")), QStringLiteral("done"));

        // Another is undone from its own row, once it is said yes to.
        QQuickItem *changes = find(full, QStringLiteral("changesCard"));
        QTRY_VERIFY(find(full, QStringLiteral("change-own-before")));
        QMetaObject::invokeMethod(find(full, QStringLiteral("change-own-before")), "clicked");
        QTRY_VERIFY(changes->property("asking").toBool());
        QCOMPARE(heading->property("text").toString(), QStringLiteral("Undo it?"));
        QVERIFY(!c.changing());
        QCOMPARE(status(QStringLiteral("before")), QStringLiteral("done"));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("47-changes-undo-asks"));
        QMetaObject::invokeMethod(find(full, QStringLiteral("changesDoIt")), "clicked");
        QTRY_COMPARE_WITH_TIMEOUT(status(QStringLiteral("before")), QStringLiteral("undone"), 10000);
        QTRY_COMPARE(heading->property("text").toString(), QStringLiteral("Undone: Put back: Top left corner"));
        QVERIFY(!isShown(full, QStringLiteral("changesUndoLatest")));
        QCOMPARE(status(QStringLiteral("first")), QStringLiteral("done"));
    }

    // Each Helper with nothing for the person to do: said plainly, whole at
    // every width, and with no main button that would do nothing.
    void aHelperSaysWhenNothingIsLeft()
    {
        QTemporaryDir store;
        Helpers c(store.path());
        const QString chores = QStringLiteral(FIXTURES_DIR "/chores/");
        const auto says = [](const QString &text) { return QStringLiteral("cat <<'LOOK'\n%1\nLOOK").arg(text); };
        c.systemUpdate()->setLookScript(says(QStringLiteral("@@ system\n@@ community\n@@ apps\n@@ free\n48000000\n@@ power\nac 1\n@@ snapshots\nyes\n@@ lastupdate\n[2026-12-22T09:12:44-0600] [PACMAN] starting full system upgrade\n@@ news\n@@ end")));
        c.spaceCleanup()->setLookScript(says(QStringLiteral("@@ disk\n500000000 320000000\n@@ pkgcache\n@@ journal\n@@ cache\n@@ trash\n0 0\n@@ snapshots\n@@ end")));
        c.spaceCleanup()->setYoursScript(says(QStringLiteral("@@ explicit\n@@ end")));
        c.restorePoints()->setLookScript(says(QStringLiteral("@@ snapper\nyes\n@@ list\n{\"root\": []}\n@@ end")));
        c.healthCheck()->setLookScript(says(QStringLiteral("@@ failed\n@@ disk\n500000000 320000000\n@@ drive\n    SmartCriticalWarning:       []\n    SmartPercentUsed:           7\n"
                                                            "@@ battery\n54000000 56000000 40\n@@ lastupdate\n[%1] [PACMAN] starting full system upgrade\n"
                                                            "@@ snapper\nyes\n@@ pacnew\n@@ crashes\nread\n@@ end")
                                                 .arg(QDateTime::currentDateTime().toString(Qt::ISODate))));
        c.appInstall()->setYoursScript(says(QStringLiteral("@@ explicit\n@@ end")));
        c.appInstall()->setSearchScript(says(QStringLiteral("@@ shelf\n@@ flathub\n@@ end")));
        c.recentChanges()->setLookScript(says(QStringLiteral("@@ pacman\n@@ end")));
        c.recentChanges()->setRecords({});
        QVERIFY(QDir(store.path()).mkpath(QStringLiteral("Downloads")));
        c.tidyUp()->setFolders({store.filePath(QStringLiteral("Downloads"))});
        QQmlApplicationEngine engine;
        std::unique_ptr<QQuickWindow> window(open(engine, c));
        QVERIFY(window);
        QQuickWindow *full = window.get();
        full->setGeometry(0, 0, 560, 800);
        const struct { const char *name, *query, *card, *heading, *said; } each[] = {
            {"update", "", "updateCard", "updateHeading", "Everything is up to date"},
            {"space", "", "spaceCard", "spaceHeading", "Nothing needs clearing"},
            {"restore", "", "restoreCard", "restoreHeading", "No restore points yet"},
            {"health", "", "healthCard", "healthHeading", "All good"},
            {"changes", "", "changesCard", "changesHeading", "Nothing changed lately"},
            {"tidy", "", "tidyCard", "tidyHeading", "Nothing to tidy up"},
            {"install", "tuba lessons", "installCard", "installHeading", "Nothing found for “tuba lessons”"},
            {"apps", "", "installCard", "installHeading", "No apps you added"},
        };
        for (const auto &it : each) {
            QVERIFY2(c.openChore(QString::fromUtf8(it.name), QString::fromUtf8(it.query)), it.name);
            full->show();
            QVERIFY(QTest::qWaitForWindowExposed(full));
            QTRY_VERIFY(isShown(full, QString::fromUtf8(it.card)));
            QTRY_COMPARE(find(full, QString::fromUtf8(it.heading))->property("text").toString(), QString::fromUtf8(it.said));
            settle();
            QVERIFY2(overflowing(full).isEmpty(), it.name);
            shoot(full, QStringLiteral("80-nothing-") + QString::fromUtf8(it.name));
        }

        // Cut off, and one that failed: what happens next, and why it did.
        SystemUpdate *update = c.systemUpdate();
        update->setElevate({});
        update->setLookScript(says(QStringLiteral("@@ system\nfirefox 143.0-1 -> 144.0-1\n@@ community\n@@ busy\nstuck\n@@ news\n@@ end")));
        QVERIFY(c.openChore(QStringLiteral("update")));
        QTRY_COMPARE(update->stage(), QStringLiteral("cutoff"));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("81-update-cut-off"));
        update->setAdmin(adminStandIn(QStringLiteral("echo \"error: failed retrieving file 'linux-firmware-with-a-very-long-name-20261124-1-any.pkg.tar.zst' from a.server.example\"; exit 1")));
        update->setLookScript(says(QStringLiteral("@@ system\nfirefox 143.0-1 -> 144.0-1\n@@ launchers\n"
                                                  "firefox\tThe Firefox Web Browser Developer Edition for Everyone Everywhere\n@@ community\n@@ news\n@@ end")));
        update->check();
        QTRY_COMPARE(update->stage(), QStringLiteral("ready"));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("82-update-long-name"));
        update->start();
        update->confirm();
        QTRY_COMPARE_WITH_TIMEOUT(update->stage(), QStringLiteral("failed"), 10000);
        QTRY_VERIFY(isShown(full, QStringLiteral("updateSaid")));
        settle();
        QVERIFY(overflowing(full).isEmpty());
        shoot(full, QStringLiteral("83-update-failed"));
    }

    // The bar moves back and forth until there is a count, then fills from
    // its start: wherever it was at that moment, it goes back there.
    void aBarWithACountStartsAtItsStart()
    {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData("import QtQuick\n"
                          "import \"file://" PROJECT_DIR "/qml\"\n"
                          "Item { id: top; width: 400; height: 60\n"
                          "property alias total: bar.total\n"
                          "QtObject { id: theme; property color accent: 'black'; property color chip: 'grey'\n"
                          "property color text: 'black'; property color quiet: 'grey'; property bool dark: false }\n"
                          "CardProgress { id: bar; barObjectName: 'bar'; done: 40 } }", QUrl());
        QScopedPointer<QObject> made(component.create());
        QVERIFY2(made, qPrintable(component.errorString()));
        QQuickWindow window;
        qobject_cast<QQuickItem *>(made.data())->setParentItem(window.contentItem());
        window.show();
        auto *fill = made->findChild<QQuickItem *>(QStringLiteral("bar"))->childItems().first();
        QTRY_VERIFY(fill->x() > 20);
        made->setProperty("total", 100);
        QCOMPARE(fill->x(), 0.0);
        QTRY_COMPARE(fill->width(), 160.0);
        QCOMPARE(fill->x(), 0.0);
    }
};

QTEST_MAIN(TestSheet)
#include "test_sheet.moc"
