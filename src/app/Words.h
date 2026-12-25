// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QTranslator>

class QCoreApplication;

namespace splitrock {

// The words of one gettext catalog (po/), built into the program so that Split
// Rock needs only Qt and installs no extra file. A phrase the catalog doesn't
// have is shown in English.
class Words : public QTranslator
{
public:
    using QTranslator::QTranslator;

    // Reads a compiled catalog (.mo). False, and empty, where it isn't one.
    bool read(const QByteArray &catalog);

    QString translate(const char *context, const char *source, const char *disambiguation = nullptr,
                      int n = -1) const override;
    bool isEmpty() const override { return m_words.isEmpty(); }

private:
    QHash<QByteArray, QString> m_words;
};

// The first of the person's languages Split Rock has words in, as the name of
// its catalog ("de", "pt_BR"); empty where English comes first, or none.
QString wordsFor(const QStringList &languages, const QStringList &catalogs);

// Gives the program the person's language, before any window is made.
void installWords(QCoreApplication *app);

} // namespace splitrock
