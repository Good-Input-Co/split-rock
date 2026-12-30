// SPDX-License-Identifier: GPL-2.0-or-later
//
// Ask Core's window, shown off screen against Ask's program on a bus of the
// test's own: a scripted engine for the model, and a pretend computer that
// notes what was made. With SPLIT_ROCK_SCREENSHOTS set to a folder, each step
// is saved there.
#include "agent/Agent.h"
#include "agent/AgentService.h"
#include "agent/Client.h"
#include "agent/Computer.h"
#include "agent/Kept.h"
#include "ask/Ask.h"
#include "ask/AskService.h"
#include "ask/LocalModel.h"

#include "ScriptedEngine.h"

#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QPalette>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>

using namespace splitrock;

namespace {

QQuickItem *find(QQuickItem *item, const QString &name)
{
    if (item->objectName() == name && item->isVisible())
        return item;
    for (QQuickItem *child : item->childItems()) {
        if (QQuickItem *found = find(child, name))
            return found;
    }
    return nullptr;
}

// Every word the window shows now.
QString shown(QQuickItem *item)
{
    if (!item->isVisible())
        return {};
    QString all = item->property("text").toString() + QLatin1Char('\n');
    for (QQuickItem *child : item->childItems())
        all += shown(child);
    return all;
}

// The computer in the window's story.
class Pretend : public agent::Sight, public agent::Hands
{
public:
    QStringList made, back;
    QString fails;
    // How long a step takes.
    int takes = 0;
    // The program is cut off just after this step is made.
    QString cut;
    std::function<void()> gone;

    QStringList offers() const override
    {
        return {QStringLiteral("core_overview"), QStringLiteral("settings_look"), QStringLiteral("files_list"),
                QStringLiteral("settings_change"), QStringLiteral("files_move"), QStringLiteral("core_history"), QStringLiteral("history_put_back")};
    }
    QStringList areas() const override { return {QStringLiteral("look"), QStringLiteral("pointer")}; }
    void look(const QString &tool, const QVariantMap &args, const std::function<void(const QJsonValue &)> &done) override
    {
        const auto can = [](const char *name, const char *now, const char *other) {
            return QJsonObject{{QLatin1String(name), QJsonObject{{QStringLiteral("now"), QLatin1String(now)}, {QStringLiteral("can be"), QJsonArray{QLatin1String(now), QLatin1String(other)}}}}};
        };
        if (tool == QLatin1String("settings_look"))
            return done(args.value(QStringLiteral("area")) == QLatin1String("look") ? can("colours", "BreezeLight", "BreezeDark") : can("size", "24", "32"));
        if (tool == QLatin1String("core_history"))
            return done(QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("c9")}, {QStringLiteral("when"), QStringLiteral("today 08:12")},
                                               {QStringLiteral("what"), QStringLiteral("Pointer and touchpad: Tap to click turned off")}, {QStringLiteral("can put back"), true}}});
        if (tool != QLatin1String("files_list") || args.value(QStringLiteral("folder")) != QLatin1String("Downloads"))
            return done(QJsonObject{});
        QJsonObject files{{QStringLiteral("lake-photos.zip"), QStringLiteral("2 GB, 4 Jul 2026")}};
        for (const QString &name : moved({}))
            files.insert(name, QStringLiteral("100 KB, 2 Apr 2026"));
        done(QJsonObject{{QStringLiteral("folder"), QStringLiteral("Downloads")}, {QStringLiteral("files"), files}});
    }
    static QStringList moved(const QVariantMap &args)
    {
        QStringList names{QStringLiteral("invoice-april.pdf"), QStringLiteral("invoice-march.pdf"), QStringLiteral("lease-2026.pdf")};
        for (int i = 1; i <= 11; ++i)
            names.append(QStringLiteral("scan-%1.pdf").arg(i, 2, 10, QLatin1Char('0')));
        const QString but = args.value(QStringLiteral("except")).toString();
        names.removeIf([&but](const QString &name) { return but.contains(name); });
        return names;
    }
    static QString words(const QString &tool, const QVariantMap &args)
    {
        if (const QStringList names = moved(args); tool == QLatin1String("files_move"))
            return QStringLiteral("Move %1 files: %2 and %3 more, from Downloads to %4, a new folder")
                .arg(names.size()).arg(names.mid(0, 6).join(QStringLiteral(", "))).arg(names.size() - 6).arg(args.value(QStringLiteral("to")).toString());
        if (tool == QLatin1String("history_put_back"))
            return QStringLiteral("Put back: Tap to click, on");
        return args.value(QStringLiteral("area")) == QLatin1String("look") ? QStringLiteral("Colours: Breeze Light to Breeze Dark") : QStringLiteral("Pointer size: 24 to 32");
    }
    void would(const QString &tool, const QVariantMap &args, const std::function<void(const Would &)> &done) override
    {
        QStringList names;
        QVariantMap hold;
        if (tool == QLatin1String("files_move")) {
            names = moved(args);
            hold = {{QStringLiteral("takes"), names}, {QStringLiteral("so"), QStringLiteral("%1 files are in %2 now.").arg(names.size()).arg(args.value(QStringLiteral("to")).toString())}};
        }
        hold.insert(QStringLiteral("names"), names);
        done({{}, {}, {tool, args, words(tool, args), hold}});
    }
    void make(const agent::Step &step, const QString &, const Mark &mark, const std::function<void(const agent::Made &)> &done) override
    {
        if (!mark(QStringLiteral("record")))
            return;
        made.append(step.words);
        if (!cut.isEmpty() && step.words.startsWith(cut)) {
            QTimer::singleShot(0, gone);
            return;
        }
        if (takes > 0) {
            QTimer::singleShot(std::exchange(takes, 0), [this, step, mark, done] {
                made.removeLast();
                make(step, {}, mark, done);
            });
            return;
        }
        if (!fails.isEmpty() && step.words.startsWith(fails))
            done({QStringLiteral("failed"), QStringLiteral("It was tried, and it did not take."), {}});
        else
            done({QStringLiteral("done"), step.tool == QLatin1String("files_move") ? QStringLiteral("Checked: %1 of %1 are there.").arg(moved(step.args).size())
                      : QStringLiteral("Checked: %1.").arg(step.args.value(QStringLiteral("value")).toString()), step.words});
    }
    void settle(const agent::Step &step, const QString &, const std::function<void(const agent::Made &)> &done) override
    {
        done(made.contains(step.words) ? agent::Made{QStringLiteral("done"), QStringLiteral("It was cut off, and it had been made."), step.words} : agent::Made{});
    }
    void putBack(const QString &change, const std::function<void(const QString &)> &done) override
    {
        back.append(change);
        done({});
    }
};

