// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDateTime>
#include <QJsonArray>
#include <QList>
#include <QString>
#include <QStringList>

namespace splitrock::reg {

// The hourly copies of the homes, as inputOS's installer sets them up
// (snapper's "home" config: a read-only copy of /home every hour, 24 hourly
// and 7 daily kept), and bringing one file back from them
// (docs/REGISTER.md § Bringing a file back).
//
// Each person sees and brings back only their own: every folder on the way
// and the file itself must be theirs, no link is followed, and the copy is
// written as them, next to the file it was, never over anything.

struct HomeCopy {
    int number = 0;
    QDateTime time;
};

// The copies under SNAPSHOTS (the copied folder's .snapshots) that hold HOME, a home's
// path below the copied folder ("pat" for a home at COPIED/pat), newest first.
QList<HomeCopy> homeCopies(const QString &snapshots, const QString &home);

// One folder of a copy, FOLDER relative to the home ("" for the home
// itself): each entry the person owns, as {name, folder, size, time}, folders
// first; at most 2000. Empty, with why set, when it can't be looked in.
QJsonArray lookInCopy(const QString &snapshots, int number, const QString &home, const QString &folder, uint uid,
                      QString *why);

// Whether a path the person gave, relative to their home, is one to use:
// no empty, "." or ".." part, no leading slash, at most 4096 characters.
bool isHomePath(const QString &path);

// Brings FILE (relative to the home) back from copy NUMBER: as the person,
// into the same folder of their home today (made again if it went), under
// its own name if nothing has it now, else "name (copy from 22 Dec 10:00).ext".
// Run as the administrator in its own process, it reads the copy, then
// becomes the person before writing anything. Gives the path it wrote.
int bringBack(const QString &snapshots, int number, const QString &home, const QString &homePath, const QString &file,
              uint uid, uint gid, QString *wrote, QString *why);

} // namespace splitrock::reg
