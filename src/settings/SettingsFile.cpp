// SPDX-License-Identifier: GPL-2.0-or-later
#include "settings/SettingsFile.h"

#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QSaveFile>
#include <QStringList>

#include <algorithm>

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

// Where a value's list was cut, kept apart from a comma a person typed.
const QChar Between = QChar(0xE000);

// Whether a value holds an end of line. None kept in this file does, so one
// that has it ran on over the lines after it, as Qt reads a quote KDE brought
// back, and was then saved that way: the lines it hid are all in there.
bool ranOn(const QString &line)
{
    return line.contains(QLatin1String("\\n")) && line.contains(QLatin1Char('=')) && !line.startsWith(QLatin1Char(';'))
        && pieces(line).contains(QStringLiteral("\\n"));
}

// What Qt reads in a value.
QString readValue(const QString &value)
{
    QString read;
    bool quoted = false;
    for (const QString &piece : pieces(value)) {
        if (piece == QString(Quote)) {
            quoted = !quoted;
        } else if (piece == QStringLiteral("\\n")) {
            read.append(QLatin1Char('\n'));
        } else if (piece.size() == 2) {
            read.append(piece.at(1));
        } else if (!quoted && piece == QStringLiteral(",")) {
            read.append(Between);
        } else if (quoted || piece != QStringLiteral(" ") || !read.endsWith(Between)) {
            read.append(piece);
        }
    }
    return read;
}

// A key's line, from the words its value had before they were hidden. What was
// a quote is a backslash there.
QString keptLine(const QString &key, QString words)
{
    const auto written = [](QString value) {
        value.replace(QString(Slash), QString(Slash) + Slash).replace(QString(Quote), QString(Slash) + Quote);
        static const QString Special = QStringLiteral("\\\",;= ");
        const bool special = std::any_of(value.cbegin(), value.cend(), [](QChar c) { return Special.contains(c); });
        return special ? Quote + value + Quote : value;
    };
    const QString start = key + QLatin1Char('=');
    if (key == QLatin1String("Groups"))
        return start + written(words.replace(Between, QLatin1Char(',')).replace(Quote, Slash));
    const auto name = [](const QString &words) {
        return keptWords(QString(words).replace(Slash, Quote).trimmed());
    };
    if (key == QLatin1String("Apps") || key == QLatin1String("Names")) {
        QStringList each;
        for (const QString &one : words.replace(Between, QLatin1Char(',')).split(QLatin1Char(','), Qt::SkipEmptyParts))
            each.append(written(name(one)));
        return start + each.join(QStringLiteral(", "));
    }
    return start + written(name(words.replace(Between, QStringLiteral(", "))));
}

// A group of the file: its header line, none for what is above the first, and
// the lines under it.
struct Section {
    QString header;
    QStringList lines;
};

QString keyIn(const QString &line)
{
    const qsizetype equals = line.indexOf(QLatin1Char('='));
    return equals > 0 && !line.startsWith(QLatin1Char(';')) ? line.left(equals).trimmed() : QString();
}

QString lineOf(const Section &section, const QString &key)
{
    for (const QString &line : section.lines)
        if (keyIn(line) == key)
            return line;
    return {};
}

bool isHeader(const QString &line)
{
    return line.startsWith(QLatin1Char('[')) && line.trimmed().endsWith(QLatin1Char(']')) && !line.contains(QLatin1Char('='));
}

// "[Layout%20" of "[Layout%203]", for a group known by its number.
QString numbered(const QString &header, int *number = nullptr)
{
    for (const QString &kind : {QStringLiteral("[Layout%20"), QStringLiteral("[Automation%20")}) {
        bool ok = false;
        const int n = header.startsWith(kind) ? header.mid(kind.size()).chopped(1).toInt(&ok) : 0;
        if (ok) {
            if (number)
                *number = n;
            return kind;
        }
    }
    return {};
}