const QString Dark = QStringLiteral("Set the colours to Breeze Dark");
const QString Bigger = QStringLiteral("size 32");

// Serves the model's file.
class FileServer : public QObject
{
public:
    QByteArray data;
    int asked = 0;
    // Half of it, until let go.
    bool hold = false;
    QPointer<QTcpSocket> held;

    FileServer()
    {
        m_server.listen(QHostAddress::LocalHost, 0);
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *socket = m_server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                if (!socket->readAll().contains("\r\n\r\n"))
                    return;
                ++asked;
                socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " + QByteArray::number(data.size()) + "\r\n\r\n" + data.left(data.size() / 3));
                held = socket;
                if (!hold)
                    letGo();
            });
        });
    }
    void letGo()
    {
        held->write(data.mid(data.size() / 3));
        held->disconnectFromHost();
    }
    QString url() const { return QStringLiteral("http://127.0.0.1:%1/m").arg(m_server.serverPort()); }

private:
    QTcpServer m_server;
};

QString catalogue(const QString &folder, const QByteArray &data, const QString &url, double memory = 0)
{
    const QString path = QDir(folder).filePath(QStringLiteral("models.json"));
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.write(QJsonDocument(QJsonObject{{QStringLiteral("models"), QJsonArray{QJsonObject{
                       {QStringLiteral("id"), QStringLiteral("small")}, {QStringLiteral("name"), QStringLiteral("Qwen3.5 4B")},
                       {QStringLiteral("credit"), QStringLiteral("Qwen3.5 4B by the Qwen team, an open model under the Apache 2.0 licence")},
                       {QStringLiteral("file"), QStringLiteral("small.gguf")}, {QStringLiteral("bytes"), double(data.size())},
                       {QStringLiteral("sha256"), QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex())},
                       {QStringLiteral("needs"), QJsonObject{{QStringLiteral("memoryGiB"), memory}}},
                       {QStringLiteral("urls"), QJsonArray{url}}}}}}).toJson());
    return path;
}

} // namespace

