// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/Words.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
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
    for (QString word : apart(text)) {
        if (word.size() < 3 || tellsNothing(word) || everywhere.contains(word))
            continue;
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
    static const QRegularExpression first(QStringLiteral("\\A\\W*(?:(?:and|so|but|ok|okay|hm+|oh|well)\\W+)*(?:can|could|will|would) (?:you|we|i|it|the|this|that|my|these|those)\\b|\\bwhat (?:do|should|can|could) (?:i|we) do\\b(?! (?:with|if|when))"), Folded);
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

} // namespace splitrock::agent::Words
