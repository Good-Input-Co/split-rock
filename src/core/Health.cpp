// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/Health.h"

#include <QHash>
#include <QStringList>

namespace splitrock::core {

namespace {

// Storage and Updates are their own topics.
bool othersSpeakFor(const QString &id)
{
    return id == QLatin1String("space") || id == QLatin1String("updates") || id == QLatin1String("pkgcache");
}

} // namespace

HealthFact judge(const HealthLook &look)
{
    HealthFact fact;
    if (!look.known)
        return fact;
    fact.known = true;
    fact.problems = int(look.problems.size());
    fact.toLookAt = fact.problems + int(look.others.size());
    for (const HealthProblem &problem : look.problems)
        fact.driveFailing = fact.driveFailing || problem.id == QLatin1String("drive");
    fact.level = fact.driveFailing ? Level::Island : fact.problems > 0 ? Level::Ticker : Level::Quiet;
    if (fact.toLookAt == 0) {
        fact.line = QStringLiteral("All good");
        fact.detail = QStringLiteral("Nothing needs a look");
    } else {
        fact.line = QStringLiteral("%1 to look at").arg(fact.toLookAt);
        // The drive first, since it is the one that can lose files.
        const HealthProblem *first = look.problems.isEmpty() ? &look.others.first() : &look.problems.first();
        for (const HealthProblem &problem : look.problems) {
            if (problem.id == QLatin1String("drive"))
                first = &problem;
        }
        fact.detail = first->title + QStringLiteral(": ") + first->detail;
    }
    return fact;
}

QList<QVariantMap> itemsToLookAt(const HealthLook &look)
{
    static const QHash<QString, QString> helpers{
        {QStringLiteral("pkgcache"), QStringLiteral("space")},
        {QStringLiteral("space"), QStringLiteral("space")},
        {QStringLiteral("updates"), QStringLiteral("update")},
        {QStringLiteral("downloads"), QStringLiteral("tidy")},
    };
    QList<QVariantMap> list;
    const auto add = [&list](const QList<HealthProblem> &from, bool problem) {
        for (const HealthProblem &item : from) {
            list.append({{QStringLiteral("id"), item.id},
                         {QStringLiteral("title"), item.title},
                         {QStringLiteral("detail"), item.detail},
                         {QStringLiteral("problem"), problem},
                         {QStringLiteral("helper"), helpers.value(item.id, QStringLiteral("health"))},
                         {QStringLiteral("button"), item.then.isEmpty() ? QString() : QStringLiteral("Turn it off")},
                         {QStringLiteral("query"), item.then}});
        }
    };
    add(look.problems, true);
    add(look.others, false);
    return list;
}

HealthLook readHealthFacts(const QString &output, const QDateTime &at)
{
    HealthLook look;
    look.at = at;
    look.known = true;
    for (const QString &line : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QStringList cells = line.split(QLatin1Char('\t'));
        if (cells.size() != 4 && cells.size() != 5)
            continue;
        const bool problem = cells.at(0) == QLatin1String("problem");
        if (!problem && cells.at(0) != QLatin1String("look"))
            continue;
        (problem && !othersSpeakFor(cells.at(1)) ? look.problems : look.others).append({cells.at(1), cells.at(2), cells.at(3),
             cells.value(4) == QLatin1String("start-off") ? cells.at(4) : QString()});
    }
    return look;
}

} // namespace splitrock::core
