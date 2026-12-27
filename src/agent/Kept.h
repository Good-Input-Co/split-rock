// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "agent/Computer.h"

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace splitrock::agent {

// One step of a kept job, and how far it came.
struct KeptStep {
    Step step;
    // How it went, or went empty while it hasn't been made.
    Made made;
    // Written down before the step is begun, so a step cut off is known to
    // have been.
    bool begun = false;
    // What was about to run, written down just before it did (Hands::Mark).
    // A step begun with none never ran.
    QString ref;

    bool settled() const { return !made.went.isEmpty(); }
};

// A job as it is written down (docs/AGENT.md § A job that is cut off): the
// person's words, what was looked at, and each step. It holds no yes that
// could be used again: whatever is left is shown and asked about anew.
struct Kept {
    QString key;
    QString words;
    // looking, plan, making or ended.
    QString state = QStringLiteral("looking");
    QDateTime changed;
    QStringList looks;
    // Every step of every plan so far; those of the last plan at the end.
    QList<KeptStep> steps;
    // Whether the person had said yes to the steps still to be made, so that
    // one that differs now can say so. It allows nothing.
    bool agreed = false;
    // How it ended, for a window that wasn't there.
    QVariantMap result;

    QJsonObject toJson() const;
    static Kept fromJson(const QJsonObject &object);
};

// The jobs kept in the person's own data folder, one file each, which only
// they can read. A file is written whole or not at all.
class KeptJobs
{
public:
    // One nobody came back to is let go after this.
    static constexpr int Days = 14;

    explicit KeptJobs(const QString &folder = defaultFolder());
    static QString defaultFolder();
    static QString newKey();

    bool save(Kept &job) const;
    void drop(const QString &key) const;
    // The newest first, without any that are too old.
    QList<Kept> all() const;

private:
    QString pathOf(const QString &key) const;

    QString m_folder;
};

} // namespace splitrock::agent
