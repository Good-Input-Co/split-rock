// SPDX-License-Identifier: GPL-2.0-or-later
#include "ask/CodexPackage.h"

#include "app/SpaceCleanup.h"

#include <QProcess>
#include <QRegularExpression>
#include <QTimer>

namespace splitrock::ask {

namespace {

// pacman -Sp lists what installing it would bring: the package itself and
// each part it needs that isn't installed yet. Neither reads nor writes
// anything of the administrator's.
const QString LookScript = QStringLiteral(R"SH(export LANG=C LC_ALL=C
command -v pacman >/dev/null 2>&1 || exit 0
targets=$(pacman -Sp --print-format '%r/%n' -- "$1" 2>/dev/null) || exit 0
[ -n "$targets" ] || exit 0
pacman -Si -- $targets 2>/dev/null | grep -E '^(Name|Download Size|Installed Size) '
)SH");

// A size as pacman prints it, in KB; -1 when unreadable.
qint64 kbOf(const QString &text)
{
    static const QRegularExpression bytes(QStringLiteral(R"(^[\d.]+\s*B$)"));
    if (bytes.match(text.trimmed()).hasMatch())
        return 0;
    return SpaceCleanup::readSize(text);
}

} // namespace

CodexPackage::CodexPackage(QObject *parent)
    : QObject(parent)
    , m_script(LookScript)
{
}

QString CodexPackage::script()
{
    return LookScript;
}

CodexPackage::Sizes CodexPackage::read(const QString &output)
{
    Sizes sizes;
    qint64 download = 0;
    qint64 installed = 0;
    bool known = true;
    for (const QString &raw : output.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        const qsizetype colon = line.indexOf(QLatin1Char(':'));
        if (colon < 0)
            continue;
        const QString key = line.left(colon).trimmed();
        const QString value = line.mid(colon + 1).trimmed();
        if (key == QLatin1String("Name")) {
            if (value == QLatin1String(Name))
                sizes.found = true;
            continue;
        }
        const bool isDownload = key == QLatin1String("Download Size");
        if (!isDownload && key != QLatin1String("Installed Size"))
            continue;
        const qint64 kb = kbOf(value);
        if (kb < 0) {
            known = false;
            continue;
        }
        (isDownload ? download : installed) += kb;
    }
    if (sizes.found && known) {
        sizes.downloadKb = download;
        sizes.installedKb = installed;
    }
    return sizes;
}

void CodexPackage::look()
{
    if (m_looking)
        return;
    m_looking = true;
    auto *process = new QProcess(this);
    process->setProcessChannelMode(QProcess::SeparateChannels);
    const auto done = [this, process](const QString &output) {
        process->deleteLater();
        m_looking = false;
        m_looked = true;
        m_sizes = read(output);
        Q_EMIT changed();
    };
    connect(process, &QProcess::finished, this,
            [process, done](int, QProcess::ExitStatus) { done(QString::fromUtf8(process->readAllStandardOutput())); });
    connect(process, &QProcess::errorOccurred, this, [done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            done(QString());
    });
    // The lists are read in a moment; a look that hangs says nothing.
    QTimer::singleShot(30000, process, [process] { process->kill(); });
    process->start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), m_script, QStringLiteral("codex"), QLatin1String(Name)});
}

} // namespace splitrock::ask
