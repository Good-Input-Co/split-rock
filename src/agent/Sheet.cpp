// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/Sheet.h"

#include "agent/Talk.h"
#include "agent/Words.h"

#include <QDate>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QTime>

#include <algorithm>
#include <cmath>
#include <map>

namespace splitrock::agent {

namespace {

constexpr auto Folded = QRegularExpression::CaseInsensitiveOption;
constexpr int MostChanges = 14, MostChoices = 8, MostListed = 12, MostNamed = 8;

const QString Name = QStringLiteral("name");

QString str(const QJsonObject &object, const char *key)
{
    // On one line and never in Core's voice: names and notes are the
    // person's, and are only ever read out.
    return notCore(object.value(QLatin1String(key)).toString().simplified()).left(400);
}

QString count(qsizetype n)
{
    static const QStringList words = QStringLiteral("no one two three four five six seven eight nine ten eleven twelve").split(QLatin1Char(' '));
    return n < words.size() ? words.at(n) : QString::number(n);
}

QString counted(qsizetype n, const QString &one)
{
    return count(n) + QLatin1Char(' ') + one + (n == 1 ? QString() : QStringLiteral("s"));
}

QString joined(const QStringList &all)
{
    if (all.size() < 2)
        return all.value(0);
    return all.mid(0, all.size() - 1).join(QStringLiteral(", ")) + QStringLiteral(" and ") + all.last();
}

// A name found on the computer can't end its line and begin one of its own, nor
// speak as Core.
QString oneLine(QString text)
{
    static const QRegularExpression breaks(QStringLiteral("[\\p{Cc}\\p{Cf}\\x{2028}\\x{2029}]+"), QRegularExpression::UseUnicodePropertiesOption);
    return notCore(text.replace(breaks, QStringLiteral(" ")));
}

QString lowered(QString text)
{
    // The days keep their capital, but for these two.
    static const QRegularExpression named(QStringLiteral("\\A(Mon|Tues|Wednes|Thurs|Fri|Satur|Sun)day\\b"));
    if (named.match(text).hasMatch())
        return text;
    // "Windows" is no name here, but "OBS" and "VLC" are.
    if (text.size() > 1 && text.at(1).isLower())
        text[0] = text.at(0).toLower();
    return text;
}

// "BreezeDark" is Breeze Dark.
QString called(QString name)
{
    static const QRegularExpression apart(QStringLiteral("(?<=\\p{Ll})(?=\\p{Lu})|[-_]+"));
    return Words::named(name.replace(apart, QStringLiteral(" ")));
}

QString clock(const QTime &time)
{
    return QLocale::c().toString(time, QStringLiteral("h:mm AP"));
}

// "yesterday 21:40" as a sentence begins with it: "Yesterday at 9:40 PM".
QString moment(const QString &when)
{
    static const QRegularExpression parts(QStringLiteral("\\A(.+?)(?:,? (\\d{1,2}:\\d{2}))?\\z"));
    const auto m = parts.match(when.simplified());
    const QString day = m.captured(1);
    const QTime time = QTime::fromString(m.captured(2), QStringLiteral("H:mm"));
    return (day.isEmpty() ? QStringLiteral("Lately") : capital(day)) + (time.isValid() ? QStringLiteral(" at ") + clock(time) : QString());
}

QDate today(const Sheet::From &from)
{
    const QDate day = QLocale::c().toDate(from.looks.value(QStringLiteral("core_overview")).toObject().value(QStringLiteral("today")).toString(), QStringLiteral("dddd d MMMM yyyy"));
    return day.isValid() ? day : QDate::currentDate();
}

QString dayWords(const QDate &day, const QDate &now)
{
    return QLocale::c().toString(day, day.daysTo(now) < 300 ? QStringLiteral("d MMMM") : QStringLiteral("d MMMM yyyy"));
}

QString ago(const QDate &day, const QDate &now)
{
    const qint64 days = day.daysTo(now);
    if (days <= 0)
        return QStringLiteral("today");
    if (days == 1)
        return QStringLiteral("yesterday");
    if (days < 14)
        return count(days) + QStringLiteral(" days ago");
    if (days < 60)
        return count(std::lround(days / 7.0)) + QStringLiteral(" weeks ago");
    if (days < 700)
        return count(std::lround(days / 30.4)) + QStringLiteral(" months ago");
    return count(std::lround(days / 365.25)) + QStringLiteral(" years ago");
}

// A file as the looks give it: "44 KB, 2 Nov 2026", with the year or without.
struct File {
    QString folder;
    QString name;
    QString size;
    double bytes = 0;
    QDate changed;
};

File file(const QString &folder, const QString &name, const QString &about, const QDate &now)
{
    static const QRegularExpression parts(QStringLiteral("\\A([\\d.]+) (bytes|[kKMGT]?i?B), (\\d{1,2} \\p{L}{3})(?: (\\d{4}))?\\z"));
    File one{folder, notCore(name.simplified()).left(120), about.section(QLatin1Char(','), 0, 0), 0, {}};
    const auto m = parts.match(about);
    if (!m.hasMatch())
        return one;
    static const QString units = QStringLiteral("KMGT");
    const qsizetype unit = units.indexOf(m.captured(2).at(0).toUpper());
    one.bytes = m.captured(1).toDouble() * std::pow(1024, m.captured(2) == QLatin1String("bytes") ? 0 : unit + 1);
    one.changed = QLocale::c().toDate(m.captured(3) + QLatin1Char(' ') + (m.captured(4).isEmpty() ? QString::number(now.year()) : m.captured(4)), QStringLiteral("d MMM yyyy"));
    // Without a year it is the last such day there was.
    if (m.captured(4).isEmpty() && one.changed > now)
        one.changed = one.changed.addYears(-1);
    return one;
}

QString sizeOf(double bytes)
{
    QString size = QLocale::c().formattedDataSize(qint64(bytes), 1, QLocale::DataSizeTraditionalFormat);
    return size.replace(QStringLiteral(".0 "), QStringLiteral(" "));
}

struct Kind {
    const char *one;
    const char *many;
    const char *endings;
    // How a person asks for them.
    const char *said;
};
constexpr Kind Kinds[] = {
    {"picture", "pictures", "jpg jpeg png gif webp heic svg", "pictures?|photos?|images?"},
    {"PDF", "PDFs", "pdf", "pdfs?"},
    {"zip file", "zip files", "zip 7z rar gz xz", "zips?|archives?"},
    {"document", "documents", "odt doc docx txt md rtf", "documents|docs|text files?"},
    {"spreadsheet", "spreadsheets", "ods xls xlsx csv", "spreadsheets?"},
    {"music file", "music files", "mp3 flac ogg wav m4a", "music|songs?"},
    {"video", "videos", "mp4 mkv mov webm avi", "videos?|films?|movies?"},
    {"Windows program", "Windows programs", "exe msi", "programs?|installers?"},
};
const Kind Other{"other file", "other files", "", "other"};

const Kind &kindOf(const QString &name)
{
    const QString ending = name.section(QLatin1Char('.'), -1).toLower();
    for (const Kind &kind : Kinds) {
        if (QString::fromLatin1(kind.endings).split(QLatin1Char(' ')).contains(ending))
            return kind;
    }
    return Other;
}

// The parts of the computer that can be looked at, what people say of each,
// what is felt when it fails, and what Core can't see of it.
struct Part {
    const char *id;
    const char *name;
    const char *said;
    const char *felt;
    const char *hidden;
};
constexpr Part Parts[] = {
    {"sound", "the sound", "sound|hear|speakers?|audio|volume|mute[d]?", "nothing can be heard", "I can't hear what comes out of the speakers."},
    {"network", "the Wi-Fi and the internet", "wi-?fi|internet|network|netflix|youtube|web ?(?:site|page)?s?|sites?|streaming|stream|buffer(?:ing|s)?|online|connection|router", "the internet doesn't work",
     "I can't measure how fast the internet is, or see why one website is slow."},
    {"bluetooth", "Bluetooth", "bluetooth|headphones|headset|earbuds|pair(?:ing|ed)?", "nothing connects over Bluetooth", "I can't see the battery or the settings of what is connected."},
    {"printing", "printing", "print(?:er|ers|ing|s)?|toner|ink", "nothing prints", "I can't see how much toner, ink or paper a printer has."},
    {"screens", "the screens", "(?:second|other|big|external) screen|monitors?|hdmi|projector", "a screen isn't right", ""},
};

const QJsonArray listOf(const QJsonValue &value) { return value.isString() ? QJsonArray{value} : value.toArray(); }

} // namespace

const QString Sheet::NoDeleting = QStringLiteral("I can't delete anything. You can, in Files.");
const QString Sheet::NoCopying = QStringLiteral("I can't copy or rename a file. I can only move it.");
const QString Sheet::NotFromHere = QStringLiteral("That isn't something I can do from here.");
const QString Sheet::NoReasons = QStringLiteral("I can see when something changed, but not who or what did it, or why.");
const QString Sheet::NoOpening = QStringLiteral("I can't open or close a single file or app, or play anything. I can open one of your layouts.");
const QString Sheet::NoKnowing = QStringLiteral("I don't know that, and nothing on this computer tells me.");

bool Sheet::mayBeWhy(const Fact &fact)
{
    static const QRegularExpression may(QStringLiteral("\\A(change .*|drive|filling|battery|power|colours|pointer size|pointer theme|opens|health|uptime)\\z"));
    return may.match(fact.key).hasMatch() || (fact.key.startsWith(QLatin1String("part ")) && fact.text.contains(QLatin1String(" That is why ")));
}

QStringList Sheet::partsIn(const QString &words)
{
    QStringList parts;
    for (const Part &part : Parts) {
        if (QRegularExpression(QStringLiteral("\\b(?:%1)\\b").arg(QLatin1String(part.said)), Folded).match(words).hasMatch())
            parts.append(QLatin1String(part.id));
    }
    return parts;
}

QStringList Sheet::looksFor(const QString &words)
{
    static const QList<std::pair<QString, QRegularExpression>> looks{
        {QStringLiteral("space_look"), QRegularExpression(QStringLiteral("\\b(space|storage|room|tak(?:es|ing|en)? (?:up|the most)|using the most|eating|full|clear|junk|clean ?up|drive|disk|gigs?|gb)\\b"), Folded)},
        {QStringLiteral("updates_look"), QRegularExpression(QStringLiteral("\\b(updates?|updated|updating|upgrades?|newer|versions?)\\b"), Folded)},
        {QStringLiteral("health_check"), QRegularExpression(QStringLiteral("\\b(health|healthy|wrong|problems?|broken|errors?|check(?:ed)?|okay with|(?:should|need to) know|how(?:'s| is) (?:my|this|the) (?:computer|laptop|pc|thing)|crash(?:ed|es|ing)?|slow|battery)\\b"), Folded)}};
    QStringList found;
    for (const auto &[look, about] : looks) {
        if (about.match(words).hasMatch())
            found.append(look);
    }
    return found;
}

const Sheet::Fact *Sheet::fact(const QString &key) const
{
    const auto at = std::find_if(facts.cbegin(), facts.cend(), [&key](const Fact &f) { return f.key == key; });
    return at == facts.cend() ? nullptr : &*at;
}

const Sheet::Doing *Sheet::doing(const QString &key) const
{
    const auto at = std::find_if(doings.cbegin(), doings.cend(), [&key](const Doing &d) { return d.key == key; });
    return at == doings.cend() ? nullptr : &*at;
}

void Sheet::add(const QString &key, const QString &text)
{
    if (!text.isEmpty() && !fact(key))
        facts.append({key, m_head, oneLine(text)});
}

void Sheet::can(const QString &key, const QString &text, const QString &use, const QString &tool, const QVariantMap &args)
{
    if (!doing(key))
        doings.append({key, oneLine(text), oneLine(use), tool, args});
}

Sheet::Sheet(const From &from)
{
    now(from);
    settings(from);
    lately(from);
    files(from);
    notes(from);
    apps(from);
    m_head = QStringLiteral("WHAT YOU CAN'T DO");
    int n = 0;
    for (const QString &limit : {NoDeleting, QStringLiteral("I couldn't bring a deleted file back, so I leave deleting to you. What you delete in Files usually waits in the Trash, where you can restore it."), NoCopying, QStringLiteral("I can't see what's inside a file or a picture, only its name, size and date. Your notes I can read."),
                                 NoOpening, QStringLiteral("I can't see what's on your screen."),
                                 QStringLiteral("I can't set an alarm or a reminder. I can save a note."), QStringLiteral("I can't pick one update out of those waiting. They go in together, from Check for updates."),
                                 QStringLiteral("I can't look things up on the internet, or see inside an app or a website."), QStringLiteral("I can't see or show your passwords."),
                                 NoReasons, QStringLiteral("I can't see how old this computer is, or what it cost."), QStringLiteral("I can't see when a note was written down, recently or long ago."), NotFromHere, NoKnowing})
        add(QStringLiteral("not %1").arg(++n), limit);
}

void Sheet::now(const From &from)
{
    m_head = QStringLiteral("NOW");
    add(QStringLiteral("core"), QStringLiteral("I'm Core, the helper built into this computer. What you say to me stays on it."));
    add(QStringLiteral("does"), QStringLiteral("I can answer questions about this computer and what changed on it, change some settings, put changes back, move files, save notes, and open your layouts and Helpers. Nothing changes without your yes."));
    const QJsonObject seen = from.looks.value(QStringLiteral("core_overview")).toObject();
    const auto each = [&](const char *key) { return str(seen, key); };
    add(QStringLiteral("today"), QStringLiteral("Today is %1.").arg(each("today")));
    if (const QString computer = each("computer"); !computer.isEmpty()) {
        static const QRegularExpression vowel(QStringLiteral("\\A[aeio]"), Folded);
        add(QStringLiteral("computer"), QStringLiteral("This is %1 %2%3.").arg(vowel.match(computer).hasMatch() ? QStringLiteral("an") : QStringLiteral("a"), computer,
                                                                                each("memory").isEmpty() ? QString() : QStringLiteral(" with %1 of memory").arg(each("memory"))));
    }
    if (!each("processor").isEmpty())
        add(QStringLiteral("processor"), QStringLiteral("Its processor is %1.").arg(each("processor")));
    add(QStringLiteral("system"), each("system").isEmpty() ? QString() : QStringLiteral("It runs %1.").arg(each("system")));
    add(QStringLiteral("uptime"), each("uptime").isEmpty() ? QString() : QStringLiteral("This computer has been on for %1.").arg(each("uptime")));

    static const QRegularExpression drive(QStringLiteral("\\A(\\d+)% full, ([\\d.]+ [MGT]B) free of ([\\d.]+ [MGT]B)(?:, filling about ([\\d.]+ [MGT]B) a day)?"));
    if (const auto m = drive.match(each("drive")); m.hasMatch()) {
        // How bad it is, too: a small model finds any room plenty.
        const int full = m.captured(1).toInt();
        add(QStringLiteral("drive"), QStringLiteral("The drive has %1 free of %2. It is %3% full%4.").arg(m.captured(2), m.captured(3), m.captured(1), full >= 95 ? QStringLiteral(", which is too full") : full >= 90 ? QStringLiteral(", which is getting tight") : QString()));
        const auto gb = [](const QString &size) { return size.section(QLatin1Char(' '), 0, 0).toDouble() * (size.endsWith(QLatin1String("TB")) ? 1024 : size.endsWith(QLatin1String("MB")) ? 1 / 1024.0 : 1); };
        if (const double daily = gb(m.captured(4)); daily > 0)
            add(QStringLiteral("filling"), QStringLiteral("It fills up by about %1 a day. At that pace it is full in about %2 days.").arg(m.captured(4)).arg(std::lround(gb(m.captured(2)) / daily)));
    }
    const QJsonObject space = from.looks.value(QStringLiteral("space_look")).toObject();
    const auto sized = [](const QJsonValue &list, const char *what, const QString &words) {
        QStringList all;
        for (const QJsonValue &value : list.toArray())
            all.append(words.arg(str(value.toObject(), what), str(value.toObject(), "size")));
        return joined(all.mid(0, MostListed));
    };
    if (const QString big = sized(space.value(QStringLiteral("biggest folders")), "folder", QStringLiteral("%1 with %2")); !big.isEmpty())
        add(QStringLiteral("biggest"), QStringLiteral("The biggest folders are %1.").arg(big));
    if (const QString clear = sized(space.value(QStringLiteral("can be cleared")), "what", QStringLiteral("%1 (%2)")); !clear.isEmpty())
        add(QStringLiteral("clear"), QStringLiteral("What Free up space could clear: %1.").arg(lowered(clear)));

    static const QRegularExpression battery(QStringLiteral("\\A(\\d+%), ([^,]+)(?:, (about .+) left)?\\z"));
    if (const auto m = battery.match(each("battery")); m.hasMatch()) {
        const QString how = m.captured(2) == QLatin1String("discharging") ? QStringLiteral("not plugged in") : m.captured(2);
        add(QStringLiteral("battery"), QStringLiteral("The battery is at %1 and %2.%3").arg(m.captured(1), how, m.captured(3).isEmpty() ? QString() : QStringLiteral(" It has %1 left.").arg(m.captured(3))));
        static const QRegularExpression about(QStringLiteral("\\bbattery|charge\\b"), Folded);
        if (about.match(from.heard).hasMatch())
            add(QStringLiteral("not battery"), QStringLiteral("I can't see which app uses the battery most."));
    }
    // What else Core watches, in the words its corner has for it.
    static const QSet<QString> told{QStringLiteral("today"), QStringLiteral("computer"), QStringLiteral("processor"), QStringLiteral("memory"), QStringLiteral("system"), QStringLiteral("uptime"),
                                    QStringLiteral("drive"), QStringLiteral("battery"), QStringLiteral("power profile"), QStringLiteral("updates"), QStringLiteral("health")};
    for (auto it = seen.begin(); it != seen.end(); ++it) {
        if (!told.contains(it.key()) && !it.value().toString().isEmpty())
            add(it.key(), it.key() == QLatin1String("wifi") ? QStringLiteral("Wi-Fi is %1.").arg(str(seen, "wifi"))
                                                          : QStringLiteral("%1: %2.").arg(capital(it.key()), notCore(it.value().toString().simplified()).left(200)));
    }

    const QJsonValue updates = from.looks.value(QStringLiteral("updates_look"));
    static const QRegularExpression many(QStringLiteral("\\A(\\d+)\\b"));
    const QString waiting = many.match(each("updates")).captured(1);
    QStringList named;
    for (const QJsonValue &value : updates.toArray()) {
        if (named.size() < MostListed)
            named.append((str(value.toObject(), "name") + QLatin1Char(' ') + str(value.toObject(), "to")).trimmed());
    }
    if (!waiting.isEmpty())
        add(QStringLiteral("updates"), (waiting == QLatin1String("1") ? QStringLiteral("One update is waiting, not installed yet") : QStringLiteral("%1 updates are waiting, not installed yet").arg(waiting))
                                           + (named.isEmpty() ? QString() : (named.size() < waiting.toInt() ? QStringLiteral(". Among the new versions: ") : QStringLiteral(": ")) + joined(named)) + QLatin1Char('.'));
    else if (!each("updates").isEmpty())
        add(QStringLiteral("updates"), QStringLiteral("Updates: %1.").arg(lowered(each("updates"))));

    // One sentence, the bad news first: "these are fine" alone would hide it.
    QStringList fine, wrong;
    for (const QJsonValue &value : from.looks.value(QStringLiteral("health_check")).toArray()) {
        const QJsonObject one = value.toObject();
        const QString detail = str(one, "detail");
        if (str(one, "state") == QLatin1String("fine"))
            fine.append(lowered(str(one, "what")) + (detail.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(detail)));
        else
            wrong.append(lowered(str(one, "what")) + (detail.isEmpty() ? QString() : QStringLiteral(": ") + detail));
    }
    const QString good = fine.isEmpty() ? QString() : wrong.isEmpty() ? QStringLiteral("The Health check says all is fine: %1.").arg(joined(fine)) : QStringLiteral(" The rest is fine: %1.").arg(joined(fine));
    add(QStringLiteral("health"), wrong.isEmpty() ? good : wrong.size() == 1 ? QStringLiteral("The Health check found one problem, with %1.").arg(wrong.first()) + good
                                                                         : QStringLiteral("The Health check found %1 problems. %2.").arg(count(wrong.size()), capital(wrong.join(QStringLiteral("; ")))) + good);

    for (const Part &part : Parts) {
        const QString id = QLatin1String(part.id);
        const QString look = QStringLiteral("fault_look ") + id;
        if (!from.looks.contains(look))
            continue;
        const QJsonObject found = from.looks.value(look).toObject();
        if (found.contains(QStringLiteral("problem"))) {
            add(QStringLiteral("part ") + id, QStringLiteral("I tried to look at %1 just now, and couldn't.").arg(QLatin1String(part.name)));
            continue;
        }
        QStringList also;
        for (const QJsonValue &value : listOf(found.value(QStringLiteral("also"))))
            also.append(notCore(value.toString().simplified()).left(300));
        const bool wrong = found.value(QStringLiteral("wrong")).isArray();
        if (!wrong) {
            add(QStringLiteral("part ") + id, (QStringList{QStringLiteral("I looked at %1 just now and see nothing wrong there.").arg(QLatin1String(part.name))} + also).join(QLatin1Char(' ')));
            // It is wrong for them all the same, and the Helper goes further.
            can(QStringLiteral("fix ") + id, QStringLiteral("Open Fix a problem, for %1").arg(id), QStringLiteral("%1 all the same, and they ask what to do").arg(QLatin1String(part.felt)),
                QStringLiteral("helper_open"), {{QStringLiteral("helper"), QStringLiteral("fix")}, {QStringLiteral("about"), id}});
        } else {
            QStringList words;
            for (const QJsonValue &value : found.value(QStringLiteral("wrong")).toArray())
                words.append(notCore(value.toString().simplified()).left(400));
            add(QStringLiteral("part ") + id, (words + also).join(QLatin1Char(' ')) + QStringLiteral(" That is why %1.").arg(QLatin1String(part.felt)));
        }
        add(QStringLiteral("not ") + id, QLatin1String(part.hidden));
        bool own = false, password = false;
        for (auto it = found.begin(); it != found.end(); ++it) {
            if (it.key().startsWith(QLatin1String("repairs for repair_make"))) {
                for (const QJsonValue &value : it.value().toArray()) {
                    const QJsonObject repair = value.toObject();
                    const QString does = str(repair, "does").section(QStringLiteral(". "), 0, 0);
                    QVariantMap args{{QStringLiteral("repair"), repair.value(QStringLiteral("repair")).toString()}};
                    if (repair.contains(QStringLiteral("of")))
                        args.insert(QStringLiteral("of"), repair.value(QStringLiteral("of")).toString());
                    can(QStringLiteral("repair ") + args.value(QStringLiteral("repair")).toString() + args.value(QStringLiteral("of")).toString(), does,
                        own ? QStringLiteral("the one before it didn't help") : QString::fromLatin1(part.felt), QStringLiteral("repair_make"), args);
                    own = true;
                }
            }
            password = password || it.key().startsWith(QLatin1String("repairs that need the password"));
        }
        if (password && !own) {
            add(QStringLiteral("password ") + id, QStringLiteral("There is a repair for that which needs your password, so you make it yourself in Fix a problem."));
            can(QStringLiteral("fix ") + id, QStringLiteral("Open Fix a problem, for %1").arg(id), QStringLiteral("%1 and they want it put right").arg(QLatin1String(part.felt)),
                QStringLiteral("helper_open"), {{QStringLiteral("helper"), QStringLiteral("fix")}, {QStringLiteral("about"), id}});
        }
    }
}

void Sheet::settings(const From &from)
{
    m_head = QStringLiteral("SETTINGS");
    const auto area = [&from](const char *name) { return from.looks.value(QStringLiteral("settings_look ") + QLatin1String(name)).toObject(); };
    const auto set = [this](const char *area, const QString &name, const QString &value, const QString &text, const QString &use) {
        can(QStringLiteral("%1 %2 %3").arg(QLatin1String(area), name, value), text, use, QStringLiteral("settings_change"),
            {{QStringLiteral("area"), QLatin1String(area)}, {Name, name}, {QStringLiteral("value"), value}});
    };
    const auto choices = [](const QJsonObject &one) { return one.value(QStringLiteral("can be")).toVariant().toStringList(); };
    // A long list keeps those the person's words name, or that are dark or
    // light, which is what is asked for.
    const auto fewer = [&from](QStringList all, const QString &also) {
        if (all.size() <= MostChoices)
            return all;
        QStringList kept;
        const QStringList telling = Words::telling(from.said.join(QLatin1Char(' ')));
        for (const QString &one : std::as_const(all)) {
            const QString plain = called(one).toLower();
            if (kept.size() < MostChoices && (std::any_of(telling.cbegin(), telling.cend(), [&plain](const QString &w) { return plain.contains(w); }) || also.split(QLatin1Char('|')).contains(one)))
                kept.append(one);
        }
        return kept;
    };

    const QJsonObject power = area("power").value(QStringLiteral("profile")).toObject();
    if (const QString is = str(power, "now"); !is.isEmpty()) {
        struct Does { const char *is; const char *use; };
        static const QHash<QString, Does> all{
            {QStringLiteral("power-saver"), {"quieter, cooler and longer on the battery, but slower", "it is loud or hot, or the battery must last"}},
            {QStringLiteral("balanced"), {"in between, and how it normally is", "they want it back to normal"}},
            {QStringLiteral("performance"), {"the fastest, for games and heavy work, but louder, and the battery drains sooner", "they play a game, do heavy work, or want all the speed there is"}}};
        add(QStringLiteral("power"), QStringLiteral("Power is on %1.").arg(is));
        for (const QString &value : choices(power)) {
            const Does does = all.value(value, {"", ""});
            if (*does.is)
                add(QStringLiteral("power ") + value, QStringLiteral("%1 is %2.").arg(capital(value), QLatin1String(does.is)));
            if (value != is)
                set("power", QStringLiteral("profile"), value, QStringLiteral("Set power to %1").arg(value), QLatin1String(does.use));
        }
    }
    const QJsonObject colours = area("look").value(QStringLiteral("colours")).toObject();
    if (const QString is = str(colours, "now"); !is.isEmpty()) {
        add(QStringLiteral("colours"), QStringLiteral("The colours are %1.").arg(called(is)));
        for (const QString &value : fewer(choices(colours), QStringLiteral("BreezeDark|BreezeLight"))) {
            const bool dark = value.contains(QLatin1String("dark"), Qt::CaseInsensitive), light = value.contains(QLatin1String("light"), Qt::CaseInsensitive);
            if (value != is)
                set("look", QStringLiteral("colours"), value, QStringLiteral("Set the colours to %1").arg(called(value)),
                    dark ? QStringLiteral("it is too bright, or they want it dark") : light ? QStringLiteral("it is too dark, or they want it light") : QString());
        }
    }
    const QJsonObject size = area("pointer").value(QStringLiteral("size")).toObject(), theme = area("pointer").value(QStringLiteral("theme")).toObject();
    if (const QString is = str(size, "now"); !is.isEmpty()) {
        const QStringList all = choices(size);
        add(QStringLiteral("pointer size"), QStringLiteral("The pointer is size %1. The sizes are %2.").arg(is, joined(all)));
        for (const QString &value : all) {
            if (value != is)
                set("pointer", QStringLiteral("size"), value, QStringLiteral("Make the pointer %1: size %2").arg(value.toInt() > is.toInt() ? QStringLiteral("bigger") : QStringLiteral("smaller"), value),
                    value.toInt() > is.toInt() ? QStringLiteral("the pointer is hard to see or find") : QStringLiteral("the pointer is too big"));
        }
    }
    if (const QString is = str(theme, "now"); !is.isEmpty()) {
        const QJsonObject looks = theme.value(QStringLiteral("what they look like")).toObject();
        const auto like = [&looks](const QString &one) { return lowered(notCore(looks.value(one).toString().simplified()).section(QStringLiteral(" and "), 0, 0).left(60)); };
        add(QStringLiteral("pointer theme"), QStringLiteral("The pointer's look is %1.").arg(called(is)));
        for (const QString &value : fewer(choices(theme), looks.keys().join(QLatin1Char('|')))) {
            if (value != is)
                set("pointer", QStringLiteral("theme"), value, QStringLiteral("Set the pointer's look to %1%2").arg(called(value), like(value).isEmpty() ? QString() : QStringLiteral(", which is ") + like(value)), {});
        }
    }
    const QJsonObject starts = area("startup");
    if (!starts.isEmpty() && !starts.contains(QStringLiteral("problem"))) {
        QStringList opens, stays;
        for (auto it = starts.begin(); it != starts.end(); ++it) {
            const QJsonObject app = it.value().toObject();
            if (!app.contains(QStringLiteral("now")))
                continue;
            const QString is = Words::named(str(app, "is").isEmpty() ? it.key() : str(app, "is").left(60));
            const bool on = str(app, "now") == QLatin1String("on");
            (on ? opens : stays).append(is);
            m_called.insert(it.key(), str(app, "is").isEmpty() ? it.key() : str(app, "is").left(60));
            // One key for both ways, so that the one it has now is taken out.
            const QVariantMap args{{QStringLiteral("area"), QStringLiteral("startup")}, {Name, it.key()}, {QStringLiteral("value"), on ? QStringLiteral("off") : QStringLiteral("on")}};
            can(QStringLiteral("startup ") + it.key(), on ? QStringLiteral("Stop %1 opening at sign-in").arg(is) : QStringLiteral("Have %1 open at sign-in").arg(is),
                on ? QStringLiteral("it is in the way, or starting up is slow") : QString(), QStringLiteral("settings_change"), args);
        }
        add(QStringLiteral("opens"), opens.isEmpty() ? QStringLiteral("No app opens by itself when you sign in.")
                                                     : QStringLiteral("%1 %2 when you sign in: %3.").arg(capital(counted(opens.size(), QStringLiteral("app"))),
                                                           opens.size() == 1 ? QStringLiteral("opens by itself") : QStringLiteral("open by themselves"), joined(opens)));
        if (!stays.isEmpty())
            add(QStringLiteral("stays"), QStringLiteral("%1 %2 open when you sign in.").arg(joined(stays), stays.size() == 1 ? QStringLiteral("doesn't") : QStringLiteral("don't")));
    }
    const QJsonObject services = area("services");
    for (auto it = services.begin(); it != services.end(); ++it) {
        const QJsonObject one = it.value().toObject();
        if (!one.contains(QStringLiteral("now")))
            continue;
        const QString is = Words::named(str(one, "is").isEmpty() ? it.key() : str(one, "is").left(60));
        const bool on = str(one, "now") == QLatin1String("on");
        add(QStringLiteral("runs ") + it.key(), QStringLiteral("%1 %2 in the background.").arg(is, on ? QStringLiteral("runs") : QStringLiteral("doesn't run")));
        can(QStringLiteral("service ") + it.key(), QStringLiteral("Turn %1 %2, which %3 in the background").arg(on ? QStringLiteral("off") : QStringLiteral("on"), is, on ? QStringLiteral("runs") : QStringLiteral("could run")), {},
            QStringLiteral("settings_change"), {{QStringLiteral("area"), QStringLiteral("services")}, {Name, it.key()}, {QStringLiteral("value"), on ? QStringLiteral("off") : QStringLiteral("on")}});
    }
    for (const QJsonValue &value : from.looks.value(QStringLiteral("layouts_list")).toArray()) {
        const QJsonObject one = value.toObject();
        QStringList apps = one.value(QStringLiteral("apps")).toVariant().toStringList().mid(0, MostListed);
        std::transform(apps.begin(), apps.end(), apps.begin(), &Words::named);
        const QString name = str(one, "name"), opens = joined(apps);
        add(QStringLiteral("layout ") + name, QStringLiteral("Your %1 layout opens %2.").arg(Words::named(name), notCore(opens.simplified())));
        can(QStringLiteral("open ") + name, QStringLiteral("Open the %1 layout").arg(Words::named(name)), {}, QStringLiteral("layouts_open"), {{Name, one.value(Name).toString()}});
    }
}

QString Sheet::happened(const QString &given)
{
    // The looks add what a change is like to live with; feltAs has that.
    const QString title = given.section(QStringLiteral(": This made "), 0, 0).simplified();
    const auto one = [&title](const char *pattern) { return QRegularExpression(QStringLiteral("\\A(?:%1)\\z").arg(QLatin1String(pattern))).match(title); };
    if (const auto m = one("(.+): scale (\\d+)% to (\\d+)%"); m.hasMatch())
        return QStringLiteral("everything on the %1 went from %2% to %3%, so it all got %4").arg(lowered(m.captured(1)), m.captured(2), m.captured(3),
                                                                                                m.captured(3).toInt() > m.captured(2).toInt() ? QStringLiteral("bigger") : QStringLiteral("smaller"));
    if (const auto m = one("Keyboard shortcut: (\\S+), from (.+) to nothing"); m.hasMatch())
        return QStringLiteral("%1 stopped opening %2").arg(Words::keys(m.captured(1)), m.captured(2) == QLatin1String("Dolphin") ? QStringLiteral("Files") : m.captured(2));
    if (const auto m = one("(.+): (.+) turned (on|off)"); m.hasMatch())
        return QStringLiteral("%1 was turned %2 (%3)").arg(m.captured(2), m.captured(3), m.captured(1));
    if (const auto m = one("(Installed|Removed):? (.+)"); m.hasMatch())
        return QStringLiteral("%1 %2 %3").arg(m.captured(2), m.captured(2).contains(QLatin1String(" and ")) ? QStringLiteral("were") : QStringLiteral("was"), m.captured(1).toLower());
    if (const auto m = one("Updated (\\d+ .+?), among them (.+)"); m.hasMatch())
        return QStringLiteral("%1 were updated, among them %2").arg(m.captured(1), m.captured(2));
    if (const auto m = one("Updated (.+)"); m.hasMatch())
        return QStringLiteral("%1 %2 updated").arg(m.captured(1), m.captured(1).contains(QLatin1String(" and ")) || m.captured(1).at(0).isDigit() ? QStringLiteral("were") : QStringLiteral("was"));
    if (const auto m = one("Moved (.+) to (.+)"); m.hasMatch())
        return QStringLiteral("%1 %2 moved to %3").arg(m.captured(1), m.captured(1).endsWith(QLatin1String(" files")) ? QStringLiteral("were") : QStringLiteral("was"), m.captured(2));
    if (const auto m = one("(.+) no longer opens at sign-in"); m.hasMatch())
        return QStringLiteral("%1 stopped opening at sign-in").arg(m.captured(1));
    if (const auto m = one("(.+) opens at sign-in"); m.hasMatch())
        return QStringLiteral("%1 began opening at sign-in").arg(m.captured(1));
    if (const auto m = one("([^:]+): ((?:\\p{Ll}+ )*)(\\S.*?) to (\\S.*)"); m.hasMatch())
        return QStringLiteral("the %1%2 went from %3 to %4").arg(lowered(m.captured(1)), m.captured(2).isEmpty() ? QString() : QStringLiteral("'s ") + m.captured(2).trimmed(), called(m.captured(3)), called(m.captured(4)));
    return title;
}

QString Sheet::feltAs(const QString &title)
{
    static const QRegularExpression scale(QStringLiteral("scale (\\d+)% to (\\d+)%"));
    static const QRegularExpression keys(QStringLiteral("\\AKeyboard shortcut: (\\S+), from .+ to nothing\\z"));
    static const QRegularExpression turned(QStringLiteral("\\A.+: (.+) turned (on|off)\\z"));
    if (const auto m = scale.match(title); m.hasMatch())
        return m.captured(2).toInt() > m.captured(1).toInt() ? QStringLiteral("everything looks too big, or they want it all smaller") : QStringLiteral("everything looks too small or is hard to read, or they want it all bigger");
    if (const auto m = keys.match(title); m.hasMatch())
        return QStringLiteral("%1 does nothing").arg(Words::keys(m.captured(1)));
    if (const auto m = turned.match(title); m.hasMatch())
        return m.captured(2) == QLatin1String("off") ? QStringLiteral("%1 doesn't work any more").arg(m.captured(1)) : QStringLiteral("%1 is in the way").arg(m.captured(1));
    return {};
}

void Sheet::lately(const From &from)
{
    m_head = QStringLiteral("DONE IN THIS CONVERSATION");
    if (from.done.isEmpty())
        add(QStringLiteral("done"), QStringLiteral("I haven't changed anything in this conversation."));
    QStringList mine;
    for (qsizetype i = 0; i < from.done.size(); ++i) {
        const Done &done = from.done.at(i);
        const bool back = from.putBack.contains(done.change) && !done.change.isEmpty();
        add(QStringLiteral("done %1").arg(i), QStringLiteral("Done here, with your yes: %1.%2").arg(lowered(done.words), back ? QStringLiteral(" That has been put back since.") : QString()));
        mine.append(done.change);
        if (done.words.startsWith(QLatin1String("Move")))
            add(QStringLiteral("moving"), QStringLiteral("Moving a file changes where it is, and nothing in it."));
        if (!done.change.isEmpty() && !back)
            can(QStringLiteral("undo ") + done.change, QStringLiteral("Put back what was done here: %1").arg(lowered(done.words)), QStringLiteral("they want that undone"), QStringLiteral("history_put_back"),
                {{QStringLiteral("id"), done.change}});
    }
    m_head = QStringLiteral("WHAT CHANGED IN THE LAST TWO WEEKS, NEWEST FIRST");
    int listed = 0;
    QStringList came, went;
    for (const QJsonValue &value : from.looks.value(QStringLiteral("core_history")).toArray()) {
        const QJsonObject change = value.toObject();
        const QString id = change.value(QStringLiteral("id")).toString(), title = str(change, change.contains(QStringLiteral("title")) ? "title" : "what"), what = happened(title), when = moment(str(change, "when"));
        static const QRegularExpression put(QStringLiteral("\\A(.+) (?:was|were) (installed|removed)\\z"));
        if (const auto m = put.match(what); m.hasMatch())
            (m.captured(2) == QLatin1String("installed") ? came : went).append(m.captured(1));
        if (mine.contains(id) || ++listed > MostChanges)
            continue;
        // "Which version do I have" is what was put in last, and not what waits.
        static const QRegularExpression asked(QStringLiteral("\\bversions?\\b"), Folded), numbered(QStringLiteral("([a-z][\\w.+-]*) (\\d+(?:\\.\\w+)+)"));
        if (!from.said.isEmpty() && asked.match(from.said.last()).hasMatch() && !what.contains(QLatin1String(" removed"))) {
            for (auto it = numbered.globalMatch(what); it.hasNext();) {
                const auto m = it.next();
                add(QStringLiteral("version ") + m.captured(1), QStringLiteral("%1 is at version %2 here.").arg(capital(m.captured(1)), m.captured(2)));
            }
        }
        const bool back = from.putBack.contains(id);
        add(QStringLiteral("change ") + id, QStringLiteral("%1, %2.%3").arg(when, what, back ? QStringLiteral(" That has been put back since.") : QString()));
        if (change.value(QStringLiteral("can put back")).toBool() && !back)
            can(QStringLiteral("back ") + id, QStringLiteral("Put back what changed %1: %2").arg(lowered(when), what), feltAs(title.section(QStringLiteral(": This made "), 0, 0)), QStringLiteral("history_put_back"),
                {{QStringLiteral("id"), id}});
        if (what.contains(QLatin1String(" updated")))
            add(QStringLiteral("updated"), QStringLiteral("The last update was %1.").arg(lowered(when)));
    }
    if (listed == 0)
        return;
    const auto only = [this](const char *key, const QStringList &what, const char *done) {
        const QString how = QLatin1String(done);
        add(QLatin1String(key), what.isEmpty() ? QStringLiteral("Nothing was %1 in those two weeks.").arg(how)
                                               : QStringLiteral("%1 %2 %3 in those two weeks, and nothing else was.").arg(joined(what), what.size() == 1 ? QStringLiteral("was") : QStringLiteral("were"), how));
    };
    only("came", came, "installed");
    only("went", went, "removed");
}

void Sheet::files(const From &from)
{
    m_head = QStringLiteral("FILES");
    const QDate day = today(from);
    const QString look = QStringLiteral("files_list ");
    const auto told = [&day](const File &f) { return QStringLiteral("%1, %2, %3").arg(Words::file(f.name), f.size, f.changed.isValid() ? dayWords(f.changed, day) : QStringLiteral("no date")); };
    const auto newest = [](const File &a, const File &b) { return a.changed > b.changed; };
    const auto smaller = [](const File &a, const File &b) { return a.bytes < b.bytes; };
    QList<std::pair<QString, QList<File>>> folders;
    for (auto it = from.looks.lowerBound(look); it != from.looks.cend() && it.key().startsWith(look); ++it) {
        const QJsonObject seen = it.value().toObject();
        if (seen.contains(QStringLiteral("problem")))
            continue;
        const QString folder = str(seen, "folder").isEmpty() ? it.key().mid(look.size()) : str(seen, "folder");
        const QString at = Words::named(folder);
        const QJsonObject names = seen.value(QStringLiteral("files")).toObject();
        QList<File> all;
        for (auto f = names.begin(); f != names.end(); ++f)
            all.append(file(folder, f.key(), f.value().toString(), day));
        std::stable_sort(all.begin(), all.end(), newest);
        folders.append({folder, all});
        if (all.isEmpty()) {
            add(QStringLiteral("folder ") + folder, QStringLiteral("There are no files in %1.").arg(at));
            continue;
        }
        // One with more in it than are listed is told of by its count alone.
        if (const int many = seen.value(QStringLiteral("how many")).toInt(); many > all.size()) {
            add(QStringLiteral("folder ") + folder, QStringLiteral("%1 has %2 files, %3 in all.").arg(at).arg(many).arg(str(seen, "all the files together")));
            continue;
        }
        QStringList kinds;
        double bytes = 0;
        for (const Kind &kind : Kinds) {
            const qsizetype n = std::count_if(all.cbegin(), all.cend(), [&kind](const File &f) { return &kindOf(f.name) == &kind; });
            if (n > 0)
                kinds.append(count(n) + QLatin1Char(' ') + QLatin1String(n == 1 ? kind.one : kind.many));
        }
        if (const qsizetype n = std::count_if(all.cbegin(), all.cend(), [](const File &f) { return &kindOf(f.name) == &Other; }); n > 0)
            kinds.append(count(n) + QLatin1Char(' ') + QLatin1String(n == 1 ? Other.one : Other.many));
        for (const File &f : std::as_const(all))
            bytes += f.bytes;
        // A few are named, and more are counted.
        if (all.size() < 5) {
            kinds.clear();
            for (const File &f : std::as_const(all))
                kinds.append(Words::file(f.name));
        }
        add(QStringLiteral("folder ") + folder, QStringLiteral("%1 has %2, %3 in all: %4.").arg(at, counted(all.size(), QStringLiteral("file")), sizeOf(bytes), joined(kinds)));
        if (all.size() > 1) {
            const File &big = *std::max_element(all.cbegin(), all.cend(), smaller);
            add(QStringLiteral("biggest ") + folder, QStringLiteral("The biggest file in %1 is %2, %3.").arg(at, Words::file(big.name), big.size));
            if (all.first().changed.isValid())
                add(QStringLiteral("newest ") + folder, QStringLiteral("The newest file in %1 is %2, from %3, and the oldest is %4, from %5.")
                                                            .arg(at, Words::file(all.first().name), dayWords(all.first().changed, day), Words::file(all.last().name), dayWords(all.last().changed, day)));
        }
    }

    // Those the talk is about by name, each by itself.
    QList<File> named;
    const auto have = [&named](const File &f) { return std::any_of(named.cbegin(), named.cend(), [&f](const File &n) { return n.name == f.name && n.folder == f.folder; }); };
    const QStringList telling = Words::joinedToo(from.heard);
    for (const auto &[folder, all] : std::as_const(folders)) {
        for (const File &f : all) {
            const QStringList name = Words::telling(f.name.section(QLatin1Char('.'), 0, -2));
            if (from.heard.contains(f.name, Qt::CaseInsensitive) || std::any_of(name.cbegin(), name.cend(), [&telling](const QString &w) { return telling.contains(w); }))
                named.append(f);
        }
    }
    for (auto it = from.looks.lowerBound(QStringLiteral("files_named ")); it != from.looks.cend() && it.key().startsWith(QLatin1String("files_named ")); ++it) {
        const QJsonObject found = it.value().toObject();
        for (auto f = found.begin(); f != found.end(); ++f) {
            const File one = file(f.key().section(QLatin1Char('/'), 0, -2), f.key().section(QLatin1Char('/'), -1), f.value().toString(), day);
            const bool gone = std::any_of(folders.cbegin(), folders.cend(), [&one](const auto &each) { return each.first == one.folder; });
            // The list of its folder is the newer look.
            if (!gone && !have(one))
                named.append(one);
        }
    }
    std::stable_sort(named.begin(), named.end(), newest);
    if (named.size() > MostNamed)
        named = named.mid(0, MostNamed);
    for (const File &f : std::as_const(named))
        add(QStringLiteral("file %1/%2").arg(f.folder, f.name), QStringLiteral("%1 is in %2: %3%4.").arg(Words::file(f.name), Words::named(f.folder), f.size,
                                                                              f.changed.isValid() ? QStringLiteral(", last changed %1, %2").arg(dayWords(f.changed, day), ago(f.changed, day)) : QString()));
    std::map<QString, QList<File>> same;
    for (const File &f : std::as_const(named))
        same[f.name].append(f);
    for (const auto &[name, all] : same) {
        if (all.size() < 2)
            continue;
        QStringList where;
        for (const File &f : all)
            where.append(Words::named(f.folder));
        const bool differ = std::any_of(all.cbegin(), all.cend(), [&all = all](const File &f) { return f.size != all.first().size; });
        add(QStringLiteral("twice ") + name, QStringLiteral("There are %1 files called %2, in %3. %4 I can't see what's in them.").arg(count(all.size()), Words::file(name), joined(where),
                                                 differ ? QStringLiteral("They differ in size, so one isn't an exact copy of the other.") : QStringLiteral("They are the same size.")));
    }
    if (named.size() > 1 && named.first().changed.isValid()) {
        const File &big = *std::max_element(named.cbegin(), named.cend(), smaller);
        QStringList all;
        for (const File &f : std::as_const(named))
            all.append(Words::file(f.name));
        all.removeDuplicates();
        // Each by its name: "those" could be taken for all there are.
        if (all.size() == named.size() && all.size() == 2 && named.first().name == big.name)
            add(QStringLiteral("of those"), QStringLiteral("Of %1, %2 is both the newer and the bigger.").arg(joined(all), Words::file(big.name)));
        else if (all.size() == named.size() && all.size() == 2)
            add(QStringLiteral("of those"), QStringLiteral("Of %1, %2 is the newer and %3 is the bigger.").arg(joined(all), Words::file(named.first().name), Words::file(big.name)));
        else if (all.size() == named.size() && all.size() < 5)
            add(QStringLiteral("of those"), QStringLiteral("Of %1, %2 is the newest, %3 the oldest and %4 the biggest.").arg(joined(all), Words::file(named.first().name), Words::file(named.last().name), Words::file(big.name)));
    }
    // Those of a kind or a folder they speak of, all in one.
    for (const auto &[folder, all] : std::as_const(folders)) {
        const bool here = QRegularExpression(QStringLiteral("\\b%1s?\\b").arg(QRegularExpression::escape(folder.section(QLatin1Char('/'), -1).chopped(1))), Folded).match(from.heard).hasMatch();
        for (qsizetype i = 0; i <= qsizetype(std::size(Kinds)); ++i) {
            const Kind &kind = i < qsizetype(std::size(Kinds)) ? Kinds[i] : Other;
            QStringList list;
            for (const File &f : all) {
                if (&kindOf(f.name) == &kind)
                    list.append(told(f));
            }
            if (list.isEmpty() || (!here && !QRegularExpression(QStringLiteral("\\b(?:%1)\\b").arg(QLatin1String(kind.said)), Folded).match(from.heard).hasMatch()))
                continue;
            const qsizetype more = list.size() - MostListed;
            add(QStringLiteral("kind %1 %2").arg(folder, QLatin1String(kind.one)), QStringLiteral("%1 in %2%3: %4%5.").arg(capital(QLatin1String(list.size() == 1 ? kind.one : kind.many)), Words::named(folder),
                    list.size() > 1 ? QStringLiteral(", the newest first") : QString(), list.mid(0, MostListed).join(QStringLiteral("; ")), more > 0 ? QStringLiteral("; and %1 more").arg(more) : QString()));
        }
    }
}

void Sheet::notes(const From &from)
{
    m_head = QStringLiteral("NOTES");
    const QDate day = today(from);
    // "What day is that", of a Tuesday that was just named: the next one.
    static const QRegularExpression which(QStringLiteral("\\b(what|which) (day|date)\\b|\\bhow (long|many days)\\b|\\bwhen\\b"), Folded);
    if (!from.said.isEmpty() && which.match(from.said.last()).hasMatch()) {
        const QString named = from.said.mid(std::max<qsizetype>(0, from.said.size() - 3)).join(QLatin1Char('\n'));
        for (int i = 1; i <= 7; ++i) {
            const QDate then = day.addDays(i);
            const QString name = QLocale::c().dayName(then.dayOfWeek());
            if (named.contains(name, Qt::CaseInsensitive))
                add(QStringLiteral("until %1").arg(then.toString(Qt::ISODate)), QStringLiteral("The next %1 is %2, %3.").arg(name, QLocale::c().toString(then, QStringLiteral("d MMMM")), i == 1 ? QStringLiteral("tomorrow") : QStringLiteral("in %1").arg(counted(i, QStringLiteral("day")))));
        }
    }
    const QString look = QStringLiteral("notes_read ");
    for (auto it = from.looks.lowerBound(look); it != from.looks.cend() && it.key().startsWith(look); ++it) {
        const QJsonObject note = it.value().toObject();
        const QString text = note.value(QStringLiteral("text")).toString();
        // Quoted, and no quote of its own can end it early.
        static const QRegularExpression quotes(QStringLiteral("[\\x{201c}-\\x{201f}\\x{00ab}\\x{00bb}\"]"));
        const QString title = notCore((note.value(QStringLiteral("title")).toString().isEmpty() ? text.section(QLatin1Char('\n'), 0, 0) : note.value(QStringLiteral("title")).toString()).simplified()).remove(quotes).left(80);
        static const QRegularExpression ends(QStringLiteral("(?<=[.!?])\\s+(?=\\S)|\\n"));
        int n = 0;
        for (const QString &part : text.split(ends, Qt::SkipEmptyParts)) {
            const QString line = notCore(part.simplified()).remove(QRegularExpression(QStringLiteral("[\u201c\u201d]"))).left(240);
            if (line.isEmpty() || line == title || ++n > 12)
                continue;
            add(QStringLiteral("note %1 %2").arg(it.key().mid(look.size())).arg(n), QStringLiteral("Your note \u201c%1\u201d says: \u201c%2\u201d").arg(title, line));
            static const QRegularExpression date(QStringLiteral("\\b(\\d{1,2})(?:st|nd|rd|th)? (January|February|March|April|May|June|July|August|September|October|November|December)\\b"));
            for (auto d = date.globalMatch(line); d.hasNext();) {
                const auto m = d.next();
                const QDate then = QLocale::c().toDate(QStringLiteral("%1 %2 %3").arg(m.captured(1), m.captured(2)).arg(day.year()), QStringLiteral("d MMMM yyyy"));
                if (then.isValid() && day.daysTo(then) > 0)
                    add(QStringLiteral("until %1").arg(then.toString(Qt::ISODate)), QStringLiteral("%1 is in %2.").arg(QLocale::c().toString(then, QStringLiteral("dddd d MMMM")), counted(day.daysTo(then), QStringLiteral("day"))));
            }
        }
    }
}

void Sheet::apps(const From &from)
{
    m_head = QStringLiteral("APPS");
    const auto app = [this](const QJsonObject &one) {
        // Of what it says of itself, the first sentence and no brackets.
        static const QRegularExpression ends(QStringLiteral("[.!?:;](?:\\s|\\z)|[()]"));
        const QString name = str(one, "name").left(80), about = lowered(str(one, "about").section(ends, 0, 0).trimmed());
        if (name.isEmpty())
            return;
        const bool here = one.value(QStringLiteral("installed")).toBool();
        const QString is = Words::named(name), what = about.isEmpty() ? is : QStringLiteral("%1 (%2)").arg(is, about);
        add(QStringLiteral("app ") + name, here ? QStringLiteral("%1 is installed.").arg(what) : QStringLiteral("%1 isn't installed. You can get it in Install an app.").arg(what));
        can(QStringLiteral("app ") + name, here ? QStringLiteral("Open Remove an app, for %1").arg(is) : QStringLiteral("Open Install an app, for %1").arg(is),
            here ? QStringLiteral("they want it gone") : QStringLiteral("they want it, or want it back"), QStringLiteral("helper_open"),
            {{QStringLiteral("helper"), here ? QStringLiteral("uninstall") : QStringLiteral("install")}, {QStringLiteral("about"), name}});
    };
    const QString look = QStringLiteral("apps_find ");
    for (auto it = from.looks.lowerBound(look); it != from.looks.cend() && it.key().startsWith(look); ++it) {
        for (const QJsonValue &value : it.value().isArray() ? it.value().toArray() : it.value().toObject().value(QStringLiteral("installed")).toArray())
            app(value.toObject());
    }
    struct Helper { const char *id; const char *text; const char *use; };
    static constexpr Helper Helpers[] = {
        {"update", "Open Check for updates", "they want to update"},
        {"space", "Open Free up space", "the drive is full, or they want junk cleared"},
        {"tidy", "Open Tidy up Downloads", "they want to sort that folder themselves"},
        {"health", "Open Health check", "they want to see all the checks"},
        {"changes", "Open What changed", "they want to see the whole list of changes"},
        {"restore", "Open Restore points", "the whole system must go back to an earlier day, not one setting"},
    };
    for (const Helper &helper : Helpers)
        can(QStringLiteral("helper ") + QLatin1String(helper.id), QLatin1String(helper.text), QLatin1String(helper.use), QStringLiteral("helper_open"), {{QStringLiteral("helper"), QLatin1String(helper.id)}});
}

QString Numbered::news(const Sheet &sheet)
{
    QStringList out;
    QStringList lines;
    const auto number = [&lines](QList<Line> &known, const QString &key, const QString &text, const QString &use, const QString &head, QString *under, const QString &mark) {
        for (Line &line : known)
            if (line.key == key && line.text == text) {
                line.stands = true;
                return;
            }
        qsizetype old = 0;
        for (qsizetype i = 0; i < known.size(); ++i)
            old = known.at(i).key == key ? i + 1 : old;
        known.append({key, text, use, true});
        if (*under != head)
            lines.append((lines.isEmpty() ? QString() : QStringLiteral("\n")) + head);
        *under = head;
        lines.append(QStringLiteral("%1%2. %3%4%5").arg(mark).arg(known.size()).arg(text, use.isEmpty() ? QString() : QStringLiteral(" For when %1.").arg(use),
                                                        old ? QStringLiteral(" (instead of %1%2)").arg(mark).arg(old) : QString()));
    };
    for (QList<Line> *known : {&facts, &doings}) {
        for (Line &line : *known)
            line.stands = false;
    }
    QString under;
    for (const Sheet::Fact &fact : sheet.facts)
        number(facts, fact.key, fact.text, {}, fact.head, &under, {});
    const bool first = doings.isEmpty();
    under.clear();
    for (const Sheet::Doing &doing : sheet.doings)
        number(doings, doing.key, doing.text + QLatin1Char('.'), doing.use, QStringLiteral("WHAT YOU CAN DO"), &under, QStringLiteral("a"));
    if (first)
        lines += {QStringLiteral("move files. Move files from one folder to another, or to a new one."), QStringLiteral("new note. Save a new note with words you write."),
                  QStringLiteral("get an app. Open Install an app, for an app you name.")};
    return lines.join(QLatin1Char('\n'));
}

QList<int> Numbered::standing() const
{
    QList<int> all;
    for (qsizetype i = 0; i < facts.size(); ++i) {
        if (facts.at(i).stands)
            all.append(int(i + 1));
    }
    return all;
}

QStringList Numbered::possible() const
{
    QStringList all;
    for (qsizetype i = 0; i < doings.size(); ++i) {
        if (doings.at(i).stands)
            all.append(QStringLiteral("a%1").arg(i + 1));
    }
    return all;
}

QStringList Numbered::drawnOn(const QString &draft, const QStringList &picked, bool whole) const
{
    // How much of each sentence is in the draft: its words, and above all its
    // numbers and names. A word that few of them have says more.
    static const QRegularExpression number(QStringLiteral("\\d+(?:[.:]\\d+)*"));
    const auto marks = [](const QString &text) {
        QStringList all = Words::stems(text);
        for (auto it = number.globalMatch(text); it.hasNext();)
            all.append(it.next().captured());
        all.removeDuplicates();
        return all;
    };
    const QStringList mine = marks(draft);
    struct Row {
        QString key;
        QStringList has;
        double score = 0;
    };
    QList<Row> rows;
    for (const Line &fact : facts) {
        if (fact.stands)
            rows.append({fact.key, marks(fact.text)});
    }
    double all = 0;
    for (const QString &word : mine) {
        const qsizetype often = std::count_if(rows.cbegin(), rows.cend(), [&word](const Row &row) { return row.has.contains(word); });
        if (often == 0)
            continue;
        all += 1.0 / double(often);
        for (Row &row : rows)
            row.score += row.has.contains(word) ? 1.0 / double(often) : 0;
    }
    if (all == 0)
        return picked;
    const auto score = [&rows](const QString &key) {
        const auto at = std::find_if(rows.cbegin(), rows.cend(), [&key](const Row &row) { return row.key == key; });
        return at == rows.cend() ? 0.0 : at->score;
    };
    double best = 0;
    for (const QString &key : picked)
        best = std::max(best, score(key));
    // One that holds far more of it than any it picked is what it meant.
    QStringList kept = picked;
    const auto top = std::max_element(rows.cbegin(), rows.cend(), [](const Row &a, const Row &b) { return a.score < b.score; });
    // "I can't see who did it" says a limit in few of its words.
    static const QRegularExpression unable(QStringLiteral("\\b(can't|cannot|can only|don't know|not able)\\b"), Folded);
    const bool limited = unable.match(QString(draft).replace(QChar(0x2019), QLatin1Char('\''))).hasMatch();
    const bool limits = limited && std::all_of(picked.cbegin(), picked.cend(), &Sheet::isLimit);
    if ((Sheet::isLimit(top->key) ? limits || (limited && best < all * 0.05) : whole || !picked.isEmpty()) && !kept.contains(top->key) && top->score >= all * 0.6 && top->score > best * 2) {
        kept.prepend(top->key);
        best = top->score;
    }
    kept.removeIf([&](const QString &key) { return best > 0 && score(key) < best * 0.15 && !(limited && Sheet::isLimit(key)); });
    return kept;
}

QStringList Numbered::near(const QString &words, const QString &heard, const QStringList &parts) const
{
    constexpr qsizetype Most = 6;
    const QStringList mine = Words::stems(words);
    static const QRegularExpression pronoun(QStringLiteral("\\b(it|that|this|them)\\b"), Folded);
    const bool it = !heard.isEmpty() && pronoun.match(words).hasMatch();
    // "And the biggest?" is still about the folder they just heard of, though
    // less surely.
    QStringList before = Words::stems(heard);
    before.removeIf([&mine](const QString &word) { return mine.contains(word); });
    struct Row {
        QString number;
        QStringList stems;
        double score = 0;
    };
    QList<Row> rows;
    QStringList first;
    for (qsizetype i = 0; i < facts.size(); ++i) {
        if (!facts.at(i).stands)
            continue;
        // "Should I restart it", with a note on restarting the router: "it" is
        // what they spoke of, and one word doesn't make it the note's.
        const QStringList its = Words::stems(facts.at(i).text);
        if (it && facts.at(i).key.startsWith(QLatin1String("note ")) && std::count_if(mine.cbegin(), mine.cend(), [&its](const QString &w) { return its.contains(w); }) < 2 && std::none_of(before.cbegin(), before.cend(), [&its](const QString &w) { return its.contains(w); }))
            continue;
        rows.append({QString::number(i + 1), its});
        if (std::any_of(parts.cbegin(), parts.cend(), [&](const QString &part) { return facts.at(i).key == QLatin1String("part ") + part || facts.at(i).key == QLatin1String("not ") + part; }))
            first.append(QString::number(i + 1));
    }
    for (qsizetype i = 0; i < doings.size(); ++i) {
        if (doings.at(i).stands)
            rows.append({QStringLiteral("a%1").arg(i + 1), Words::stems(doings.at(i).text + QLatin1Char(' ') + doings.at(i).use)});
    }
    // A word that few of them have says more.
    for (const QString &word : mine + before) {
        const qsizetype often = std::count_if(rows.cbegin(), rows.cend(), [&word](const Row &row) { return row.stems.contains(word); });
        for (Row &row : rows)
            row.score += row.stems.contains(word) ? (mine.contains(word) ? 1.0 : 0.3) / double(often) : 0;
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) { return a.score > b.score; });
    for (const Row &row : std::as_const(rows).mid(0, Most)) {
        if (row.score > 0 && !first.contains(row.number))
            first.append(row.number);
    }
    return first;
}

} // namespace splitrock::agent
