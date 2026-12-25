// SPDX-License-Identifier: GPL-2.0-or-later
#include <QFile>
#include <QtTest>

#include "app/Words.h"

using namespace splitrock;

namespace {
QByteArray catalog(const QString &language)
{
    QFile file(QStringLiteral(WORDS_DIR "/%1.mo").arg(language));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
} // namespace

class TestWords : public QObject
{
    Q_OBJECT

private slots:
    void readsEveryLanguage_data()
    {
        QTest::addColumn<QString>("language");
        QTest::addColumn<QString>("notNow");
        QTest::newRow("German") << "de" << "Nicht jetzt";
        QTest::newRow("French") << "fr" << "Pas maintenant";
        QTest::newRow("Spanish") << "es" << "Ahora no";
        QTest::newRow("Brazilian Portuguese") << "pt_BR" << QString::fromUtf8("Agora não");
    }

    void readsEveryLanguage()
    {
        QFETCH(QString, language);
        QFETCH(QString, notNow);
        Words words;
        QVERIFY(words.read(catalog(language)));
        QVERIFY(!words.isEmpty());
        QCOMPARE(words.translate("CardNote", "Not now"), notNow);
    }

    void aPhraseWithANoteIsFoundByBoth()
    {
        Words words;
        QVERIFY(words.read(catalog("de")));
        QCOMPARE(words.translate("UpdateCard", "and", "between two amounts"), QStringLiteral("und"));
        QVERIFY(words.translate("UpdateCard", "and").isNull());
    }

    void aPhraseItDoesntHaveStaysEnglish()
    {
        Words words;
        QVERIFY(words.read(catalog("de")));
        // No answer sends Qt back to the words in the window.
        QVERIFY(words.translate("RestoreCard", "No such phrase").isNull());
    }

    void aDamagedCatalogIsRefused()
    {
        const QByteArray whole = catalog("de");
        QVERIFY(whole.size() > 100);
        Words words;
        QVERIFY(!words.read(QByteArray()));
        QVERIFY(!words.read("Not a catalog at all, only some words"));
        QVERIFY(words.isEmpty());
        // Cut short anywhere, it reads what is there and nothing past the end.
        for (qsizetype length = 0; length < whole.size(); length += 97)
            words.read(whole.left(length));
        // A head that claims more than the file holds.
        QByteArray boastful = whole;
        boastful.replace(8, 4, QByteArray("\xff\xff\xff\x7f", 4));
        QVERIFY(!words.read(boastful));
    }

    // What a Helper wrote, as a window shows it.
    void saysWhatAHelperWrote_data()
    {
        QTest::addColumn<QString>("written");
        QTest::addColumn<QString>("shown");
        const auto row = [](const char *name, const char *written, const char *shown) {
            QTest::newRow(name) << QString::fromUtf8(written) << QString::fromUtf8(shown);
        };
        row("a phrase", "Free up space", "Platz schaffen");
        row("with a day filled in", "Last updated 115 days ago.", "Zuletzt aktualisiert: vor 115 Tagen.");
        row("with sizes", "46.5 GB free of 477 GB.", "46,5 GB von 477 GB frei.");
        row("with a share", "Holds 86% of its original charge.", "Fasst noch 86\u00a0% der ursprünglichen Ladung.");
        row("a day alone", "Today", "Heute");
        row("a day and its time", "9 October, 10:42", "9. Oktober, 10:42");
        row("a clock", "Displays · 2:40 am", "Bildschirme · 02:40");
        row("two sentences", "It reports no problems. Last updated today.", "Es meldet keine Probleme. Zuletzt aktualisiert: heute.");
        row("a list", "The rest of the system, like the Linux kernel and Firefox",
            "Der Rest des Systems, zum Beispiel der Linux-Kernel und Firefox");
        row("a line each", "Trash\nnotes.txt · 800 KB", "Papierkorb\nnotes.txt · 800 KB");
        row("a change with its time", "Built-in screen: scale 175% to 150%, at 2:43 am today. No password needed.",
            "Eingebauter Bildschirm: Skalierung 175\u00a0%, jetzt 150\u00a0%, heute um 02:43. Kein Passwort nötig.");
        // English, whole, where any of it isn't known.
        row("a sentence it doesn't have", "No such sentence.", "No such sentence.");
        row("known, then unknown", "Last updated today. No such sentence.", "Last updated today. No such sentence.");
        row("unknown, with a list's and", "They couldn't be seen, and nothing was changed here.",
            "They couldn't be seen, and nothing was changed here.");
        row("a name", "Kadunce", "Kadunce");
        row("nothing", "", "");
    }

    void saysWhatAHelperWrote()
    {
        QFETCH(QString, written);
        QFETCH(QString, shown);
        Words words;
        QCOMPARE(words.say(written), written);
        QVERIFY(words.read(catalog("de"), "de"));
        QCOMPARE(words.say(written), shown);
        // The same again, from memory.
        QCOMPARE(words.say(written), shown);
    }

    // No phrase hides another: each one filled in is said by its own words.
    void everyPhraseIsFoundFilledIn()
    {
        QFile file(QStringLiteral(SAID_FILE));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QStringList lines = QString::fromUtf8(file.readAll()).section(QStringLiteral("[formats]"), 0, 0).split(QLatin1Char('\n'));
        for (const char *language : {"de", "fr", "es", "pt_BR"}) {
            Words words;
            QVERIFY(words.read(catalog(QString::fromLatin1(language)), QString::fromLatin1(language)));
            int seen = 0;
            for (const QString &line : lines) {
                if (line.isEmpty() || QStringLiteral("#[!").contains(line.at(0)))
                    continue;
                const bool word = line.startsWith(QLatin1String("~ "));
                QString phrase = line.section(QStringLiteral(" <-"), 0, 0).mid(word ? 2 : 0);
                phrase.replace(QStringLiteral("\\n"), QStringLiteral("\n"));
                QString told = words.translate("", phrase.toUtf8().constData(), word ? Said::Word : Said::Sentence);
                if (told.isEmpty())
                    continue;
                QString filled = phrase;
                for (int i = 1; i <= 6; ++i) {
                    filled.replace(QStringLiteral("%%1").arg(i), QString::number(20 + i));
                    told.replace(QStringLiteral("%%1").arg(i), QString::number(20 + i));
                }
                QCOMPARE(words.say(filled), told);
                ++seen;
            }
            QVERIFY(seen > 300);
        }
    }

    void picksThePersonsLanguage_data()
    {
        QTest::addColumn<QStringList>("languages");
        QTest::addColumn<QString>("picked");
        QTest::newRow("Austria") << QStringList{"de-AT", "de"} << "de";
        QTest::newRow("Brazil") << QStringList{"pt-BR", "pt"} << "pt_BR";
        QTest::newRow("Portugal has none") << QStringList{"pt-PT", "pt"} << "";
        QTest::newRow("English") << QStringList{"en-US", "en"} << "";
        QTest::newRow("English before German") << QStringList{"en-GB", "de-DE"} << "";
        QTest::newRow("the next one it has") << QStringList{"it-IT", "it", "fr-FR"} << "fr";
        QTest::newRow("none set") << QStringList{"C"} << "";
    }

    void picksThePersonsLanguage()
    {
        QFETCH(QStringList, languages);
        QFETCH(QString, picked);
        QCOMPARE(wordsFor(languages, {"de", "es", "fr", "pt_BR"}), picked);
    }
};

QTEST_GUILESS_MAIN(TestWords)
#include "test_words.moc"
