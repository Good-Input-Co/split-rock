// SPDX-License-Identifier: GPL-2.0-or-later
#include "register/Record.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <unistd.h>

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

QString Record::older() const
{
    return m_folder + QStringLiteral("/record.1.jsonl");
}

bool Record::write(QJsonObject line, const QDateTime &now)
{
    if (!QDir().mkpath(m_folder))
        return false;
    line.insert(QStringLiteral("time"), now.toUTC().toString(Qt::ISODate));
    // At its size limit the record moves aside whole, as record.1.jsonl,
    // which is still read, so nothing can fill the record's folder.
    if (QFileInfo(file()).size() > MaxBytes) {
        QFile::remove(older());
        QFile::rename(file(), older());
    }
    QFile out(file());
    if (!out.open(QIODevice::WriteOnly | QIODevice::Append))
        return false;
    // The administrator's alone: each person reads their own entries
    // through the register, which shows them only theirs.
    out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    const QByteArray bytes = QJsonDocument(line).toJson(QJsonDocument::Compact) + '\n';
    if (out.write(bytes) != bytes.size())
        return false;
    if (!out.flush())
        return false;
    // A change's start is on the drive before the change runs: a power cut
    // seconds into it otherwise left no line at all, so What changed said
    // nothing of it (0.2.test3 D4). It covers what was asked, written just
    // before. Other lines are not worth the wait.
    if (line.value(QStringLiteral("step")).toString() == QLatin1String("started") && ::fsync(out.handle()) != 0)
        return false;
    return true;
}

QJsonArray Record::lines(const QDateTime &since) const
{
    QJsonArray found;
    for (const QString &name : {older(), file()}) {
    QFile in(name);
    if (!in.open(QIODevice::ReadOnly))
        continue;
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
