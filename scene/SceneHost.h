// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>

// What a scene needs to know of the computer it is on, for
//     import co.goodinput.scene
// Both are read from files already here; nothing is looked up elsewhere.
class SceneHost : public QObject
{
    Q_OBJECT
    // The time zone's own city lies south of the equator, so its seasons are
    // the other way round.
    Q_PROPERTY(bool south READ south NOTIFY changed)
    // The desktop's animations are turned off.
    Q_PROPERTY(bool still READ still NOTIFY changed)

public:
    explicit SceneHost(QObject *parent = nullptr);

    bool south() const { return m_south; }
    bool still() const { return m_still; }

    // Reads both again; a scene asks when its window comes back into use.
    Q_INVOKABLE void refresh();

    // Whether a zone lies south, by the system's own table of zones.
    static bool liesSouth(const QByteArray &zone, const QString &table);
    // Whether the first of these settings files that says anything about
    // animations turns them off.
    static bool animationsOff(const QStringList &files);

Q_SIGNALS:
    void changed();

private:
    bool m_south = false;
    bool m_still = false;
};