class TestAskWindow : public QObject
{
    Q_OBJECT

    // Ask's program and the window, each on its own connection, as they are.
    struct Desk {
        QTemporaryDir dir;
        ScriptedEngine engine;
        FileServer files;
        Pretend computer;
        std::unique_ptr<LocalModel> model;
        std::unique_ptr<ask::Ask> asking;
        agent::KeptJobs kept{dir.filePath(QStringLiteral("jobs"))};
        std::unique_ptr<agent::Agent> agent;
        std::unique_ptr<agent::AgentService> service;
        std::unique_ptr<ask::AskService> askService;
        std::unique_ptr<agent::Client> job;
        std::unique_ptr<QQmlApplicationEngine> qml;
        std::unique_ptr<QQuickWindow> window;

        explicit Desk(bool served = true, double memory = 0, bool shipped = false)
        {
            files.data = QByteArray(300000, 'm');
            model = std::make_unique<LocalModel>(QStringLiteral("/bin/true"),
                                                 shipped ? QStringLiteral(PROJECT_DIR "/data/models.json") : catalogue(dir.path(), files.data, files.url(), memory), dir.filePath(QStringLiteral("models")));
            model->surveyAs(8, 0);
            ask::Ask::Setup setup;
            setup.engine = QStringLiteral("/bin/true");
            setup.server = served ? engine.url() : QString();
            setup.settings = dir.filePath(QStringLiteral("rc"));
            asking = std::make_unique<ask::Ask>(model.get(), setup);
            const bool up = startProgram();
            job = std::make_unique<agent::Client>(QDBusConnection::sessionBus());
            qml = std::make_unique<QQmlApplicationEngine>();
            qml->rootContext()->setContextProperty(QStringLiteral("job"), job.get());
            QQmlComponent component(qml.get(), QUrl(QStringLiteral("qrc:/qml/AskWindow.qml")));
            window.reset(qobject_cast<QQuickWindow *>(component.create(qml->rootContext())));
            if (!window || !up) {
                qWarning().noquote() << component.errorString() << up;
                return;
            }
            window->show();
            if (!QTest::qWaitForWindowExposed(window.get()))
                qWarning("The window didn't show.");
        }
        ~Desk()
        {
            window.reset();
            qml.reset();
            stopProgram();
        }
        // Ask's program, which can be gone and started again under the window.
        bool startProgram()
        {
            agent = std::make_unique<agent::Agent>(asking.get(), model.get(), &computer, &computer);
            agent->keepIn(&kept);
            QDBusConnection program = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("program"));
            service = std::make_unique<agent::AgentService>(agent.get(), QCoreApplication::applicationFilePath());
            askService = std::make_unique<ask::AskService>(asking.get(), model.get(), codex::Agent{}, QString());
            return service->publish(program) && askService->publish(program)
                && program.registerService(QLatin1String(ask::AskService::Service));
        }
        void stopProgram()
        {
            QDBusConnection program(QStringLiteral("program"));
            program.unregisterService(QLatin1String(ask::AskService::Service));
            program.unregisterObject(QLatin1String(agent::AgentService::Path));
            program.unregisterObject(QLatin1String(ask::AskService::Path));
            service.reset();
            askService.reset();
            agent.reset();
        }
        // As the person opens Ask Core.
        void open()
        {
            window->show();
            job->open();
        }
        QString words() const { return shown(window->contentItem()); }
        QString phase() const { return job->phase(); }
        bool tap(const char *name)
        {
            // Once the buttons that came with this step are laid out.
            QTest::qWait(50);
            QQuickItem *item = find(window->contentItem(), QLatin1String(name));
            if (!item)
                return false;
            const QPointF centre = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
            QTest::mouseClick(window.get(), Qt::LeftButton, Qt::NoModifier, centre.toPoint());
            return true;
        }
        void type(const QString &text)
        {
            if (QQuickItem *field = find(window->contentItem(), QStringLiteral("ask-field")))
                field->setProperty("text", text);
            tap("ask-send");
        }
        void shoot(const QString &name)
        {
            const QString folder = qEnvironmentVariable("SPLIT_ROCK_SCREENSHOTS");
            if (folder.isEmpty())
                return;
            QTest::qWait(400);
            QDir().mkpath(folder);
            window->grabWindow().save(folder + QLatin1Char('/') + name + QStringLiteral(".png"));
        }
    };

