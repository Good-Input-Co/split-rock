// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace splitrock::reg {

// The jobs the register runs, by name: the Helpers' administrator jobs, which
// it runs through split-rock-admin as before, and Protector's own, which it
// does itself (docs/REGISTER.md § Jobs). A name not here is refused before
// anything else is looked at.
struct Job {
    QString name;
    // The polkit action the caller must be allowed, whose message is the
    // password prompt's words.
    QString action;
    // What it does, in the words the record and What changed use.
    QString title;
    // Reads only: it may run beside a change, and is not written in the
    // record.
    bool readOnly = false;
    // Done by the register itself, not by split-rock-admin.
    bool own = false;
    // Changes nothing: only its line in the record, which the person's own
    // Helper asks for once the thing is done.
    bool note = false;
    // A change to the person's own files only: recorded, but it neither
    // waits for nor holds the system's one change at a time, so nothing
    // the person runs can hold an update up through it.
    bool apart = false;
};

const QList<Job> &jobs();
// The job by its name, or nullptr.
const Job *findJob(const QString &name);

// Whether a note's arguments are ones it takes.
bool noteTakes(const Job &job, const QStringList &arguments);

// The title for one run: "Install firefox", "Update", from the job's own
// title and its checked arguments.
// A restore point is promised only where the computer takes them.
QString titleFor(const Job &job, const QStringList &arguments, bool takesPoints = true);

} // namespace splitrock::reg
