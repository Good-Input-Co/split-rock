// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/Talk.h"

#include <QJsonObject>
#include <QStringList>

#include <algorithm>

namespace splitrock::agent {

namespace {

QString after(const QString &note, const QString &words)
{
    return note.isEmpty() ? words : QStringLiteral("(Core) %1\n\nThe person says now:\n%2").arg(note, words);
}

} // namespace

QJsonArray Talk::messages() const
{
    QJsonArray messages;
    QString note;
    for (const Exchange &each : m_all) {
        messages.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("user")}, {QStringLiteral("content"), after(note, each.said)}});
        messages.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("assistant")},
                                    {QStringLiteral("content"), each.heard.isEmpty() ? QStringLiteral("Here's the plan.") : each.heard}});
        note = each.note;
    }
    return messages;
}

QString Talk::next(const QString &words) const
{
    return after(m_all.isEmpty() ? QString() : m_all.last().note, words);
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
