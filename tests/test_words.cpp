// SPDX-License-Identifier: GPL-2.0-or-later
#include <QDir>
#include <QElapsedTimer>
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
        // What Core says in the desktop's corner.
        row("how full the drive is", "How full it is, out of 477 GB. Not what fills it.", "Wie voll es ist, von 477 GB. Nicht, was es füllt.");
        row("room on the drive", "46.5 GB free", "46,5 GB frei");
        row("what a look found", "92% full", "Zu 92\u00a0% voll");
        row("a new drive", "New drive, SanDisk Ultra", "Neues Laufwerk, SanDisk Ultra");
        row("a setting's name", "Built-in screen scale", "Eingebauter Bildschirm: Skalierung");
        row("something put back", "Put back: Blur effect turned off", "Zurückgesetzt: Effekt Blur ausgeschaltet");
        row("a pointer", "Pointer changed from Breeze to Nordzy", "Zeiger: von Breeze zu Nordzy");
        row("a pointer's size", "Pointer size changed from 24 to 48", "Zeigergröße: von 24 zu 48");
        row("half of an icon pack", "Icons changed from Shuffle, dark to Shuffle, light", "Symbole: von Shuffle, dunkel zu Shuffle, hell");
        row("a corner", "Top right corner changed from Nothing to Show desktop", "Ecke oben rechts: von Nichts zu Arbeitsfläche anzeigen");
        row("an effect's corners", "Corner for Overview changed from Top left corner, bottom edge to None",
            "Ecke für Übersicht geändert: vorher Ecke oben links, unterer Rand, jetzt Keine");
        row("a question", "Pointer set to Nordzy, made today at 10:42 am. Needs your password.",
            "Zeiger: jetzt Nordzy, vorgenommen heute um 10:42. Braucht Ihr Passwort.");
        row("a switch", "On", "An");
        row("a color", "Teal", "Petrol");
        row("a delay's name", "Plugged in, the screen turns off", "Am Netz: Bildschirm geht aus");
        row("a value", "The default", "Standard");
        // What it says is wrong, or offers.
        row("room, and how fast it goes", "36 GB free · filling about 2.0 GB a day", "36 GB frei · füllt sich um etwa 2,0 GB am Tag");
        row("when the trial ends", "Your trial ends on Fri 2 Jan. Without a key, this PC switches to plain KDE Plasma and keeps every app and file.",
            "Ihre Testzeit endet am Freitag, 2. Januar. Ohne Schlüssel wechselt dieser PC zum normalen KDE Plasma und behält alle Apps und Dateien.");
        row("last time's apps", "Bring back 3 apps from yesterday?", "3 Apps von gestern zurückholen?");
        row("apps used together", "You've started with these three times", "Damit haben Sie schon drei Mal begonnen");
        // A sentence with its full stop off, as a heading or inside another.
        row("a heading", "Sound is muted", "Der Ton ist stummgeschaltet");
        row("what is still wrong", "Still wrong: The printer “Office” was stopped after something went wrong, and it stays stopped until it's told to go on. Check that the printer is on, has paper and is connected.",
            "Immer noch falsch: Der Drucker „Office“ wurde nach einem Fehler angehalten und bleibt es, bis er weitermachen darf. Prüfen Sie, ob der Drucker eingeschaltet ist, Papier hat und verbunden ist.");
        row("the clock, still wrong", "Still wrong: The clock is set to a time in the past, which makes every update look unsafe.",
            "Immer noch falsch: Die Uhr steht auf einer vergangenen Zeit, und dadurch wirkt jedes Update unsicher.");
        row("two versions and a day", "5.3.2-1 to 5.3.3-1, yesterday", "5.3.2-1 auf 5.3.3-1, gestern");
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
        for (const char *language : {"de", "es", "fr", "pt_BR"}) {
            Words words;
            QVERIFY(words.read(catalog(QString::fromLatin1(language)), QString::fromLatin1(language)));
            int seen = 0;
            for (const QString &line : lines) {
                if (line.isEmpty() || QStringLiteral("#[!").contains(line.at(0)))
                    continue;
                const bool word = line.startsWith(QLatin1String("~ "));
                QString phrase = line.section(QStringLiteral(" <-"), 0, 0).mid(word ? 2 : 0);
                // Also a line of its own, and said as that one.
                if (word && lines.contains(phrase))
                    continue;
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

    // Every shape a Helper writes a date, a time, a size or a list in.
    void turnsWhatIsFilledIn_data()
    {
        QTest::addColumn<QString>("written");
        QTest::addColumn<QString>("shown");
        const auto row = [](const char *name, const char *written, const char *shown) {
            QTest::newRow(name) << QString::fromUtf8(written) << QString::fromUtf8(shown);
        };
        row("terabytes", "1.8 TB", "1,8 TB");
        row("thousands", "1,204 files", "1.204 Dateien");
        row("a clock in capitals", "10:42 AM", "10:42");
        row("a clock with a narrow space", "9:05\u202fPM", "21:05");
        row("a day and a clock", "24 December, 9:05 am", "24. Dezember, 09:05");
        row("a short day and a clock", "20 Dec, 8:00 am", "20. Dez., 08:00");
        row("the month first", "December 24", "24. Dezember");
        row("the month first, with a year", "December 24, 2025", "24. Dezember 2025");
        row("a weekday", "Thursday, 24 December", "Donnerstag, 24. Dezember");
        row("a weekday, the month first, and a clock", "Thursday, December 24, 9:05 am", "Donnerstag, 24. Dezember, 09:05");
        row("a weekday inside a sentence", "Last backed up Thursday, December 24, 9:05 am", "Zuletzt gesichert: Donnerstag, 24. Dezember, 09:05");
        row("no such day", "31 February", "31 February");
        row("a phrase, then its stop", "12 files.", "12 Dateien.");
        row("sentences that begin with a number", "12 files. 2 can't be read", "12 Dateien. 2 sind nicht lesbar");
        row("a name in the list before the last", "2 can't be read. Documents and 2 more folders can't be read",
            "2 sind nicht lesbar. Documents und 2 weitere Ordner sind nicht lesbar");
    }

    void turnsWhatIsFilledIn()
    {
        QFETCH(QString, written);
        QFETCH(QString, shown);
        Said said;
        const auto add = [&said](const char *note, const char *english, const char *translated) {
            said.add(note, QString::fromUtf8(english), QString::fromUtf8(translated));
        };
        add(Said::Sentence, "%1 files", "%1 Dateien");
        add(Said::Sentence, "%1 can't be read", "%1 sind nicht lesbar");
        add(Said::Sentence, "Last backed up %1", "Zuletzt gesichert: %1");
        add(Said::Word, "%1 more folders", "%1 weitere Ordner");
        add(Said::Format, "%1 TB", "%1 TB");
        add(Said::Format, "d MMM", "d. MMM");
        add(Said::Format, "d MMMM", "d. MMMM");
        add(Said::Format, "d MMMM yyyy", "d. MMMM yyyy");
        add(Said::Format, "dddd, d MMMM", "dddd, d. MMMM");
        add(Said::Format, "and", "und");
        said.ready(QLocale(QStringLiteral("de")));
        QCOMPARE(said.say(written), shown);
    }

    // Only names, so not a sentence anyone could know; the "and" is turned.
    void aListOfNamesIsTurnedWhereItIsAskedFor()
    {
        Said said;
        QCOMPARE(said.list(QStringLiteral("Firefox and VLC")), QStringLiteral("Firefox and VLC"));
        said.add(Said::Word, QStringLiteral("%1 more"), QStringLiteral("%1 weitere"));
        said.add(Said::Format, QStringLiteral("and"), QStringLiteral("und"));
        said.ready(QLocale(QStringLiteral("de")));
        QCOMPARE(said.say(QStringLiteral("Firefox and VLC")), QStringLiteral("Firefox and VLC"));
        QCOMPARE(said.list(QStringLiteral("Firefox and VLC")), QStringLiteral("Firefox und VLC"));
        QCOMPARE(said.list(QStringLiteral("Firefox, VLC, Krita and 2 more")), QStringLiteral("Firefox, VLC, Krita und 2 weitere"));
        QCOMPARE(said.list(QStringLiteral("Blender")), QStringLiteral("Blender"));
    }

    // Japanese has no space between sentences, and a comma of its own.
    void japaneseIsWrittenWithoutSpaces()
    {
        Said said;
        const auto add = [&said](const char *note, const char *english, const char *translated) {
            said.add(note, QString::fromUtf8(english), QString::fromUtf8(translated));
        };
        add(Said::Sentence, "Updated %1", "%1を更新しました");
        add(Said::Sentence, "Needs your password.", "パスワードが必要です。");
        add(Said::Sentence, "It updated %1 at %2.", "%1の%2に更新しました。");
        add(Said::Word, "on %1", "%1");
        add(Said::Format, "and", "と");
        add(Said::Format, "d MMMM", "M月d日");
        said.ready(QLocale(QStringLiteral("ja")));
        QCOMPARE(said.say(QStringLiteral("Updated Firefox, VLC and Krita")), QStringLiteral("Firefox、VLCとKritaを更新しました"));
        QCOMPARE(said.say(QStringLiteral("It updated on 9 October at 10:42. Needs your password.")),
                 QStringLiteral("10月9日の10:42に更新しました。パスワードが必要です。"));
        QCOMPARE(said.say(QStringLiteral("It updated on Tuesday at 10:42.")), QStringLiteral("火曜日の10:42に更新しました。"));
    }

    // A file or a program can be called anything, and a settings file can hold
    // any text: a name stays inside its sentence, and nothing takes long.
    void namesAndLongTextsFromOutside()
    {
        Words words;
        QVERIFY(words.read(catalog("de"), "de"));
        // A name that is also a phrase is said as one, in its own place.
        QCOMPARE(words.say(QStringLiteral("the desktop is for Windows")), QStringLiteral("die Arbeitsfläche ist für Windows"));
        for (const int times : {30, 200, 5000}) {
            const QString text = QStringLiteral("On. ").repeated(times) + QStringLiteral("Zzz qq.");
            QElapsedTimer timer;
            timer.start();
            QCOMPARE(words.say(text), text);
            QVERIFY2(timer.elapsed() < 2000, qPrintable(QStringLiteral("%1 sentences took %2 ms").arg(times).arg(timer.elapsed())));
        }
    }

    void picksThePersonsLanguage_data()
    {
        QTest::addColumn<QStringList>("languages");
        QTest::addColumn<QString>("picked");
        QTest::newRow("Austria") << QStringList{"de-AT", "de"} << "de";
        QTest::newRow("Brazil") << QStringList{"pt-BR", "pt"} << "pt_BR";
        QTest::newRow("Portugal has none") << QStringList{"pt-PT", "pt"} << "";
        QTest::newRow("China") << QStringList{"zh-Hans-CN", "zh-CN", "zh-Hans", "zh"} << "zh_CN";
        QTest::newRow("Taiwan has none") << QStringList{"zh-Hant-TW", "zh-TW", "zh-Hant", "zh"} << "";
        QTest::newRow("English") << QStringList{"en-US", "en"} << "";
        QTest::newRow("English before German") << QStringList{"en-GB", "de-DE"} << "";
        QTest::newRow("the next one it has") << QStringList{"it-IT", "it", "fr-FR"} << "fr";
        QTest::newRow("none set") << QStringList{"C"} << "";
    }

    void picksThePersonsLanguage()
    {
        QFETCH(QStringList, languages);
        QFETCH(QString, picked);
        QCOMPARE(wordsFor(languages, {"de", "es", "fr", "pt_BR", "zh_CN"}), picked);
    }

    // What is built in shows by itself on a computer set to it, so a language
    // whose words nobody has read yet must not be there: it gets English.
    void aLanguageThatWaitsGetsEnglish()
    {
        QStringList built;
        for (const QString &file : QDir(QStringLiteral(WORDS_DIR)).entryList({QStringLiteral("*.mo")}))
            built.append(file.chopped(3));
        QCOMPARE(wordsFor({QStringLiteral("de-DE")}, built), QStringLiteral("de"));
        for (const char *language : {"it-IT", "nl-NL", "pl-PL", "ja-JP", "zh-CN", "ko-KR"})
            QCOMPARE(wordsFor({QString::fromLatin1(language)}, built), QString());
    }
};

QTEST_GUILESS_MAIN(TestWords)
#include "test_words.moc"
