// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QJsonArray>
#include <QList>
#include <QRegularExpression>
#include <QString>

#include <algorithm>

namespace splitrock::agent {

// The person's words to an open plan, where they are nothing but an answer to
// it: "okay, thanks" leaves it, and "yes" is not the yes, which is the tap.
enum class Reply { Neither, Leaves, Agrees };
Reply replyIn(const QString &words);

// Text that isn't Core's, so that it can't be read as Core speaking: "(Core)"
// at the start of a line is how Core speaks to the model.
QString notCore(QString text);

// The conversation, beside the jobs it asks for (docs/AGENT.md, The
// conversation): what the person said, what they read in answer, and Core's own
// note of what became of any plan. A job stays the unit of work, with its own
// yes. This is only so the next words can mean something from the last ones.
// It is kept in memory and never written down.
class Talk
{
public:
    // As many as a small model can hold beside a job.
    static constexpr int Most = 8;

    struct Exchange {
        QString said;
        QString heard;
        // For the model alone, never shown.
        QString note;
        // The calls behind a plan they were shown, or that was made, as the
        // model made them. A small model does next time what it sees it did:
        // where it reads "Here's the plan" or "Done" in its own words, it says
        // only that.
        QJsonArray calls = {};
        // Whether the person said yes and something was changed. Core's to say,
        // and never read out of the note, which has a model's words in it.
        bool made = false;
        // The note Core read them that time, whole.
        QString read = {};
        // The folder or the settings it was about, as the look at them: tool
        // and args. "What else is in there?" is about that.
        QVariantMap place = {};
        // Which note that was.
        QString readId = {};
    };

    void add(Exchange exchange)
    {
        exchange.said = exchange.said.left(2000);
        exchange.heard = exchange.heard.trimmed().left(1200);
        exchange.note = exchange.note.left(2400);
        exchange.read = exchange.read.left(2000);
        m_all.append(exchange);
        while (m_all.size() > Most)
            m_all.removeFirst();
    }
    // Something came of the last answer after it was given.
    void afterwards(const QString &note)
    {
        if (!m_all.isEmpty())
            m_all.last().note = (m_all.last().note + QLatin1Char(' ') + note).trimmed();
    }
    void clear() { m_all.clear(); }
    bool isEmpty() const { return m_all.isEmpty(); }
    qsizetype size() const { return m_all.size(); }
    // The earlier messages, as the model reads them.
    QJsonArray messages() const;
    // The person's words as the model reads them, after Core's note of what
    // became of the last answer.
    QString next(const QString &words) const;
    // Whether any plan in it was made.
    bool made() const
    {
        return std::any_of(m_all.cbegin(), m_all.cend(), [](const Exchange &each) { return each.made; });
    }
    // Whether that was what they talked of last.
    bool justMade() const { return !m_all.isEmpty() && m_all.last().made; }
    // Whether the last thing they read was a question to them.
    bool asked() const { return !m_all.isEmpty() && m_all.last().heard.trimmed().endsWith(QLatin1Char('?')); }
    // All the last exchange said of anything, for a name they point at.
    QString lastSaid() const { return m_all.isEmpty() ? QString() : m_all.last().heard + QLatin1Char('\n') + m_all.last().note; }
    QString lastHeard() const { return m_all.isEmpty() ? QString() : m_all.last().heard; }
    QVariantMap lastPlace() const
    {
        const auto last = std::find_if(m_all.crbegin(), m_all.crend(), [](const Exchange &each) { return !each.place.isEmpty(); });
        return last == m_all.crend() ? QVariantMap() : last->place;
    }
    // The last note Core read in it: what they are still talking about.
    QString lastRead() const
    {
        const auto last = std::find_if(m_all.crbegin(), m_all.crend(), [](const Exchange &each) { return !each.read.isEmpty(); });
        return last == m_all.crend() ? QString() : last->read;
    }
    QString lastReadId() const
    {
        const auto last = std::find_if(m_all.crbegin(), m_all.crend(), [](const Exchange &each) { return !each.read.isEmpty(); });
        return last == m_all.crend() ? QString() : last->readId;
    }
    // The latest of what they were told that fits, or nothing.
    QString told(const QRegularExpression &words) const;
    // Everything said and heard, a line for each.
    QString whole() const;
    // The person's own last words, and these.
    QString lately(const QString &words) const;

private:
    QList<Exchange> m_all;
};

} // namespace splitrock::agent
