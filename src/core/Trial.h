// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDate>
#include <QString>

namespace splitrock::core {

// Shuffle's trial on inputOS, Core's tenth topic (docs/CORE.md § Shuffle
// trial). inputOS keeps it (its keyportal); Core reads what it keeps and
// counts the days itself, so it needs nothing running to be right.

struct TrialLook {
    // A trial, ended or running, is kept on this computer.
    bool known = false;
    // A key's licence that has ended, not a trial: Shuffle stays 30 days more.
    bool licence = false;
    // trial or ended; a key (keyed) or nothing kept reads as not known.
    QString state;
    QDate ends;
    int daysLeft = 0;
    // How often Not now can still put the switch to plain Plasma off a week.
    int putOffLeft = 0;
};

// The status file keyportal writes (/var/lib/inputos/shuffle/status: state=,
// ends=, seen=, what=, put-off-left= lines), read for today. The latest day the computer has seen
// counts when it is later than today, so a clock set back gains nothing.
// clockSet: the network has set the clock since start-up. While it hasn't,
// only the latest day seen counts, so a wrong clock never says the trial is
// over.
TrialLook readTrial(const QString &statusFile, const QDate &today, bool clockSet);

// Whether the network has set the clock since start-up (systemd-timesyncd
// leaves this file when it has).
bool clockSetByNetwork(const QString &mark = QStringLiteral("/run/systemd/timesync/synchronized"));

// How near the end: 0 with more than 14 days left, then 1 (14 days or
// fewer), 2 (3 or fewer), 3 (the last day) and 4 (ended). Each step is news
// once, on the island.
int trialStep(const TrialLook &look);

} // namespace splitrock::core
