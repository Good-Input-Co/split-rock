// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "settings/SettingsFile.h"

#include <QSettings>
#include <QString>
#include <QtGlobal>

namespace splitrock::core {

// The person's Notice setting, how readily Core speaks: [General] Notice in
// split-rock-corerc, from 0 (Less) to 100 (More), 50 by default; the words
// quiet and eager are 0 and 100. Header-only, so the Health check reads the
// same marks as Core without linking Core.
inline int noticeLevel(const QString &settingsFile)
{
    const QString word = QSettings(soundSettings(settingsFile), QSettings::IniFormat)
                             .value(QStringLiteral("Notice"), 50).toString().trimmed();
    if (word == QLatin1String("quiet"))
        return 0;
    if (word == QLatin1String("eager"))
        return 100;
    bool number = false;
    const double level = word.toDouble(&number);
    return number ? qBound(0, qRound(level), 100) : 50;
}

// A mark along the Notice slider: the value at 0 (Less), 50 (the default) and
// 100 (More), and straight lines between.
inline int noticeMark(int level, int less, int balanced, int more)
{
    if (level <= 50)
        return qRound(less + (balanced - less) * level / 50.0);
    return qRound(balanced + (more - balanced) * (level - 50) / 50.0);
}

// How little free space Core says something at, in GB: [Storage] WarnBelow in
// split-rock-corerc, 50 by default. Zero stands for a person who hasn't chosen.
constexpr int StorageWarnBelow = 50;

inline int storageWarnBelow(const QString &settingsFile)
{
    const int chosen = QSettings(soundSettings(settingsFile), QSettings::IniFormat)
                           .value(QStringLiteral("Storage/WarnBelow"), 0).toInt();
    return chosen > 0 ? qMin(chosen, 10000) : 0;
}

// How near the drive is to full, from 0 to 100, as Core counts it: 75 where it
// first speaks, whatever the drive's size. A percentage of the drive alone would
// call 72 GB free of 298 GB nearly full. So a drive counts as no larger than
// four times the free space it speaks at. By default a smaller drive counts as
// its own size, and Core speaks once a quarter of it is left.
inline int storageScore(qint64 totalKb, qint64 freeKb, int warnBelow)
{
    constexpr qint64 Gb = 1024 * 1024;
    if (totalKb <= 0)
        return 0;
    const qint64 most = qint64(warnBelow > 0 ? warnBelow : StorageWarnBelow) * 4 * Gb;
    const qint64 counted = warnBelow > 0 ? most : qMin(totalKb, most);
    const qint64 used = qMax<qint64>(0, counted - qMax<qint64>(0, freeKb));
    return int(used * 100 / counted);
}

} // namespace splitrock::core
