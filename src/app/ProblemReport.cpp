// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/ProblemReport.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

namespace splitrock {

namespace {

// inputos-report's own headings, and what the card calls each.
struct Known {
    const char *heading;
    const char *id;
    const char *title;
};
constexpr Known KnownParts[] = {
    {"This PC", "pc", "This computer"},
    {"inputOS", "system", "inputOS"},
    {"Drives", "drives", "Drives"},
    {"Updates", "updates", "Updates"},
    {"Parts that failed to start", "failed", "Parts that didn't start"},
    {"Errors since this start", "errors", "Errors since this start"},
    {"Errors in the start before", "before", "Errors in the start before"},
};

// What follows "Name: " on a part's line, or empty.
QString said(const QStringList &lines, const QString &name)
{
    for (const QString &line : lines) {
        if (line.startsWith(name + QLatin1String(": ")))
            return line.mid(name.size() + 2);
    }
    return QString();
}

QString counted(qsizetype n, const QString &one, const QString &more)
{
    return n == 1 ? QStringLiteral("1 %1").arg(one) : QStringLiteral("%1 %2").arg(n).arg(more);
}

QString both(const QString &a, const QString &b)
{
    return a.isEmpty() ? b : b.isEmpty() ? a : a + QStringLiteral(" · ") + b;
}

// What a part holds, in one line, for the row that opens it.
QString about(const QString &id, const QStringList &lines)
{
    if (id == QLatin1String("pc"))
        return both(said(lines, QStringLiteral("Maker and model")),
                    said(lines, QStringLiteral("Memory")).isEmpty() ? QString() : said(lines, QStringLiteral("Memory")) + QStringLiteral(" of memory"));
    if (id == QLatin1String("system")) {
        const QString kernel = said(lines, QStringLiteral("Kernel (Linux)"));
        return both(said(lines, QStringLiteral("Version")), kernel.isEmpty() ? QString() : QStringLiteral("Linux ") + kernel);
    }
    if (id == QLatin1String("drives")) {
        const auto drives = std::count_if(lines.cbegin(), lines.cend(), [](const QString &l) { return l.startsWith(QLatin1String("drive ")); });
        const QString room = said(lines, QStringLiteral("Room left for inputOS"));
        return both(drives ? counted(drives, QStringLiteral("drive"), QStringLiteral("drives")) : QString(),
                    room.isEmpty() ? QString() : room + QStringLiteral(" free"));
    }
    if (id == QLatin1String("updates")) {
        const auto changes = std::count_if(lines.cbegin(), lines.cend(), [](const QString &l) { return l.startsWith(QLatin1Char('[')); });
        return changes ? QStringLiteral("The last %1 to the system").arg(counted(changes, QStringLiteral("change"), QStringLiteral("changes")))
                       : QStringLiteral("No changes to the system found");
    }
    if (id == QLatin1String("failed")) {
        if (lines.value(0) == QLatin1String("None"))
            return QStringLiteral("None");
        static const QRegularExpression more(QStringLiteral("^(?:and )?(\\d+) .*not named here"));
        qsizetype n = 0;
        for (const QString &line : lines) {
            const QRegularExpressionMatch m = more.match(line);
            n += m.hasMatch() ? m.captured(1).toInt() : 1;
        }
        return counted(n, QStringLiteral("part"), QStringLiteral("parts"));
    }
    if (id == QLatin1String("errors") || id == QLatin1String("before")) {
        static const QRegularExpression quoted(QStringLiteral("^(\\d\\d:\\d\\d:\\d\\d|--:--:--) "));
        static const QRegularExpression left(QStringLiteral("^(\\d+) left out because"));
        const auto n = std::count_if(lines.cbegin(), lines.cend(), [](const QString &l) { return quoted.match(l).hasMatch(); });
        QString dropped;
        for (const QString &line : lines) {
            if (const QRegularExpressionMatch m = left.match(line); m.hasMatch())
                dropped = QStringLiteral("%1 left out as private").arg(m.captured(1));
        }
        return both(n ? counted(n, QStringLiteral("line"), QStringLiteral("lines")) : dropped.isEmpty() ? QStringLiteral("None") : QString(), dropped);
    }
    return counted(lines.size(), QStringLiteral("line"), QStringLiteral("lines"));
}

} // namespace

ProblemReport::ProblemReport(QObject *parent)
    : Chore(parent)
    , m_program(defaultProgram())
    , m_folder(QDir::homePath())
{
}

QString ProblemReport::defaultProgram()
{
    return QStringLiteral("/usr/bin/inputos-report");
}

bool ProblemReport::available(const QString &program)
{
    return QFileInfo(program).isExecutable();
}

void ProblemReport::setWords(const QString &words)
{
    if (words == m_words)
        return;
    m_words = words;
    Q_EMIT wordsChanged();
}

QVariantList ProblemReport::partList() const
{
    QVariantList list;
    for (const Part &part : m_printed.parts)
        list.append(QVariantMap{{QStringLiteral("id"), part.id},
                                {QStringLiteral("title"), part.title},
                                {QStringLiteral("detail"), part.detail},
                                {QStringLiteral("text"), part.text},
                                {QStringLiteral("kept"), part.kept}});
    return list;
}

int ProblemReport::kept() const
{
    return int(std::count_if(m_printed.parts.cbegin(), m_printed.parts.cend(), [](const Part &p) { return p.kept; }));
}

QString ProblemReport::fileName() const
{
    return m_file.isEmpty() ? QString() : QFileInfo(m_file).fileName();
}

void ProblemReport::check()
{
    // Asked for again while it is open, it stays as the person has it.
    if (!stage().isEmpty())
        return;
    setWords(QString());
    m_printed = {};
    m_problem.clear();
    m_file.clear();
    m_size = 0;
    setStage(QStringLiteral("asking"));
}

void ProblemReport::write()
{
    if (stage() != QLatin1String("asking") && stage() != QLatin1String("failed"))
        return;
    m_problem.clear();
    setStage(QStringLiteral("writing"));
    // Each thing it asks the computer has its own limit; this one is for all.
    run(asPerson(QStringLiteral("exec \"$1\" 2>/dev/null"), {m_program}), 180000, [this](int exitCode, const QString &output) {
        // What was left out before stays out.
        QStringList out;
        for (const Part &part : std::as_const(m_printed.parts)) {
            if (!part.kept)
                out.append(part.id);
        }
        Printed printed = exitCode == 0 ? read(output) : Printed();
        if (printed.parts.isEmpty()) {
            setStage(QStringLiteral("failed"));
            return;
        }
        for (Part &part : printed.parts)
            part.kept = !out.contains(part.id);
        m_printed = printed;
        setStage(QStringLiteral("reading"));
    });
}

void ProblemReport::back()
{
    if (stage() == QLatin1String("writing"))
        stopRunning();
    else if (stage() != QLatin1String("reading") && stage() != QLatin1String("failed"))
        return;
    m_problem.clear();
    setStage(QStringLiteral("asking"));
}

void ProblemReport::readAgain()
{
    if (stage() == QLatin1String("saved"))
        setStage(QStringLiteral("reading"));
}

void ProblemReport::keep(const QString &id, bool kept)
{
    // What was saved is what was read, so a saved one no longer changes.
    if (stage() != QLatin1String("reading"))
        return;
    for (Part &part : m_printed.parts) {
        if (part.id == id && part.kept != kept) {
            part.kept = kept;
            Q_EMIT changed();
            return;
        }
    }
}

// Said, so whoever helps doesn't take it for a part that is missing.
QString ProblemReport::leftOut() const
{
    QStringList out;
    for (const Part &part : m_printed.parts) {
        if (!part.kept)
            out.append(part.title);
    }
    return out.isEmpty() ? QString() : QStringLiteral("Left out by the person: %1.").arg(out.join(QStringLiteral(", ")));
}

QString ProblemReport::text() const
{
    QStringList whole{QStringLiteral("inputOS problem report")};
    if (!m_printed.made.isEmpty())
        whole.append(m_printed.made);
    const QString said = m_words.trimmed();
    whole += {QString(), QStringLiteral("== What happened =="), said.isEmpty() ? QStringLiteral("Nothing was written here.") : said};
    for (const Part &part : m_printed.parts) {
        if (part.kept)
            whole += {QString(), QStringLiteral("== %1 ==").arg(part.title), part.text};
    }
    if (const QString out = leftOut(); !out.isEmpty())
        whole += {QString(), out};
    return whole.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

void ProblemReport::save()
{
    if (stage() != QLatin1String("reading") || (kept() == 0 && m_words.trimmed().isEmpty()))
        return;
    const QByteArray data = text().toUtf8();
    const QString name = QStringLiteral("inputOS report %1").arg(QDate::currentDate().toString(Qt::ISODate));
    const QDir folder(m_folder);
    QByteArray path;
    int file = -1;
    // Always a new file, for this person only, never through a link.
    for (int n = 1; n < 1000; ++n) {
        path = QFile::encodeName(folder.filePath(n == 1 ? name + QStringLiteral(".txt") : QStringLiteral("%1 (%2).txt").arg(name).arg(n)));
        file = ::open(path.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (file >= 0 || errno != EEXIST)
            break;
    }
    int error = file < 0 ? errno : 0;
    if (file >= 0) {
        qsizetype at = 0;
        while (at < data.size()) {
            const ssize_t wrote = ::write(file, data.constData() + at, size_t(data.size() - at));
            if (wrote < 0 && errno == EINTR)
                continue;
            if (wrote <= 0) {
                error = wrote < 0 ? errno : EIO;
                break;
            }
            at += wrote;
        }
        // A full drive can say so only once it has to put the file down.
        if (!error && ::fsync(file) != 0)
            error = errno;
        if (::close(file) != 0 && !error)
            error = errno;
        // Half a report is worse than none.
        if (error)
            ::unlink(path.constData());
    }
    if (error) {
        m_problem = error == ENOSPC || error == EDQUOT ? QStringLiteral("room") : QStringLiteral("other");
        Q_EMIT changed();
        return;
    }
    m_problem.clear();
    m_file = QFile::decodeName(path);
    m_size = data.size();
    setStage(QStringLiteral("saved"));
}

void ProblemReport::showFile()
{
    if (m_file.isEmpty())
        return;
    QDBusMessage ask = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.FileManager1"), QStringLiteral("/org/freedesktop/FileManager1"),
                                                      QStringLiteral("org.freedesktop.FileManager1"), QStringLiteral("ShowItems"));
    ask.setArguments({QStringList{QUrl::fromLocalFile(m_file).toString(QUrl::FullyEncoded)}, QString()});
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(ask), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *answered) {
        const QDBusPendingReply<> reply = *answered;
        answered->deleteLater();
        // No file manager answers to that name: its folder, at least.
        if (reply.isError())
            QProcess::startDetached(QStringLiteral("xdg-open"), {QFileInfo(m_file).path()});
    });
}

