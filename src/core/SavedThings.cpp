// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/SavedThings.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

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
    const QString whose = noted.value(QStringLiteral("person")).toString();
    if (noted.value(QStringLiteral("version")).toInt() != 1 || drive.isEmpty() || (!whose.isEmpty() && whose != person))
        return {};
    const QJsonObject answered = read(answer);
    // An answer to an earlier save says nothing of this one.
    for (const QString &same : {QStringLiteral("folder"), QStringLiteral("saved")}) {
        if (answered.value(same) != noted.value(same))
            return {drive, false};
    }
    const QString how = answered.value(QStringLiteral("how")).toString();
    if (how == QLatin1String("brought"))
        return {};
    return {drive, how == QLatin1String("later")};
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