private Q_SLOTS:
    void initTestCase()
    {
        if (qEnvironmentVariable("SPLIT_ROCK_LOOK") == QLatin1String("dark")) {
            QPalette dark;
            dark.setColor(QPalette::Window, QColor(0x14, 0x14, 0x14));
            dark.setColor(QPalette::WindowText, QColor(0xff, 0xff, 0xff));
            QGuiApplication::setPalette(dark);
        }
    }

    // From the words to put back, with nothing made before Do it.
    void fromTheWordsToPutBack()
    {
        Desk d;
        QVERIFY(d.window);
        QVERIFY(d.words().contains(QStringLiteral("nothing you ask leaves it")));
        d.shoot(QStringLiteral("1-ask"));
        d.engine.turns = {moves({move("*.pdf", "Downloads", "Documents/Papers")}, {Bigger})};
        d.type(QStringLiteral("Put the PDFs in Downloads into a folder called Papers, and make the pointer bigger"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("plan"), 5000);
        QVERIFY(d.words().contains(QStringLiteral("2 steps, if you say yes")));
        QVERIFY(d.words().contains(QStringLiteral("Nothing has changed yet.")));
        QVERIFY(d.words().contains(QStringLiteral("Move 14 files")));
        QVERIFY(d.words().contains(QStringLiteral("Can be put back")));
        QVERIFY(d.words().contains(QStringLiteral("See all 14 files")));
        QVERIFY(d.words().contains(QStringLiteral("The names of the files in Downloads")));
        QVERIFY(d.computer.made.isEmpty());
        d.shoot(QStringLiteral("5-plan"));
        QVERIFY(d.tap("ask-yes"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 5000);
        QCOMPARE(d.computer.made.size(), 2);
        // Core's account of it.
        QVERIFY(d.words().contains(QStringLiteral("14 of 14 are there")));
        d.shoot(QStringLiteral("6-done"));
        QVERIFY(d.tap("ask-put-back"));
        QTRY_VERIFY(d.words().contains(QStringLiteral("Put back as it was")));
        QCOMPARE(d.computer.back.size(), 2);
        QVERIFY(!find(d.window->contentItem(), QStringLiteral("ask-put-back")));
        d.shoot(QStringLiteral("7-back"));
    }

    // A conversation: a question back, a plan changed by talking, and all of it
    // still there to read.
    void talksItThrough()
    {
        Desk d;
        d.engine.turns = {asks(QStringLiteral("Just the PDFs, or all of it?"), {QStringLiteral("Downloads has")})};
        d.type(QStringLiteral("Sort out my downloads, and make the pointer bigger"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 5000);
        QVERIFY(d.words().contains(QStringLiteral("One question first")));
        QVERIFY(d.words().contains(QStringLiteral("Just the PDFs, or all of it?")));
        d.shoot(QStringLiteral("talk-1-asks"));
        d.engine.turns = {moves({move("*.pdf", "Downloads", "Documents/Papers")}, {Bigger})};
        d.type(QStringLiteral("just the PDFs"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("plan"), 5000);
        QVERIFY(d.words().contains(QStringLiteral("Sort out my downloads, and make the pointer bigger")));
        d.shoot(QStringLiteral("talk-2-plan"));
        d.engine.turns = {moves({move("*.pdf", "Downloads", "Documents/Papers")})};
        d.type(QStringLiteral("leave the pointer as it is"));
        QTRY_VERIFY_WITH_TIMEOUT(d.phase() == QStringLiteral("plan") && d.words().contains(QStringLiteral("1 step, if you say yes")), 5000);
        QVERIFY(d.computer.made.isEmpty());
        // The first plan is there to read, and says it was not made.
        QVERIFY(d.words().contains(QStringLiteral("Not done: Pointer size: 24 to 32")));
        d.shoot(QStringLiteral("talk-3-changed"));
        QVERIFY(d.tap("ask-yes"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 5000);
        QCOMPARE(d.computer.made.size(), 1);
        d.shoot(QStringLiteral("talk-4-done"));
        d.engine.turns = {chats(QStringLiteral("Anytime."))};
        d.type(QStringLiteral("thanks"));
        QTRY_VERIFY_WITH_TIMEOUT(d.phase() == QStringLiteral("ended") && d.words().contains(QStringLiteral("Anytime.")), 5000);
        QVERIFY(d.words().contains(QStringLiteral("Sort out my downloads, and make the pointer bigger")));
        d.shoot(QStringLiteral("talk-5-thanks"));
    }

    // "Clean up my downloads", as the product owner says it.
    void cleansUpByTalking()
    {
        Desk d;
        d.engine.turns = {asks(QStringLiteral("Do you want it tidier, or do you need the space?"), {QStringLiteral("Downloads has")})};
        d.type(QStringLiteral("Clean up my downloads"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 5000);
        d.shoot(QStringLiteral("clean-1-asks"));
        d.engine.turns = {moves({move("*.pdf", "Downloads", "Documents/PDFs")})};
        d.type(QStringLiteral("Tidier. Just the PDFs"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("plan"), 5000);
        d.shoot(QStringLiteral("clean-2-plan"));
        QJsonObject fewer = move("*.pdf", "Downloads", "Documents/PDFs");
        fewer.insert(QStringLiteral("but not"), QStringLiteral("invoice-april.pdf, invoice-march.pdf"));
        d.engine.turns = {moves({fewer})};
        d.type(QStringLiteral("Not the invoices"));
        QTRY_VERIFY_WITH_TIMEOUT(d.phase() == QStringLiteral("plan") && d.words().contains(QStringLiteral("Move 12 files")), 5000);
        QVERIFY(d.computer.made.isEmpty());
        d.shoot(QStringLiteral("clean-3-changed"));
        QVERIFY(d.tap("ask-yes"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 5000);
        d.shoot(QStringLiteral("clean-4-done"));
    }

    // What was found stands above the plan, and an answer in words is known.
    void answersThePlanInWords()
    {
        Desk d;
        const QString big = QStringLiteral("Today at 8:12 AM, Tap to click was turned off (Pointer and touchpad).");
        d.engine.turns = {plans({QStringLiteral("Put back what changed today")})};
        d.type(QStringLiteral("Tapping does nothing any more"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("plan"), 5000);
        QVERIFY(d.words().contains(big));
        QVERIFY(d.words().contains(QStringLiteral("What Core found")));
        d.shoot(QStringLiteral("talk-6-found"));
        d.type(QStringLiteral("yes"));
        QTRY_VERIFY_WITH_TIMEOUT(d.phase() == QStringLiteral("plan") && d.words().contains(QStringLiteral("Tap Do it, and I will.")), 5000);
        QVERIFY(d.computer.made.isEmpty());
        d.type(QStringLiteral("Okay, thanks"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 5000);
        QVERIFY(d.words().contains(QStringLiteral("Okay, I left it alone. Nothing was changed.")));
        QVERIFY(d.computer.made.isEmpty());
    }

    void notNowChangesNothing()
    {
        Desk d;
        d.engine.turns = {plans({Dark})};
        d.type(QStringLiteral("dark mode"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("plan"), 5000);
        QVERIFY(d.tap("ask-no"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 5000);
        QVERIFY(d.computer.made.isEmpty());
        QVERIFY(d.words().contains(QStringLiteral("Okay, I left it alone. Nothing was changed.")));
        QVERIFY(!find(d.window->contentItem(), QStringLiteral("ask-yes")));

        // Closing the window with a plan open changes nothing either, and the
        // plan is there when they come back.
        d.engine.turns = {plans({Dark})};
        d.type(QStringLiteral("dark mode, then"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("plan"), 5000);
        d.window->close();
        QTRY_VERIFY(!d.agent->busy());
        QVERIFY(d.computer.made.isEmpty());
        d.open();
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("plan"), 5000);
        QVERIFY(d.words().contains(QStringLiteral("dark mode, then")));
        QVERIFY(d.words().contains(QStringLiteral("1 step, if you say yes")));
        QVERIFY(d.computer.made.isEmpty());
        QVERIFY(d.tap("ask-no"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 5000);
        QVERIFY(d.words().contains(QStringLiteral("Okay, I left it alone. Nothing was changed.")));
        QVERIFY(d.kept.all().isEmpty());
    }

    // The computer shut down with the job half done. The window says where it
    // stopped, and nothing more is made before Go on.
    void goesOnWhereItStopped()
    {
        Desk d;
        d.computer.cut = QStringLiteral("Move 14");
        d.computer.gone = [&d] { d.stopProgram(); };
        d.engine.turns = {moves({move("*.pdf", "Downloads", "Documents/Papers")}, {Dark, Bigger})};
        d.type(QStringLiteral("Put the PDFs in Papers, turn on dark mode and make the pointer bigger"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("plan"), 5000);
        QVERIFY(d.tap("ask-yes"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("setDown"), 5000);
        QVERIFY(d.words().contains(QStringLiteral("It was cut off.")));
        d.shoot(QStringLiteral("10-cut-off"));
        d.window->close();
        QCOMPARE(d.phase(), QStringLiteral("asking"));
        d.computer.cut.clear();
        QVERIFY(d.startProgram());
        d.open();
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("plan"), 5000);
        QVERIFY(d.words().contains(QStringLiteral("Go on where it stopped?")));
        QVERIFY(d.words().contains(QStringLiteral("It stopped partway. 2 steps are left.")));
        QVERIFY(d.words().contains(QStringLiteral("it had been made")));
        QCOMPARE(d.computer.made.size(), 1);
        d.shoot(QStringLiteral("11-go-on"));
        QVERIFY(d.tap("ask-yes"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 5000);
        QCOMPARE(d.computer.made.size(), 3);
        QVERIFY(d.words().contains(QStringLiteral("Done")));
        QVERIFY(d.words().contains(QStringLiteral("it had been made")));
        QVERIFY(d.tap("ask-put-back"));
        QTRY_VERIFY(d.words().contains(QStringLiteral("Put back as it was")));
        QCOMPARE(d.computer.back.size(), 3);
    }

    // Closed as it works, it is finished all the same, and the window has how
    // it went when it opens again. New words meanwhile wait their turn.
    void finishesWithTheWindowClosed()
    {
        Desk d;
        QSignalSpy waiting(d.agent.get(), &agent::Agent::waiting);
        d.engine.turns = {plans({Dark})};
        d.computer.takes = 300;
        d.type(QStringLiteral("dark mode"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("plan"), 5000);
        QVERIFY(d.job->kept());
        QVERIFY(d.tap("ask-yes"));
        d.window->close();
        QTRY_COMPARE_WITH_TIMEOUT(waiting.size(), 1, 5000);
        QCOMPARE(waiting.first().first().toString(), QStringLiteral("done"));
        QCOMPARE(d.computer.made.size(), 1);
        d.open();
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 5000);
        QVERIFY(d.words().contains(QStringLiteral("dark mode")));
        QVERIFY(d.words().contains(QStringLiteral("Colours: Breeze Light to Breeze Dark")));
        QVERIFY(d.tap("ask-put-back"));
        QTRY_VERIFY(d.words().contains(QStringLiteral("Put back as it was")));

        // Closed as it looks, with the engine held, and asked something new.
        d.window->close();
        d.engine.hold = true;
        d.job->ask(QStringLiteral("a first thing"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("looking"), 5000);
        QTRY_VERIFY(!d.kept.all().isEmpty());
        QTest::qWait(100);
        d.job->end();
        d.window->show();
        d.job->ask(QStringLiteral("a second thing"));
        QTRY_VERIFY(d.words().contains(QStringLiteral("a first thing")));
        QCOMPARE(d.phase(), QStringLiteral("looking"));
        QVERIFY(d.tap("ask-stop"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 5000);
        QTRY_VERIFY(find(d.window->contentItem(), QStringLiteral("ask-field")));
        QCOMPARE(find(d.window->contentItem(), QStringLiteral("ask-field"))->property("text").toString(), QStringLiteral("a second thing"));
    }

    void saysWhatDidNotTake()
    {
        Desk d;
        d.computer.fails = QStringLiteral("Pointer");
        d.engine.turns = {plans({Dark, Bigger})};
        d.type(QStringLiteral("Turn on dark mode and make the pointer bigger"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("plan"), 5000);
        QVERIFY(d.tap("ask-yes"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 5000);
        QVERIFY(d.words().contains(QStringLiteral("Part of it is done")));
        QVERIFY(d.words().contains(QStringLiteral("It was tried, and it did not take.")));
        d.shoot(QStringLiteral("8-part"));
    }

    void answersAQuestion()
    {
        Desk d;
        d.engine.turns = {answers({QStringLiteral("The biggest file in Downloads"), QStringLiteral("Downloads has")}, "a thought", QStringLiteral("That's the one I'd look at first."))};
        d.type(QStringLiteral("What takes the most room in my downloads?"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 5000);
        QVERIFY(d.words().contains(QStringLiteral("The biggest file in Downloads is lake-photos.zip, 2 GB.")));
        QVERIFY(d.words().contains(QStringLiteral("look at first")));
        QVERIFY(d.words().contains(QStringLiteral("Nothing was changed.")));
        d.shoot(QStringLiteral("9-answer"));
    }

    // The model: asked for, fetched only after the tap, checked, and then the
    // words that waited are taken up.
    void asksBeforeTheDownload()
    {
        Desk d(false);
        d.files.hold = true;
        d.type(QStringLiteral("Turn on dark mode and make the pointer bigger"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("needsModel"), 5000);
        QTRY_VERIFY(d.words().contains(QStringLiteral("one-time download")));
        QTRY_VERIFY(d.words().contains(QStringLiteral("Apache 2.0")));
        QCOMPARE(d.files.asked, 0);
        QVERIFY(d.tap("ask-no"));
        QCOMPARE(d.phase(), QStringLiteral("asking"));
        QTest::qWait(100);
        QCOMPARE(d.files.asked, 0);

        d.type(QStringLiteral("Turn on dark mode and make the pointer bigger"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("needsModel"), 5000);
        QVERIFY(d.tap("ask-download"));
        QTRY_COMPARE_WITH_TIMEOUT(d.files.asked, 1, 5000);
        QTRY_VERIFY(d.words().contains(QStringLiteral("33% of")));
        d.shoot(QStringLiteral("3-downloading"));
        d.files.letGo();
        QTRY_COMPARE_WITH_TIMEOUT(d.model->state(), QStringLiteral("ready"), 5000);
        // The engine here is no engine, so it ends there, having changed
        // nothing; the words were taken up without being typed again.
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 10000);
        QVERIFY(d.words().contains(QStringLiteral("Turn on dark mode and make the pointer bigger")));
        QVERIFY(d.words().contains(QStringLiteral("Nothing was changed.")));
        QVERIFY(d.computer.made.isEmpty());
    }

    void namesTheModelThatShips()
    {
        Desk d(false, 0, true);
        d.type(QStringLiteral("Turn on dark mode and make the pointer bigger"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("needsModel"), 5000);
        QTRY_VERIFY(d.words().contains(QStringLiteral("Download, about ")));
        QVERIFY(d.words().contains(d.model->name()));
        d.shoot(QStringLiteral("2-first-time"));
        QVERIFY(d.tap("ask-no"));
        QCOMPARE(d.model->state(), QStringLiteral("missing"));
    }

    void saysWhenTheComputerIsTooSmall()
    {
        Desk d(false, 16);
        d.type(QStringLiteral("Turn on dark mode"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 5000);
        QVERIFY(d.words().contains(QStringLiteral("needs 8 GB or more")));
        QVERIFY(!find(d.window->contentItem(), QStringLiteral("ask-download")));
        d.shoot(QStringLiteral("4-too-small"));
    }

    void saysWhenItsProgramGoes()
    {
        Desk d;
        d.engine.turns = {plans({Dark})};
        d.type(QStringLiteral("dark mode"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("plan"), 5000);
        d.stopProgram();
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("setDown"), 5000);
        QVERIFY(d.words().contains(QStringLiteral("Waiting for you")));
        // Nothing is begun again by itself, and the plan is still there.
        QVERIFY(d.startProgram());
        QTest::qWait(100);
        QCOMPARE(d.phase(), QStringLiteral("setDown"));
        QVERIFY(d.tap("ask-again"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("plan"), 5000);
        QVERIFY(d.computer.made.isEmpty());

        // Where nothing was kept, it says that.
        d.stopProgram();
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("setDown"), 5000);
        for (const agent::Kept &job : d.kept.all())
            d.kept.drop(job.key);
        QVERIFY(d.startProgram());
        QVERIFY(d.tap("ask-again"));
        QTRY_COMPARE_WITH_TIMEOUT(d.phase(), QStringLiteral("ended"), 5000);
        QVERIFY(d.words().contains(QStringLiteral("nothing left of it")));
    }
};

QTEST_MAIN(TestAskWindow)
#include "test_ask_window.moc"
