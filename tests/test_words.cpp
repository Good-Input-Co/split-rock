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
