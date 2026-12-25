// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QStandardPaths>
#include <QString>

namespace splitrock {

// Whether Shuffle's Settings is on this computer. While Shuffle is on, KDE's
// System Settings is left out of Search, so a direction names one or the other.
inline bool shuffleSettingsHere()
{
    return !QStandardPaths::findExecutable(QStringLiteral("shuffle-settings")).isEmpty();
}

// A place in Shuffle's Settings, as an answer names it: the page, and what
// the person looks for on it. Both are written out where this is called:
// tests/verify-directions.py reads them there and holds each to the names in
// tests/shuffle-screens.json, which Shuffle's own checks hold to its screens.
inline QString inShuffleSettings(const char *page, const char *part = "")
{
    const QString where = QStringLiteral("Settings (Meta+I), %1").arg(QString::fromUtf8(page));
    return *part ? QStringLiteral("%1, %2").arg(where, QString::fromUtf8(part)) : where;
}

// Where Codex is signed in: Shuffle's Settings, or Split Rock's own where
// Shuffle isn't installed.
inline QString codexSignIn()
{
    return shuffleSettingsHere() ? inShuffleSettings("Search and Ask", "Codex, for bigger fixes")
                                 : QStringLiteral("Split Rock Settings");
}

// Where a person's own account and other people's are.
inline QString accountsPlace()
{
    return shuffleSettingsHere() ? inShuffleSettings("People and accounts") : QStringLiteral("System Settings, Users");
}

} // namespace splitrock
