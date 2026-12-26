// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Helpers' pictures: that what shows an amount is drawn to scale, that the
// day outside is the right one, and that a picture nobody is looking at costs
// nothing.
#include "SceneHost.h"

#include <QFile>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>

class TestScene : public QObject
{
    Q_OBJECT

    QQmlEngine m_engine;

    std::unique_ptr<QObject> make(const QByteArray &body)
    {
        QQmlComponent component(&m_engine);
        component.setData("import QtQuick\nimport QtQuick.Window\nimport \"qrc:/goodinput/scene\"\nimport \"qrc:/goodinput/scene/Day.js\" as Day\n"
                          "import \"qrc:/qml\"\nimport \"qrc:/qml/Amounts.js\" as Amounts\n" + body,
                          QUrl(QStringLiteral("qrc:/qml/ForTest.qml")));
        std::unique_ptr<QObject> made(component.create());
        if (!made)
            qWarning().noquote() << component.errorString();
        return made;
    }

    QVariant ask(const QByteArray &expression)
    {
        const auto object = make("QtObject { property var answer: " + expression + " }");
        const QVariant answer = object ? object->property("answer") : QVariant();
        return answer.metaType() == QMetaType::fromType<QJSValue>() ? answer.value<QJSValue>().toVariant() : answer;
    }

private Q_SLOTS:
    void aBoxIsAsBigAsItsDownload_data()
    {
        QTest::addColumn<QByteArray>("parcels");
        QTest::newRow("a usual update") << QByteArray("[{name:'Firmware',bytes:419e6,count:1},{name:'Linux kernel',bytes:148e6,count:2},{name:'Krita',bytes:83e6,count:1},{name:'',bytes:197e6,count:39}]");
        QTest::newRow("one small thing") << QByteArray("[{name:'Notes',bytes:2e6,count:1}]");
        QTest::newRow("only the system's parts") << QByteArray("[{name:'',bytes:310e6,count:80}]");
        QTest::newRow("very big") << QByteArray("[{name:'A',bytes:9e9,count:1},{name:'B',bytes:2e9,count:1},{name:'',bytes:3e9,count:900}]");
        QTest::newRow("many, some tiny") << QByteArray("[1,2,3,4,5,6,7,8,9].map(i => ({name:'App '+i,bytes:Math.pow(3,i)*1e5,count:i})).concat([{name:'',bytes:5e7,count:20}])");
        QTest::newRow("some weigh nothing") << QByteArray("[{name:'Files',bytes:5e7,count:1},{name:'Tiny',bytes:0,count:3}]");
        QTest::newRow("all the same") << QByteArray("[1,2,3,4,5,6].map(i => ({name:'App '+i,bytes:3e8,count:1}))");
    }

    void aBoxIsAsBigAsItsDownload()
    {
        QFETCH(QByteArray, parcels);
        const QVariantMap found = ask("(() => { const all = " + parcels + ", boxes = Amounts.boxes(all, 242, 205);"
                                      " return { boxes: boxes, bytes: all.reduce((s, p) => s + p.bytes, 0), count: all.reduce((s, p) => s + p.count, 0) } })()").toMap();
        const QVariantList boxes = found.value(QStringLiteral("boxes")).toList();
        QVERIFY(!boxes.isEmpty() && boxes.size() <= 6);
        double scale = 0, bytes = 0;
        int count = 0;
        for (const QVariant &each : boxes) {
            const QVariantMap box = each.toMap();
            const double w = box.value(QStringLiteral("width")).toDouble(), h = box.value(QStringLiteral("height")).toDouble();
            const double x = box.value(QStringLiteral("x")).toDouble(), y = box.value(QStringLiteral("y")).toDouble();
            const double perByte = w * h / box.value(QStringLiteral("bytes")).toDouble();
            if (scale > 0)
                QVERIFY2(std::abs(perByte / scale - 1) < 1e-6, "two boxes on two scales");
            scale = perByte;
            QVERIFY(x >= -0.001 && x + w <= 242.001 && y >= -0.001 && y + h <= 205.001);
            bytes += box.value(QStringLiteral("bytes")).toDouble();
            count += box.value(QStringLiteral("count")).toInt();
        }
        // Nothing waiting is left out of the picture.
        QCOMPARE(bytes, found.value(QStringLiteral("bytes")).toDouble());
        QCOMPARE(count, found.value(QStringLiteral("count")).toInt());
        QVERIFY(scale * 1024 * 1024 <= 27.001);
    }

