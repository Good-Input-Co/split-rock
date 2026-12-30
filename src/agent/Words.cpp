// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/Words.h"

#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace splitrock::agent::Words {

namespace {

constexpr auto Folded = QRegularExpression::CaseInsensitiveOption;

QStringList apart(const QString &text)
{
    static const QRegularExpression between(QStringLiteral("[^\\p{L}\\p{N}]+"));
    return text.toLower().split(between, Qt::SkipEmptyParts);
}

// Words that tell nothing. "Mom", "dog", "car" and "Sam" do.
bool tellsNothing(const QString &word)
{
    static const auto set = [](const char *words) {
        const QStringList all = QString::fromLatin1(words).split(QLatin1Char(' '));
        return QSet<QString>(all.cbegin(), all.cend());
    };
    static const QSet<QString> none = set(
        "what when where which whose time that this them they then than have been since yesterday today tomorrow again about some make doe does want need computer note just everything there enough leave work "
        "please would could should back your said tell know find show open much many long okay thank thanks actually ahead will didn doesn from with into only like take thing never first else every still those these "
        "really good keep the and did was how can you not but may has had who why are all any now too get got put set let our its hey yes for one two new she him her his use try see say ask off out yet bit lot big "
        "own old day way due end far few isn don won aren ain via run ran saw sat sit top low mid pdf app pls thx bye wow hmm huh lol ago nor yep yup nah per buy ive ill");
    return none.contains(word);
}

QString plain(const QString &text)
{
    return QString(text).replace(QChar(0x2019), QLatin1Char('\'')).simplified();
}

} // namespace

QStringList telling(const QString &text)
{
    static const QRegularExpression mixed(QStringLiteral("(?=.*\\p{L})(?=.*\\d)"));
    QStringList words;
    for (QString word : apart(text)) {
        if (word.size() > 4 && word.endsWith(QLatin1Char('s')) && !word.endsWith(QLatin1String("ss")))
            word.chop(1);
        if ((word.size() < 3 && !mixed.match(word).hasMatch()) || tellsNothing(word))
            continue;
        // The latest counts most.
        words.removeAll(word);
        words.prepend(word);
    }
    return words;
}

QStringList joinedToo(const QString &text)
{
    const QStringList all = apart(text);
    QStringList words = telling(text);
    for (qsizetype i = 1; i < all.size(); ++i)
        words.append(all.at(i - 1) + all.at(i));
    return words;
}

QStringList stems(const QString &text)
{
    static const QRegularExpression ending(QStringLiteral("(ing|ed|es|s|ly|er)\\z"));
    // Said of nearly every sentence.
    static const QStringList everywhere{QStringLiteral("opens"), QStringLiteral("computer")};
    QStringList stems;
    // The key is no window.
    for (QString word : apart(QString(text).replace(QLatin1String("Windows key"), QLatin1String("winkey"), Qt::CaseInsensitive))) {
        if (word.size() < 3 || tellsNothing(word) || everywhere.contains(word))
            continue;
        // What some call it, and what it is called here.
        static const QHash<QString, QString> same{{QStringLiteral("mouse"), QStringLiteral("pointer")}, {QStringLiteral("cursor"), QStringLiteral("pointer")}, {QStringLiteral("trackpad"), QStringLiteral("touchpad")},
                                                  {QStringLiteral("color"), QStringLiteral("colour")}, {QStringLiteral("colors"), QStringLiteral("colour")}, {QStringLiteral("photo"), QStringLiteral("picture")}, {QStringLiteral("photos"), QStringLiteral("picture")}};
        word = same.value(word, word);
        if (word.size() > 4)
            word.remove(ending);
        if (!stems.contains(word))
            stems.append(word);
    }
    return stems;
}

bool bareUndo(const QString &text)
{
    static const QRegularExpression back(QStringLiteral("\\b(undo|revert)\\b|\\b(put|change|turn|set|switch|bring|move|get)\\b.*\\bback\\b|\\bhow it was\\b"), Folded);
    static const QRegularExpression filler(QStringLiteral("\\b(undo|revert|put|change|turn|set|switch|bring|move|get|back|how|was|were|normal|before|please|can|could|you|same|way|last|did|all|nope?|yeah|yes|ok)\\b"), Folded);
    const QString said = plain(text);
    return back.match(said).hasMatch() && telling(QString(said).replace(filler, QStringLiteral(" "))).isEmpty();
}

bool dislikes(const QString &text)
{
    static const QRegularExpression no(QStringLiteral("\\A\\W*(?:(?:hm+|oh|um+|eh|ew|ugh|actually|wait|well|ok|okay|yeah)\\W+)*(?:no|nope|nah|(?:i )?(?:don't|do not|didn't) (?:really )?(?:like|want|love) (?:it|that|this)|(?:i )?hate (?:it|that|this)|not like (?:that|this))(?:\\W+(?:i )?(?:don't|do not) (?:like|want) (?:it|that|this))?\\W*\\z"), Folded);
    return no.match(plain(text)).hasMatch();
}

