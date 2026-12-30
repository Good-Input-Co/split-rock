// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "agent/Sheet.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace splitrock::agent {

// The person's words to an open plan, where they are nothing but an answer to
// it: "okay, thanks" leaves it, and "yes" is not the yes, which is the tap.
enum class Reply { Neither, Leaves, Agrees };
Reply replyIn(const QString &words);

// Text that isn't Core's, so that it can't be read as Core speaking: "(Core)"
// at the start of a line is how Core speaks to the model.
QString notCore(QString text);

// The conversation, beside the jobs it asks for (docs/AGENT.md, The
// conversation): what was said, what was looked at, and what was done with a
// yes. A job stays the unit of work, with its own yes. This is only so the
// next words can mean something from the last ones. It is kept in memory and
// never written down.
struct Talk {
    struct Exchange {
        QString said;
        QString heard;
    };
    QList<Exchange> all;
    // As the model has it so far. Only ever added to, so the engine reads
    // nothing twice, until it is too long and begun afresh.
    QJsonArray messages;
    Numbered known;
    // What Core looked at, by the look (Sheet::From).
    QMap<QString, QJsonValue> looks;
    QList<Sheet::Done> done;
    QStringList putBack;
    // What the person was told last, by the facts' keys.
    QStringList told;
    // What became of the last answer, for the model to read before the
    // person's next words. Core's own account.
    QString news;

    bool isEmpty() const { return all.isEmpty(); }
    void add(const QString &said, const QString &heard) { all.append({said.left(2000), heard.trimmed().left(1200)}); }
    // Everything said and heard, a line for each; with only these many of the
    // last, or all.
    QString whole(qsizetype last = -1) const;
    QStringList said() const;
    // The person tapped Put back under the last answer.
    void wentBack(bool all, const QStringList &changes);
};

} // namespace splitrock::agent
