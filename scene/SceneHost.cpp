// SPDX-License-Identifier: GPL-2.0-or-later
#include "SceneHost.h"

#include <QCoreApplication>
#include <QFile>
#include <QStandardPaths>
#include <QTimeZone>
#include <qqml.h>

SceneHost::SceneHost(QObject *parent)
    : QObject(parent)
{
    refresh();
}

void SceneHost::refresh()
{
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    // The person's own setting, then their Global Theme's, then the system's.
    QStringList files{config + QStringLiteral("/kdeglobals"), config + QStringLiteral("/kdedefaults/kdeglobals")};
    for (const QString &found : QStandardPaths::locateAll(QStandardPaths::GenericConfigLocation, QStringLiteral("kdeglobals"))) {
        if (!files.contains(found))
            files.append(found);
    }
    const bool still = animationsOff(files);
    const bool south = liesSouth(QTimeZone::systemTimeZoneId(), QStringLiteral("/usr/share/zoneinfo/zone1970.tab"));
    if (still == m_still && south == m_south)
        return;
    m_still = still;
    m_south = south;
    Q_EMIT changed();
}

bool SceneHost::liesSouth(const QByteArray &zone, const QString &table)
{
    QFile file(table);
    if (zone.isEmpty() || !file.open(QIODevice::ReadOnly))
        return false;
    // Countries, coordinates such as -3352+15113, zone, notes; by tabs.
    while (!file.atEnd()) {
        const QList<QByteArray> fields = file.readLine().trimmed().split('\t');
        if (fields.size() > 2 && fields.at(2) == zone)
            return fields.at(1).startsWith('-');
    }
    return false;
}

bool SceneHost::animationsOff(const QStringList &files)
{
    for (const QString &path : files) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        bool inGroup = false;
        while (!file.atEnd()) {
            const QByteArray line = file.readLine().trimmed();
            if (line.startsWith('['))
                inGroup = line == "[KDE]";
            else if (inGroup && line.startsWith("AnimationDurationFactor")) {
                bool isNumber = false;
                const double factor = line.mid(line.indexOf('=') + 1).trimmed().toDouble(&isNumber);
                if (isNumber)
                    return factor <= 0;
            }
        }
    }
    return false;
}

static void registerSceneHost()
{
    qmlRegisterSingletonType<SceneHost>("co.goodinput.scene", 1, 0, "SceneHost",
                                        [](QQmlEngine *, QJSEngine *) -> QObject * { return new SceneHost; });
}
Q_COREAPP_STARTUP_FUNCTION(registerSceneHost)