    // Nothing waits: no box. Something waits and nobody said how big: one
    // small box, which claims no size and stands for all of it.
    void anUnsaidSizeIsOneSmallBox()
    {
        QVERIFY(ask("Amounts.boxes([], 242, 205)").toList().isEmpty());
        const QVariantList unsaid = ask("Amounts.boxes([{name:'',bytes:0,count:4}], 242, 205)").toList();
        QCOMPARE(unsaid.size(), 1);
        QCOMPARE(unsaid.first().toMap().value(QStringLiteral("count")).toInt(), 4);
        QCOMPARE(unsaid.first().toMap().value(QStringLiteral("bytes")).toDouble(), 0.0);
    }

    void boxesOpenAsPackagesArrive()
    {
        const QByteArray list("Amounts.boxes([{name:'A',bytes:4e8,count:2},{name:'B',bytes:1e8,count:1},{name:'',bytes:2e8,count:40}], 242, 205)");
        int before = 0;
        for (int done = 0; done <= 43; ++done) {
            const int open = ask("Amounts.opened(" + list + ", " + QByteArray::number(done) + ")").toList().size();
            QVERIFY(open >= before);
            QVERIFY2(done == 43 || open < 3, "the last box opened early");
            before = open;
        }
        QCOMPARE(before, 3);
    }

    // In the jar itself, and while it moves: a layer's height is its amount on
    // the one scale, whatever else is picked.
    void aLayerKeepsItsSizeWhateverElseIsPicked()
    {
        const auto scene = make("Item { id: top; property var picked: [1, 1, 1, 1, 1]\n"
                                "SceneClock { id: hour }\n"
                                "SpacePicture { width: 360; height: 340; clock: hour; layers: [41000, 9000, 700, 27000, 1200].map((kb, i) => ({ kb: kb, colour: '#5491CC', in: top.picked[i] })) } }");
        QVERIFY(scene);
        const QList<double> sizes{41000, 9000, 700, 27000, 1200};
        QList<QObject *> layers;
        std::function<void(QQuickItem *)> look = [&](QQuickItem *item) {
            if (item->objectName().startsWith(QLatin1String("layer-")))
                layers << item;
            for (QQuickItem *child : item->childItems())
                look(child);
        };
        look(qobject_cast<QQuickItem *>(scene.get()));
        QCOMPARE(layers.size(), 5);
        std::sort(layers.begin(), layers.end(), [](QObject *a, QObject *b) { return a->objectName() < b->objectName(); });
        const auto height = [&layers](int i) {
            return layers.at(i)->property("reaches").toDouble() - (i > 0 ? layers.at(i - 1)->property("reaches").toDouble() : 0);
        };
        QVariantList before{1, 1, 1, 1, 1};
        // Each way of picking, from the one before it; half of them one tap away.
        for (int picked : {30, 14, 15, 11, 9, 0, 4, 20, 31}) {
            QVariantList now;
            for (int i = 0; i < 5; ++i)
                now << (picked >> i & 1);
            scene->setProperty("picked", now);
            for (int look = 0; look < 9; ++look) {
                for (int i = 0; i < 5; ++i) {
                    const double full = sizes[i] / 78900 * 176;
                    QVERIFY(std::abs(layers.at(i)->property("tall").toDouble() - full) < 1e-6);
                    if (now[i] == before[i])
                        QVERIFY(std::abs(height(i) - full * now[i].toInt()) < 1e-6);
                    else
                        QVERIFY(height(i) > -1e-6 && height(i) < full + 1e-6);
                }
                QTest::qWait(100);
            }
            for (int i = 0; i < 5; ++i)
                QVERIFY(std::abs(height(i) - sizes[i] / 78900 * 176 * now[i].toInt()) < 1e-6);
            before = now;
        }
    }

    void theSeasonIsTheCalendars()
    {
        const QStringList north{"winter", "winter", "spring", "spring", "spring", "summer", "summer", "summer", "autumn", "autumn", "autumn", "winter"};
        for (int month = 0; month < 12; ++month) {
            const QByteArray date = "new Date(2027, " + QByteArray::number(month) + ", 1)";
            QCOMPARE(ask("Day.season(" + date + ", false)").toString(), north.at(month));
            QCOMPARE(ask("Day.season(" + date + ", true)").toString(), north.at((month + 6) % 12));
        }
        const double wet = ask("(() => { let n = 0; for (let i = 0; i < 1461; ++i) n += Day.wet(new Date(2027, 0, 1 + i)); return n / 1461 })()").toDouble();
        QVERIFY2(wet > 0.2 && wet < 0.32, qPrintable(QString::number(wet)));
    }

