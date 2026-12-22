// SPDX-License-Identifier: GPL-2.0-or-later
#include "register/Jobs.h"

#include <QRegularExpression>

namespace splitrock::reg {

namespace {

Job admin(const char *name, const char *title, bool readOnly = false)
{
    const QString job = QString::fromLatin1(name);
    return Job{job, QStringLiteral("io.github.carlsonjm.splitrock.admin.") + job, QString::fromUtf8(title), readOnly, false};
}

Job protector(const char *name, const char *title, bool readOnly = false, bool own = true)
{
    const QString job = QString::fromLatin1(name);
    return Job{job, QStringLiteral("io.github.carlsonjm.splitrock.protector.") + job, QString::fromUtf8(title), readOnly, own};
}

} // namespace

const QList<Job> &jobs()
{
    static const QList<Job> all{
        // The Helpers' jobs, as split-rock-admin holds them.
        admin("update", "Update this computer"),
        admin("update-rest", "Update this computer, leaving what is held back"),
        admin("install", "Install an app"),
        admin("remove", "Remove an app"),
        admin("free-space", "Free up space"),
        admin("unused", "List the parts nothing uses", true),
        admin("kept", "Check whether the system runs on a package", true),
        admin("restore-list", "List the restore points", true),
        admin("restore-delete", "Delete restore points"),
        admin("restore-undo", "Put back what changed between two restore points"),
        admin("start-service", "Start a service that stopped working"),
        admin("flatpak-back", "Take an app back to its version before"),
        admin("appstore", "Add the app store"),
        // Protector's switches that change the system, also in
        // split-rock-admin.
        protector("remote-login", "Remote login", false, false),
        protector("tightening", "System tightening", false, false),
        protector("firewall", "Firewall", false, false),
        protector("weekly-check", "Security check", true),
        // Protector's own, done by the register.
        protector("quarantine-restore", "Put back a file Protector set aside"),
        protector("quarantine-delete", "Delete a file Protector set aside"),
        protector("protector-set", "Change Protector's settings"),
        protector("protector-keep", "Keep something Protector asked about"),
        protector("startup-off", "Stop a program starting by itself"),
        // Check this PC's line for a report it sent or took back.
        Job{QStringLiteral("pc-report"), QStringLiteral("io.github.carlsonjm.splitrock.register.pc-report"),
            QStringLiteral("Sent a Check this PC report"), false, true, true},
    };
    return all;
}

const Job *findJob(const QString &name)
{
    for (const Job &job : jobs()) {
        if (job.name == name)
            return &job;
    }
    return nullptr;
}

bool noteTakes(const Job &job, const QStringList &arguments)
{
    return job.note && (arguments == QStringList{QStringLiteral("sent")} || arguments == QStringList{QStringLiteral("taken-back")});
}

QString titleFor(const Job &job, const QStringList &arguments)
{
    // The words go in the password prompt, so they name the package only
    // when the ask is the one split-rock-admin takes (a name, 0 or 1, and
    // one package) and the package's name is a package's; anything else
    // gets the job's own title, and split-rock-admin refuses it anyway.
    const auto packages = [&arguments, &job](const QString &verb) {
        static const QRegularExpression name(QStringLiteral(R"x(^[a-z0-9@_+][a-z0-9@._+-]{0,99}$)x"));
        if (arguments.size() != 3 || !name.match(arguments.at(2)).hasMatch())
            return job.title;
        return QStringLiteral("%1 %2").arg(verb, arguments.at(2));
    };
    if (job.name == QLatin1String("install"))
        return packages(QStringLiteral("Install"));
    if (job.name == QLatin1String("remove"))
        return packages(QStringLiteral("Remove"));
    if (job.name == QLatin1String("remote-login") || job.name == QLatin1String("tightening")
        || job.name == QLatin1String("firewall"))
        return QStringLiteral("%1 %2").arg(job.title, arguments.value(0) == QLatin1String("on") ? QStringLiteral("on") : QStringLiteral("off"));
    if (job.name == QLatin1String("protector-set"))
        return QStringLiteral("Protector: %1 %2").arg(arguments.value(0), arguments.value(1));
    if (job.note && arguments.value(0) == QLatin1String("taken-back"))
        return QStringLiteral("Took back a Check this PC report");
    return job.title;
}

} // namespace splitrock::reg
