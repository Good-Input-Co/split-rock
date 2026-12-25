// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/Words.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QtEndian>

namespace splitrock {

bool Words::read(const QByteArray &catalog)
{
    m_words.clear();
    const auto number = [&catalog](qsizetype at) {
        return at + 4 <= catalog.size() ? qFromLittleEndian<quint32>(catalog.constData() + at) : 0;
    };
    // The file's head: its mark, a version, how many phrases, then where the
    // English and the translated ones are listed, each as a length and a place.
    if (number(0) != 0x950412de)
        return false;
    const auto text = [&](quint32 list, quint32 index) -> QByteArray {
        const qsizetype entry = qsizetype(list) + 8 * qsizetype(index);
        const quint32 length = number(entry);
        const quint32 place = number(entry + 4);
        if (qsizetype(place) + length > catalog.size())
            return QByteArray();
        return catalog.mid(place, length);
    };
    const quint32 count = number(8);
    if (qsizetype(count) * 16 > catalog.size())
        return false;
    for (quint32 i = 0; i < count; ++i) {
        const QByteArray english = text(number(12), i);
        const QByteArray translated = text(number(16), i);
        if (!english.isEmpty() && !translated.isEmpty())
            m_words.insert(english, QString::fromUtf8(translated));
    }
    return !m_words.isEmpty();
}

QString Words::translate(const char *, const char *source, const char *disambiguation, int) const
{
    // A phrase with a note on what it means is kept under both.
    QByteArray key;
    if (disambiguation && *disambiguation)
        key = QByteArray(disambiguation) + '\4';
    return m_words.value(key + source);
}

QString wordsFor(const QStringList &languages, const QStringList &catalogs)
{
    for (QString language : languages) {
        language.replace(QLatin1Char('-'), QLatin1Char('_'));
        const QString alone = language.section(QLatin1Char('_'), 0, 0);
        if (alone == QLatin1String("en") || alone == QLatin1String("C"))
            return QString();
        if (catalogs.contains(language))
            return language;
        if (catalogs.contains(alone))
            return alone;
    }
    return QString();
}

void installWords(QCoreApplication *app)
{
    const QDir folder(QStringLiteral(":/words"));
    QStringList catalogs;
    for (const QString &file : folder.entryList({QStringLiteral("*.mo")}))
        catalogs.append(file.chopped(3));
    const QString language = wordsFor(QLocale::system().uiLanguages(), catalogs);
    if (language.isEmpty())
        return;
    QFile file(folder.filePath(language + QStringLiteral(".mo")));
    auto *words = new Words(app);
    if (file.open(QIODevice::ReadOnly) && words->read(file.readAll()))
        QCoreApplication::installTranslator(words);
}

} // namespace splitrock
