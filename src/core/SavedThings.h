// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>
#include <QStringList>

namespace splitrock::core {

// Someone's things on the USB drive an install saved them to before it erased
// the old system (docs/CORE.md § Saved things). The installer notes which
// drive that is; no other drive is ever looked into for this.

struct SavedThings {
    // The file system's own number, as UDisks says it. Empty when nothing
    // waits: no note, another person's, or brought over already.
    QString drive;
    // The person said Not now since.
    bool later = false;

    bool amongst(const QStringList &filesystems) const
    {
        return !drive.isEmpty() && filesystems.contains(drive, Qt::CaseInsensitive);
    }
};

// The installer's note, and the person's answer to it, which
// split-rock-bring keeps.
SavedThings readSavedThings(const QString &note, const QString &answer, const QString &person);

// Whether a program running for the person, by its command line, is setting
// the desktop up or welcoming them to it: Shuffle's Set up and its first start
// page, or Plasma's own welcome. A card doesn't open over those.
bool isWelcome(const QStringList &commandLine);

} // namespace splitrock::core
