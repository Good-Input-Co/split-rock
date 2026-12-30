// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Change.h"

#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <optional>

namespace splitrock::agent {

// The few changes the agent can make to this account, each with its way back:
// light and dark, the pointer, what opens at sign-in, the power profile, and
// moving files between the person's own folders. It only reads: it says what
// can be changed and to what, and works out the change with its undo and its
// check. ChangeRunner makes it (ThisComputer.h), so it is written down before
// it is made, never reaches the administrator, and shows in What changed
// beside every other one.
class Changes
{
public:
    struct Setup {
        // The settings skills, for the apps that open at sign-in.
        QString skills;
        QString home;
    };

    // A change worked out, or why there is none.
    struct Worked {
        std::optional<ChangeProposal> change;
        QString refused;
        QString already;
        // Stands for exactly what was seen as it was worked out: the setting's
        // value, or the very files the words named.
        QString seen;
        // Every file a move would take, though its words name only the first
        // few, and the two folders.
        QStringList names;
        QString from;
        QString to;
        // A setting's choices, each with what it is where that is known.
        QVariantMap choices;
        // What is so once it is made, as a person would say it.
        QString so = {};
    };

    explicit Changes(const Setup &setup);

    // The areas this computer has: look, pointer, startup and power.
    QStringList areas() const;
    // What an area's settings are now, and every name each can be given.
    QVariantMap look(const QString &area) const;
    // The names, sizes and dates of the files in one of the person's folders.
    // Never what is in them, and never a hidden one.
    QVariantMap files(const QString &folder) const;
    // The files in the person's usual folders whose names have one of these
    // words in them, by where they are: "Downloads/lease-2026.pdf".
    QVariantMap named(const QStringList &words) const;

    Worked setting(const QString &area, const QString &name, const QString &value) const;
    // but names files to leave, by name, pattern or a word in the name, with a
    // comma between two.
    Worked move(const QString &from, const QString &match, const QString &to, const QString &but = {}) const;

    static constexpr int MostFiles = 100;
    // And listed: a folder is told of whole, as far as anyone has one.
    static constexpr int MostListed = 2000;
    static constexpr int MostNamed = 8;
    static constexpr int NamesInWords = 6;

private:
    // The folder a person's words name, inside their home and never hidden or
    // reached through a link; empty, with why, otherwise. A folder still to be
    // made is allowed when missing is.
    QString folderFor(const QString &words, bool missing, QString *problem) const;
    // A folder as the person says it: "Documents/Taxes".
    QString said(const QString &path) const;

    Setup m_setup;
};

} // namespace splitrock::agent
