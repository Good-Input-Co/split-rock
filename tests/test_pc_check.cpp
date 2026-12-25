// SPDX-License-Identifier: GPL-2.0-or-later
//
// Check this PC: what a look reads, the questions, exactly what the report
// holds, and sending it, against a stand-in for Good Input's service on this
// computer. Nothing here reaches the network.
#include "app/PcCheck.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

using namespace splitrock;

namespace {

QString fixture()
{
    QFile file(QStringLiteral(FIXTURES_DIR "/chores/pc-look.txt"));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

QString with(QString look, const QString &from, const QString &to)
{
    return look.replace(from, to);
}

QString state(const PcCheck::Look &look, const QString &id)
{
    for (const PcCheck::Item &item : look.items) {
        if (item.id == id)
            return item.state;
    }
    return {};
}

} // namespace

// Answers every request with one status, and keeps what it was asked.
class StandInService : public QTcpServer
{
    Q_OBJECT
public:
    int status = 200;
    QList<QByteArray> heads;
    QList<QByteArray> bodies;

    StandInService()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                m_read += socket->readAll();
                const qsizetype end = m_read.indexOf("\r\n\r\n");
                if (end < 0)
                    return;
                const QByteArray head = m_read.left(end);
                const qsizetype at = head.toLower().indexOf("content-length: ");
                const int length = head.mid(at + 16).split('\r').first().toInt();
                if (m_read.size() < end + 4 + length)
                    return;
                heads.append(head);
                bodies.append(m_read.mid(end + 4, length));
                m_read.clear();
                // The report came, and the answer is lost on the way back.
                if (status == 0) {
                    socket->abort();
                    return;
                }
                socket->write("HTTP/1.1 " + QByteArray::number(status)
                              + " Said\r\nContent-Length: 2\r\nConnection: close\r\n\r\n{}");
                socket->disconnectFromHost();
            });
        });
    }
    QUrl url() const { return QUrl(QStringLiteral("http://127.0.0.1:%1/api/pcs").arg(serverPort())); }

private:
    QByteArray m_read;
};

class TestPcCheck : public QObject
{
    Q_OBJECT

    static void answerAll(PcCheck &check, const QString &failing = {})
    {
        while (check.stage() == QLatin1String("asking"))
            check.answer(check.question().value(QStringLiteral("id")).toString() == failing ? QStringLiteral("fails")
                                                                                              : QStringLiteral("works"));
    }

private Q_SLOTS:
    void init() { QSettings(QStringLiteral("split-rock"), QStringLiteral("pc-check")).clear(); }

