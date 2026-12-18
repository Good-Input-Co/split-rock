// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace splitrock::reg {

// The record: one log of every change the register made and everything
// Protector noticed, for the whole computer (docs/REGISTER.md § The record).
//
// It is a plain file of JSON lines, record.jsonl, in a folder the register
// alone can write. A line is never rewritten or removed: each step of a job
// (asked, refused, started, done, failed) is a line of its own carrying the
// job's id, and a reader folds them together. On inputOS the folder is on a
// compartment of its own that restore points never roll back, so the record
// still says what was done after the system is put back.
class Record
{
public:
    explicit Record(const QString &folder);

    QString folder() const { return m_folder; }
    QString file() const;
    // The record before the last move aside.
    QString older() const;
    // The size at which the record moves aside: two of them are read, so
    // reading the record is bounded too.
    static constexpr qint64 MaxBytes = 16 * 1024 * 1024;

    // A new id for a job or a notice: the time and a counter, so ids sort in
    // the order they were made.
    QString newId(const QDateTime &now = QDateTime::currentDateTimeUtc());

    // Appends one line, stamped with the time; false when it couldn't be
    // written, which stops a job before it changes anything.
    bool write(QJsonObject line, const QDateTime &now = QDateTime::currentDateTimeUtc());

    // Every line since `since`, oldest first, as written.
    QJsonArray lines(const QDateTime &since = {}) const;
    // The lines folded by id: one object a job or notice, its fields the
    // latest each line gave, with "steps" listing each step and its time;
    // newest first.
    QJsonArray entries(const QDateTime &since = {}) const;
    // Only the entries that person may read: their own, and every one about
    // the whole computer (uid -1 or absent). Root reads all.
    static QJsonArray forUser(const QJsonArray &entries, uint uid);

private:
    QString m_folder;
    int m_counter = 0;
};

} // namespace splitrock::reg
