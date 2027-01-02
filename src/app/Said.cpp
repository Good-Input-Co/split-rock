// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/Said.h"

#include <QDate>
#include <QTime>

#include <algorithm>

namespace splitrock {

namespace {

const QRegularExpression &place()
{
    static const QRegularExpression shape(QStringLiteral("%([1-9])"));
    return shape;
}

int letterCount(const QString &text)
{
    return int(std::count_if(text.cbegin(), text.cend(), [](QChar c) { return c.isLetter(); }));
}

// Japanese and Chinese write no space between sentences or round an "and",
// and have a comma of their own for a list.
bool isUnspaced(const QLocale &locale)
{
    return locale.language() == QLocale::Japanese || locale.language() == QLocale::Chinese;
}

QString withCapital(QString text)
{
    if (!text.isEmpty())
        text[0] = text.at(0).toUpper();
    return text;
}

} // namespace

void Said::clear()
{
    m_words.clear();
    m_lines.clear();
    m_exact.clear();
    m_formats.clear();
    m_patterns.clear();
    m_told.clear();
    m_locale = QLocale::c();
}

void Said::add(const QByteArray &note, const QString &english, const QString &translated)
{
    if (note == Format) {
        m_formats.insert(english, translated);
        return;
    }
    const bool word = note == Word;
    if (!word && note != Sentence)
        return;
    if (!english.contains(place())) {
        // A phrase that is both a word and a line of its own may be said two
        // ways: by itself it is the line.
        if (word)
            m_words.insert(english, translated);
        else
            m_lines.insert(english);
        if (!word || !m_lines.contains(english))
            m_exact.insert(english, translated);
        return;
    }
    Pattern pattern;
    pattern.translated = translated;
    pattern.word = word;
    QString shape;
    QString seen;
    qsizetype from = 0;
    const auto literal = [&](const QString &piece) {
        shape += QRegularExpression::escape(piece);
        pattern.words += int(piece.size());
        pattern.letters += letterCount(piece);
        if (piece.size() > pattern.piece.size())
            pattern.piece = piece;
    };
    for (auto it = place().globalMatch(english); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        literal(english.mid(from, m.capturedStart() - from));
        from = m.capturedEnd();
        const QString number = m.captured(1);
        // After "didn't work: " or a quote mark come a program's own words.
        static const QRegularExpression opening(QStringLiteral("(: |[\"“(])\\z"));
        if (english.left(m.capturedStart()).contains(opening))
            pattern.anything += number;
        // The same one again holds the same words. A time isn't split.
        shape += seen.contains(number) ? QStringLiteral("\\k<p%1>").arg(number) : QStringLiteral("(?<p%1>\\d{1,2}:\\d\\d [ap]m|.+?)").arg(number);
        seen += number;
        pattern.places = std::max(pattern.places, number.toInt());
    }
    literal(english.mid(from));
    pattern.closed = from < english.size();
    static const QRegularExpression leads(QStringLiteral("\\A[^%]+: %1\\z"));
    pattern.leads = leads.match(english).hasMatch();
    pattern.shape = QRegularExpression(QStringLiteral("\\A") + shape + QStringLiteral("\\z"),
                                       QRegularExpression::DotMatchesEverythingOption);
    m_patterns.append(pattern);
}

void Said::ready(const QLocale &locale)
{
    m_locale = locale;
    // "Put back: Blur effect turned off" is something put back, not an effect
    // called "Put back: Blur". Then the one with the most words of its own.
    std::stable_sort(m_patterns.begin(), m_patterns.end(), [](const Pattern &a, const Pattern &b) {
        return a.leads != b.leads ? a.leads : a.words > b.words;
    });
}

QString Said::say(const QString &text) const
{
    if (text.isEmpty() || isEmpty())
        return text;
    if (const auto it = m_told.constFind(text); it != m_told.cend())
        return it.value();
    m_unknown.clear();
    QString told = whole(text);
    if (told.isNull())
        told = text;
    // Progress lines and names are never the same for long.
    if (m_told.size() > 2000)
        m_told.clear();
    m_told.insert(text, told);
    return told;
}

QString Said::list(const QString &text) const
{
    if (text.isEmpty() || isEmpty())
        return text;
    m_unknown.clear();
    const QString told = whole(text);
    return told.isNull() ? filled(text) : told;
}

QString Said::whole(const QString &text) const
{
    // The same end of a text is come to from each of its beginnings.
    if (m_unknown.contains(text))
        return QString();
    const QString told = inParts(text);
    if (told.isNull())
        m_unknown.insert(text);
    return told;
}

QString Said::inParts(const QString &text) const
{
    if (QString told = phrase(text, false, true); !told.isNull())
        return told;
    // What is set apart stands by itself, and some of it is a name.
    for (const QString &between : {QStringLiteral("\n"), QStringLiteral(" · "), QStringLiteral("; ")}) {
        if (QString told = joined(text, between); !told.isNull())
            return told;
    }
    if (QString told = written(text); !told.isNull())
        return withCapital(told);
    // Sentence by sentence, each of them known. The longest beginning first:
    // some phrases are two sentences.
    static const QRegularExpression end(QStringLiteral("[.!?] (?=[\\p{Lu}\\d“\"%])"));
    QList<qsizetype> ends;
    for (auto it = end.globalMatch(text); it.hasNext();)
        ends.prepend(it.next().capturedStart() + 1);
    // No Helper says so much in one line. It came from a file, and would take
    // long to look through.
    if (ends.size() > 40)
        return QString();
    for (const qsizetype at : std::as_const(ends)) {
        const QString first = sentence(text.left(at));
        if (first.isNull())
            continue;
        if (const QString rest = whole(text.mid(at + 1)); !rest.isNull())
            return isUnspaced(m_locale) ? first + rest : first + QLatin1Char(' ') + rest;
    }
    if (QString told = sentence(text); !told.isNull())
        return told;
    // Words that came from a program may hold anything.
    return phrase(text, false, false);
}

QString Said::sentence(const QString &text) const
{
    if (QString told = phrase(text, false, true); !told.isNull())
        return told;
    if (text.size() < 2)
        return QString();
    // A sentence said without its full stop, as a heading or inside another.
    // Not "%1.", which would only come back to this.
    if (text.back().isLetterOrNumber() || text.endsWith(QLatin1Char('%'))) {
        QString told = phrase(text + QLatin1Char('.'), false, true, true);
        if (told.endsWith(QLatin1Char('.')) || told.endsWith(QChar(0x3002)))
            told.chop(1);
        return told;
    }
    // A phrase listed with no full stop, said as a sentence.
    if (!text.endsWith(QLatin1Char('.')))
        return QString();
    const QString told = phrase(text.chopped(1), false, true);
    if (told.isNull() || told.endsWith(QLatin1Char('.')))
        return told;
    QString stopped = m_formats.value(QStringLiteral("%1."));
    return stopped.isEmpty() ? told + QLatin1Char('.') : stopped.replace(QStringLiteral("%1"), told);
}

QString Said::joined(const QString &text, const QString &between) const
{
    if (!text.contains(between))
        return QString();
    bool any = false;
    QStringList parts = text.split(between);
    for (QString &part : parts) {
        const QString told = whole(part);
        if (told.isNull())
            continue;
        part = told;
        any = true;
    }
    return any ? parts.join(between) : QString();
}

QString Said::exact(const QString &text, bool wordsOnly) const
{
    const QHash<QString, QString> &from = wordsOnly ? m_words : m_exact;
    if (const auto it = from.constFind(text); it != from.cend())
        return it.value();
    // "Today" at the start of a line is the "today" inside a sentence.
    if (!wordsOnly && text.at(0).isUpper()) {
        const QString small = text.at(0).toLower() + text.mid(1);
        if (const auto it = m_words.constFind(small); it != m_words.cend())
            return withCapital(it.value());
    }
    return QString();
}

QString Said::phrase(const QString &text, bool wordsOnly, bool strict, bool ownWords) const
{
    if (text.isEmpty())
        return QString();
    if (const QString told = exact(text, wordsOnly); !told.isNull())
        return told;
    static const QRegularExpression apart(QStringLiteral("[.!?] [\\p{Lu}\\d]|; |\n| · "));
    for (const Pattern &pattern : m_patterns) {
        if ((wordsOnly && !pattern.word) || (ownWords && pattern.letters < 3) || !text.contains(pattern.piece))
            continue;
        const QRegularExpressionMatch m = pattern.shape.match(text);
        if (!m.hasMatch())
            continue;
        QStringList values;
        bool fits = true;
        for (int i = 1; i <= pattern.places && fits; ++i) {
            const QString value = m.captured(QStringLiteral("p%1").arg(i));
            // "the Linux kernel and Firefox" is a list, not a version.
            fits = !value.startsWith(QLatin1String("and ")) && ((!strict && pattern.anything.contains(QString::number(i))) || !value.contains(apart));
            // Nor is "Documents and 2" the 2 of "2 more folders".
            fits = fits && !(pattern.word && value.contains(QLatin1String(" and ")));
            values.append(value);
        }
        // A full stop the phrase doesn't have means more was said than it holds.
        fits = fits && (!strict || !text.endsWith(QLatin1Char('.')) || pattern.closed);
        // With next to no words of its own, "%1: %2" would fit anything.
        if (!fits || (pattern.letters < 3 && !known(values.first())))
            continue;
        for (QString &value : values)
            value = filled(value);
        QString told;
        qsizetype from = 0;
        for (auto it = place().globalMatch(pattern.translated); it.hasNext();) {
            const QRegularExpressionMatch at = it.next();
            told += QStringView(pattern.translated).mid(from, at.capturedStart() - from);
            told += values.value(at.captured(1).toInt() - 1);
            from = at.capturedEnd();
        }
        return told + pattern.translated.mid(from);
    }
    return QString();
}

QString Said::written(const QString &text) const
{
    // Every date, time and size the Helpers write is English's own.
    if (text.size() > 40)
        return QString();
    static const QRegularExpression size(QStringLiteral("\\A(\\d+(?:\\.\\d+)?)[ \u00a0](TB|GB|MB|KB)\\z"));
    static const QRegularExpression percent(QStringLiteral("\\A(\\d+)%\\z"));
    static const QRegularExpression many(QStringLiteral("\\A\\d{1,3}(,\\d{3})+\\z"));
    static const QRegularExpression clock(QStringLiteral("\\A(\\d{1,2}:\\d\\d)[ \u00a0\u202f]([ap]m)\\z"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression dayFirst(QStringLiteral("\\A\\d{1,2} \\p{Lu}[a-z]+( \\d{4})?\\z"));
    static const QRegularExpression monthFirst(QStringLiteral("\\A(\\p{Lu}[a-z]+) (\\d{1,2})(, \\d{4})?\\z"));
    static const QRegularExpression weekdayFirst(QStringLiteral("\\A(\\p{Lu}[a-z]+day), (.+)\\z"));
    static const QLocale english = QLocale::c();
    if (const QRegularExpressionMatch m = size.match(text); m.hasMatch()) {
        QString number = m.captured(1);
        number.replace(QLatin1Char('.'), m_locale.decimalPoint());
        const QString shape = m_formats.value(QStringLiteral("%1 ") + m.captured(2));
        return shape.isEmpty() ? QString() : QString(shape).replace(QStringLiteral("%1"), number);
    }
    if (const QRegularExpressionMatch m = percent.match(text); m.hasMatch()) {
        const QString shape = m_formats.value(QStringLiteral("%1%"));
        return shape.isEmpty() ? QString() : QString(shape).replace(QStringLiteral("%1"), m.captured(1));
    }
    if (many.match(text).hasMatch())
        return QString(text).replace(QLatin1Char(','), m_locale.groupSeparator());
    if (const QRegularExpressionMatch m = clock.match(text); m.hasMatch()) {
        const QTime time = english.toTime(m.captured(1) + QLatin1Char(' ') + m.captured(2).toUpper(), QStringLiteral("h:mm AP"));
        return time.isValid() ? time.toString(QStringLiteral("HH:mm")) : QString();
    }
    // "9 October, 10:42", its time as every language here writes it.
    static const QRegularExpression dayAndTime(QStringLiteral("\\A(.+?)(,? )(\\d{1,2}:\\d\\d(?:[ \u00a0\u202f][ap]m)?)\\z"),
                                                QRegularExpression::CaseInsensitiveOption);
    if (const QRegularExpressionMatch m = dayAndTime.match(text); m.hasMatch()) {
        const QString day = written(m.captured(1));
        const QString time = m.captured(3).size() > 5 ? written(m.captured(3)) : m.captured(3);
        return day.isNull() || time.isNull() ? QString() : day + m.captured(2) + time;
    }
    const auto dated = [&](const QString &day, const QString &shape, const QString &as) {
        // A leap year, for a 29 February with no year beside it.
        const bool year = shape.contains(QLatin1String("yyyy"));
        const QDate date = year ? english.toDate(day, shape)
                                : english.toDate(day + QStringLiteral(" 2000"), shape + QStringLiteral(" yyyy"));
        const QString format = m_formats.value(as);
        return date.isValid() && !format.isEmpty() ? m_locale.toString(date, format) : QString();
    };
    // "Thu 2 Jan" is "Thursday, 2 January".
    static const QRegularExpression shortDay(QStringLiteral("\\A(\\p{Lu}[a-z]{2}) (\\d{1,2} \\p{Lu}[a-z]{2})\\z"));
    if (const QRegularExpressionMatch m = shortDay.match(text); m.hasMatch()) {
        const QDate date = english.toDate(m.captured(2) + QStringLiteral(" 2000"), QStringLiteral("d MMM yyyy"));
        for (int weekday = 1; date.isValid() && weekday <= 7; ++weekday) {
            if (m.captured(1) == english.dayName(weekday, QLocale::ShortFormat))
                return written(english.dayName(weekday) + QStringLiteral(", ") + english.toString(date, QStringLiteral("d MMMM")));
        }
        return QString();
    }
    // "December 24" is "24 December".
    QString day = text;
    if (const QRegularExpressionMatch m = monthFirst.match(text); m.hasMatch())
        day = m.captured(2) + QLatin1Char(' ') + m.captured(1) + m.captured(3).remove(QLatin1Char(','));
    if (dayFirst.match(day).hasMatch()) {
        const QString full = day.count(QLatin1Char(' ')) == 2 ? dated(day, QStringLiteral("d MMMM yyyy"), QStringLiteral("d MMMM yyyy"))
                                                               : dated(day, QStringLiteral("d MMMM"), QStringLiteral("d MMMM"));
        return full.isNull() ? dated(day, QStringLiteral("d MMM"), QStringLiteral("d MMM")) : full;
    }
    if (const QRegularExpressionMatch m = weekdayFirst.match(text); m.hasMatch()) {
        // Which day of the week it is comes from the words: they have no year.
        for (int weekday = 1; weekday <= 7; ++weekday) {
            QString shape = m_formats.value(QStringLiteral("dddd, d MMMM"));
            const QString rest = written(m.captured(2));
            if (m.captured(1) != english.dayName(weekday) || shape.isEmpty() || rest.isNull())
                continue;
            QString whole = m.captured(2);
            if (const QRegularExpressionMatch turned = monthFirst.match(whole); turned.hasMatch())
                whole = turned.captured(2) + QLatin1Char(' ') + turned.captured(1);
            // The day's name goes in as it is, letters and all.
            shape.replace(QStringLiteral("dddd"), QLatin1Char('\'') + m_locale.dayName(weekday) + QLatin1Char('\''));
            const QDate date = english.toDate(whole + QStringLiteral(" 2000"), QStringLiteral("d MMMM yyyy"));
            return date.isValid() ? m_locale.toString(date, shape) : QString();
        }
        return QString();
    }
    for (int day = 1; day <= 7; ++day) {
        if (text.compare(english.dayName(day), Qt::CaseInsensitive) == 0)
            return m_locale.dayName(day);
    }
    return QString();
}

QString Said::filled(const QString &value) const
{
    if (const QString told = exact(value, true); !told.isNull())
        return told;
    if (const QString told = written(value); !told.isNull())
        return told;
    // A whole sentence that lost its full stop, before the words in it are
    // taken apart.
    if (value.contains(QLatin1Char(' ')) && value.back().isLetterOrNumber()) {
        if (const QString told = phrase(value + QLatin1Char('.'), false, true, true); told.endsWith(QLatin1Char('.')) || told.endsWith(QChar(0x3002)))
            return told.chopped(1);
        // One that leads to another: "Still wrong: The clock is set ...".
        if (value.contains(QLatin1String(": "))) {
            if (const QString told = sentence(value); !told.isNull())
                return told;
        }
    }
    if (const QString told = phrase(value, true, true); !told.isNull())
        return told;
    // "Firefox, the Linux kernel and 3 more".
    const QString last = QStringLiteral(" and ");
    const qsizetype at = value.lastIndexOf(last);
    if (at > 0 || value.contains(QLatin1String(", "))) {
        QStringList items = (at > 0 ? value.left(at) : value).split(QStringLiteral(", "));
        for (QString &item : items)
            item = filled(item);
        const bool unspaced = isUnspaced(m_locale);
        const QString list = items.join(unspaced ? QStringLiteral("\u3001") : QStringLiteral(", "));
        const QString gap = unspaced ? QString() : QStringLiteral(" ");
        return at > 0 ? list + gap + m_formats.value(QStringLiteral("and"), QStringLiteral("and")) + gap
                            + filled(value.mid(at + last.size()))
                      : list;
    }
    // A title or a reason inside another sentence. One word alone is a name.
    if (value.contains(QLatin1Char(' '))) {
        if (const QString told = whole(value); !told.isNull())
            return told;
    }
    return value;
}

bool Said::known(const QString &value) const
{
    bool number = false;
    value.toDouble(&number);
    // A list is only as well known as what is in it, and an unknown sentence
    // reads as one.
    // As well known as a number: a version, "5.3.2-1" or "1:26.3.1-1".
    static const QRegularExpression version(QStringLiteral("\\A(\\d+:)?\\d+(\\.[\\w+~]+)+(-[\\d.]+)?\\z"));
    return number || version.match(value).hasMatch() || !whole(value).isNull();
}

} // namespace splitrock
