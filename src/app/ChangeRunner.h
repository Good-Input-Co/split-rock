// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Appearance.h"
#include "app/Change.h"

#include <QDateTime>
#include <QObject>

#include <functional>
#include <optional>

class QProcess;

namespace splitrock {

// Makes a change the person approved on the Do it card, and puts it back.
//
// Split Rock runs the change itself, outside the assistant's fence, as the
// person and never as the administrator (docs/DECISIONS.md, No card runs a
// command as the administrator): a proposal that reaches for the administrator
// is refused, and the change runs where sudo, pkexec and the system bus can't
// lift it. Changes to the system are made by Split Rock's own Helpers instead.
// The person's own files the change names are copied aside first. Each change
// is kept, with how to undo it, in a folder of its own.
class ChangeRunner : public QObject
{
    Q_OBJECT

public:
    struct Copy {
        QString original;
        QString copy;
        // The original did not exist, so Undo removes it.
        bool absent = false;
        // The original just after the change: its SHA-256, "-" when there
        // was none, or empty in a record from before this was kept. Undo
        // leaves a file that has changed since alone.
        QString after;
    };

    struct Record {
        QString id;
        QDateTime made;
        ChangeProposal proposal;
        // making, done, failed, undone or undoFailed.
        QString status;
        int exitCode = -1;
        QString output;
        // What the proposal's check read back after the change.
        QString checked;
        // The snapshot pair taken around a system change, from before cards
        // stopped making them, or -1.
        int pre = -1;
        int post = -1;
        QList<Copy> copies;
        QDateTime undone;

        // How Undo would put it back, in plain words, or empty when it can't.
        QString undoWay() const;
        bool canUndo() const { return !undoWay().isEmpty() && (status == QLatin1String("done") || status == QLatin1String("failed")); }
        QJsonObject toJson() const;
        static Record fromJson(const QJsonObject &object);
    };

    // store: the folder each change is kept in, one folder a change.
    explicit ChangeRunner(const QString &store = defaultStore(), QObject *parent = nullptr);
    ~ChangeRunner() override;

    static QString defaultStore();
    // What tells the running desktop to read again the settings a change
    // writes, run after the change and after Undo; empty when none is known.
    static QString reloadFor(const ChangeProposal &change);
    // The proposal with the undo and check Split Rock knows for it: a change
    // to the desktop's look is undone by putting the look of now back as a
    // whole, live, whatever way back the assistant gave.
    static ChangeProposal withKnownUndo(const ChangeProposal &change, const Appearance &now);
    // The command with the yes already given to package tools that would
    // stop to ask it: the person said yes on the card, and no one is there to
    // answer a question in the middle of the change. pacman's installs,
    // removals and upgrades get --noconfirm, Flatpak's -y --noninteractive.
    static QString unattended(const QString &command);

    // What a change, its undo and its check run inside: bubblewrap at bwrap,
    // with no way to gain rights, and the system bus hidden, or replaced by
    // systemBus, a filtered one. Empty when bwrap is, and then nothing is made.
    static QStringList guard(const QString &bwrap, const QString &systemBus);
    static QString bubblewrap();
    // The system services the filtered system bus reaches.
    static QStringList systemServices();

    // The program that asks the system's password prompt, for putting back
    // an old system change's snapshots; tests replace it.
    void setElevate(const QStringList &program) { m_elevate = program; }
    // The program that holds the administrator's jobs (app/Admin.h).
    void setAdmin(const QStringList &program) { m_admin = program; }
    // The register's client, and the jobs it carries, as Chore::setRegister:
    // tests give a stand-in and the list; otherwise the installed client and
    // the list the running register gives.
    void setRegister(const QStringList &client, const QStringList &carries)
    {
        m_register = client;
        m_carries = carries;
        m_askRegister = false;
    }
    // How long a change may run before it is stopped. For one that moves
    // files, how long it may stand still.
    void setTimeLimit(int milliseconds) { m_timeLimit = milliseconds; }
    // Where its records are, for another runner that adds to them.
    QString store() const { return m_store; }

    bool busy() const { return m_process != nullptr || m_finishing; }
    // Starts making the change; made() follows. before is given the record
    // once the person's files are copied and before anything runs, to write
    // the change down; when it returns false nothing is made. Empty when
    // nothing was started.
    QString make(const ChangeProposal &change, const std::function<bool(const Record &)> &before = {});
    // Starts putting a change back; undone() follows. False, with why, when it
    // can't be.
    bool undo(const QString &id, QString *error = nullptr);

    // Calls then once nothing a change started is running any more. When this
    // program is killed, the change's shell goes with it, but the one command
    // it was on, such as the move of a large file, can still be finishing. It
    // is waited for, and stopped once it has stood still for a while. A copy
    // that is still growing isn't. The unfinished copy of a file is cleared.
    // A change being put back is asked for apart: what it started when it was made, such as a
    // window it opened, isn't part of that and is left alone.
    void whenOver(const QString &id, bool puttingBack, const std::function<void()> &then);
    // How long it may stand still, for tests.
    void setPatience(int milliseconds) { m_patience = milliseconds; }

    // Settles a change that was cut off while it was being made, once its
    // maker has looked at what is there: done, or stopped partway. Nothing of
    // it runs again but the desktop's reload and its check. The record then
    // has its way back, and shows like any other. settled is given it, or
    // nothing where there is no such change to settle.
    void settle(const QString &id, bool done, const std::function<void(const std::optional<Record> &)> &settled);

    QList<Record> records() const;
    std::optional<Record> record(const QString &id) const;

Q_SIGNALS:
    void made(const splitrock::ChangeRunner::Record &record);
    void undone(const splitrock::ChangeRunner::Record &record);

private:
    // Written whole or not at all; false when it couldn't be.
    bool save(const Record &record) const;
    // Puts the person's files back from the copies made before the change.
    // A file is first kept aside in the change's folder, so Undo never
    // loses one, and one changed since the change is left as it is. False,
    // with why, when any file wasn't put back.
    bool putBackCopies(const Record &record, QString *why) const;
    // The command run inside the guard, or empty when it can't be.
    QStringList guarded(const QString &command);
    // The filtered system bus's socket, started for a change and stopped once
    // it and its check are done; empty when there is no system bus to filter.
    QString startSystemBus();
    void stopSystemBus();
    // mark is what everything it starts is marked with, for a change or its
    // way back. halves are the unfinished copies it may leave.
    void run(const QStringList &program, int timeLimit, std::function<void(int exitCode, const QString &output)> done, const QString &mark = {},
             const QStringList &halves = {});
    // Runs the desktop's reload, then the check, as the person, and hands
    // on the check's output.
    void afterChange(const ChangeProposal &change, bool withCheck, std::function<void(const QString &checked)> done);

    QString m_store;
    QStringList m_elevate{QStringLiteral("pkexec")};
    QStringList m_admin;
    QStringList m_register;
    QStringList m_carries;
    bool m_askRegister = true;
    QString m_bwrap;
    QProcess *m_proxy = nullptr;
    QString m_proxySocket;
    int m_timeLimit = 120000;
    int m_patience = 20000;
    QProcess *m_process = nullptr;
    // The change's own command is done, and the desktop's reload or the check
    // is still running.
    bool m_finishing = false;
};

} // namespace splitrock
