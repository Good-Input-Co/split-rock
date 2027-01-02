// SPDX-License-Identifier: GPL-2.0-or-later
#include "register/Jobs.h"

#include <QHash>
#include <QRegularExpression>

#include <algorithm>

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

Job apart(Job job)
{
    job.apart = true;
    return job;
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
        admin("restore-list", "List the restore points", true),
        admin("restore-delete", "Delete restore points"),
        admin("restore-undo", "Put back what changed between two restore points"),
        admin("restore-repair", "Repair restore points"),
        admin("restore-keep", "Keep a restore point"),
        admin("start-service", "Start a service that stopped working"),
        admin("clear-lock", "Put right an update that was cut off"),
        admin("flatpak-back", "Take an app back to its version before"),
        admin("appstore", "Add the app store"),
        // The repairs of everyday faults (docs/REPAIRS.md).
        admin("wifi-reset", "Start Wi-Fi again"),
        admin("wifi-driver", "Load the Wi-Fi driver again"),
        admin("bluetooth-reset", "Start Bluetooth again"),
        admin("printing-restart", "Start printing again"),
        admin("printing-clear", "Throw away every waiting print job"),
        admin("clock", "Change whether the clock sets itself"),
        admin("servers", "Change which servers updates come from first"),
        admin("package-back", "Take one part back to an earlier version"),
        admin("package-again", "Put one part in again"),
        admin("package-keys", "Renew the keys that show updates are genuine"),
        admin("flatpak-mend", "Mend the Flathub apps installed for everyone"),
        // Protector's switches that change the system, also in
        // split-rock-admin.
        protector("remote-login", "Remote login", false, false),
        protector("tightening", "System tightening", false, false),
        protector("firewall", "Firewall", false, false),
        protector("home-network", "Home network", false, false),
        protector("weekly-check", "Security check", true),
        // Protector's own, done by the register.
        protector("quarantine-restore", "Put back a file Protector set aside"),
        protector("quarantine-delete", "Delete a file Protector set aside"),
        protector("protector-set", "Change Protector's settings"),
        protector("protector-keep", "Keep something Protector asked about"),
        // Only a warning about a file already set aside: seeing it changes
        // nothing, so it asks no password and isn't a change in the record.
        protector("protector-seen", "Mark a Protector warning as seen", true),
        protector("startup-off", "Stop a program starting by itself"),
        // The hourly copies of the person's own home: looking needs no
        // password; bringing one of their own files back, as a new file
        // beside what is there now, needs none either and is recorded.
        protector("home-copies", "See the hourly copies of your files", true),
        protector("home-look", "Look in an hourly copy of your files", true),
        apart(protector("home-bring", "Bring back a file from an hourly copy")),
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

namespace {

// The checks split-rock-admin makes, so the prompt names a subject only when
// the job would take it; anything else gets the job's own title, and
// split-rock-admin refuses it anyway.
bool isName(const QString &a)
{
    return a == QLatin1String("Split Rock") || a == QLatin1String("Shuffle Core") || a == QLatin1String("Genie");
}

bool isSnap(const QString &a)
{
    return a == QLatin1String("0") || a == QLatin1String("1");
}

bool isPackage(const QString &a)
{
    static const QRegularExpression name(QStringLiteral(R"x(^[a-z0-9@_+][a-z0-9@._+-]{0,127}$)x"));
    return name.match(a).hasMatch();
}

bool isVersion(const QString &a)
{
    static const QRegularExpression version(QStringLiteral(R"x(^[A-Za-z0-9:_+~][A-Za-z0-9:._+~]*-[A-Za-z0-9:._+~-]*$)x"));
    return a.size() <= 128 && version.match(a).hasMatch();
}

bool isNumber(const QString &a)
{
    static const QRegularExpression number(QStringLiteral(R"x(^[0-9]{1,9}$)x"));
    return number.match(a).hasMatch() && a.toLongLong() > 0;
}

bool isUnit(const QString &a)
{
    static const QRegularExpression unit(QStringLiteral(R"x(^[A-Za-z0-9:_.@\\][A-Za-z0-9:_.@\\-]{0,255}\.(service|socket|timer|mount|path)$)x"));
    return a.size() <= 256 && unit.match(a).hasMatch();
}

bool isApp(const QString &a)
{
    static const QRegularExpression app(QStringLiteral(R"x(^[A-Za-z0-9_][A-Za-z0-9._-]*\.[A-Za-z0-9._-]+\.[A-Za-z0-9._-]+$)x"));
    return a.size() <= 255 && !a.contains(QLatin1String("..")) && app.match(a).hasMatch();
}

bool isCommit(const QString &a)
{
    static const QRegularExpression commit(QStringLiteral(R"x(^[0-9a-f]{64}$)x"));
    return commit.match(a).hasMatch();
}

// A list read aloud: "a", "a and b", "a, b and 3 more".
QString listed(const QStringList &items, int most = 3)
{
    if (items.size() <= 1)
        return items.value(0);
    if (items.size() <= most)
        return QStringLiteral("%1 and %2").arg(items.mid(0, items.size() - 1).join(QStringLiteral(", ")), items.last());
    return QStringLiteral("%1 and %2 more").arg(items.mid(0, most).join(QStringLiteral(", "))).arg(items.size() - most);
}

QString withPoints(const QString &words, const QString &snap, bool takesPoints)
{
    return takesPoints && snap == QLatin1String("1") ? words + QStringLiteral(", with a restore point first") : words;
}

} // namespace

QString titleFor(const Job &job, const QStringList &arguments, bool takesPoints)
{
    // The words go in the password prompt, so each names what will change:
    // the package, the restore points, the service or the app, built only
    // from arguments that pass split-rock-admin's own checks.
    const QString &name = job.name;
    const int n = int(arguments.size());
    if (name == QLatin1String("install") || name == QLatin1String("remove")) {
        if (n != 3 || !isName(arguments.at(0)) || !isSnap(arguments.at(1)) || !isPackage(arguments.at(2)))
            return job.title;
        return QStringLiteral("%1 %2").arg(name == QLatin1String("install") ? QStringLiteral("Install") : QStringLiteral("Remove"),
                                           arguments.at(2));
    }
    if (name == QLatin1String("update") || name == QLatin1String("appstore")) {
        if (n != 2 || !isName(arguments.at(0)) || !isSnap(arguments.at(1)))
            return job.title;
        return withPoints(job.title, arguments.at(1), takesPoints);
    }
    if (name == QLatin1String("update-rest")) {
        const QStringList held = arguments.mid(2);
        if (n < 3 || !isName(arguments.at(0)) || !isSnap(arguments.at(1))
            || !std::all_of(held.cbegin(), held.cend(), isPackage))
            return job.title;
        return withPoints(QStringLiteral("Update this computer, leaving %1 as %2").arg(listed(held), held.size() == 1 ? QStringLiteral("it is") : QStringLiteral("they are")), arguments.at(1), takesPoints);
    }
    if (name == QLatin1String("free-space")) {
        if (n < 2 || !isName(arguments.at(0)) || !isSnap(arguments.at(1)))
            return job.title;
        static const QHash<QString, QString> words{{QStringLiteral("pkgcache"), QStringLiteral("old copies of updates")},
                                                   {QStringLiteral("journal"), QStringLiteral("old system logs")},
                                                   {QStringLiteral("crashes"), QStringLiteral("crash reports")},
                                                   {QStringLiteral("restores"), QStringLiteral("all but the newest 3 restore points")}};
        QStringList what;
        int i = 2;
        for (; i < n && arguments.at(i) != QLatin1String("--"); ++i) {
            if (!words.contains(arguments.at(i)))
                return job.title;
            what.append(words.value(arguments.at(i)));
        }
        const QStringList packages = i < n ? arguments.mid(i + 1) : QStringList();
        if (!std::all_of(packages.cbegin(), packages.cend(), isPackage))
            return job.title;
        if (!packages.isEmpty())
            what.append(packages.size() == 1 ? QStringLiteral("the unused part %1").arg(packages.first())
                                             : QStringLiteral("%1 unused parts").arg(packages.size()));
        if (what.isEmpty())
            return job.title;
        return QStringLiteral("Free up space: remove %1").arg(listed(what, 5));
    }
    if (name == QLatin1String("restore-delete")) {
        if (n < 1 || n > 500 || !std::all_of(arguments.cbegin(), arguments.cend(), isNumber))
            return job.title;
        return n == 1 ? QStringLiteral("Delete restore point %1").arg(arguments.first())
                      : QStringLiteral("Delete %1 restore points: %2").arg(n).arg(listed(arguments, 6));
    }
    if (name == QLatin1String("restore-undo")) {
        if (n != 2 || !isNumber(arguments.at(0)) || !isNumber(arguments.at(1))
            || arguments.at(1).toLongLong() <= arguments.at(0).toLongLong())
            return job.title;
        return QStringLiteral("Put back what changed between restore points %1 and %2").arg(arguments.at(0), arguments.at(1));
    }
    if (name == QLatin1String("restore-keep")) {
        if (n != 1 || !isNumber(arguments.at(0)))
            return job.title;
        return QStringLiteral("Keep restore point %1").arg(arguments.at(0));
    }
    if (name == QLatin1String("start-service")) {
        if (n != 1 || !isUnit(arguments.at(0)))
            return job.title;
        return QStringLiteral("Start %1 again").arg(arguments.at(0));
    }
    if (name == QLatin1String("flatpak-back")) {
        if (n != 2 || !isApp(arguments.at(0)) || !isCommit(arguments.at(1)))
            return job.title;
        return QStringLiteral("Take %1 back to its version before").arg(arguments.at(0));
    }
    if (name == QLatin1String("clock") && n == 1 && (arguments.at(0) == QLatin1String("on") || arguments.at(0) == QLatin1String("off")))
        return arguments.at(0) == QLatin1String("on") ? QStringLiteral("Let the clock set itself") : QStringLiteral("Stop the clock setting itself");
    if (name == QLatin1String("package-back")) {
        if (n != 4 || !isName(arguments.at(0)) || !isSnap(arguments.at(1)) || !isPackage(arguments.at(2)) || !isVersion(arguments.at(3)))
            return job.title;
        return withPoints(QStringLiteral("Take %1 back to version %2").arg(arguments.at(2), arguments.at(3)), arguments.at(1), takesPoints);
    }
    if (name == QLatin1String("package-again")) {
        if (n != 3 || !isName(arguments.at(0)) || !isSnap(arguments.at(1)) || !isPackage(arguments.at(2)))
            return job.title;
        return withPoints(QStringLiteral("Put %1 in again").arg(arguments.at(2)), arguments.at(1), takesPoints);
    }
    if (name == QLatin1String("package-keys")) {
        if (n != 2 || !isName(arguments.at(0)) || !isSnap(arguments.at(1)))
            return job.title;
        return withPoints(job.title, arguments.at(1), takesPoints);
    }
    if (name == QLatin1String("remote-login") || name == QLatin1String("tightening") || name == QLatin1String("firewall"))
        return QStringLiteral("%1 %2").arg(job.title, arguments.value(0) == QLatin1String("on") ? QStringLiteral("on") : QStringLiteral("off"));
    if (name == QLatin1String("home-network")) {
        static const QRegularExpression uuid(QStringLiteral(R"x(^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$)x"));
        static const QRegularExpression control(QStringLiteral(R"x([\x00-\x1f\x7f])x"));
        if (n != 3 || !uuid.match(arguments.at(1)).hasMatch() || arguments.at(2).isEmpty() || arguments.at(2).size() > 64
            || control.match(arguments.at(2)).hasMatch())
            return job.title;
        return arguments.at(0) == QLatin1String("on")
            ? QStringLiteral("Let phones reach this computer on the Wi-Fi network “%1”").arg(arguments.at(2))
            : QStringLiteral("Stop letting phones reach this computer on the Wi-Fi network “%1”").arg(arguments.at(2));
    }
    if (name == QLatin1String("protector-set"))
        return QStringLiteral("Protector: %1 %2").arg(arguments.value(0), arguments.value(1));
    if (job.note && arguments.value(0) == QLatin1String("taken-back"))
        return QStringLiteral("Took back a Check this PC report");
    return job.title;
}

} // namespace splitrock::reg
