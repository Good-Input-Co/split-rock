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

// Whether something came over whole and is still here, by the records
// split-rock-bring keeps in this folder: not what was stopped halfway, waits
// for a sign-in or was taken back out.
bool thingsCameOver(const QString &records);

// What a card doesn't open over: the desktop being set up, or Shuffle's start
// page, which may stay open for days.
enum class Welcome { None, StartPage, SettingUp };

// What a program running for the person is, by its command line: Shuffle's Set
// up or start page, or Plasma's own welcome. Set up becomes the start page in
// the same window; startPageReached says that it has.
Welcome welcomeOf(const QStringList &commandLine, bool startPageReached);

} // namespace splitrock::core
