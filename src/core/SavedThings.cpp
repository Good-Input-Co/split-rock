// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/SavedThings.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>

namespace splitrock::core {

namespace {

QJsonObject read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.read(64 * 1024)).object() : QJsonObject();
}

} // namespace

SavedThings readSavedThings(const QString &note, const QString &answer, const QString &person)
{
    const QJsonObject noted = read(note);
    const QString drive = noted.value(QStringLiteral("uuid")).toString();
    if (noted.value(QStringLiteral("version")).toInt() != 1 || drive.isEmpty())
        return {};
    // A save by its folder and time, as both files name it.
    const auto save = [](const QJsonValue &from) {
        const QJsonObject words = from.toObject();
        return QJsonObject{{QStringLiteral("folder"), words.value(QStringLiteral("folder"))},
                           {QStringLiteral("saved"), words.value(QStringLiteral("saved"))}};
    };
    const QJsonObject first = save(noted);
    // The installer can't know which account will be whose, and lists the
    // saves in no order that says so: any of them that came over in this
    // account ends the asking here, the first account's own included.
    QList<QJsonObject> listed{first};
    for (const QJsonValue &other : noted.value(QStringLiteral("others")).toArray())
        listed.append(save(other));
    // Another account is asked only where someone else's things were saved too.
    const QString whose = noted.value(QStringLiteral("person")).toString();
    if (!whose.isEmpty() && whose != person && listed.size() == 1)
        return {};
    const QJsonObject answered = read(answer);
    for (const QJsonValue &came : answered.value(QStringLiteral("came")).toArray()) {
        if (listed.contains(save(came)))
            return {};
    }
    return {drive, save(answered.value(QStringLiteral("later"))) == first};
}

bool thingsCameOver(const QString &records)
{
    const QDir folder(records);
    for (const QString &name : folder.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QJsonObject about = read(folder.filePath(name + QStringLiteral("/about.json")));
        QFile kept(folder.filePath(name + QStringLiteral("/state")));
        const QByteArray state = kept.open(QIODevice::ReadOnly) ? kept.read(64).trimmed() : QByteArray();
        const QString kind = about.value(QStringLiteral("kind")).toString();
        // Files have no state until they are taken back out, and count only
        // where the record says they came whole; a setup is in place once a
        // sign-in has put it there.
        if (kind == QLatin1String("files") ? state.isEmpty() && about.value(QStringLiteral("whole")).toBool()
                                           : kind == QLatin1String("setup") && state == "in place")
            return true;
    }
    return false;
}

Welcome welcomeOf(const QStringList &commandLine, bool startPageReached)
{
    const QString program = commandLine.value(0).section(QLatin1Char('/'), -1);
    if (program == QLatin1String("shuffle-settings")) {
        if (commandLine.contains(QStringLiteral("--start")))
            return Welcome::StartPage;
        if (commandLine.contains(QStringLiteral("--first-run")))
            return startPageReached ? Welcome::StartPage : Welcome::SettingUp;
        return commandLine.contains(QStringLiteral("--welcome")) ? Welcome::SettingUp : Welcome::None;
    }
    // A script runs as its interpreter's first argument.
    return program == QLatin1String("plasma-welcome") || program == QLatin1String("shuffle-setup")
            || commandLine.value(1).section(QLatin1Char('/'), -1) == QLatin1String("shuffle-setup")
        ? Welcome::SettingUp
        : Welcome::None;
}

} // namespace splitrock::core