// Puts HIDDEN back among SECTIONS. What was kept since is newer and stays: a
// number taken by then goes to that one, and a group with one place gets only
// the keys it lacks.
void putBack(QList<Section> &sections, Section hidden)
{
    int number = 0;
    const QString kind = numbered(hidden.header, &number);
    const auto same = [&hidden](const Section &each) { return each.header == hidden.header; };
    const auto there = std::find_if(sections.begin(), sections.end(), same);
    if (there != sections.end() && kind.isEmpty()) {
        for (const QString &line : std::as_const(hidden.lines))
            if (lineOf(*there, keyIn(line)).isEmpty())
                there->lines.append(line);
        return;
    }
    if (!kind.isEmpty()) {
        const QString what = kind == QLatin1String("[Layout%20") ? QStringLiteral("Groups") : QStringLiteral("Apps");
        const QString line = lineOf(hidden, QStringLiteral("Name"));
        // As it reads, since one name can be written with quotes round it or not.
        const auto nameOf = [](const Section &section) {
            const QString line = lineOf(section, QStringLiteral("Name"));
            return readValue(line.mid(line.indexOf(QLatin1Char('=')) + 1)).replace(Between, QStringLiteral(", ")).trimmed();
        };
        const auto bare = [&what](const Section &section) {
            return lineOf(section, what).remove(QLatin1Char(' ')).remove(Slash).remove(Quote);
        };
        const QString name = nameOf(hidden);
        int highest = 0;
        QStringList taken;
        for (const Section &each : std::as_const(sections)) {
            int n = 0;
            if (numbered(each.header, &n) != kind)
                continue;
            highest = std::max(highest, n);
            const QString other = nameOf(each);
            // Saved again since, just as it was. Versions spell a quote in
            // there differently, and what was hidden can have more spaces.
            if (other.compare(name, Qt::CaseInsensitive) == 0 && bare(each) == bare(hidden))
                return;
            taken.append(other);
        }
        if (there != sections.end())
            hidden.header = kind + QString::number(highest + 1) + QLatin1Char(']');
        // Two of one name are told apart, as saving by name goes to the first.
        if (!name.isEmpty() && taken.contains(name, Qt::CaseInsensitive)) {
            int n = 2;
            const auto apart = [&name, &n] { return name + QStringLiteral(" (%1)").arg(n); };
            while (taken.contains(apart(), Qt::CaseInsensitive))
                ++n;
            hidden.lines.replaceInStrings(line, keptLine(QStringLiteral("Name"), apart()));
        }
    }
    if (!sections.constLast().lines.isEmpty() && !sections.constLast().lines.constLast().isEmpty())
        sections.last().lines.append(QString());
    sections.append(hidden);
}

// TEXT with every group a value ran on over standing as a group again.
QString broughtBack(const QString &text)
{
    QList<Section> sections{{}};
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        if (isHeader(line))
            sections.append({line, {}});
        else
            sections.last().lines.append(line);
    }
    QList<Section> hidden;
    for (Section &section : sections) {
        QStringList own;
        QStringList after;
        for (const QString &line : std::as_const(section.lines)) {
            if (!ranOn(line)) {
                own.append(line);
                continue;
            }
            const QString key = keyIn(line);
            QStringList within = readValue(line.mid(line.indexOf(QLatin1Char('=')) + 1)).split(QLatin1Char('\n'));
            own.append(keptLine(key, within.takeFirst()));
            // Its own group's other keys come first, then the groups after it.
            QStringList *into = &after;
            for (const QString &each : std::as_const(within)) {
                if (isHeader(each)) {
                    hidden.append({each, {}});
                    into = &hidden.last().lines;
                } else if (const QString name = keyIn(each); !name.isEmpty()) {
                    into->append(keptLine(name, each.mid(each.indexOf(QLatin1Char('=')) + 1)));
                }
            }
        }
        section.lines = own;
        // Before the empty line that ends the group.
        qsizetype end = section.lines.size();
        while (end > 0 && section.lines.at(end - 1).isEmpty())
            --end;
        for (const QString &line : std::as_const(after))
            if (lineOf(section, keyIn(line)).isEmpty())
                section.lines.insert(end++, line);
    }
    for (const Section &each : std::as_const(hidden))
        putBack(sections, each);
    QStringList lines;
    for (const Section &section : std::as_const(sections)) {
        if (!section.header.isEmpty())
            lines.append(section.header);
        lines.append(section.lines);
    }
    if (!lines.constLast().isEmpty())
        lines.append(QString());
    return lines.join(QLatin1Char('\n'));
}

// Whether a value in TEXT hides the lines after it.
bool hides(const QByteArray &text)
{
    const QList<QByteArray> lines = text.split('\n');
    return std::any_of(lines.cbegin(), lines.cend(), [](const QByteArray &line) { return ranOn(QString::fromUtf8(line)); });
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
    if (hides(text))
        lines = broughtBack(QString::fromUtf8(text)).toUtf8().split('\n');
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
    if (mended == now)
        return path;
    // As it was, beside it, in case a mend reads something wrong. A smaller
    // mend leaves the copy that still holds what was hidden.
    const QString before = path + QStringLiteral(".before-mending");
    if (hides(now) || !hides(contents(before))) {
        QFile::remove(before);
        QFile::copy(path, before);
    }
    if (file.open(QIODevice::WriteOnly) && file.write(mended) == mended.size())
        file.commit();
    return path;
}

bool settingsKeep(const QString &path)
{
    const QByteArray now = contents(soundSettings(path));
    const bool whole = !(now.isEmpty() && QFileInfo(path).size() > 0) && mendedSettings(now) == now;
    if (!whole)
        qWarning("Split Rock: the settings file can't be made whole just now, so nothing was saved to it");
    return whole;
}

QString keptWords(const QString &words)
{
    QString kept;
    for (const QChar c : words)
        kept.append(c == Quote ? curly(kept.isEmpty() ? QChar() : kept.back()) : c < QLatin1Char(' ') ? QLatin1Char(' ') : c);
    return kept;
}

} // namespace splitrock
