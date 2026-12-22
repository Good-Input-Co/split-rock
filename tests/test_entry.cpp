// SPDX-License-Identifier: GPL-2.0-or-later
// A second start of Split Rock hands what it was asked for to the one running,
// and opens it itself when that one is ending.
#include "desktop/Entry.h"

#include <QElapsedTimer>
#include <QProcess>
#include <QSemaphore>
#include <QTest>
#include <QThread>

#include <cstdio>
#include <cstdlib>

using splitrock::Entry;

namespace {

// A Split Rock running, on a connection and a thread of its own as another
// program would be.
class Running
{
public:
    explicit Running(std::function<void(const QStringList &)> handle)
    {
        m_context.moveToThread(&m_thread);
        m_thread.start();
        on([this, handle] {
            m_entry = std::make_unique<Entry>(handle);
            QDBusConnection bus = connection();
            bus.registerObject(QLatin1String(Entry::Path), m_entry.get(), QDBusConnection::ExportScriptableSlots);
            m_claimed = Entry::claim(bus);
        });
    }
    ~Running()
    {
        on([this] {
            Entry::letGo(connection());
            QDBusConnection::disconnectFromBus(QStringLiteral("running"));
            m_entry.reset();
        });
        m_thread.quit();
        m_thread.wait();
    }

    QDBusConnection connection() { return QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("running")); }
    void on(std::function<void()> work) { QMetaObject::invokeMethod(&m_context, work, Qt::BlockingQueuedConnection); }
    void soon(std::function<void()> work) { QMetaObject::invokeMethod(&m_context, work, Qt::QueuedConnection); }
    bool claimed() const { return m_claimed; }

private:
    QThread m_thread;
    QObject m_context;
    std::unique_ptr<Entry> m_entry;
    bool m_claimed = false;
};

// This program again, as a Split Rock that ends the moment it is asked.
constexpr char EndsWhenAsked[] = "--ends-when-asked";

const QStringList Asked{QStringLiteral("split-rock"), QStringLiteral("--card"), QStringLiteral("free-up-space")};

} // namespace

class EntryTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theOneRunningOpensIt()
    {
        QStringList opened;
        Running running([&](const QStringList &arguments) { opened = arguments; });
        QVERIFY(running.claimed());
        QCOMPARE(Entry::handOver(QDBusConnection::sessionBus(), Asked), Entry::Handed::Taken);
        QCOMPARE(opened, Asked);
        QVERIFY(!Entry::claim(QDBusConnection::sessionBus()));
    }

    void withNoneRunningItOpensHere()
    {
        QCOMPARE(Entry::handOver(QDBusConnection::sessionBus(), Asked), Entry::Handed::NoOne);
    }

    // It took the request and ended without a word.
    void oneThatEndsUnderTheRequestLeavesItToThisOne()
    {
        QProcess ending;
        ending.start(QCoreApplication::applicationFilePath(), {QLatin1String(EndsWhenAsked)});
        QVERIFY(ending.waitForReadyRead());
        QElapsedTimer took;
        took.start();
        QCOMPARE(Entry::handOver(QDBusConnection::sessionBus(), Asked), Entry::Handed::NoOne);
        QVERIFY2(took.elapsed() < 3000, "it waited for an answer that could not come");
        QVERIFY(Entry::claim(QDBusConnection::sessionBus()));
        Entry::letGo(QDBusConnection::sessionBus());
        QTRY_COMPARE(ending.state(), QProcess::NotRunning);
    }

    void oneThatNeverAnswersIsNotOpenedOver()
    {
        QSemaphore busy, over;
        Running running([](const QStringList &) {});
        running.soon([&] {
            busy.release();
            over.acquire();
        });
        busy.acquire();
        QCOMPARE(Entry::handOver(QDBusConnection::sessionBus(), Asked, 300), Entry::Handed::Silent);
        over.release();
    }

    // Split Rock looks at whether it is done, finds that it is, and is asked
    // for another Helper before it has ended.
    void askedForAsItEndsItIsHandledBeforeEnding()
    {
        QStringList opened;
        bool openedBeforeEnding = false;
        QSemaphore looking;
        Running running([&](const QStringList &arguments) { opened = arguments; });
        running.soon([&] {
            looking.release();
            QThread::msleep(400); // The request arrives meanwhile.
            Entry::letGo(running.connection());
            openedBeforeEnding = !opened.isEmpty();
        });
        looking.acquire();
        QCOMPARE(Entry::handOver(QDBusConnection::sessionBus(), Asked), Entry::Handed::Taken);
        running.on([] {});
        QVERIFY(openedBeforeEnding);
        QCOMPARE(opened, Asked);
        // Whoever starts next is on their own, at once.
        QCOMPARE(Entry::handOver(QDBusConnection::sessionBus(), Asked), Entry::Handed::NoOne);
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    if (app.arguments().contains(QLatin1String(EndsWhenAsked))) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        Entry entry([](const QStringList &) { std::_Exit(0); });
        bus.registerObject(QLatin1String(Entry::Path), &entry, QDBusConnection::ExportScriptableSlots);
        if (!Entry::claim(bus))
            return 1;
        std::puts("ready");
        std::fflush(stdout);
        return app.exec();
    }
    EntryTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "test_entry.moc"
