// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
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

    // One part of a drawing kept as a file, as one season has it: what the
    // file's <g id="..."> of that name holds, for Drawn to paint. A colour of
    // the day is written var(--name) there, as Day.js names it. A shape of
    // class winter, spring, summer or autumn is there in that season alone,
    // and one of class thawed in every season but winter.
    Q_INVOKABLE QString part(const QString &file, const QString &name, const QString &season);
    // Whether the file has such a part.
    Q_INVOKABLE bool holds(const QString &file, const QString &name);

    // Whether a zone lies south, by the system's own table of zones.
    static bool liesSouth(const QByteArray &zone, const QString &table);
    // Whether the first of these settings files that says anything about
    // animations turns them off.
    static bool animationsOff(const QStringList &files);

Q_SIGNALS:
    void changed();

private:
    const QString &text(const QString &file);
    QHash<QString, QString> m_files;
    bool m_south = false;
    bool m_still = false;
};
