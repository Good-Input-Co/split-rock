// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Said.h"

#include <QHash>
#include <QTranslator>

class QCoreApplication;

namespace splitrock {

// The words of one gettext catalog (po/), built into the program so that Split
// Rock needs only Qt and installs no extra file. A phrase the catalog doesn't
// have is shown in English.
class Words : public QTranslator
{
    Q_OBJECT

public:
    using QTranslator::QTranslator;

    // Reads a compiled catalog (.mo) in language, as "pt_BR". False, and empty,
    // where it isn't one.
    bool read(const QByteArray &catalog, const QString &language = QString());

    // What a Helper wrote, for a window to show (src/app/Said.h). QML asks its
    // own words of qsTr(), and a Helper's of language.say().
    Q_INVOKABLE QString say(const QString &text) const { return m_said.say(text); }
    // The same for a row that may hold only names: "Firefox and VLC".
    Q_INVOKABLE QString list(const QString &text) const { return m_said.list(text); }

    QString translate(const char *context, const char *source, const char *disambiguation = nullptr,
                      int n = -1) const override;
    bool isEmpty() const override { return m_words.isEmpty(); }

private:
    QHash<QByteArray, QString> m_words;
    Said m_said;
};

// The first of the person's languages Split Rock has words in, as the name of
// its catalog ("de", "pt_BR"); empty where English comes first, or none.
QString wordsFor(const QStringList &languages, const QStringList &catalogs);

// Gives the program the person's language, before any window is made.
void installWords(QCoreApplication *app);
// The same with a catalog already read, which stays its owner's.
void useWords(Words *words);
// The words in use; empty ones, which say everything as it is, in English.
Words *wordsInUse();

} // namespace splitrock
