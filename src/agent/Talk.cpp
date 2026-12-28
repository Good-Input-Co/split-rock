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
    static const QRegularExpression speaks(QStringLiteral("[(\\x{FF08}]\\s*(?=core\\b)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression says(QStringLiteral("\\bthe person says now\\s*:"), QRegularExpression::CaseInsensitiveOption);
    return text.replace(speaks, QStringLiteral("[")).replace(says, QStringLiteral("the person says now,"));
}

Reply replyIn(const QString &words)
{
    // Whole messages only: one word that isn't here, and the model hears it.
    static const QString agrees = QStringLiteral("yes|yeah|yep|yup|sure|do it|do that|go ahead|go on|go for it|please do|sounds good|looks good|perfect");
    static const QString leaves = QStringLiteral("no|nah|nope|not now|never ?mind|leave (it|that)( alone| be)?( for now)?|forget it|don't( do (it|that))?|"
                                                 "thanks|thank you|cheers|that's (all|it)|cancel|stop");
    static const QString either = QStringLiteral("ok|okay|alright|all right|fine|great|good|cool|please|then|ha|hm+|oh|well|so much|a lot|for now|and|but|just");
    static const QRegularExpression all(QStringLiteral("\\A(?:(?:%1|%2|%3)\\b[\\s,.!]*)+\\z").arg(agrees, leaves, either), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression no(QStringLiteral("\\b(?:%1)\\b").arg(leaves), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression thanks(QStringLiteral("\\b(thanks|thank you|cheers)\\b"), QRegularExpression::CaseInsensitiveOption);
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
        const bool made = !each.calls.isEmpty() && each.note.contains(saidYes());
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
