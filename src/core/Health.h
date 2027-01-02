// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/Storage.h"

#include <QDateTime>
#include <QList>
#include <QString>
#include <QVariantMap>

namespace splitrock::core {

// Health, Core's third topic (docs/CORE.md): the problems the Health check
// finds, looked for once a week with `split-rock --health-facts`, which runs
// the card's own look and only reads. Space, updates, old copies of
// updates and backups are not Core's to speak of here, since Storage, Updates and
// Backup do, but they count, so Core and the Health check always give the same number. A look the
// Health check itself makes comes to Core as well.

struct HealthProblem {
    QString id;
    QString title;
    QString detail;
    // What starts a program that is gone and Health check can turn off, by its
    // file's name, or empty.
    QString entry;
};

// One look.
struct HealthLook {
    QDateTime at;
    // False when the look failed: the last fact stands.
    bool known = false;
    QList<HealthProblem> problems;
    // The rest of what the Health check counts as something to look at.
    QList<HealthProblem> others;
};

// What a surface lists for one thing to look at: its id, title and detail,
// whether it is a problem, the Helper that opens for it, and, the entry
// it can turn off (Core::turnOff).
QList<QVariantMap> itemsToLookAt(const HealthLook &look);

struct HealthFact {
    bool known = false;
    int problems = 0;
    // Everything to look at, the problems with it: the Health check's number.
    int toLookAt = 0;
    // The drive reports it is failing: the one problem that can lose files.
    bool driveFailing = false;
    Level level = Level::Quiet;
    // "3 to look at", "All good"
    QString line;
    // The first problem's own words, or the first other thing's, or "Nothing needs a look"
    QString detail;
};

// The fact a look gives: the ticker for any problem, the island only for a
// failing drive.
HealthFact judge(const HealthLook &look);

// What `split-rock --health-facts` printed, one item to a line: its state
// (good, look or problem), id, title and detail, separated by tabs, and
// after another the entry Health check can turn off. What is good is left out.
HealthLook readHealthFacts(const QString &output, const QDateTime &at);

// How often Core looks.
constexpr int HealthEveryDays = 7;
// A person who opens what Core sees reads a look no older than this.
constexpr int HealthReadMinutes = 15;

} // namespace splitrock::core
