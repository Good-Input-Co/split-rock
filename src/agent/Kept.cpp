// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/Kept.h"

#include "app/Product.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>

#include <fcntl.h>
#include <unistd.h>

namespace splitrock::agent {

namespace {

constexpr int Version = 1;
// Far more than a job of a hundred files comes to.
constexpr qint64 MostBytes = 4 * 1024 * 1024;

bool isKey(const QString &key)
{
    static const QRegularExpression shape(QStringLiteral("\\A[0-9a-f]{16}\\z"));
    return shape.match(key).hasMatch();
}

} // namespace

QJsonObject Kept::toJson() const
{
    QJsonArray each;
    for (const KeptStep &s : steps) {
        each.append(QJsonObject{{QStringLiteral("tool"), s.step.tool},
                                {QStringLiteral("args"), QJsonObject::fromVariantMap(s.step.args)},
                                {QStringLiteral("words"), s.step.words},
                                {QStringLiteral("hold"), QJsonObject::fromVariantMap(s.step.hold)},
                                {QStringLiteral("begun"), s.begun},
                                {QStringLiteral("ref"), s.ref},
                                {QStringLiteral("went"), s.made.went},
                                {QStringLiteral("says"), s.made.says},
                                {QStringLiteral("change"), s.made.change},
                                {QStringLiteral("fell"), s.made.fell}});
    }
    return {{QStringLiteral("version"), Version},
            {QStringLiteral("key"), key},
            {QStringLiteral("words"), words},
            {QStringLiteral("state"), state},
            {QStringLiteral("changed"), changed.toUTC().toString(Qt::ISODateWithMs)},
            {QStringLiteral("looks"), QJsonArray::fromStringList(looks)},
            {QStringLiteral("steps"), each},
            {QStringLiteral("agreed"), agreed},
            {QStringLiteral("result"), QJsonObject::fromVariantMap(result)}};
}

Kept Kept::fromJson(const QJsonObject &object)
{
    const auto text = [](const QJsonObject &from, const char *name) { return from.value(QLatin1String(name)).toString(); };
    Kept job;
    // One from a version this one doesn't know is no job.
    if (object.value(QStringLiteral("version")).toInt() != Version)
        return job;
    job.key = text(object, "key");
    job.words = text(object, "words");
    job.state = text(object, "state");
    job.changed = QDateTime::fromString(text(object, "changed"), Qt::ISODateWithMs);
    job.looks = object.value(QStringLiteral("looks")).toVariant().toStringList();
    job.agreed = object.value(QStringLiteral("agreed")).toBool();
    job.result = object.value(QStringLiteral("result")).toObject().toVariantMap();
    for (const QJsonValue &value : object.value(QStringLiteral("steps")).toArray()) {
        const QJsonObject s = value.toObject();
        job.steps.append({{text(s, "tool"), s.value(QStringLiteral("args")).toObject().toVariantMap(), text(s, "words"),
                           s.value(QStringLiteral("hold")).toObject().toVariantMap()},
                          {text(s, "went"), text(s, "says"), text(s, "change"), s.value(QStringLiteral("fell")).toBool()},
                          s.value(QStringLiteral("begun")).toBool(),
                          text(s, "ref")});
    }
    return job;
}

KeptJobs::KeptJobs(const QString &folder)
    : m_folder(folder)
{
}

QString KeptJobs::defaultFolder()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)).filePath(QStringLiteral("split-rock/jobs"));
}

QString KeptJobs::newKey()
{
    return QStringLiteral("%1").arg(QRandomGenerator::system()->generate64(), 16, 16, QLatin1Char('0'));
}

QString KeptJobs::pathOf(const QString &key) const
{
    return isKey(key) ? QDir(m_folder).filePath(key + QStringLiteral(".json")) : QString();
}

bool KeptJobs::save(Kept &job) const
{
    const QString path = pathOf(job.key);
    if (path.isEmpty())
        return false;
    QDir().mkpath(m_folder);
    QFile::setPermissions(m_folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    job.changed = QDateTime::currentDateTimeUtc();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
        || file.write(QJsonDocument(job.toJson()).toJson(QJsonDocument::Compact)) < 0 || !file.commit()) {
        qWarning().noquote() << QStringLiteral("%1: couldn't write down a job: %2").arg(productName(), file.errorString());
        return false;
    }
    // Its name too, so that a step never runs before what says so is on the
    // drive.
    if (const int folder = ::open(QFile::encodeName(m_folder).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC); folder >= 0) {
        ::fsync(folder);
        ::close(folder);
    }
    return true;
}

void KeptJobs::drop(const QString &key) const
{
    if (const QString path = pathOf(key); !path.isEmpty())
        QFile::remove(path);
}

QList<Kept> KeptJobs::all() const
{
    static const QStringList states{QStringLiteral("looking"), QStringLiteral("plan"), QStringLiteral("making"), QStringLiteral("ended")};
    QList<Kept> jobs;
    const QDir folder(m_folder);
    const QDateTime now = QDateTime::currentDateTimeUtc();
    for (const QString &name : folder.entryList({QStringLiteral("*.json")}, QDir::Files | QDir::NoSymLinks)) {
        const QString key = name.chopped(5);
        QFile file(folder.filePath(name));
        if (!isKey(key) || file.size() > MostBytes || !file.open(QIODevice::ReadOnly))
            continue;
        Kept job = Kept::fromJson(QJsonDocument::fromJson(file.readAll()).object());
        if (job.key != key || job.words.isEmpty() || !states.contains(job.state) || !job.changed.isValid())
            continue;
        if (job.changed.daysTo(now) > Days) {
            drop(key);
            continue;
        }
        jobs.append(job);
    }
    std::sort(jobs.begin(), jobs.end(), [](const Kept &a, const Kept &b) { return a.changed > b.changed; });
    return jobs;
}

} // namespace splitrock::agent
