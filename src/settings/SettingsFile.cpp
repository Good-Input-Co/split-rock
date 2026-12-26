// SPDX-License-Identifier: GPL-2.0-or-later
#include "settings/SettingsFile.h"

#include <QFile>
#include <QLockFile>
#include <QSaveFile>
#include <QStringList>

namespace splitrock {

namespace {

const QChar Slash = QLatin1Char('\\');
const QChar Quote = QLatin1Char('"');

// A line cut as Qt reads it: a backslash goes with the character after it.
QStringList pieces(const QString &line)
{
    QStringList cut;
    for (qsizetype i = 0; i < line.size(); ++i) {
        const bool pair = line.at(i) == Slash && i + 1 < line.size();
        cut.append(line.mid(i, pair ? 2 : 1));
        i += pair ? 1 : 0;
    }
    return cut;
}

bool balanced(const QStringList &cut)
{
    return cut.count(QString(Quote)) % 2 == 0;
}

QChar curly(QChar before)
{
    const bool opens = before.isNull() || before.isSpace() || before == QLatin1Char('(') || before == Quote;
    return opens ? QChar(0x201C) : QChar(0x201D);
}

QString mendedLine(const QString &line)
{
    static const QString Escaped = QStringLiteral("\\\"");
    static const QString Slashes = QStringLiteral("\\\\");
    if (line.startsWith(QLatin1Char(';')))
        return line;
    QStringList cut = pieces(line);
    // As KDE leaves a quote inside a value. Words that end in a backslash look
    // the same at their closing quote; there the line is whole as it stands.
    QStringList before;
    for (const QString &piece : std::as_const(cut)) {
        if (piece == QString(Quote) && !before.isEmpty() && before.last() == Slashes)
            before.last() = Escaped;
        else
            before.append(piece);
    }
    if (before.size() != cut.size() && balanced(before))
        cut = before;
    if (!balanced(cut))
        cut.removeAll(QString(Quote));
    // A backslash that ends a line would take the next one with it.
    if (!cut.isEmpty() && cut.last() == QString(Slash))
        cut.removeLast();

    if (cut.contains(Escaped)) {
        if (line.startsWith(QLatin1String("Groups="))) {
            // A layout's groups, whose reader takes a backslash for a quote.
            // One already holding a backslash can't be told apart, and stays.
            if (!cut.contains(Slashes))
                cut.replaceInStrings(Escaped, Slashes);
        } else {
            const qsizetype value = line.indexOf(QLatin1Char('=')) + 1;
            qsizetype at = 0;
            QChar last;
            for (QString &piece : cut) {
                const qsizetype size = piece.size();
                if (piece == Escaped)
                    piece = curly(at == value ? QChar() : last);
                at += size;
                last = piece.back();
            }
        }
    }
    return cut.join(QString());
}

QByteArray contents(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

QByteArray mendedSettings(const QByteArray &text)
{
    if (!text.contains('"') && !text.contains('\\'))
        return text;
    QList<QByteArray> lines = text.split('\n');
    for (QByteArray &line : lines) {
        if (line.contains('"') || line.contains('\\')) {
            const QString words = QString::fromUtf8(line);
            const QString mended = mendedLine(words);
            if (mended != words)
                line = mended.toUtf8();
        }
    }
    return lines.join('\n');
}

QString soundSettings(const QString &path)
{
    const QByteArray seen = contents(path);
    if (mendedSettings(seen) == seen)
        return path;
    // The lock Qt and KDE both take to write it, and what is there by then.
    QLockFile lock(path + QStringLiteral(".lock"));
    if (!lock.tryLock(1000))
        return path;
    const QByteArray now = contents(path);
    const QByteArray mended = mendedSettings(now);
    QSaveFile file(path);
    if (mended != now && file.open(QIODevice::WriteOnly) && file.write(mended) == mended.size())
        file.commit();
    return path;
}

QString keptWords(const QString &words)
{
    QString kept;
    for (const QChar c : words)
        kept.append(c == Quote ? curly(kept.isEmpty() ? QChar() : kept.back()) : c < QLatin1Char(' ') ? QLatin1Char(' ') : c);
    return kept;
}

} // namespace splitrock