QString worked(const QString &text)
{
    static const QString n = QStringLiteral("\\$?(\\d{1,9}(?:\\.\\d{1,4})?)");
    static const QString lead = QStringLiteral("\\A\\W*(?:(?:ok|okay|and|so|hey|quick(?: question)?)\\W+)*(?:(?:what's|whats|what is|what are|how much is|calculate|work out)\\s+)?");
    static const QRegularExpression part(lead + n + QStringLiteral("\\s*(?:%|percent)\\s*of\\s*") + n + QStringLiteral("\\W*\\z"), Folded);
    static const QRegularExpression two(lead + n + QStringLiteral("\\s*(\\+|-|\\*|x|/|\u00d7|\u00f7|plus|minus|times|multiplied by|divided by|over)\\s*") + n + QStringLiteral("\\W*\\z"), Folded);
    const auto shown = [](double value) { return QLocale::c().toString(value, 'f', value == std::floor(value) ? 0 : 2).remove(QLatin1Char(',')); };
    const QString said = plain(text).trimmed();
    if (const auto m = part.match(said); m.hasMatch())
        return QStringLiteral("%1% of %2 is %3.").arg(m.captured(1), m.captured(2), shown(m.captured(1).toDouble() * m.captured(2).toDouble() / 100));
    const auto m = two.match(said);
    if (!m.hasMatch())
        return {};
    const double a = m.captured(1).toDouble(), b = m.captured(3).toDouble();
    const QString by = m.captured(2).toLower();
    if (by == QLatin1String("+") || by == QLatin1String("plus"))
        return QStringLiteral("%1 plus %2 is %3.").arg(m.captured(1), m.captured(3), shown(a + b));
    if (by == QLatin1String("-") || by == QLatin1String("minus"))
        return QStringLiteral("%1 minus %2 is %3.").arg(m.captured(1), m.captured(3), shown(a - b));
    if (by == QLatin1String("*") || by == QLatin1String("x") || by == QStringLiteral("\u00d7") || by == QLatin1String("times") || by == QLatin1String("multiplied by"))
        return QStringLiteral("%1 times %2 is %3.").arg(m.captured(1), m.captured(3), shown(a * b));
    if (b == 0)
        return QStringLiteral("Nothing can be divided by zero.");
    const double shares = a / b;
    return QStringLiteral("%1 divided by %2 is %3%4.").arg(m.captured(1), m.captured(3), std::abs(shares - std::round(shares * 100) / 100) > 1e-9 ? QStringLiteral("about ") : QString(), shown(shares));
}

bool oneSlip(const QString &a, const QString &b)
{
    const qsizetype may = std::min(a.size(), b.size()) >= 8 ? 2 : 1;
    if (std::min(a.size(), b.size()) < 5 || std::abs(a.size() - b.size()) > may)
        return false;
    QList<qsizetype> row(b.size() + 1);
    std::iota(row.begin(), row.end(), 0);
    for (qsizetype i = 1; i <= a.size(); ++i) {
        qsizetype corner = std::exchange(row[0], i);
        for (qsizetype j = 1; j <= b.size(); ++j)
            corner = std::exchange(row[j], std::min({row.at(j) + 1, row.at(j - 1) + 1, corner + (a.at(i - 1) == b.at(j - 1) ? 0 : 1)}));
    }
    return row.last() <= may;
}

bool asks(const QString &text)
{
    static const QRegularExpression first(QStringLiteral("\\A\\W*(?:(?:and|so|but|ok|okay|hm+|oh|well)\\W+)*(?:what|when|where|which|who|whose|why|how|is|are|was|were|do|does|did|can|could|will|would|should|has|have|am)(?:'s|'re)?\\b"), Folded);
    const QString said = plain(text);
    return said.contains(QLatin1Char('?')) || first.match(said).hasMatch();
}

bool wishes(const QString &text)
{
    static const QRegularExpression first(QStringLiteral("\\A\\W*(?:(?:and|so|but|ok|okay|hm+|oh|well)\\W+)*(?:can|could|will|would) (?:you|we|i|it|the|this|that|my|these|those)\\b|\\bwhat (?:do|should|can|could) (?:i|we) do\\b(?! (?:with|if|when))|\\A\\W*(?:(?:got|have you got|is there|any chance of) )?(?:some|any)thing (?:to|for|that)\\b"), Folded);
    return first.match(plain(text)).hasMatch();
}

QString keys(const QString &shortcut)
{
    return QString(shortcut).replace(QStringLiteral("Meta"), QStringLiteral("the Windows key")).replace(QLatin1Char('+'), QStringLiteral(" and "));
}

QStringList sentences(const QString &text)
{
    static const QRegularExpression ends(QStringLiteral("(?<=[.!?])\\s+(?=\\S)|\\n+"));
    return text.trimmed().split(ends, Qt::SkipEmptyParts);
}

QString file(const QString &name)
{
    static const QRegularExpression quotes(QStringLiteral("[\\x{201c}-\\x{201f}\\x{00ab}\\x{00bb}\"]")), apart(QStringLiteral("[\\s\\p{Z}\\p{C}\\x{115f}\\x{1160}\\x{3164}\\x{ffa0}\\x{2800}]"), QRegularExpression::UseUnicodePropertiesOption);
    return name.contains(apart) || name.contains(quotes) ? QChar(0x201c) + QString(name).remove(quotes) + QChar(0x201d) : name;
}

QString named(const QString &name)
{
    static const QRegularExpression says(QStringLiteral("[.!?:;,\\p{Pd}]\\s|(\\S+\\s+){4}\\S|\\b(is|are|was|were|has|have|had|can|can't|will|isn't|must|needs?)\\b|[\\x{115f}\\x{1160}\\x{3164}\\x{ffa0}\\x{2800}]|[\\x{201c}-\\x{201f}\\x{00ab}\\x{00bb}\"]"));
    return says.match(name).hasMatch() ? file(name) : name;
}

} // namespace splitrock::agent::Words