ProblemReport::Printed ProblemReport::read(const QString &output)
{
    Printed printed;
    static const QRegularExpression heading(QStringLiteral("^== (.+) ==$"));
    QStringList lines;
    const auto finish = [&printed, &lines] {
        if (printed.parts.isEmpty())
            return;
        while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
            lines.removeLast();
        Part &part = printed.parts.last();
        part.text = lines.join(QLatin1Char('\n'));
        part.detail = about(part.id, lines);
        lines.clear();
    };
    const QStringList all = output.split(QLatin1Char('\n'));
    if (all.value(0) != QLatin1String("inputOS problem report"))
        return printed;
    for (const QString &line : all) {
        if (const QRegularExpressionMatch m = heading.match(line); m.hasMatch()) {
            finish();
            // A part this card has never heard of is shown by its own name,
            // so nothing is in the file that wasn't on the screen.
            Part part{QStringLiteral("other-%1").arg(printed.parts.size()), m.captured(1), QString(), QString()};
            for (const Known &known : KnownParts) {
                // A heading that comes twice is two parts, each with its own tick.
                const bool taken = std::any_of(printed.parts.cbegin(), printed.parts.cend(), [&known](const Part &p) { return p.id == QLatin1String(known.id); });
                if (!taken && part.title == QLatin1String(known.heading)) {
                    part.id = QLatin1String(known.id);
                    part.title = QString::fromUtf8(known.title);
                    break;
                }
            }
            printed.parts.append(part);
        } else if (!printed.parts.isEmpty()) {
            lines.append(line);
        } else if (line.startsWith(QLatin1String("Made "))) {
            printed.made = line;
        }
    }
    finish();
    return printed;
}

} // namespace splitrock
