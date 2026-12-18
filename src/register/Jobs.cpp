// SPDX-License-Identifier: GPL-2.0-or-later
#include "register/Jobs.h"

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

QString titleFor(const Job &job, const QStringList &arguments)
{
    const auto last = [&arguments] { return arguments.isEmpty() ? QString() : arguments.last(); };
    if (job.name == QLatin1String("install"))
        return QStringLiteral("Install %1").arg(last());
    if (job.name == QLatin1String("remove"))
        return QStringLiteral("Remove %1").arg(last());
    if (job.name == QLatin1String("remote-login") || job.name == QLatin1String("tightening")
        || job.name == QLatin1String("firewall"))
        return QStringLiteral("%1 %2").arg(job.title, arguments.value(0) == QLatin1String("on") ? QStringLiteral("on") : QStringLiteral("off"));
    if (job.name == QLatin1String("protector-set"))
        return QStringLiteral("Protector: %1 %2").arg(arguments.value(0), arguments.value(1));
    return job.title;
}

} // namespace splitrock::reg