    void theHalfOfTheWorldIsTheTimeZones()
    {
        QTemporaryDir folder;
        const QString table = folder.filePath(QStringLiteral("zone1970.tab"));
        QFile file(table);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("# a comment\nUS\t+415100-0873900\tAmerica/Chicago\tCentral\nAU\t-2728+15302\tAustralia/Brisbane\tQueensland\n");
        file.close();
        QVERIFY(!SceneHost::liesSouth("America/Chicago", table));
        QVERIFY(SceneHost::liesSouth("Australia/Brisbane", table));
        QVERIFY(!SceneHost::liesSouth("UTC", table));
        QVERIFY(!SceneHost::liesSouth("Australia/Brisbane", folder.filePath(QStringLiteral("none"))));
    }

    void theDesktopsAnimationsAreReadInOrder()
    {
        QTemporaryDir folder;
        const auto write = [&folder](const char *name, const char *text) {
            QFile file(folder.filePath(QLatin1String(name)));
            if (file.open(QIODevice::WriteOnly))
                file.write(text);
            return file.fileName();
        };
        const QString off = write("off", "[General]\nAnimationDurationFactor=1\n[KDE]\nAnimationDurationFactor=0\n");
        const QString on = write("on", "[KDE]\nAnimationDurationFactor=0.5\n");
        const QString silent = write("silent", "[KDE]\nSingleClick=true\n");
        QVERIFY(SceneHost::animationsOff({silent, off, on}));
        QVERIFY(!SceneHost::animationsOff({on, off}));
        QVERIFY(!SceneHost::animationsOff({silent, folder.filePath(QStringLiteral("none"))}));
    }

    // A window being sized shows the last drawing until the next is ready.
    void aPictureNeverGoesBlankWhileItIsSized()
    {
        const auto made = make("Window { id: w; width: 300; height: 200; visible: true; color: 'black'\n"
                               "Drawn { drawing: '<rect x=\"-900\" y=\"-900\" width=\"1800\" height=\"1800\" fill=\"#ff0000\"/>'\n"
                               "box: Qt.rect(-w.width / 2, -w.height / 2, w.width, w.height); x: 0; y: 0; day: ({}); zoom: 1 } }");
        auto *window = qobject_cast<QQuickWindow *>(made.get());
        QVERIFY(window);
        const auto red = [&](int x, int y) { return window->grabWindow().pixelColor(x, y).red() > 200; };
        QTRY_VERIFY(red(150, 100));
        for (int step = 1; step <= 40; ++step) {
            window->resize(300 + step * 7, 200 + step * 4);
            QCoreApplication::processEvents();
            QVERIFY2(red(window->width() / 2, window->height() / 2), qPrintable(QString::number(step)));
        }
        // And it ends up drawn for the size it was left at.
        QTRY_VERIFY(red(3, 3) && red(window->width() - 4, window->height() - 4));
    }

