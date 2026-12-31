// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QMap>
#include <QString>
#include <QStringList>

namespace splitrock {

// Packages by the names people know them by, for lists a person reads: Free
// up space's old copies and Check for updates' list. A package's launcher
// gives its name where it has one; a few well-known parts with no launcher
// have one here; the rest are the system's own parts (docs/DECISIONS.md).

// The name of one of our own packages, or empty for any other. It goes before
// its launchers' names: one package can hold several apps, or, as inputOS's
// own does, the entry for another package's app.
QString ownPackageName(const QString &package);

// The icon that goes with that name: a package's launcher's, launchers, unless
// that launcher is only one of its apps or another package's.
QString ownPackageIcon(const QString &package, const QString &launchers);

// The name a package with no launcher is known by, or empty for one of the
// system's own parts.
QString knownPackageName(const QString &package);

// A look's section of "package<TAB>launcher name<TAB>icon" lines, as
// launcherNamesScript() prints them, read into a map of the names, and one of
// the icons.
QMap<QString, QString> readLauncherNames(const QStringList &lines);
QMap<QString, QString> readLauncherIcons(const QStringList &lines);

// Shell, run as the person: reads package names from its input, one a line,
// and prints "package<TAB>name<TAB>icon" for each with a launcher the menu
// shows: a hidden one only opens files, or belongs to the system.
QString launcherNamesScript();

// The name a package is known by: ours, its launcher's, then knownPackageName's;
// empty for one of the system's own parts.
QString packageName(const QString &package, const QMap<QString, QString> &launchers);

} // namespace splitrock
