// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/Trial.h"

#include <QFile>
#include <QHash>

namespace splitrock::core {

TrialLook readTrial(const QString &statusFile, const QDate &today, bool clockSet)
{
    TrialLook look;
    QFile file(statusFile);
    if (!file.open(QIODevice::ReadOnly))
        return look;
    QHash<QString, QString> values;
    const auto lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const int at = line.indexOf(QLatin1Char('='));
        if (at > 0)
            values.insert(line.left(at).trimmed(), line.mid(at + 1).trimmed());
    }
    const QString state = values.value(QStringLiteral("state"));
    if (state != QLatin1String("trial") && state != QLatin1String("ending") && state != QLatin1String("ended"))
        return look;
    const QDate ends = QDate::fromString(values.value(QStringLiteral("ends")), Qt::ISODate);
    if (!ends.isValid())
        return look;
    QDate now = today;
    const QDate seen = QDate::fromString(values.value(QStringLiteral("seen")), Qt::ISODate);
    if (seen.isValid() && (!clockSet || seen > now))
        now = seen;
    look.known = true;
    look.licence = values.value(QStringLiteral("what")) == QLatin1String("licence");
    look.putOffLeft = qBound(0, values.value(QStringLiteral("put-off-left")).toInt(), 9);
    look.ends = ends;
    look.daysLeft = int(qMax<qint64>(0, now.daysTo(ends)));
    look.state = state == QLatin1String("ended") || look.daysLeft == 0 ? QStringLiteral("ended") : QStringLiteral("trial");
    return look;
}

bool clockSetByNetwork(const QString &mark)
{
    return QFile::exists(mark);
}

int trialStep(const TrialLook &look)
{
    if (!look.known)
        return 0;
    if (look.state == QLatin1String("ended"))
        return 4;
    if (look.daysLeft <= 1)
        return 3;
    if (look.daysLeft <= 3)
        return 2;
    if (look.daysLeft <= 14)
        return 1;
    return 0;
}

} // namespace splitrock::core
