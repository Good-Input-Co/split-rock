// SPDX-License-Identifier: GPL-2.0-or-later
// The agent experiment's hands (src/hands): what they refuse, that a change is
// the one described, and that it goes back. A home folder of the test's own.

#include "hands/Hands.h"
#include "tools/Capabilities.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace splitrock;
using hands::Hands;

class TestHands : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> m_home;
    std::unique_ptr<ChangeRunner> m_runner;
    std::unique_ptr<Hands> m_hands;

    QString at(const QString &path) const { return m_home->filePath(path); }
    void put(const QString &path, const QByteArray &text = "x")
    {
        QDir().mkpath(QFileInfo(at(path)).path());
        QFile file(at(path));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text);
    }
    QByteArray text(const QString &path) const
    {
        QFile file(at(path));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
    static QVariantMap answer(const std::function<void(const Hands::Reply &)> &ask)
    {
        auto result = std::make_shared<std::optional<QVariantMap>>();
        ask([result](const QVariantMap &r) { *result = r; });
        if (!QTest::qWaitFor([result] { return result->has_value(); }, 10000))
            qWarning("No answer came.");
        return result->value_or(QVariantMap());
    }
    QVariantMap move(const QString &from, const QString &match, const QString &to)
    {
        const QString seen = m_hands->wouldMove(from, match, to).value(QStringLiteral("seen")).toString();
        return answer([&](const Hands::Reply &reply) { m_hands->move(from, match, to, seen, reply); });
    }
    QVariantMap putBack(const QVariantMap &made)
    {
        return answer([&](const Hands::Reply &reply) { m_hands->putBack(made.value(QStringLiteral("id")).toString(), reply); });
    }
    static QString problem(const QVariantMap &map) { return map.value(QStringLiteral("problem")).toString(); }

private Q_SLOTS:
    void init()
    {
        if (ChangeRunner::bubblewrap().isEmpty())
            QSKIP("bubblewrap isn't here, so no change can be made.");
        m_home = std::make_unique<QTemporaryDir>();
        qputenv("XDG_CONFIG_HOME", at(QStringLiteral(".config")).toUtf8());
        qputenv("XDG_CONFIG_DIRS", at(QStringLiteral("system")).toUtf8());
        m_runner = std::make_unique<ChangeRunner>(at(QStringLiteral(".changes")));
        m_hands = std::make_unique<Hands>(m_runner.get(), Hands::Setup{QStringLiteral(PROJECT_DIR "/skills/plasma"), m_home->path()});
    }

    void movesAndPutsBack()
    {
        // Names a shell, or Qt's own %1, would trip over.
        const QStringList odd{QStringLiteral("a 'quoted' one.pdf"), QStringLiteral("$(touch oops) %1 %2.pdf"), QStringLiteral("-rf.pdf")};
        for (const QString &name : odd)
            put(QStringLiteral("Downloads/") + name, name.toUtf8());
        put(QStringLiteral("Downloads/dog.jpg"));
        put(QStringLiteral("Downloads/coming.pdf.part"));

        const QVariantMap would = m_hands->wouldMove(QStringLiteral("Downloads"), QStringLiteral("*.pdf"), QStringLiteral("Documents/Papers"));
        QCOMPARE(problem(would), QString());
        QVERIFY(would.value(QStringLiteral("what")).toString().contains(QStringLiteral("3 files")));
        QVERIFY(!QFileInfo::exists(at(QStringLiteral("Documents"))));

        const QVariantMap made = move(QStringLiteral("Downloads"), QStringLiteral("*.pdf"), QStringLiteral("Documents/Papers"));
        QCOMPARE(problem(made), QString());
        QCOMPARE(made.value(QStringLiteral("checked")).toString(), QStringLiteral("3 of 3 are there"));
        for (const QString &name : odd)
            QCOMPARE(text(QStringLiteral("Documents/Papers/") + name), name.toUtf8());
        QVERIFY(QFileInfo::exists(at(QStringLiteral("Downloads/dog.jpg"))));
        QVERIFY(QFileInfo::exists(at(QStringLiteral("Downloads/coming.pdf.part"))));

        QCOMPARE(problem(putBack(made)), QString());
        for (const QString &name : odd)
            QCOMPARE(text(QStringLiteral("Downloads/") + name), name.toUtf8());
        // The folders it made are gone again.
        QVERIFY(!QFileInfo::exists(at(QStringLiteral("Documents"))));
        QVERIFY(!problem(putBack(made)).isEmpty());
    }

    void neverReplaces()
    {
        put(QStringLiteral("Downloads/w2.pdf"), "new");
        put(QStringLiteral("Downloads/w3.pdf"), "three");
        put(QStringLiteral("Taxes/w2.pdf"), "old");
        QVERIFY(m_hands->wouldMove(QStringLiteral("Downloads"), QStringLiteral("*.pdf"), QStringLiteral("Taxes"))
                    .value(QStringLiteral("what")).toString().contains(QStringLiteral("Left where they are")));
        const QVariantMap made = move(QStringLiteral("Downloads"), QStringLiteral("*.pdf"), QStringLiteral("Taxes"));
        QCOMPARE(problem(made), QString());
        QCOMPARE(text(QStringLiteral("Taxes/w2.pdf")), QByteArray("old"));
        QCOMPARE(text(QStringLiteral("Downloads/w2.pdf")), QByteArray("new"));
        QVERIFY(problem(move(QStringLiteral("Downloads"), QStringLiteral("w2.pdf"), QStringLiteral("Taxes"))).contains(QStringLiteral("Nothing is replaced")));

        // A new file took the old place meanwhile: the way back leaves both.
        put(QStringLiteral("Downloads/w3.pdf"), "newer");
        QVERIFY(!problem(putBack(made)).isEmpty());
        QCOMPARE(text(QStringLiteral("Downloads/w3.pdf")), QByteArray("newer"));
        QCOMPARE(text(QStringLiteral("Taxes/w3.pdf")), QByteArray("three"));
    }

    void onlyWhatWasSeen()
    {
        put(QStringLiteral("Downloads/a.pdf"));
        const QString seen = m_hands->wouldMove(QStringLiteral("Downloads"), QStringLiteral("*.pdf"), QStringLiteral("P")).value(QStringLiteral("seen")).toString();
        put(QStringLiteral("Downloads/b.pdf"));
        const QVariantMap made = answer([&](const Hands::Reply &reply) {
            m_hands->move(QStringLiteral("Downloads"), QStringLiteral("*.pdf"), QStringLiteral("P"), seen, reply);
        });
        QVERIFY(problem(made).contains(QStringLiteral("changed since")));
        QVERIFY(!QFileInfo::exists(at(QStringLiteral("P"))));
    }

    void staysInTheHome_data()
    {
        QTest::addColumn<QString>("folder");
        for (const char *folder : {"/etc", "../..", "Downloads/../../..", ".ssh", "Downloads/.hidden", "out", "out/deeper", "/"})
            QTest::newRow(folder) << QString::fromLatin1(folder);
    }
    void staysInTheHome()
    {
        QFETCH(QString, folder);
        put(QStringLiteral("Downloads/a.pdf"));
        put(QStringLiteral(".ssh/id"));
        put(QStringLiteral("Downloads/.hidden/a"));
        QFile::link(QStringLiteral("/etc"), at(QStringLiteral("out")));
        QVERIFY(!problem(m_hands->files(folder)).isEmpty());
        QVERIFY(!problem(m_hands->wouldMove(folder, QStringLiteral("*"), QStringLiteral("P"))).isEmpty());
        QVERIFY(!problem(m_hands->wouldMove(QStringLiteral("Downloads"), QStringLiteral("*"), folder)).isEmpty());
    }

    void settingsFilesNeverKeys()
    {
        put(QStringLiteral(".config/kwinrc"), "[Windows]\nA=1\n");
        put(QStringLiteral(".config/app/config"), "x");
        put(QStringLiteral(".config/kwalletrc"), "x");
        put(QStringLiteral(".ssh/id"));
        QVERIFY(m_hands->settingsFile(QStringLiteral("~/.config/kwinrc")).value(QStringLiteral("text")).toString().contains(QStringLiteral("A=1")));
        for (const char *path : {"~/.config/app/config", "~/.config/kwalletrc", "~/.ssh/id", "/etc/shadow", "/etc/../root/.bashrc", "/proc/self/environ", ""})
            QVERIFY2(!problem(m_hands->settingsFile(QString::fromLatin1(path))).isEmpty(), path);
        for (const char *name : {"cups; id", "$(id)", "--file=/etc/shadow", ""})
            QVERIFY2(problem(m_hands->logLines(QString::fromLatin1(name))).contains(QStringLiteral("isn't a program's")), name);
    }

    void startupAndBack()
    {
        put(QStringLiteral("system/autostart/chat.desktop"), "[Desktop Entry]\nName=Chat\nExec=chat\n");
        // The skill's list reads the system's own folder; the person's entry
        // is what the test can give it.
        put(QStringLiteral(".config/autostart/chat.desktop"), "[Desktop Entry]\nName=Chat\nExec=chat\n");
        const auto now = [this] {
            return m_hands->look(QStringLiteral("startup")).value(QStringLiteral("chat")).toMap().value(QStringLiteral("now")).toString();
        };
        QCOMPARE(now(), QStringLiteral("on"));
        QVERIFY(!problem(m_hands->wouldChange(QStringLiteral("startup"), QStringLiteral("chat"), QStringLiteral("on"))).isEmpty());
        QVERIFY(!problem(m_hands->wouldChange(QStringLiteral("startup"), QStringLiteral("nothing"), QStringLiteral("off"))).isEmpty());
        QVERIFY(!problem(m_hands->wouldChange(QStringLiteral("services"), QStringLiteral("sshd"), QStringLiteral("off"))).isEmpty());
        const QVariantMap made = answer([&](const Hands::Reply &reply) {
            m_hands->change(QStringLiteral("startup"), QStringLiteral("chat"), QStringLiteral("off"), reply);
        });
        QCOMPARE(problem(made), QString());
        QCOMPARE(now(), QStringLiteral("off"));
        QCOMPARE(problem(putBack(made)), QString());
        QCOMPARE(now(), QStringLiteral("on"));
        const QVariantMap kept = m_hands->changes().constFirst().toMap();
        QCOMPARE(kept.value(QStringLiteral("state")).toString(), QStringLiteral("undone"));
    }

    void describedForTheBroker_data()
    {
        QTest::addColumn<QString>("file");
        QTest::newRow("hands") << QStringLiteral("hands.json");
        QTest::newRow("core") << QStringLiteral("core.json");
    }
    void describedForTheBroker()
    {
        QFETCH(QString, file);
        QFile f(QStringLiteral(PROJECT_DIR "/data/capabilities/") + file);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QString why;
        const QList<tools::Tool> tools = tools::Capabilities::parse(f.readAll(), &why);
        QCOMPARE(why, QString());
        QVERIFY(!tools.isEmpty());
        for (const tools::Tool &tool : tools) {
            QVERIFY(!tool.codex);
            if (QStringList{QStringLiteral("Change"), QStringLiteral("Move"), QStringLiteral("PutBack"), QStringLiteral("OpenLayout"), QStringLiteral("OpenAction")}.contains(tool.method))
                QCOMPARE(tool.risk, QStringLiteral("write"));
        }
    }
};

QTEST_GUILESS_MAIN(TestHands)
#include "test_hands.moc"
