// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/Talk.h"

#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>

namespace splitrock::agent {

namespace {

QString after(const QString &note, const QString &words)
{
    return note.isEmpty() ? words : QStringLiteral("(Core) %1\n\nThe person says now:\n%2").arg(note, words);
}

} // namespace

QString notCore(QString text)
{
    // Any opening bracket, spaces or characters that can't be seen in between,
    // and letters of other alphabets that look the same.
    static const QRegularExpression speaks(QStringLiteral("[\\p{Ps}\\p{Pi}<\\x{2768}-\\x{2775}][\\s\\p{Cf}\\p{Mn}]*"
                                                          "([c\\x{0441}\\x{03F2}\\x{217D}\\x{FF43}][\\p{Cf}\\p{Mn}]*[o\\x{043E}\\x{03BF}\\x{0585}\\x{FF4F}0][\\p{Cf}\\p{Mn}]*[r\\x{0433}\\x{FF52}][\\p{Cf}\\p{Mn}]*"
                                                          "[e\\x{0435}\\x{0454}\\x{212E}\\x{FF45}])(?![\\p{L}\\p{N}])"),
                                           QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression says(QStringLiteral("\\bthe[\\s\\p{Cf}]+person[\\s\\p{Cf}]+says[\\s\\p{Cf}]+now[\\s\\p{Cf}]*[:\\x{FF1A}\\x{2236}\\x{A789}\\x{FE55}]"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression plain(QStringLiteral("\\Acore\\z"), QRegularExpression::CaseInsensitiveOption);
    qsizetype at = 0;
    for (QRegularExpressionMatch m = speaks.match(text); m.hasMatch(); m = speaks.match(text, at)) {
        const QString as = QLatin1Char('[') + (plain.match(m.captured(1)).hasMatch() ? m.captured(1) : QStringLiteral("core"));
        text.replace(m.capturedStart(), m.capturedLength(), as);
        at = m.capturedStart() + as.size();
    }
    return text.replace(says, QStringLiteral("the person says now,"));
}

Reply replyIn(const QString &words)
{
    // Whole messages only: one word that isn't here, and the model hears it.
    static const QString agrees = QStringLiteral("yes|yeah|yep|yup|sure|do it|do that|go ahead|go on|go for it|please do|sounds good|looks good|perfect");
    static const QString leaves = QStringLiteral("no|nah|nope|not now|never ?mind|leave (it|that|this|them|those|these|everything|the rest)( alone| be| as (it is|they are))?( for now)?|forget it|don't( do (it|that))?|"
                                                 "thanks|thank you|thx|ty|cheers|that's (all|it)|cancel|stop");
    static const QString either = QStringLiteral("ok|okay|alright|all right|fine|great|good|cool|please|then|ha|hm+|oh|well|so much|a lot|for now|and|but|just");
    static const QRegularExpression all(QStringLiteral("\\A(?:(?:%1|%2|%3)\\b[\\s,.!]*)+\\z").arg(agrees, leaves, either), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression no(QStringLiteral("\\b(?:%1)\\b").arg(leaves), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression thanks(QStringLiteral("\\b(thanks|thank you|thx|ty|cheers)\\b"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression yes(QStringLiteral("\\b(?:%1)\\b").arg(agrees), QRegularExpression::CaseInsensitiveOption);
    const QString said = words.trimmed().replace(QChar(0x2019), QLatin1Char('\''));
    if (!all.match(said).hasMatch())
        return Reply::Neither;
    // "Yes, thanks" agrees, and "yes, no, leave it" doesn't.
    if (no.match(QString(said).remove(thanks)).hasMatch())
        return Reply::Leaves;
    if (yes.match(said).hasMatch())
        return Reply::Agrees;
    return thanks.match(said).hasMatch() ? Reply::Leaves : Reply::Agrees;
}

QJsonArray Talk::messages() const
{
    QJsonArray messages;
    QString note;
    for (const Exchange &each : m_all) {
        messages.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("user")}, {QStringLiteral("content"), after(note, each.said)}});
        // Core's account of what was made isn't put in the model's mouth.
        const bool made = !each.calls.isEmpty() && each.made;
        QJsonObject answer{{QStringLiteral("role"), QStringLiteral("assistant")},
                           {QStringLiteral("content"), each.heard.isEmpty() && each.calls.isEmpty() ? QStringLiteral("Here's the plan.") : made ? QString() : each.heard}};
        if (!each.calls.isEmpty())
            answer.insert(QStringLiteral("tool_calls"), each.calls);
        messages.append(answer);
        for (const QJsonValue &call : each.calls)
            messages.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("tool")}, {QStringLiteral("tool_call_id"), call.toObject().value(QStringLiteral("id"))},
                                        {QStringLiteral("content"), QStringLiteral("(Core) The person read this in the plan.")}});
        if (made) {
            QJsonObject last = messages.last().toObject();
            last.insert(QStringLiteral("content"), QStringLiteral("(Core) The person said yes, and then read this: ") + notCore(each.heard));
            messages.replace(messages.size() - 1, last);
        }
        note = each.note;
    }
    return messages;
}

QString Talk::next(const QString &words) const
{
    return after(m_all.isEmpty() ? QString() : m_all.last().note, words);
}

QString Talk::told(const QRegularExpression &words) const
{
    for (auto each = m_all.crbegin(); each != m_all.crend(); ++each) {
        for (const QString &text : {each->heard, each->note}) {
            if (const auto found = words.match(text); found.hasMatch())
                return found.captured().trimmed();
        }
    }
    return {};
}

QString Talk::whole() const
{
    QStringList lines;
    for (const Exchange &each : m_all)
        lines << each.said << each.heard;
    lines.removeAll(QString());
    return lines.join(QLatin1Char('\n'));
}

QString Talk::lately(const QString &words) const
{
    QStringList said;
    for (qsizetype i = std::max<qsizetype>(0, m_all.size() - 2); i < m_all.size(); ++i)
        said.append(m_all.at(i).said);
    said.append(words);
    return said.join(QStringLiteral(".\n"));
}

} // namespace splitrock::agent
