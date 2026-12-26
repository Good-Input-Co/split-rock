// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/ChangeRunner.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

namespace splitrock::hands {

// The few jobs an agent may do to this account, each with its way back: the
// experiment in tools/agent-trial. Built only with SPLIT_ROCK_HANDS.
//
// Nothing here decides anything. A caller first asks what a change would do,
// in words for the person, then makes exactly that one; the broker lets a
// change through only with the person's yes (docs/BROKER.md § Tools). Every
// change goes through ChangeRunner, so it is written down with its way back
// before it is made, never reaches the administrator, and shows in What
// changed beside every other one.
class Hands : public QObject
{
    Q_OBJECT

public:
    using Reply = std::function<void(const QVariantMap &result)>;

    struct Setup {
        // The settings skills, for the apps that open at sign-in.
        QString skills;
        QString home;
    };

    Hands(ChangeRunner *runner, const Setup &setup, QObject *parent = nullptr);

    // What an area's settings are now, and every name each can be given:
    // look, pointer or startup.
    QVariantMap look(const QString &area) const;
    // The names, sizes and dates of the files in one of the person's folders.
    // Never what is in them, and never a hidden one.
    QVariantMap files(const QString &folder) const;
    // The changes made from here or a card, newest first, with whether each
    // can still be put back.
    QVariantList changes() const;

    // One more look, asked for by a helper the person called in: the last lines
    // a program or service logged, or one settings file. What comes back is
    // shown to the person before it goes anywhere (tools/agent-trial).
    QVariantMap logLines(const QString &name) const;
    QVariantMap settingsFile(const QString &path) const;

    // What a change would do: "what", for the person, or "problem". For files,
    // "seen" stands for exactly the files the words named.
    QVariantMap wouldChange(const QString &area, const QString &name, const QString &value) const;
    QVariantMap wouldMove(const QString &from, const QString &match, const QString &to) const;

    // Makes it: "id", "what" and "checked", or "problem". A move whose files
    // are not the ones seen is not made.
    void change(const QString &area, const QString &name, const QString &value, const Reply &reply);
    void move(const QString &from, const QString &match, const QString &to, const QString &seen, const Reply &reply);
    void putBack(const QString &id, const Reply &reply);

    static constexpr int MostFiles = 100;

private:
    struct Move {
        QString from;
        QString to;
        QStringList names;
        QStringList taken;
        // The folders the move has to make, the outermost first.
        QStringList makes;
        QString problem;
        QString seen() const;
        QString what() const;
    };

    // The folder a person's words name, inside their home and never hidden or
    // reached through a link; empty, with why, otherwise. A folder still to be
    // made is allowed when missing is.
    QString folderFor(const QString &words, bool missing, QString *problem) const;
    // A folder as the person says it: "Documents/Taxes".
    QString said(const QString &path) const;
    Move moveFor(const QString &from, const QString &match, const QString &to) const;
    // The change for a setting, or why there is none.
    ChangeProposal proposalFor(const QString &area, const QString &name, const QString &value, QString *problem) const;
    void make(const ChangeProposal &proposal, const Reply &reply);

    ChangeRunner *m_runner;
    Setup m_setup;
    Reply m_waiting;
};

} // namespace splitrock::hands
