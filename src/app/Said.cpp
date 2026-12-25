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
        m_exact.insert(english, translated);
        if (word)
            m_words.insert(english, translated);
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
    pattern.shape = QRegularExpression(QStringLiteral("\\A") + shape + QStringLiteral("\\z"),
                                       QRegularExpression::DotMatchesEverythingOption);
    m_patterns.append(pattern);
}

void Said::ready(const QLocale &locale)
{
    m_locale = locale;
    // The one with the most words of its own fits best.
    std::stable_sort(m_patterns.begin(), m_patterns.end(), [](const Pattern &a, const Pattern &b) { return a.words > b.words; });
}

QString Said::say(const QString &text) const
{
    if (text.isEmpty() || isEmpty())
        return text;
    if (const auto it = m_told.constFind(text); it != m_told.cend())
        return it.value();
    QString told = whole(text);
    if (told.isNull())
        told = text;
    // Progress lines and names are never the same for long.
    if (m_told.size() > 2000)
        m_told.clear();
    m_told.insert(text, told);
    return told;
}

QString Said::whole(const QString &text) const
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
    for (const qsizetype at : std::as_const(ends)) {
        const QString first = phrase(text.left(at), false, true);
        if (first.isNull())
            continue;
        if (const QString rest = whole(text.mid(at + 1)); !rest.isNull())
            return first + QLatin1Char(' ') + rest;
    }
    // Words that came from a program may hold anything.
    return phrase(text, false, false);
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

QString Said::phrase(const QString &text, bool wordsOnly, bool strict) const
{
    if (text.isEmpty())
        return QString();
    if (const QString told = exact(text, wordsOnly); !told.isNull())
        return told;
    static const QRegularExpression apart(QStringLiteral("[.!?] \\p{Lu}|; |\n| · "));
    for (const Pattern &pattern : m_patterns) {
        if ((wordsOnly && !pattern.word) || !text.contains(pattern.piece))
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
    if (text.size() > 32)
        return QString();
    static const QRegularExpression size(QStringLiteral("\\A(\\d+(?:\\.\\d+)?)[ \u00a0](GB|MB|KB)\\z"));
    static const QRegularExpression percent(QStringLiteral("\\A(\\d+)%\\z"));
    static const QRegularExpression clock(QStringLiteral("\\A\\d{1,2}:\\d\\d (am|pm)\\z"));
    static const QRegularExpression dayFirst(QStringLiteral("\\A\\d{1,2} \\p{Lu}[a-z]+( \\d{4})?\\z"));
    static const QRegularExpression monthFirst(QStringLiteral("\\A\\p{Lu}[a-z]{2} \\d{1,2}\\z"));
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
    if (clock.match(text).hasMatch()) {
        const QTime time = english.toTime(text.toUpper(), QStringLiteral("h:mm AP"));
        return time.isValid() ? time.toString(QStringLiteral("HH:mm")) : QString();
    }
    // "9 October, 10:42", its time as every language here writes it.
    static const QRegularExpression dayAndTime(QStringLiteral("\\A(.+?)(,? \\d\\d:\\d\\d)\\z"));
    if (const QRegularExpressionMatch m = dayAndTime.match(text); m.hasMatch()) {
        const QString day = written(m.captured(1));
        return day.isNull() ? QString() : day + m.captured(2);
    }
    const auto dated = [&](const QString &shape, const QString &as) {
        // A leap year, for a 29 February with no year beside it.
        const bool year = shape.contains(QLatin1String("yyyy"));
        const QDate date = year ? english.toDate(text, shape)
                                : english.toDate(text + QStringLiteral(" 2000"), shape + QStringLiteral(" yyyy"));
        const QString format = m_formats.value(as);
        return date.isValid() && !format.isEmpty() ? m_locale.toString(date, format) : QString();
    };
    if (dayFirst.match(text).hasMatch()) {
        const QString full = text.count(QLatin1Char(' ')) == 2 ? dated(QStringLiteral("d MMMM yyyy"), QStringLiteral("d MMMM yyyy"))
                                                                : dated(QStringLiteral("d MMMM"), QStringLiteral("d MMMM"));
        return full.isNull() ? dated(QStringLiteral("d MMM"), QStringLiteral("d MMM")) : full;
    }
    if (monthFirst.match(text).hasMatch())
        return dated(QStringLiteral("MMM d"), QStringLiteral("d MMM"));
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
    if (const QString told = phrase(value, true, true); !told.isNull())
        return told;
    // "Firefox, the Linux kernel and 3 more".
    const QString last = QStringLiteral(" and ");
    const qsizetype at = value.lastIndexOf(last);
    if (at > 0 || value.contains(QLatin1String(", "))) {
        QStringList items = (at > 0 ? value.left(at) : value).split(QStringLiteral(", "));
        for (QString &item : items)
            item = filled(item);
        const QString list = items.join(QStringLiteral(", "));
        return at > 0 ? list + QLatin1Char(' ') + m_formats.value(QStringLiteral("and"), QStringLiteral("and")) + QLatin1Char(' ')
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
    return number || !whole(value).isNull();
}

} // namespace splitrock
