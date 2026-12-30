// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>
#include <QStringList>

namespace splitrock::agent {

inline QString capital(QString text)
{
    if (!text.isEmpty())
        text[0] = text.at(0).toUpper();
    return text;
}

// What a person's words are about and what sort of words they are, read off
// without a model.
namespace Words {

// The words that say what it is about, the latest first: "ferry", of "What
// time's the ferry again?". Short ones with a number in them count: "W2".
QStringList telling(const QString &text);
// Those, and each two side by side as one: "to-do" is in todo.txt.
QStringList joinedToo(const QString &text);
// Telling words without their endings, for what is near what.
QStringList stems(const QString &text);
// "Put it back", with nothing in it that says what.
bool bareUndo(const QString &text);
// "Hmm, no" and "I don't like it", said of what was just done, and nothing else.
bool dislikes(const QString &text);
// "What's 15% of 80": the sum with its answer, or empty.
QString worked(const QString &text);
// The same word but for a letter or two, in one that is long enough to tell.
bool oneSlip(const QString &a, const QString &b);
// A question by its first word or its last mark.
bool asks(const QString &text);
// "Can you", "could it": a question that may well be a wish.
bool wishes(const QString &text);
// "Meta+E" as it is said: "the Windows key and E".
QString keys(const QString &shortcut);
QStringList sentences(const QString &text);
// A file's or an app's name in a sentence of Core's: in quotes where it could
// pass for more of the sentence. Whoever makes a file or an app picks its name.
QString file(const QString &name);
QString named(const QString &name);

} // namespace Words

} // namespace splitrock::agent