    void theScriptRunsHereToItsEnd()
    {
        QProcess look;
        look.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), PcCheck::defaultLookScript()});
        QVERIFY(look.waitForFinished(30000));
        QVERIFY(PcCheck::lookFinished(QString::fromUtf8(look.readAllStandardOutput())));
        // Nothing that names one computer or its owner is read at all.
        for (const char *never : {"serial", "uuid", "/address", "hostname", "machine-id", "$USER", "$HOME", "asset_tag"})
            QVERIFY2(!PcCheck::defaultLookScript().contains(QLatin1String(never)), never);
    }

    void aLookIsRead()
    {
        const PcCheck::Look look = PcCheck::readLook(fixture());
        QCOMPARE(look.maker, QStringLiteral("ASUS"));
        QCOMPARE(look.model, QStringLiteral("ROG Flow Z13 GZ302EA"));
        QCOMPARE(look.kind, QStringLiteral("tablet"));
        QCOMPARE(look.product, QStringLiteral("inputos"));
        QCOMPARE(look.version, QStringLiteral("0.2"));
        for (const char *id : {"graphics", "wifi", "bluetooth", "battery"})
            QCOMPARE(state(look, QString::fromLatin1(id)), QStringLiteral("works"));
        for (const char *id : {"sound", "brightness", "camera", "touch", "pen", "keylight", "sleep"})
            QCOMPARE(state(look, QString::fromLatin1(id)), QStringLiteral("ask"));
        // A part this computer doesn't have isn't mentioned.
        QCOMPARE(state(look, QStringLiteral("fingerprint")), QString());
    }

    void namesAreTheOnesPeopleKnow()
    {
        QString lenovo = with(fixture(), QStringLiteral("ASUSTeK COMPUTER INC."), QStringLiteral("LENOVO"));
        lenovo = with(lenovo, QStringLiteral("product_name=ROG Flow Z13 GZ302EA_GZ302EA"), QStringLiteral("product_name=21CBCTO1WW"));
        lenovo = with(lenovo, QStringLiteral("product_version=1.0"), QStringLiteral("product_version=ThinkPad X1 Carbon Gen 10"));
        QCOMPARE(PcCheck::readLook(lenovo).maker, QStringLiteral("Lenovo"));
        QCOMPARE(PcCheck::readLook(lenovo).model, QStringLiteral("ThinkPad X1 Carbon Gen 10"));
        QString built = with(fixture(), QStringLiteral("sys_vendor=ASUSTeK COMPUTER INC."), QStringLiteral("sys_vendor=System manufacturer"));
        built = with(built, QStringLiteral("ROG Flow Z13 GZ302EA_GZ302EA"), QStringLiteral("System Product Name"));
        QCOMPARE(PcCheck::readLook(built).maker, QStringLiteral("ASUS"));
        QCOMPARE(PcCheck::readLook(built).model, QStringLiteral("GZ302EA board"));
        const QString hp = with(with(fixture(), QStringLiteral("ASUSTeK COMPUTER INC."), QStringLiteral("HP")),
                                QStringLiteral("ROG Flow Z13 GZ302EA_GZ302EA"), QStringLiteral("HP Spectre x360"));
        QCOMPARE(PcCheck::readLook(hp).model, QStringLiteral("Spectre x360"));
    }

    void missingDriversAreProblems()
    {
        QString look = with(fixture(), QStringLiteral("|mt7925e|"), QStringLiteral("||"));
        look = with(look, QStringLiteral("@@ wifi\nup"), QStringLiteral("@@ wifi"));
        look = with(look, QStringLiteral("renderD128"), QString());
        const PcCheck::Look read = PcCheck::readLook(look);
        QCOMPARE(state(read, QStringLiteral("wifi")), QStringLiteral("fails"));
        QCOMPARE(state(read, QStringLiteral("graphics")), QStringLiteral("fails"));
    }

    void shuffleCountsOnAnyOtherSystem()
    {
        const QString cachy = with(fixture(), QStringLiteral("id=inputos\nname=inputOS\nversion=0.2"),
                                   QStringLiteral("id=cachyos\nname=CachyOS Linux\nversion="));
        const PcCheck::Look look = PcCheck::readLook(cachy);
        QCOMPARE(look.product, QStringLiteral("shuffle"));
        QCOMPARE(look.version, QStringLiteral("1.1.43"));
        QCOMPARE(PcCheck::report(look, QString()).value(QStringLiteral("system")).toString(), QStringLiteral("CachyOS Linux"));
        const PcCheck::Look neither = PcCheck::readLook(with(cachy, QStringLiteral("shuffle=1.1.43-1"), QStringLiteral("shuffle=")));
        QCOMPARE(neither.product, QString());
    }

    void theReportHoldsOnlyWhatIsPromised()
    {
        const QJsonObject report = PcCheck::report(PcCheck::readLook(fixture()), QStringLiteral("t"));
        QCOMPARE(report.keys(), (QStringList{QStringLiteral("checks"), QStringLiteral("chips"), QStringLiteral("format"),
                                              QStringLiteral("kernel"), QStringLiteral("kind"), QStringLiteral("maker"),
                                              QStringLiteral("model"), QStringLiteral("plasma"), QStringLiteral("product"),
                                              QStringLiteral("system"), QStringLiteral("token"), QStringLiteral("version")}));
        // Unanswered goes as not checked, never as a pass.
        QCOMPARE(report.value(QStringLiteral("checks")).toObject().value(QStringLiteral("sound")).toString(), QStringLiteral("skipped"));
    }

    void nothingGoesWithoutBothTaps()
    {
        StandInService service;
        PcCheck check;
        check.setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/chores/pc-look.txt'"));
        check.setService(service.url());
        QStringList attempts;
        check.setAttempt([&attempts](const QString &id) { attempts.append(id); });
        QStringList notes;
        check.setNote([&notes](const QString &what) { notes.append(what); });
        check.check();
        QTRY_COMPARE(check.stage(), QStringLiteral("asking"));
        QCOMPARE(check.questionCount(), 7);
        QCOMPARE(check.question().value(QStringLiteral("id")).toString(), QStringLiteral("sound"));
        check.attempt();
        QCOMPARE(attempts, QStringList{QStringLiteral("sound")});
        check.answer(QStringLiteral("works"));
        check.back();
        QCOMPARE(check.questionNumber(), 1);
        check.send();
        check.preview();
        QCOMPARE(check.stage(), QStringLiteral("asking"));
        answerAll(check, QStringLiteral("camera"));
        QCOMPARE(check.stage(), QStringLiteral("done"));
        QCOMPARE(check.failing(), 1);
        check.send();
        QCOMPARE(check.stage(), QStringLiteral("done"));
        check.preview();
        const QByteArray shown = check.exactText().toUtf8();
        QTest::qWait(50);
        QVERIFY(service.bodies.isEmpty());

        check.send();
        QTRY_COMPARE(check.stage(), QStringLiteral("sent"));
        QCOMPARE(service.bodies.size(), 1);
        QVERIFY(service.heads.first().startsWith("POST "));
        // What went is what was shown.
        QCOMPARE(QJsonDocument::fromJson(service.bodies.first()), QJsonDocument::fromJson(shown));

        // Sent again, it carries the same number; taken back, the number goes.
        const QString token = QJsonDocument::fromJson(shown).object().value(QStringLiteral("token")).toString();
        QCOMPARE(token.size(), 32);
        check.takeBack();
        QTRY_COMPARE(check.stage(), QStringLiteral("done"));
        QVERIFY(service.heads.last().startsWith("DELETE "));
        QCOMPARE(service.bodies.last(), QByteArray("{\"token\":\"" + token.toUtf8() + "\"}"));
        QVERIFY(!check.shared());
        QCOMPARE(notes, (QStringList{QStringLiteral("sent"), QStringLiteral("taken-back")}));
        check.preview();
        QVERIFY(!check.exactText().contains(token));
    }

    void aReportThatCannotGoSaysSoAndStays()
    {
        StandInService service;
        service.status = 503;
        PcCheck check;
        check.setNote([](const QString &) { QFAIL("Nothing was sent, so nothing is noted"); });
        check.setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/chores/pc-look.txt'"));
        check.setService(service.url());
        check.check();
        QTRY_COMPARE(check.stage(), QStringLiteral("asking"));
        answerAll(check);
        check.preview();
        check.send();
        QTRY_COMPARE(check.stage(), QStringLiteral("preview"));
        QVERIFY(!check.problem().isEmpty());
        QVERIFY(!check.shared());
        QVERIFY(check.tried());
        // Before the site takes reports, it says that and not to look at
        // the connection.
        service.status = 404;
        check.send();
        QTRY_VERIFY(check.problem().contains(QStringLiteral("isn't taking reports yet")));
        QCOMPARE(check.stage(), QStringLiteral("preview"));
        QVERIFY(!check.shared());
        service.close();
        check.send();
        QTRY_COMPARE(check.stage(), QStringLiteral("preview"));
        QVERIFY(check.problem().contains(QStringLiteral("Check the internet connection")));
        // It was never reached, so there is nothing to take back.
        QVERIFY(!check.unsure());
    }

    // The report may have arrived though no answer came, so it can be taken
    // back, by a card opened later too.
    void aReportWithNoAnswerCanStillBeTakenBack()
    {
        StandInService service;
        service.status = 0;
        QStringList notes;
        const auto looked = [&service, &notes](PcCheck &check) {
            check.setNote([&notes](const QString &what) { notes.append(what); });
            check.setLookScript(QStringLiteral("cat '" FIXTURES_DIR "/chores/pc-look.txt'"));
            check.setService(service.url());
            check.check();
            QTRY_COMPARE(check.stage(), QStringLiteral("asking"));
            answerAll(check);
        };
        {
            PcCheck check;
            looked(check);
            QVERIFY(!check.unsure());
            check.preview();
            check.send();
            QTRY_COMPARE(check.stage(), QStringLiteral("preview"));
            QVERIFY(check.problem().contains(QStringLiteral("may or may not have arrived")));
            QVERIFY(check.unsure());
            QVERIFY(!check.shared());
        }
        const QString token = QJsonDocument::fromJson(service.bodies.first()).object().value(QStringLiteral("token")).toString();
        PcCheck later;
        looked(later);
        QVERIFY(later.unsure());
        service.status = 200;
        later.takeBack();
        QTRY_VERIFY(!later.unsure());
        QCOMPARE(later.stage(), QStringLiteral("done"));
        QVERIFY(service.heads.last().startsWith("DELETE "));
        QVERIFY(service.bodies.last().contains(token.toUtf8()));
        QVERIFY(notes.isEmpty());
        later.preview();
        QVERIFY(!later.exactText().contains(token));
    }

    void aComputerWithNeitherHasNothingToSend()
    {
        PcCheck check;
        check.setLookScript(QStringLiteral("sed 's/^id=.*/id=arch/; s/^shuffle=.*/shuffle=/' '" FIXTURES_DIR "/chores/pc-look.txt'"));
        check.check();
        QTRY_COMPARE(check.stage(), QStringLiteral("asking"));
        answerAll(check);
        QVERIFY(check.product().isEmpty());
        check.preview();
        QCOMPARE(check.stage(), QStringLiteral("done"));
    }

    void aLookThatStopsSaysSo()
    {
        PcCheck check;
        check.setLookScript(QStringLiteral("echo '@@ dmi'"));
        check.check();
        QTRY_COMPARE(check.stage(), QStringLiteral("done"));
        QVERIFY(!check.problem().isEmpty());
        QVERIFY(check.items().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPcCheck)
#include "test_pc_check.moc"