    // Nor when the next can't be drawn; what can be drawn after it still is.
    void aDrawingThatFailsLeavesTheLastOne()
    {
        const auto made = make("Window { width: 100; height: 100; visible: true; color: 'black'\n"
                               "Drawn { objectName: 'part'; drawing: '<rect width=\"100\" height=\"100\" fill=\"#ff0000\"/>'\n"
                               "box: Qt.rect(0, 0, 100, 100); day: ({}); zoom: 1 } }");
        auto *window = qobject_cast<QQuickWindow *>(made.get());
        QVERIFY(window);
        auto *part = window->findChild<QObject *>(QStringLiteral("part"));
        QVERIFY(part);
        const auto colour = [&] { return window->grabWindow().pixelColor(50, 50); };
        QTRY_COMPARE(colour(), QColor(255, 0, 0));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("Error decoding|Cannot|Opening and ending")));
        part->setProperty("drawing", QStringLiteral("<rect></g>"));
        QTRY_VERIFY(!part->property("failed").toString().isEmpty());
        QCOMPARE(colour(), QColor(255, 0, 0));
        part->setProperty("drawing", QStringLiteral("<rect width=\"100\" height=\"100\" fill=\"#0000ff\"/>"));
        QTRY_COMPARE(colour(), QColor(0, 0, 255));
    }

    // More apps than the shelf holds: the plant keeps the last place, says so
    // and is pressed for the list; with twelve, every place is an app's.
    void theShelfSaysWhereThereIsMore()
    {
        const auto made = make("Window { width: 700; height: 380; visible: true\n"
                               "property int count: 14; property int asked: 0\n"
                               "SceneClock { id: hours; still: true; day: Day.at(10, 'winter', true) }\n"
                               "AppsPicture { objectName: 'shelf'; anchors.fill: parent; clock: hours; onMoreAsked: ++parent.Window.window.asked\n"
                               "apps: Array.from({ length: parent.Window.window.count }, (x, i) => ({ key: 'app' + i, icon: '' })) } }");
        auto *window = qobject_cast<QQuickWindow *>(made.get());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto *plant = window->findChild<QQuickItem *>(QStringLiteral("shelfPlant"));
        QVERIFY(plant);
        QVERIFY(plant->isVisible());
        const QRectF place = plant->mapRectToScene(QRectF(0, 0, plant->width(), plant->height()));
        const auto covered = [&] {
            const auto items = plant->parentItem()->childItems();
            return std::any_of(items.cbegin(), items.cend(), [&](QQuickItem *item) {
                return item->inherits("QQuickItem") && item->property("modelData").isValid()
                    && item->mapRectToScene(QRectF(0, 0, item->width(), item->height())).intersects(place);
            });
        };
        QTRY_VERIFY(!covered());
        QTest::mouseClick(window, Qt::LeftButton, {}, place.center().toPoint());
        QTRY_COMPARE(window->property("asked").toInt(), 1);
        window->setProperty("count", 12);
        QTRY_VERIFY(!plant->isVisible());
        QVERIFY(covered());
        window->setProperty("count", 5);
        QTRY_VERIFY(plant->isVisible());
        QTest::mouseClick(window, Qt::LeftButton, {}, place.center().toPoint());
        QCOMPARE(window->property("asked").toInt(), 1);
    }

    // The costly part: how often the window is drawn.
    void aPictureNobodyWatchesIsNeverDrawn()
    {
        const auto made = make("Window { width: 520; height: 320; visible: true\n"
                               "SceneClock { objectName: 'clock'; day: Day.at(10, 'winter', true) }\n"
                               "Porch { anchors.fill: parent; clock: parent.Window.window.data[0]; parcels: [{name:'A',bytes:4e8,count:2}] } }");
        auto *window = qobject_cast<QQuickWindow *>(made.get());
        QVERIFY(window);
        auto *clock = window->findChild<QObject *>(QStringLiteral("clock"));
        QVERIFY(clock);
        int drawn = 0;
        connect(window, &QQuickWindow::afterRendering, this, [&drawn] { ++drawn; }, Qt::DirectConnection);
        const auto drawnIn = [&drawn, clock](int ms) {
            // Until what was already under way is drawn, however long a busy
            // computer takes over it, unless it is moving.
            for (int waited = 0; waited < 5000; waited += 300) {
                drawn = 0;
                QTest::qWait(300);
                if (drawn == 0 || (clock->property("inUse").toBool() && !clock->property("still").toBool() && !clock->property("rested").toBool()))
                    break;
            }
            drawn = 0;
            QTest::qWait(ms);
            return drawn;
        };
        QCOMPARE(drawnIn(600), 0);

        clock->setProperty("inUse", true);
        const int moving = drawnIn(1000);
        QVERIFY2(moving >= 5 && moving <= 34, qPrintable(QString::number(moving)));

        clock->setProperty("still", true);
        QCOMPARE(drawnIn(600), 0);
        clock->setProperty("still", false);
        QVERIFY(drawnIn(500) > 0);
        // Untouched for a minute, then touched again.
        clock->setProperty("rested", true);
        QCOMPARE(drawnIn(600), 0);
        QVERIFY(QMetaObject::invokeMethod(clock, "touched"));
        QVERIFY(drawnIn(500) > 0);
        clock->setProperty("inUse", false);
        QCOMPARE(drawnIn(600), 0);
    }
};

QTEST_MAIN(TestScene)
#include "test_scene.moc"
