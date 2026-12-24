// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QString>

namespace splitrock::ask {

// What adding Codex costs, read from the package lists where Codex isn't
// installed (docs/ASK.md, Codex): its package and whatever it brings that this
// computer doesn't have yet, such as Node.js. Only reads; installing is
// Install an app's, after the person's yes.
class CodexPackage : public QObject
{
    Q_OBJECT

public:
    // The package Shuffle lists Codex under, as an optional part.
    static constexpr char Name[] = "split-rock-codex";

    struct Sizes {
        // The lists have the package, so Install an app can add it.
        bool found = false;
        // What the download costs, and what it takes on disk once installed,
        // in KB; -1 when not known.
        qint64 downloadKb = -1;
        qint64 installedKb = -1;
    };

    explicit CodexPackage(QObject *parent = nullptr);

    // Looks once; a look already under way is not started again.
    void look();
    bool looked() const { return m_looked; }
    Sizes sizes() const { return m_sizes; }

    // What the look printed: pacman -Si's Name, Download Size and Installed
    // Size lines for each package the install would bring.
    static Sizes read(const QString &output);
    static QString script();
    // Tests run a /bin/sh script of their own.
    void setScript(const QString &script) { m_script = script; }

Q_SIGNALS:
    void changed();

private:
    QString m_script;
    Sizes m_sizes;
    bool m_looked = false;
    bool m_looking = false;
};

} // namespace splitrock::ask
