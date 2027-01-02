// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QString>

namespace splitrock {

// What the Helpers wrote, in the person's language, for a window to show.
//
// The Helpers write English: it is compared, kept in the notebook, read by the
// model and sent by the system's own part, which can't know who will read it.
// Only the window that shows it asks here. A sentence is looked for among the
// catalog's, by the words around what was filled in ("Last updated %1."), and
// what was filled in is looked for in turn. A text with a sentence that isn't
// known is shown as it was written, whole, never half in each language.
class Said
{
public:
    // The catalog's notes on the phrases that are looked for here, written by
    // tools/messages.py from src/app/said.txt.
    static constexpr char Sentence[] = "said by a Helper";
    static constexpr char Word[] = "a word in what a Helper says";
    static constexpr char Format[] = "how a date, a time or a size is written";

    void clear();
    void add(const QByteArray &note, const QString &english, const QString &translated);
    // Once every phrase is in: the language dates and numbers are written in.
    void ready(const QLocale &locale);

    bool isEmpty() const { return m_exact.isEmpty() && m_patterns.isEmpty(); }
    QString say(const QString &text) const;
    // A text that may be nothing but names with "and" before the last.
    QString list(const QString &text) const;

private:
    struct Pattern {
        QRegularExpression shape;
        QString translated;
        // The longest piece of its own words, to pass over it quickly.
        QString piece;
        // The places that may hold whole sentences.
        QString anything;
        int words = 0;
        int letters = 0;
        int places = 0;
        bool word = false;
        // It ends in its own words, not in a place.
        bool closed = false;
        // Its own words, a colon and a place for all the rest.
        bool leads = false;
    };

    // Each is null for a text it doesn't know.
    QString whole(const QString &text) const;
    QString inParts(const QString &text) const;
    // With or without its full stop.
    QString sentence(const QString &text) const;
    QString phrase(const QString &text, bool wordsOnly, bool strict, bool ownWords = false) const;
    QString exact(const QString &text, bool wordsOnly) const;
    QString written(const QString &text) const;
    QString joined(const QString &text, const QString &between) const;
    // What was filled in: as it is where it is a name.
    QString filled(const QString &value) const;
    bool known(const QString &value) const;

    // The words that stand in a sentence, and every phrase with no place in it.
    QHash<QString, QString> m_words;
    QSet<QString> m_lines; // those said by themselves
    QHash<QString, QString> m_exact;
    QHash<QString, QString> m_formats;
    QList<Pattern> m_patterns;
    QLocale m_locale = QLocale::c();
    mutable QHash<QString, QString> m_told;
    // What wasn't known, while one text is looked through.
    mutable QSet<QString> m_unknown;
};

} // namespace splitrock
