// SPDX-License-Identifier: GPL-2.0-or-later
#include "register/Record.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonDocument>

namespace splitrock::reg {

Record::Record(const QString &folder)
    : m_folder(folder)
{
}

QString Record::file() const
{
    return m_folder + QStringLiteral("/record.jsonl");
}

QString Record::newId(const QDateTime &now)
{
    return now.toUTC().toString(QStringLiteral("yyyyMMdd-HHmmss")) + QStringLiteral("-%1").arg(++m_counter, 4, 10, QLatin1Char('0'));
}

bool Record::write(QJsonObject line, const QDateTime &now)
{
    if (!QDir().mkpath(m_folder))
        return false;
    line.insert(QStringLiteral("time"), now.toUTC().toString(Qt::ISODate));
    QFile out(file());
    if (!out.open(QIODevice::WriteOnly | QIODevice::Append))
        return false;
    // Readable by everyone on the computer, as the package manager's own log
    // is; nothing secret is ever written here.
    out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    const QByteArray bytes = QJsonDocument(line).toJson(QJsonDocument::Compact) + '\n';
    if (out.write(bytes) != bytes.size())
        return false;
    return out.flush();
}

QJsonArray Record::lines(const QDateTime &since) const
{
    QJsonArray found;
    QFile in(file());
    if (!in.open(QIODevice::ReadOnly))
        return found;
    while (!in.atEnd()) {
        const QByteArray raw = in.readLine().trimmed();
        if (raw.isEmpty())
            continue;
        const QJsonObject line = QJsonDocument::fromJson(raw).object();
        if (line.isEmpty())
            continue;
        if (since.isValid() && QDateTime::fromString(line.value(QStringLiteral("time")).toString(), Qt::ISODate) < since)
            continue;
        found.append(line);
    }
    return found;
}

QJsonArray Record::entries(const QDateTime &since) const
{
    QHash<QString, QJsonObject> byId;
    QStringList order;
    for (const QJsonValue &value : lines(since)) {
        const QJsonObject line = value.toObject();
        const QString id = line.value(QStringLiteral("id")).toString();
        if (id.isEmpty())
            continue;
        if (!byId.contains(id))
            order.append(id);
        QJsonObject &entry = byId[id];
        QJsonArray steps = entry.value(QStringLiteral("steps")).toArray();
        steps.append(QJsonObject{{QStringLiteral("step"), line.value(QStringLiteral("step"))},
                                 {QStringLiteral("time"), line.value(QStringLiteral("time"))}});
        for (auto it = line.begin(); it != line.end(); ++it)
            entry.insert(it.key(), it.value());
        entry.insert(QStringLiteral("steps"), steps);
        if (!entry.contains(QStringLiteral("first")))
            entry.insert(QStringLiteral("first"), line.value(QStringLiteral("time")));
    }
    QJsonArray folded;
    for (auto it = order.crbegin(); it != order.crend(); ++it)
        folded.append(byId.value(*it));
    return folded;
}

QJsonArray Record::forUser(const QJsonArray &entries, uint uid)
{
    if (uid == 0)
        return entries;
    QJsonArray mine;
    for (const QJsonValue &value : entries) {
        const QJsonObject entry = value.toObject();
        const QJsonValue owner = entry.value(QStringLiteral("for"));
        if (owner.isUndefined() || owner.toInt(-1) < 0 || uint(owner.toInt()) == uid)
            mine.append(entry);
    }
    return mine;
}

} // namespace splitrock::reg
