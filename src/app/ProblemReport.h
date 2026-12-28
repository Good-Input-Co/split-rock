// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Chore.h"

#include <QList>
#include <QVariantList>

namespace splitrock {

// Report a problem: what the person says went wrong, with what the computer
// knows beside it, in one plain text file for them to read and hand to
// whoever helps (docs/REPORT.md). The computer's part comes from
// inputos-report, which runs as the person, only reads, and has already taken
// names and addresses out. The person reads all of it, leaves out what they
// like, and the file saved is made from the very text they read. Nothing is
// sent.
//
// Its stages: asking, writing, reading, failed and saved.
class ProblemReport : public Chore
{
    Q_OBJECT
    // What the person says happened, as they typed it.
    Q_PROPERTY(QString words READ words WRITE setWords NOTIFY wordsChanged)
    // Each: id, title, detail (what it holds, in a line), text and kept.
    Q_PROPERTY(QVariantList parts READ partList NOTIFY changed)
    Q_PROPERTY(int kept READ kept NOTIFY changed)
    // The file's lines that are in no part, word for word: when it was made,
    // and what was left out.
    Q_PROPERTY(QString made READ made NOTIFY changed)
    Q_PROPERTY(QString leftOut READ leftOut NOTIFY changed)
    // Why the file couldn't be saved: room, or other; empty otherwise.
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    // The file saved, by its name, and its size in bytes.
    Q_PROPERTY(QString fileName READ fileName NOTIFY changed)
    Q_PROPERTY(qint64 fileSize READ fileSize NOTIFY changed)
    // Whether this computer has the program that writes one.
    Q_PROPERTY(bool here READ here CONSTANT)

public:
    // One part of what the computer adds.
    struct Part {
        QString id; ///< pc, system, drives, updates, failed, errors, or other-N.
        QString title;
        QString detail;
        QString text;
        bool kept = true;
    };
    // What inputos-report printed: the lines before its first part, and the
    // parts. No parts when it isn't a report.
    struct Printed {
        QString made; ///< "Made 2026-12-26 05:20. Times are in UTC."
        QList<Part> parts;
    };

    explicit ProblemReport(QObject *parent = nullptr);

    // Reading and writing change nothing, so the card always closes.
    bool busy() const override { return false; }
    QString words() const { return m_words; }
    void setWords(const QString &words);
    QVariantList partList() const;
    QList<Part> parts() const { return m_printed.parts; }
    int kept() const;
    QString made() const { return m_printed.made; }
    QString leftOut() const;
    QString problem() const { return m_problem; }
    QString fileName() const;
    qint64 fileSize() const { return m_size; }
    bool here() const { return available(m_program); }
    // Where inputos-report is, on a computer that has it.
    static QString defaultProgram();
    static bool available(const QString &program = defaultProgram());

    // Opens the card on its question, with nothing left from the last one.
    Q_INVOKABLE void check();
    // Has the computer write its part.
    Q_INVOKABLE void write();
    // Back to the question, stopping what is being written.
    Q_INVOKABLE void back();
    // From the saved file back to what it holds.
    Q_INVOKABLE void readAgain();
    Q_INVOKABLE void keep(const QString &id, bool kept);
    // Everything that is saved or copied, as it stands.
    Q_INVOKABLE QString text() const;
    // Writes it as a new file in the person's home folder.
    Q_INVOKABLE void save();
    // The file, picked out in the file manager.
    Q_INVOKABLE void showFile();

    static Printed read(const QString &output);

    void setProgram(const QString &program) { m_program = program; }
    void setFolder(const QString &folder) { m_folder = folder; }

Q_SIGNALS:
    void wordsChanged();

private:
    QString m_program;
    QString m_folder;
    QString m_words;
    Printed m_printed;
    QString m_problem;
    QString m_file;
    qint64 m_size = 0;
};

} // namespace splitrock
