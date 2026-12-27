// SPDX-License-Identifier: GPL-2.0-or-later
// The model Ask runs on this computer: which model a computer gets, and its
// download, against a file server of the test's own. No real model and no
// network are used.

#include "ask/LocalModel.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

using namespace splitrock;

namespace {

// Serves one file, honouring a range, as a download server does.
class FileServer : public QObject
{
public:
    QByteArray data;
    int requests = 0;
    // Sends the first ask on to another address, as the models' own site does.
    bool sendsOn = false;
    bool busy = false;

    FileServer()
    {
        m_server.listen(QHostAddress::LocalHost, 0);
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                    const QByteArray request = socket->readAll();
                    if (!request.contains("\r\n\r\n"))
                        return;
                    ++requests;
                    if (busy || (sendsOn && !request.contains(" /elsewhere"))) {
                        const QByteArray page(5000, 'x');
                        socket->write((busy ? QByteArray("HTTP/1.1 503 Service Unavailable\r\n")
                                            : QByteArray("HTTP/1.1 302 Found\r\nLocation: /elsewhere\r\n"))
                                      + "Content-Length: 5000\r\nConnection: close\r\n\r\n" + page);
                        socket->disconnectFromHost();
                        return;
                    }
                    qsizetype from = 0;
                    const qsizetype range = request.indexOf("Range: bytes=");
                    if (range >= 0)
                        from = request.mid(range + 13, request.indexOf('-', range + 13) - range - 13).toLongLong();
                    const QByteArray body = data.mid(from);
                    socket->write((from > 0 ? "HTTP/1.1 206 Partial Content\r\n" : "HTTP/1.1 200 OK\r\n")
                                  + QByteArray("Content-Length: ") + QByteArray::number(body.size())
                                  + "\r\nConnection: close\r\n\r\n" + body);
                    socket->disconnectFromHost();
                });
            }
        });
    }

    QString url() const { return QStringLiteral("http://127.0.0.1:%1/model.gguf").arg(m_server.serverPort()); }

private:
    QTcpServer m_server;
};

QString writeCatalogue(const QString &folder, const QByteArray &data, const QString &url, const QString &sha = QString())
{
    const QString sum = sha.isEmpty() ? QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()) : sha;
    const QJsonObject small{{QStringLiteral("id"), QStringLiteral("small")},
                            {QStringLiteral("file"), QStringLiteral("small.gguf")},
                            {QStringLiteral("bytes"), double(data.size())},
                            {QStringLiteral("sha256"), sum},
                            {QStringLiteral("needs"), QJsonObject{{QStringLiteral("memoryGiB"), 4}, {QStringLiteral("graphicsMiB"), 0}}},
                            {QStringLiteral("urls"), QJsonArray{url}}};
    const QJsonObject large{{QStringLiteral("id"), QStringLiteral("large")},
                            {QStringLiteral("file"), QStringLiteral("large.gguf")},
                            {QStringLiteral("bytes"), 5e9},
                            {QStringLiteral("sha256"), QString(64, QLatin1Char('a'))},
                            {QStringLiteral("needs"), QJsonObject{{QStringLiteral("memoryGiB"), 13}, {QStringLiteral("graphicsMiB"), 6000}}},
                            {QStringLiteral("urls"), QJsonArray{url}}};
    const QJsonObject before{{QStringLiteral("id"), QStringLiteral("before")}, {QStringLiteral("file"), QStringLiteral("before.gguf")}, {QStringLiteral("earlier"), true}};
    const QString path = QDir(folder).filePath(QStringLiteral("models.json"));
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.write(QJsonDocument(QJsonObject{{QStringLiteral("models"), QJsonArray{large, small, before}}}).toJson());
    return path;
}

QByteArray someModel()
{
    QByteArray data;
    for (int i = 0; i < 300000; ++i)
        data.append(char(i * 7 % 251));
    return data;
}

} // namespace

class TestLocalModel : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void choosesByMemoryAndGraphics()
    {
        QTemporaryDir dir;
        const QList<LocalModel::Choice> list = LocalModel::catalog(writeCatalogue(dir.path(), "x", QStringLiteral("https://example.invalid/m")));
        QCOMPARE(list.size(), 3);
        QCOMPARE(LocalModel::choose(list, 30, 65536).id, QStringLiteral("large"));
        // Plenty of memory, but no graphics chip it can use: the smaller one.
        QCOMPARE(LocalModel::choose(list, 30, 0).id, QStringLiteral("small"));
        QCOMPARE(LocalModel::choose(list, 30, 4096).id, QStringLiteral("small"));
        QCOMPARE(LocalModel::choose(list, 7.6, 65536).id, QStringLiteral("small"));
        // A 16 GB computer reports a little under 16 GiB.
        QCOMPARE(LocalModel::choose(list, 14.9, 16000).id, QStringLiteral("large"));
        // Too small for any: none, and never the one only an earlier version
        // offered.
        QCOMPARE(LocalModel::choose(list, 3, 65536).id, QString());
    }

    void saysWhenTheComputerIsTooSmall()
    {
        QTemporaryDir dir;
        LocalModel model(QString(), writeCatalogue(dir.path(), "x", QStringLiteral("https://example.invalid/m")), dir.filePath(QStringLiteral("models")));
        model.surveyAs(3, 0);
        QVERIFY(model.tooSmall());
        QVERIFY(model.path().isEmpty());
        QVERIFY(model.answersWith().isEmpty());
        QVERIFY(model.why().contains(QLatin1String("3 GB")));
        model.download();
        QCOMPARE(model.state(), QStringLiteral("failed"));
        QCOMPARE(model.problem(), model.why());
        model.remove();
        QCOMPARE(model.state(), QStringLiteral("missing"));
    }

    void keepsAnEarlierModelUntilTheNewOneIsHere()
    {
        QTemporaryDir dir;
        FileServer server;
        server.data = someModel();
        const QString models = dir.filePath(QStringLiteral("models"));
        QDir().mkpath(models);
        const QString before = QDir(models).filePath(QStringLiteral("before.gguf"));
        const auto put = [&before] {
            QFile file(before);
            return file.open(QIODevice::WriteOnly);
        };
        QVERIFY(put());
        LocalModel model(QString(), writeCatalogue(dir.path(), server.data, server.url()), models);
        model.surveyAs(8, 0);
        QCOMPARE(model.state(), QStringLiteral("missing"));
        QCOMPARE(model.answersWith(), before);
        model.download();
        QTRY_COMPARE_WITH_TIMEOUT(model.state(), QStringLiteral("ready"), 10000);
        QCOMPARE(model.answersWith(), model.path());
        QVERIFY(!QFile::exists(before));
        // Removed by the person: nothing of either is left.
        QVERIFY(put());
        model.remove();
        QVERIFY(!QFile::exists(before));
        QVERIFY(!QFile::exists(model.path()));
        QVERIFY(model.answersWith().isEmpty());
    }

    void readsTheDevicesLlamaCppLists()
    {
        const QString amd = QStringLiteral("Available devices:\n  Vulkan0: AMD Radeon Graphics (RADV GFX1151) (65536 MiB, 63210 MiB free)\n");
        QCOMPARE(LocalModel::graphicsMiB(amd), 65536);
        const QString software = QStringLiteral("Available devices:\n  Vulkan0: llvmpipe (LLVM 19.1.7, 256 bits) (31876 MiB, 31876 MiB free)\n");
        QCOMPARE(LocalModel::graphicsMiB(software), 0);
        const QString small = QStringLiteral("Available devices:\n  Vulkan0: Intel(R) UHD Graphics 620 (KBL GT2) (3072 MiB, 3000 MiB free)\n");
        QCOMPARE(LocalModel::graphicsMiB(small), 0);
        // Intel's built-in graphics answer wrongly; the processor answers.
        const QString mini = QStringLiteral("Available devices:\n  Vulkan0: Intel(R) UHD Graphics 630 (CFL GT2) (15946 MiB, 15000 MiB free)\n");
        QCOMPARE(LocalModel::graphicsMiB(mini), 0);
        QCOMPARE(LocalModel::graphicsMiB(QStringLiteral("  Vulkan0: Intel(R) Iris(R) Xe Graphics (TGL GT2) (15000 MiB, 14000 MiB free)")), 0);
        QCOMPARE(LocalModel::graphicsMiB(QStringLiteral("  Vulkan0: Intel(R) Arc(tm) A770 Graphics (DG2) (16032 MiB, 16000 MiB free)")), 16032);
        QCOMPARE(LocalModel::graphicsMiB(QStringLiteral("Available devices:\n")), 0);
        QCOMPARE(LocalModel::graphicsMiB(QStringLiteral("  CUDA0: NVIDIA GeForce RTX 4060 Laptop GPU (8188 MiB, 7900 MiB free)")), 8188);
    }

    void downloadsChecksAndKeeps()
    {
        QTemporaryDir dir;
        FileServer server;
        server.data = someModel();
        LocalModel model(QString(), writeCatalogue(dir.path(), server.data, server.url()), dir.filePath(QStringLiteral("models")));
        model.surveyAs(8, 0);
        QCOMPARE(model.state(), QStringLiteral("missing"));
        QCOMPARE(model.choice().id, QStringLiteral("small"));
        model.download();
        QTRY_COMPARE_WITH_TIMEOUT(model.state(), QStringLiteral("ready"), 10000);
        QFile kept(model.path());
        QVERIFY(kept.open(QIODevice::ReadOnly));
        QCOMPARE(kept.readAll(), server.data);
        QVERIFY(!QFile::exists(model.path() + QStringLiteral(".part")));
        // Already there next time.
        LocalModel again(QString(), writeCatalogue(dir.path(), server.data, server.url()), dir.filePath(QStringLiteral("models")));
        again.surveyAs(8, 0);
        QVERIFY(again.isReady());
    }

    void carriesOnWhereItStopped()
    {
        QTemporaryDir dir;
        FileServer server;
        server.data = someModel();
        const QString models = dir.filePath(QStringLiteral("models"));
        QDir().mkpath(models);
        QFile part(QDir(models).filePath(QStringLiteral("small.gguf.part")));
        QVERIFY(part.open(QIODevice::WriteOnly));
        part.write(server.data.left(100000));
        part.close();
        LocalModel model(QString(), writeCatalogue(dir.path(), server.data, server.url()), models);
        model.surveyAs(8, 0);
        model.download();
        QTRY_COMPARE_WITH_TIMEOUT(model.state(), QStringLiteral("ready"), 10000);
        QFile kept(model.path());
        QVERIFY(kept.open(QIODevice::ReadOnly));
        QCOMPARE(kept.readAll(), server.data);
    }

    void aBusyServerSpoilsNothing()
    {
        QTemporaryDir dir;
        FileServer server;
        server.data = someModel();
        server.sendsOn = true;
        const QString models = dir.filePath(QStringLiteral("models"));
        QDir().mkpath(models);
        QFile part(QDir(models).filePath(QStringLiteral("small.gguf.part")));
        QVERIFY(part.open(QIODevice::WriteOnly));
        part.write(server.data.left(100000));
        part.close();
        LocalModel model(QString(), writeCatalogue(dir.path(), server.data, server.url()), models);
        model.surveyAs(8, 0);
        server.busy = true;
        model.download();
        QTRY_COMPARE_WITH_TIMEOUT(model.state(), QStringLiteral("failed"), 10000);
        QCOMPARE(part.size(), 100000);
        // Then it carries on from the same place, through the address it is
        // sent on to.
        server.busy = false;
        server.requests = 0;
        model.download();
        QTRY_COMPARE_WITH_TIMEOUT(model.state(), QStringLiteral("ready"), 10000);
        QCOMPARE(server.requests, 2);
        QFile kept(model.path());
        QVERIFY(kept.open(QIODevice::ReadOnly));
        QCOMPARE(kept.readAll(), server.data);
    }

    // A server that sends more than the model is cut off, not left to fill the
    // drive.
    void stopsAtTheModelsSize()
    {
        QTemporaryDir dir;
        FileServer server;
        const QByteArray data = someModel();
        server.data = data + QByteArray(60000000, 'x');
        LocalModel model(QString(), writeCatalogue(dir.path(), data, server.url()), dir.filePath(QStringLiteral("models")));
        model.surveyAs(8, 0);
        qint64 most = 0;
        const QString part = dir.filePath(QStringLiteral("models/small.gguf.part"));
        connect(&model, &LocalModel::changed, &model, [&] { most = std::max(most, QFileInfo(part).size()); });
        model.download();
        QTRY_COMPARE_WITH_TIMEOUT(model.state(), QStringLiteral("failed"), 10000);
        QVERIFY(model.problem().contains(QStringLiteral("wrong size")));
        QVERIFY2(most < 30000000, qPrintable(QString::number(most)));
        QVERIFY(!QFile::exists(part));
        QVERIFY(!model.isReady());
    }

    void neverKeepsAFileThatDoesntMatch()
    {
        QTemporaryDir dir;
        FileServer server;
        server.data = someModel();
        LocalModel model(QString(), writeCatalogue(dir.path(), server.data, server.url(), QString(64, QLatin1Char('0'))),
                         dir.filePath(QStringLiteral("models")));
        model.surveyAs(8, 0);
        model.download();
        QTRY_COMPARE_WITH_TIMEOUT(model.state(), QStringLiteral("failed"), 10000);
        QVERIFY(!QFile::exists(model.path()));
        QVERIFY(!QFile::exists(model.path() + QStringLiteral(".part")));
        QVERIFY(model.problem().contains(QLatin1String("fingerprint")));
    }

    void neverDownloadsWithoutAFingerprint()
    {
        QTemporaryDir dir;
        LocalModel model(QString(), writeCatalogue(dir.path(), "x", QStringLiteral("https://example.invalid/m"), QStringLiteral("none")),
                         dir.filePath(QStringLiteral("models")));
        model.surveyAs(8, 0);
        model.download();
        QCOMPARE(model.state(), QStringLiteral("failed"));
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("models"))));
    }

    void theModelsThatShip()
    {
        QTemporaryDir dir;
        LocalModel model(QString(), QStringLiteral(PROJECT_DIR "/data/models.json"), dir.filePath(QStringLiteral("models")));
        // Which computer gets which (docs/DECISIONS.md, A model by what the computer can run).
        for (const auto &[memory, graphics] : {std::pair(61.3, 31000), std::pair(46.5, 23800)}) {
            model.surveyAs(memory, graphics);
            QCOMPARE(model.choice().id, QStringLiteral("gemma-4-26b-a4b"));
            QCOMPARE(model.layers(), QStringLiteral("99"));
        }
        for (const auto &[memory, graphics] : {std::pair(31.0, 65536), std::pair(61.3, 12000)}) {
            model.surveyAs(memory, graphics);
            QCOMPARE(model.choice().id, QStringLiteral("gemma-4-12b"));
            QCOMPARE(model.layers(), QStringLiteral("99"));
        }
        for (const auto &[memory, graphics] : {std::pair(31.0, 0), std::pair(31.0, 8188), std::pair(14.9, 16000), std::pair(7.5, 0)}) {
            model.surveyAs(memory, graphics);
            QCOMPARE(model.choice().id, QStringLiteral("qwen3.5-4b"));
        }
        model.surveyAs(3.7, 0);
        QVERIFY(model.tooSmall());
        for (const LocalModel::Choice &choice : LocalModel::catalog(QStringLiteral(PROJECT_DIR "/data/models.json"))) {
            if (choice.earlier) {
                QVERIFY(choice.urls.isEmpty());
                continue;
            }
            // Each can be checked, comes over a safe line from one exact version
            // (a newer file at the same address would fail its check), and says
            // whose it is and its licence.
            QCOMPARE(choice.sha256.size(), 64);
            QVERIFY(choice.bytes > 1000000000);
            QVERIFY(!choice.urls.isEmpty());
            for (const QString &url : choice.urls)
                QVERIFY(QRegularExpression(QStringLiteral("^https://[^?]+/resolve/[0-9a-f]{40}/")).match(url).hasMatch());
            QVERIFY(choice.credit.contains(QLatin1String("Apache 2.0")));
        }
    }

    void removesTheModel()
    {
        QTemporaryDir dir;
        const QString models = dir.filePath(QStringLiteral("models"));
        QDir().mkpath(models);
        for (const char *name : {"small.gguf", "small.gguf.part"}) {
            QFile file(QDir(models).filePath(QLatin1String(name)));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        LocalModel model(QStringLiteral("/bin/true"), writeCatalogue(dir.path(), "x", QStringLiteral("https://example.invalid/m")),
                         models);
        model.surveyAs(8, 0);
        QVERIFY(model.isReady());
        model.remove();
        QCOMPARE(model.state(), QStringLiteral("missing"));
        QVERIFY(!QFile::exists(model.path()));
        QVERIFY(!QFile::exists(model.path() + QStringLiteral(".part")));
    }
};

QTEST_GUILESS_MAIN(TestLocalModel)
#include "test_local_model.moc"
