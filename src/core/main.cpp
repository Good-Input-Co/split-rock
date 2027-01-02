// SPDX-License-Identifier: GPL-2.0-or-later
//
// Core, Split Rock's front desk: a background program with no window, one for
// each person, that looks at the computer on a schedule and tells the
// desktop's surfaces when a fact deserves attention (docs/CORE.md). It runs as
// the person, never as the administrator, and never calls a language model.
//
//   split-rock-core [--folder DIR] [--settings FILE] [--drive DIR] [--every MINUTES]
//                   [--updates-every HOURS] [--downloads DIR] [--desktop DIR]
//
// It also looks over the computer's health once a week, with Split Rock's own
// `split-rock --health-facts`, and, on the system bus, for a printer, a drive
// or a Bluetooth device it hasn't seen before, and in the kernel's own folders
// for a game controller or a screen. It keeps a copy of the
// desktop's settings files, to tell What changed exactly what changed in them
// and since when (src/settings/SettingsHistory.h).
//
// --folder    where its logbook and looks are kept
//             (default: split-rock/core in the person's data folder)
// --settings  the settings file where a topic is switched off
//             (default: split-rock-corerc in the person's settings folder)
// --drive     a folder on the drive to watch (default: the home folder)
// --every     minutes between looks at the drive (default: 30)
// --updates-every
//             hours between looks for updates (default: 3); it also looks after
//             the computer slept, when Check for updates looked, and a
//             little after pacman's log or a Flatpak installation stops
//             changing, so a finished update is seen at once
// --downloads the folder where a Windows installer would arrive
//             (default: the person's Downloads folder)
// --desktop   the Desktop folder, measured with Downloads for Tidy up
//             Downloads (default: the person's Desktop folder)
//
// Core runs once: a second start ends at once.

#include "app/ProtectorHere.h"
#include "app/TakesPoints.h"
#include "core/AppStore.h"
#include "core/Core.h"
#include "core/NetworkFolder.h"
#include "core/ProtectorWatch.h"
#include "core/CoreService.h"
#include "settings/SettingsFile.h"
#include "settings/SettingsHistory.h"
#include "settings/StartFiles.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDir>
#include <QDateTime>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHash>
#include <QSet>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QThreadPool>
#include <QTimer>

#include <algorithm>
#include <chrono>

#include <pwd.h>
#include <sys/utsname.h>
#include <unistd.h>

using namespace splitrock::core;

namespace {

const QString Notifications = QStringLiteral("org.freedesktop.Notifications");
const QString NotificationsPath = QStringLiteral("/org/freedesktop/Notifications");

// When the desktop's own compositor started for this person: this sign-in.
QDateTime signedIn()
{
    QFile stat(QStringLiteral("/proc/stat"));
    qint64 boot = 0;
    if (stat.open(QIODevice::ReadOnly)) {
        for (const QByteArray &line : stat.readAll().split('\n')) {
            if (line.startsWith("btime "))
                boot = line.mid(6).trimmed().toLongLong();
        }
    }
    const long ticks = sysconf(_SC_CLK_TCK);
    if (boot <= 0 || ticks <= 0)
        return {};
    const uint me = getuid();
    QDateTime earliest;
    const QStringList pids = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &pid : pids) {
        if (pid.isEmpty() || !pid.at(0).isDigit() || QFileInfo(QStringLiteral("/proc/") + pid).ownerId() != me)
            continue;
        QFile comm(QStringLiteral("/proc/%1/comm").arg(pid));
        if (!comm.open(QIODevice::ReadOnly) || comm.readAll().trimmed() != "kwin_wayland")
            continue;
        QFile procStat(QStringLiteral("/proc/%1/stat").arg(pid));
        if (!procStat.open(QIODevice::ReadOnly))
            continue;
        // The fields after the name in parentheses; the start is the 22nd.
        const QByteArray text = procStat.readAll();
        const QList<QByteArray> fields = text.mid(text.lastIndexOf(')') + 2).split(' ');
        if (fields.size() < 20)
            continue;
        const QDateTime started = QDateTime::fromSecsSinceEpoch(boot + fields.at(19).toLongLong() / ticks);
        if (!earliest.isValid() || started < earliest)
            earliest = started;
    }
    return earliest;
}

// Whether an update changed the desktop itself since this sign-in: KWin,
// Plasma's shell, their plugins, and the widgets and effects Shuffle adds
// among them. A package update replaces files, which changes their status
// time (their own times are the package's).
QString desktopChangedSinceSignIn()
{
    const QDateTime since = signedIn();
    if (!since.isValid())
        return {};
    const QString mark = QString::number(since.toSecsSinceEpoch());
    const auto changed = [&since](const QString &path) {
        const QFileInfo info(path);
        return info.exists() && info.metadataChangeTime() > since.addSecs(60);
    };
    for (const QString &program : {QStringLiteral("/usr/bin/kwin_wayland"), QStringLiteral("/usr/bin/plasmashell")}) {
        if (changed(program))
            return mark;
    }
    for (const QString &root : {QStringLiteral("/usr/lib/qt6/plugins/kwin"), QStringLiteral("/usr/share/kwin"),
                                QStringLiteral("/usr/share/plasma/plasmoids"), QStringLiteral("/usr/share/plasma/shells")}) {
        if (changed(root))
            return mark;
        QDirIterator each(root, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (each.hasNext()) {
            if (changed(each.next()))
                return mark;
        }
    }
    return {};
}

// Split Rock's own program, which opens a card on its own: beside Core in a
// build, where it was installed otherwise.
QString splitRockProgram()
{
    const QDir here(QCoreApplication::applicationDirPath());
    if (QFileInfo(here.filePath(QStringLiteral("split-rock"))).isExecutable())
        return here.filePath(QStringLiteral("split-rock"));
    return QStringLiteral(SPLIT_ROCK_INSTALLED_PROGRAM);
}

// What of this person's a card would open over (welcomeOf). Shuffle leaves an
// empty file once its Set up has come to the start page.
Welcome welcomeNow()
{
    const QString state = qEnvironmentVariable("XDG_STATE_HOME");
    const bool reached = QFileInfo::exists((state.isEmpty() ? QDir::homePath() + QStringLiteral("/.local/state") : state)
                                           + QStringLiteral("/shuffle/start-page-reached"));
    Welcome found = Welcome::None;
    const uint me = getuid();
    for (const QString &pid : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!pid.at(0).isDigit() || QFileInfo(QStringLiteral("/proc/") + pid).ownerId() != me)
            continue;
        QFile file(QStringLiteral("/proc/%1/cmdline").arg(pid));
        if (file.open(QIODevice::ReadOnly))
            found = std::max(found, welcomeOf(QString::fromLocal8Bit(file.readAll()).split(QChar::Null, Qt::SkipEmptyParts), reached));
    }
    return found;
}

// Notifications Core sent, by id, so a tap on one opens its topic's card.
class Ticker : public QObject
{
    Q_OBJECT

public:
    Ticker(QDBusConnection bus, std::function<void(const QString &topic)> opened)
        : m_bus(bus)
        , m_opened(std::move(opened))
    {
        m_bus.connect(Notifications, NotificationsPath, Notifications, QStringLiteral("ActionInvoked"), this,
                      SLOT(invoked(uint, QString)));
    }

    void send(const QString &topic, const QString &summary, const QString &body)
    {
        // Each topic's name, icon and card.
        struct Words {
            QString name;
            QString icon;
            QString card;
        };
        const Words words = topic == QLatin1String("updates")
            ? Words{QStringLiteral("Updates"), QStringLiteral("system-software-update"), QStringLiteral("Check for updates")}
            : topic == QLatin1String("health")
            ? Words{QStringLiteral("Health"), QStringLiteral("security-high"), QStringLiteral("Health check")}
            : topic == QLatin1String("backup")
            ? Words{QStringLiteral("Backup"), QStringLiteral("drive-harddisk"), QStringLiteral("Open Backup")}
            : topic == QLatin1String("devices")
            ? Words{QStringLiteral("Devices"), QStringLiteral("device-notifier"), QStringLiteral("Set it up")}
            : topic == QLatin1String("windows")
            ? Words{QStringLiteral("Windows programs"), QStringLiteral("application-x-ms-dos-executable"),
                    QStringLiteral("Find the Linux version")}
            : topic == QLatin1String("restart")
            ? Words{QStringLiteral("Restart"), QStringLiteral("system-reboot"), QStringLiteral("Restart")}
            : topic == QLatin1String("signout")
            ? Words{QStringLiteral("Sign out"), QStringLiteral("system-log-out"), QStringLiteral("Sign out")}
            : topic == QLatin1String("tidy")
            ? Words{QStringLiteral("Downloads"), QStringLiteral("folder-download"), QStringLiteral("Tidy up Downloads")}
            : topic == QLatin1String("memory")
            ? Words{QStringLiteral("Workspace Memory"), QStringLiteral("window-restore"), QStringLiteral("Bring back")}
            : topic == QLatin1String("bring")
            ? Words{QStringLiteral("Bring your things"), QStringLiteral("drive-removable-media-usb"), QStringLiteral("Bring them in")}
            : topic == QLatin1String("protector")
            ? Words{QStringLiteral("Protector"), QStringLiteral("security-medium"), QStringLiteral("Open Protector")}
            : Words{QStringLiteral("Storage"), QStringLiteral("drive-harddisk"), QStringLiteral("Free up space")};
        QDBusMessage call = QDBusMessage::createMethodCall(Notifications, NotificationsPath, Notifications,
                                                           QStringLiteral("Notify"));
        const QVariantMap hints{{QStringLiteral("desktop-entry"), QStringLiteral("io.github.carlsonjm.SplitRock")},
                                {QStringLiteral("urgency"), QVariant::fromValue<uchar>(1)}};
        // Each topic replaces only its own last notification.
        const uint last = m_last.value(topic);
        // A tap on the notice and its button do the same; the button shows
        // where a surface lists actions but not the tap.
        call.setArguments({words.name, last, words.icon, summary, body,
                           QStringList{QStringLiteral("default"), words.card, QStringLiteral("open"), words.card}, hints, -1});
        const QDBusReply<uint> reply = m_bus.call(call, QDBus::Block, 2000);
        if (reply.isValid())
            m_last.insert(topic, reply.value());
    }

    bool doNotDisturb()
    {
        QDBusMessage call = QDBusMessage::createMethodCall(Notifications, NotificationsPath,
                                                           QStringLiteral("org.freedesktop.DBus.Properties"),
                                                           QStringLiteral("Get"));
        call.setArguments({Notifications, QStringLiteral("Inhibited")});
        const QDBusReply<QDBusVariant> reply = m_bus.call(call, QDBus::Block, 1000);
        return reply.isValid() && reply.value().variant().toBool();
    }

private Q_SLOTS:
    void invoked(uint id, const QString &action)
    {
        if (id == 0 || (action != QLatin1String("default") && action != QLatin1String("open")))
            return;
        for (auto it = m_last.cbegin(); it != m_last.cend(); ++it) {
            if (it.value() == id)
                m_opened(it.key());
        }
    }

private:
    QDBusConnection m_bus;
    std::function<void(const QString &topic)> m_opened;
    QHash<QString, uint> m_last;
};

// Looks for updates without holding Core up: checkupdates fetches the lists
// into the folder the Check for updates Helper fetches into too, so the
// Helper opens on lists already fresh, and may wait on the network; then
// Flatpak's apps, then pacman's log for the last full update. One look at a
// time.
class UpdatesLooker : public QObject
{
public:
    // begun: a look really started; seen always follows it.
    UpdatesLooker(std::function<void()> begun, std::function<void(const UpdatesLook &)> seen)
        : m_begun(std::move(begun))
        , m_seen(std::move(seen))
    {
    }

    void look()
    {
        if (m_busy) {
            // Asked while looking, such as by an update that just ended: what
            // this look finds can be old already.
            m_again = true;
            return;
        }
        const QString checker = QStandardPaths::findExecutable(QStringLiteral("checkupdates"));
        if (checker.isEmpty())
            return; // Not an Arch computer: Core has nothing to say about updates.
        m_busy = true;
        m_tried = QDateTime::currentDateTimeUtc();
        m_begun();
        m_look = UpdatesLook();
        m_look.at = QDateTime::currentDateTimeUtc();
        run(checker, {}, [this](int code, const QString &output) {
            // 0: updates listed; 2: none; anything else, such as no network: unknown.
            if (code != 0 && code != 2) {
                finish();
                return;
            }
            m_look.known = true;
            m_look.waiting = code == 0 ? countLines(output) : 0;
            const QString flatpak = QStandardPaths::findExecutable(QStringLiteral("flatpak"));
            if (flatpak.isEmpty()) {
                finish();
                return;
            }
            run(flatpak, {QStringLiteral("remote-ls"), QStringLiteral("--updates"), QStringLiteral("--columns=application")},
                [this](int code, const QString &output) {
                    if (code == 0)
                        m_look.waiting += countLines(output);
                    finish();
                });
        });
    }

    bool due(bool asleep, int hours) const
    {
        return updatesDue(m_tried, m_checked, asleep, QDateTime::currentDateTimeUtc(), hours);
    }

private:
    void run(const QString &program, const QStringList &arguments, std::function<void(int, const QString &)> done)
    {
        auto *process = new QProcess(this);
        process->setProcessChannelMode(QProcess::SeparateChannels);
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("CHECKUPDATES_DB"), updatesListsFolder());
        process->setProcessEnvironment(environment);
        auto *limit = new QTimer(process);
        limit->setSingleShot(true);
        QObject::connect(limit, &QTimer::timeout, process, &QProcess::kill);
        QObject::connect(process, &QProcess::finished, this, [process, done](int code, QProcess::ExitStatus status) {
            process->deleteLater();
            done(status == QProcess::NormalExit ? code : -1, QString::fromUtf8(process->readAllStandardOutput()));
        });
        QObject::connect(process, &QProcess::errorOccurred, this, [process, done](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart)
                return;
            process->deleteLater();
            done(-1, QString());
        });
        limit->start(std::chrono::minutes(3));
        process->start(program, arguments);
    }

    void finish()
    {
        if (m_look.known) {
            QFile log(QStringLiteral("/var/log/pacman.log"));
            if (log.open(QIODevice::ReadOnly))
                m_look.lastUpdate = lastFullUpdate(QString::fromUtf8(log.readAll()));
        }
        m_busy = false;
        m_checked = m_look.known;
        m_seen(m_look);
        if (std::exchange(m_again, false))
            look();
    }

    bool m_again = false;
    bool m_checked = false;
    QDateTime m_tried;
    std::function<void()> m_begun;
    std::function<void(const UpdatesLook &)> m_seen;
    UpdatesLook m_look;
    bool m_busy = false;
};

// Looks over the computer's health with Split Rock's own program, which runs
// the Health check's look as the person and only reads. One look at a time.
class HealthLooker : public QObject
{
public:
    // begun: a look really started; seen always follows it.
    HealthLooker(std::function<void()> begun, std::function<void(const HealthLook &)> seen)
        : m_begun(std::move(begun))
        , m_seen(std::move(seen))
    {
    }

    void look()
    {
        if (m_process)
            return;
        m_begun();
        m_process = new QProcess(this);
        m_process->setProcessChannelMode(QProcess::SeparateChannels);
        auto *limit = new QTimer(m_process);
        limit->setSingleShot(true);
        QObject::connect(limit, &QTimer::timeout, m_process, &QProcess::kill);
        QObject::connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            const bool known = status == QProcess::NormalExit && code == 0;
            HealthLook seen;
            if (known)
                seen = readHealthFacts(QString::fromUtf8(m_process->readAllStandardOutput()), QDateTime::currentDateTimeUtc());
            m_process->deleteLater();
            m_process = nullptr;
            m_seen(seen);
        });
        QObject::connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart)
                return;
            m_process->deleteLater();
            m_process = nullptr;
            m_seen(HealthLook());
        });
        limit->start(std::chrono::minutes(3));
        m_process->start(splitRockProgram(), {QStringLiteral("--health-facts")});
    }

private:
    std::function<void()> m_begun;
    std::function<void(const HealthLook &)> m_seen;
    QProcess *m_process = nullptr;
};

// Reads what changed lately with Split Rock's own program, as the What
// changed Helper would list it. It only reads; Core asks for one at a time.
void readHistory(std::function<void(const std::optional<QList<QVariantMap>> &)> answered)
{
    auto *process = new QProcess(QCoreApplication::instance());
    process->setProcessChannelMode(QProcess::SeparateChannels);
    auto *limit = new QTimer(process);
    limit->setSingleShot(true);
    QObject::connect(limit, &QTimer::timeout, process, &QProcess::kill);
    QObject::connect(process, &QProcess::finished, process, [process, answered](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        answered(status == QProcess::NormalExit && code == 0 ? readHistoryLook(process->readAllStandardOutput()) : std::nullopt);
    });
    QObject::connect(process, &QProcess::errorOccurred, process, [process, answered](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        answered(std::nullopt);
    });
    limit->start(std::chrono::minutes(1));
    process->start(splitRockProgram(), {QStringLiteral("--look"), QStringLiteral("changes")});
}

// Runs Split Rock's own program to put settings back, or to undo a change,
// and hands on how it went.
void changeWith(const QStringList &arguments, std::function<void(const ChangeEnd &)> ended)
{
    auto *process = new QProcess(QCoreApplication::instance());
    process->setProcessChannelMode(QProcess::SeparateChannels);
    // The change is stopped by its own limit, two minutes, long before this.
    auto *limit = new QTimer(process);
    limit->setSingleShot(true);
    QObject::connect(limit, &QTimer::timeout, process, &QProcess::kill);
    QObject::connect(process, &QProcess::finished, process, [process, ended] {
        process->deleteLater();
        ended(readChangeEnd(process->readAllStandardOutput()));
    });
    QObject::connect(process, &QProcess::errorOccurred, process, [process, ended](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        ended(readChangeEnd({}));
    });
    limit->start(std::chrono::minutes(4));
    process->start(splitRockProgram(), arguments);
}

// What the folders hold, folders inside them too, in kilobytes; links are not
// followed. It stops counting at a hundred thousand files, which is enough to
// say a folder is big.
qint64 heldKb(const QStringList &folders)
{
    qint64 bytes = 0;
    int seen = 0;
    for (const QString &folder : folders) {
        QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
        while (it.hasNext() && seen < 100000) {
            it.next();
            bytes += it.fileInfo().size();
            ++seen;
        }
    }
    return bytes / 1024;
}

// What a service's ObjectManager lists: each object and its interfaces'
// properties.
using Interfaces = QMap<QString, QVariantMap>;
using ManagedObjects = QMap<QDBusObjectPath, Interfaces>;

// Watches the system bus for devices: UDisks2's drives, BlueZ's paired
// devices and the printers udev hands to systemd's printer.target. Each kind
// is listed whole when Core starts and again a moment after anything about
// it changes, and Core decides what is new. A service that isn't there
// leaves its kind unlooked at.
class DeviceWatcher : public QObject
{
    Q_OBJECT

public:
    DeviceWatcher(QDBusConnection bus, std::function<void(DeviceKind, const QList<Device> &)> seen,
                  std::function<void(const QStringList &)> filesystems)
        : m_bus(bus)
        , m_seen(std::move(seen))
        , m_filesystems(std::move(filesystems))
    {
        qDBusRegisterMetaType<Interfaces>();
        qDBusRegisterMetaType<ManagedObjects>();
        for (const auto &[kind, timer] : {std::pair{DeviceKind::Drive, &m_drives}, std::pair{DeviceKind::Bluetooth, &m_bluetooth},
                                         std::pair{DeviceKind::Printer, &m_printers}}) {
            timer->setSingleShot(true);
            timer->setInterval(std::chrono::seconds(3));
            QObject::connect(timer, &QTimer::timeout, this, [this, kind = kind] { list(kind); });
        }
        const QString objects = QStringLiteral("org.freedesktop.DBus.ObjectManager");
        for (const QString &signal : {QStringLiteral("InterfacesAdded"), QStringLiteral("InterfacesRemoved")}) {
            m_bus.connect(UDisks, UDisksPath, objects, signal, this, SLOT(drivesChanged()));
            m_bus.connect(BlueZ, QStringLiteral("/"), objects, signal, this, SLOT(bluetoothChanged()));
        }
        // Pairing an existing device changes its Paired property, on its own path.
        m_bus.connect(BlueZ, QString(), QStringLiteral("org.freedesktop.DBus.Properties"),
                      QStringLiteral("PropertiesChanged"), this, SLOT(bluetoothChanged()));
        // systemd speaks of new units only to those who asked.
        m_bus.connect(Systemd, SystemdPath, SystemdManager, QStringLiteral("UnitNew"), this,
                      SLOT(unitNew(QString)));
        m_bus.asyncCall(QDBusMessage::createMethodCall(Systemd, SystemdPath, SystemdManager, QStringLiteral("Subscribe")));
    }

    void start()
    {
        m_drives.start();
        m_bluetooth.start();
        m_printers.start();
    }

private Q_SLOTS:
    void drivesChanged() { m_drives.start(); }
    void bluetoothChanged() { m_bluetooth.start(); }
    void unitNew(const QString &id)
    {
        if (id.endsWith(QLatin1String(".device")))
            m_printers.start();
    }

private:
    const QString UDisks = QStringLiteral("org.freedesktop.UDisks2");
    const QString BlueZ = QStringLiteral("org.bluez");
    const QString Systemd = QStringLiteral("org.freedesktop.systemd1");
    const QString UDisksPath = QStringLiteral("/org/freedesktop/UDisks2");
    const QString SystemdPath = QStringLiteral("/org/freedesktop/systemd1");
    const QString SystemdManager = QStringLiteral("org.freedesktop.systemd1.Manager");

    void list(DeviceKind kind)
    {
        if (kind == DeviceKind::Printer) {
            listPrinters();
            return;
        }
        const bool drives = kind == DeviceKind::Drive;
        const QString service = drives ? UDisks : BlueZ;
        const QString path = drives ? UDisksPath : QStringLiteral("/");
        const QString interface = drives ? QStringLiteral("org.freedesktop.UDisks2.Drive") : QStringLiteral("org.bluez.Device1");
        const QDBusReply<ManagedObjects> reply = m_bus.call(
            QDBusMessage::createMethodCall(service, path, QStringLiteral("org.freedesktop.DBus.ObjectManager"),
                                           QStringLiteral("GetManagedObjects")),
            QDBus::Block, 3000);
        if (!reply.isValid())
            return;
        QList<Device> present;
        for (const Interfaces &interfaces : reply.value()) {
            if (!interfaces.contains(interface))
                continue;
            const auto device = drives ? driveFrom(interfaces.value(interface)) : bluetoothFrom(interfaces.value(interface));
            if (device)
                present.append(*device);
        }
        m_seen(kind, present);
        if (!drives)
            return;
        // Each file system's own number; nothing is opened to read it.
        QStringList filesystems;
        for (const Interfaces &interfaces : reply.value()) {
            const QString id = interfaces.value(QStringLiteral("org.freedesktop.UDisks2.Block")).value(QStringLiteral("IdUUID")).toString();
            if (!id.isEmpty())
                filesystems.append(id);
        }
        m_filesystems(filesystems);
    }

    QVariant unitProperty(const QDBusObjectPath &unit, const QString &name)
    {
        QDBusMessage call = QDBusMessage::createMethodCall(Systemd, unit.path(),
                                                           QStringLiteral("org.freedesktop.DBus.Properties"),
                                                           QStringLiteral("Get"));
        call.setArguments({QStringLiteral("org.freedesktop.systemd1.Unit"), name});
        const QDBusReply<QDBusVariant> reply = m_bus.call(call, QDBus::Block, 2000);
        return reply.isValid() ? reply.value().variant() : QVariant();
    }

    QDBusObjectPath unit(const QString &method, const QString &name)
    {
        QDBusMessage call = QDBusMessage::createMethodCall(Systemd, SystemdPath, SystemdManager, method);
        call.setArguments({name});
        const QDBusReply<QDBusObjectPath> reply = m_bus.call(call, QDBus::Block, 2000);
        return reply.isValid() ? reply.value() : QDBusObjectPath();
    }

    // The printers are the device units that want printer.target, which
    // udev's own rules give every printer it sees.
    void listPrinters()
    {
        const QDBusObjectPath target = unit(QStringLiteral("LoadUnit"), QStringLiteral("printer.target"));
        if (target.path().isEmpty())
            return;
        QList<Device> present;
        for (const QString &wanting : unitProperty(target, QStringLiteral("WantedBy")).toStringList()) {
            if (!wanting.endsWith(QLatin1String(".device")))
                continue;
            const QDBusObjectPath device = unit(QStringLiteral("GetUnit"), wanting);
            if (device.path().isEmpty())
                continue;
            if (const auto printer = printerFrom(unitProperty(device, QStringLiteral("Description")).toString()))
                present.append(*printer);
        }
        m_seen(DeviceKind::Printer, present);
    }

    QDBusConnection m_bus;
    std::function<void(DeviceKind, const QList<Device> &)> m_seen;
    std::function<void(const QStringList &)> m_filesystems;
    QTimer m_drives;
    QTimer m_bluetooth;
    QTimer m_printers;
};

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("split-rock-core"));
    QCoreApplication::setApplicationVersion(QStringLiteral(PROJECT_VERSION));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Split Rock's front desk: looks at the computer and tells the desktop."));
    parser.addHelpOption();
    const QCommandLineOption folderOption(QStringLiteral("folder"), QStringLiteral("Where the logbook is kept."),
                                          QStringLiteral("dir"));
    const QCommandLineOption settingsOption(QStringLiteral("settings"),
                                            QStringLiteral("The settings file where a topic is switched off."),
                                            QStringLiteral("file"));
    const QCommandLineOption driveOption(QStringLiteral("drive"), QStringLiteral("A folder on the drive to watch."),
                                         QStringLiteral("dir"));
    const QCommandLineOption everyOption(QStringLiteral("every"), QStringLiteral("Minutes between looks at the drive."),
                                         QStringLiteral("minutes"), QStringLiteral("30"));
    const QCommandLineOption updatesOption(QStringLiteral("updates-every"),
                                           QStringLiteral("Hours between looks for updates."), QStringLiteral("hours"),
                                           QStringLiteral("3"));
    const QCommandLineOption downloadsOption(QStringLiteral("downloads"),
                                             QStringLiteral("Where a Windows installer would arrive."), QStringLiteral("dir"));
    const QCommandLineOption desktopOption(QStringLiteral("desktop"),
                                           QStringLiteral("The Desktop, measured with Downloads."), QStringLiteral("dir"));
    parser.addOptions({folderOption, settingsOption, driveOption, everyOption, updatesOption, downloadsOption, desktopOption});
    parser.process(app);

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qWarning("Core speaks only on the session bus, and there is none.");
        return 1;
    }
    const QString service = QLatin1String(CoreService::Service);
    if (bus.interface()->isServiceRegistered(service))
        return 0;

    const QString drive = parser.isSet(driveOption) ? parser.value(driveOption) : QDir::homePath();
    Core *core = nullptr;
    const auto openCard = [&core](const QString &card, const QString &query) {
        if (card == QLatin1String("bring")) {
            // Stays when Core goes, as any card does: it has no parent, and
            // is never deleted while it runs. A desktop that restarts takes
            // its windows' programs with it, so Core hears of that.
            auto *process = new QProcess;
            process->setProcessChannelMode(QProcess::ForwardedChannels);
            process->setStandardInputFile(QProcess::nullDevice());
            QObject::connect(process, &QProcess::finished, process, [process, &core](int code, QProcess::ExitStatus status) {
                process->deleteLater();
                if (!core)
                    return;
                if (status == QProcess::CrashExit || code != 0)
                    core->savedCardFell();
                core->lookAtBring();
            });
            QObject::connect(process, &QProcess::errorOccurred, process, [process](QProcess::ProcessError error) {
                if (error == QProcess::FailedToStart)
                    process->deleteLater();
            });
            process->start(splitRockProgram(), {QStringLiteral("--card"), card});
            return;
        }
        QStringList arguments{QStringLiteral("--card"), card};
        if (!query.isEmpty())
            arguments << QStringLiteral("--query") << query;
        QProcess::startDetached(splitRockProgram(), arguments);
    };

    CoreService *offeredService = nullptr;
    // Cards, from Kadunce, where it runs: Workspace Memory's saved session
    // and the apps opened together.
    KadunceMemory kadunce(bus);
    // And its saved layouts: reading the desk and arranging one.
    KadunceLayouts kadunceLayouts(bus);
    Ticker ticker(bus, [&core](const QString &topic) {
        if (core)
            core->act(topic, QStringLiteral("open"));
    });
    Core::Hooks hooks;
    hooks.look = [drive](const QDateTime &now) { return look(drive, now); };
    hooks.doNotDisturb = [&ticker] { return ticker.doNotDisturb(); };
    hooks.notify = [&ticker](const QString &topic, const QString &summary, const QString &body) {
        ticker.send(topic, summary, body);
    };
    hooks.openCard = openCard;
    hooks.turnOff = [](const QString &entry) {
        // One argument, so no name can be read as another option.
        QProcess::startDetached(splitRockProgram(), {QStringLiteral("--card"), QStringLiteral("health"), QStringLiteral("--turn-off=") + entry});
    };
    hooks.appStoreMissing = [] { return AppStore::look().missing(); };
    hooks.takesPoints = [] { return splitrock::computerTakesPoints(); };
    hooks.reportHere = [] { return QFileInfo(QStringLiteral("/usr/bin/inputos-report")).isExecutable(); };
    hooks.protectorHere = [] { return splitrock::protectorSetUp(); };
    hooks.startsAfresh = [] { return QSysInfo::productType() == QLatin1String("inputos"); };
    hooks.thingsCameOver = [] {
        return thingsCameOver(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                              + QStringLiteral("/split-rock/bring"));
    };
    // While packages are being changed, the files already look new: asking for a
    // restart or a sign-out then would stop the update halfway. And without
    // start-up files a restart may not come back.
    const auto packagesChanging = [] { return QFileInfo::exists(QStringLiteral("/var/lib/pacman/db.lck")); };
    hooks.restartNeeded = [packagesChanging] {
        if (packagesChanging() || splitrock::startFilesMissing())
            return QString();
        struct utsname running {};
        if (uname(&running) != 0)
            return QString();
        const QString kernel = QString::fromLocal8Bit(running.release);
        return QFileInfo::exists(QStringLiteral("/usr/lib/modules/") + kernel) ? QString() : kernel;
    };
    hooks.promptRestart = [] {
        QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.kde.LogoutPrompt"), QStringLiteral("/LogoutPrompt"),
                                                           QStringLiteral("org.kde.LogoutPrompt"), QStringLiteral("promptReboot"));
        QDBusConnection::sessionBus().asyncCall(call);
    };
    hooks.signOutNeeded = [packagesChanging] { return packagesChanging() ? QString() : desktopChangedSinceSignIn(); };
    hooks.promptSignOut = [] {
        QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.kde.LogoutPrompt"), QStringLiteral("/LogoutPrompt"),
                                                           QStringLiteral("org.kde.LogoutPrompt"), QStringLiteral("promptLogout"));
        QDBusConnection::sessionBus().asyncCall(call);
    };
    // Shuffle's trial, where inputOS keeps one (its keyportal writes this).
    hooks.trial = [](const QDate &today) {
        return readTrial(qEnvironmentVariable("SPLIT_ROCK_TRIAL_STATUS", QStringLiteral("/var/lib/inputos/shuffle/status")),
                         today, clockSetByNetwork());
    };
    // Its own polkit action allows this one command to whoever is at the PC,
    // without a password. A look that is at work is waited for.
    hooks.putOffSwitch = [&core](std::function<void(bool)> done) {
        auto *process = new QProcess;
        process->setProcessChannelMode(QProcess::ForwardedChannels);
        process->setStandardInputFile(QProcess::nullDevice());
        QObject::connect(process, &QProcess::finished, process, [process, done, &core](int code, QProcess::ExitStatus status) {
            process->deleteLater();
            if (core)
                done(status == QProcess::NormalExit && code == 0);
        });
        QObject::connect(process, &QProcess::errorOccurred, process, [process, done, &core](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart)
                return;
            process->deleteLater();
            if (core)
                done(false);
        });
        process->start(QStringLiteral("pkexec"), {QStringLiteral("/usr/bin/keyportal"), QStringLiteral("put-off")});
    };
    // The backup to another drive, by the note its program keeps.
    hooks.backup = [] { return readBackup(backupNote()); };
    // What the installer saved to a USB drive before it erased the old
    // system, by its note, and what this person answered.
    hooks.savedThings = [] {
        const passwd *me = getpwuid(getuid());
        return readSavedThings(qEnvironmentVariable("SPLIT_ROCK_SAVED_THINGS", QStringLiteral("/etc/split-rock/saved-things.json")),
                               QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                                   + QStringLiteral("/split-rock/bring/saved-things.json"),
                               me ? QString::fromLocal8Bit(me->pw_name) : QString());
    };
    hooks.welcome = [] { return welcomeNow(); };
    hooks.openUrl = [](const QString &url) { QProcess::startDetached(QStringLiteral("xdg-open"), {url}); };
    // Shuffle's bottom surface is the one part every Shuffle install has.
    hooks.shuffle = [] {
        return !QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                       QStringLiteral("plasma/plasmoids/co.goodinput.shuffle.bottomsurface"),
                                       QStandardPaths::LocateDirectory).isEmpty();
    };
    hooks.openNotifications = [&offeredService](const QString &screen) {
        if (offeredService)
            Q_EMIT offeredService->OpenNotifications(screen);
    };
    // KDE's settings pages are plugins; System Settings opens one by name.
    hooks.hasSettings = [](const QString &page) {
        for (const QString &plugins : QCoreApplication::libraryPaths()) {
            if (QFile::exists(plugins + QStringLiteral("/plasma/kcms/systemsettings/") + page + QStringLiteral(".so")))
                return true;
        }
        return false;
    };
    hooks.openSettings = [](const QString &page) {
        const QString settings = QStandardPaths::findExecutable(QStringLiteral("systemsettings"));
        if (!settings.isEmpty())
            QProcess::startDetached(settings, {page});
        else
            QProcess::startDetached(QStringLiteral("kcmshell6"), {page});
    };
    hooks.bringBack = [&kadunce, &core] {
        kadunce.bringBack([](const QString &id) { launchApp(id); },
                          [&core](const BringBackRun &run) {
                              if (core)
                                  core->broughtBack(run);
                          });
    };
    hooks.dismissSavedSession = [&kadunce] { kadunce.dismissSavedSession(); };
    hooks.openApps = [](const QStringList &ids) {
        for (const QString &id : ids)
            launchApp(id);
    };
    hooks.openNewWindows = [](const QStringList &ids) {
        for (const QString &id : ids)
            launchNewWindow(id);
    };
    hooks.currentLayout = [&kadunceLayouts](std::function<void(std::optional<CurrentDesk>)> answered) {
        kadunceLayouts.currentLayout(std::move(answered));
    };
    hooks.arrangeLayout = [&kadunceLayouts](const QList<LayoutGroup> &groups, std::function<void(const LayoutPlan &)> armed,
                                            std::function<void(const LayoutRun &)> done) {
        kadunceLayouts.arrange(groups, std::move(armed), std::move(done));
    };
    // The copies below are compared first, so a setting changed a moment ago
    // is in the list a person opens.
    std::function<void()> freshSettings;
    hooks.readHistory = [&freshSettings](std::function<void(const std::optional<QList<QVariantMap>> &)> answered) {
        if (freshSettings)
            freshSettings();
        readHistory(std::move(answered));
    };
    hooks.putBack = [](const QStringList &ids, std::function<void(const ChangeEnd &)> ended) {
        changeWith(QStringList{QStringLiteral("--put-back")} + ids, std::move(ended));
    };
    // The copies below, once there are any.
    std::function<bool(bool)> settingUp;
    hooks.desktopSetUp = [&settingUp](bool begins) {
        return settingUp && settingUp(begins);
    };
    hooks.undoChange = [](const QString &record, std::function<void(const ChangeEnd &)> ended) {
        changeWith({QStringLiteral("--undo-change"), record}, std::move(ended));
    };
    Core desk(parser.isSet(folderOption) ? parser.value(folderOption) : Core::defaultFolder(),
              parser.isSet(settingsOption) ? parser.value(settingsOption) : Core::defaultSettings(), hooks);
    core = &desk;
    // Search's Helpers row offers the app store from the first, where the
    // computer has none.
    desk.lookAtAppStore();
    desk.lookAtProtector();
    desk.lookAtBring();

    CoreService offered(&desk);
    offeredService = &offered;
    if (!offered.publish(bus))
        return 1;
    const auto claimed = bus.interface()->registerService(service, QDBusConnectionInterface::DontQueueService,
                                                          QDBusConnectionInterface::DontAllowReplacement);
    if (!claimed.isValid() || claimed.value() != QDBusConnectionInterface::ServiceRegistered)
        return 0; // Another started at the same moment.

    // The first look once the session has settled, then on the schedule.
    // Looking costs one call to the file system, so it never wakes the
    // computer for long.
    QTimer::singleShot(std::chrono::seconds(20), &desk, [&desk] { desk.check(); });
    QTimer every;
    every.setInterval(std::chrono::minutes(qMax(1, parser.value(everyOption).toInt())));
    QObject::connect(&every, &QTimer::timeout, &desk, [&desk] { desk.check(); });
    every.start();

    // Updates: a first look once the network has had time to come up, then on
    // the schedule by the clock on the wall, since a timer stands still while
    // the computer sleeps, and again a little after an update ends. Asking
    // every few minutes costs nothing until a look is due.
    UpdatesLooker updates([&desk] { desk.beginLook(QStringLiteral("updates")); }, [&desk](const UpdatesLook &look) { desk.seeUpdates(look); });
    const auto lookForUpdates = [&desk, &updates] {
        if (desk.watchesUpdates())
            updates.look();
    };
    QObject::connect(&desk, &Core::updatesWanted, &desk, lookForUpdates);
    QTimer::singleShot(std::chrono::seconds(30), &desk, lookForUpdates);
    QTimer updatesEvery;
    updatesEvery.setInterval(std::chrono::minutes(5));
    QDateTime asked = QDateTime::currentDateTimeUtc();
    bool slept = false;
    const int updatesHours = parser.value(updatesOption).toInt();
    QObject::connect(&updatesEvery, &QTimer::timeout, &desk, [&updates, &asked, &slept, lookForUpdates, updatesHours] {
        // Far more time went by than the timer counted: the computer slept.
        const QDateTime before = std::exchange(asked, QDateTime::currentDateTimeUtc());
        slept = slept || before.secsTo(asked) > 15 * 60;
        if (!updates.due(slept, updatesHours))
            return;
        slept = false;
        lookForUpdates();
    });
    updatesEvery.start();
    // What changes when an update finishes: pacman's log, and the mark each
    // Flatpak installation, the system's and the person's own, sets on every
    // install or update. A mark is replaced, not edited, so its folder is
    // watched too, and the mark again whenever it comes back.
    const QStringList flatpaks{QStringLiteral("/var/lib/flatpak"),
                               QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                                   + QStringLiteral("/flatpak")};
    QStringList marks{QStringLiteral("/var/log/pacman.log")};
    for (const QString &flatpak : flatpaks)
        marks.append(flatpak + QStringLiteral("/.changed"));
    QFileSystemWatcher logWatcher;
    QTimer settled;
    settled.setSingleShot(true);
    settled.setInterval(std::chrono::minutes(2));
    QObject::connect(&settled, &QTimer::timeout, &desk, lookForUpdates);
    const auto watchMarks = [&logWatcher, marks, flatpaks] {
        for (const QString &mark : marks) {
            if (!logWatcher.files().contains(mark) && QFile::exists(mark))
                logWatcher.addPath(mark);
        }
        for (const QString &flatpak : flatpaks) {
            if (!logWatcher.directories().contains(flatpak) && QFileInfo(flatpak).isDir())
                logWatcher.addPath(flatpak);
        }
    };
    watchMarks();
    // Health: once a week, counted from the last look, so a computer that was
    // off or asleep looks soon after it is back. Asking each hour costs
    // nothing until the week is up.
    HealthLooker health([&desk] { desk.beginLook(QStringLiteral("health")); }, [&desk](const HealthLook &look) { desk.seeHealth(look); });
    const auto lookAtHealth = [&desk, &health] {
        if (desk.healthDue())
            health.look();
    };
    QObject::connect(&desk, &Core::healthWanted, &desk, [&health] { health.look(); });
    QTimer::singleShot(std::chrono::minutes(10), &desk, lookAtHealth);
    QTimer healthEvery;
    healthEvery.setInterval(std::chrono::hours(1));
    QObject::connect(&healthEvery, &QTimer::timeout, &desk, lookAtHealth);
    healthEvery.start();

    // Windows installers: a new .exe or .msi in the Downloads folder, a few
    // seconds after the folder stops changing, so a download has finished
    // and been named. Only files that arrive while Core runs count; one
    // already there was seen before, or arrived when nobody asked.
    const QString downloads = parser.isSet(downloadsOption)
        ? parser.value(downloadsOption)
        : QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    const QDateTime started = QDateTime::currentDateTime();
    QSet<QString> installersSeen;
    QFileSystemWatcher downloadsWatcher;
    // A folder on a network drive is left alone: while that is away, even a
    // look at it would hold up everything Core answers.
    if (!downloads.isEmpty() && !splitrock::core::onNetwork(downloads) && QFileInfo(downloads).isDir())
        downloadsWatcher.addPath(downloads);
    QTimer downloadsSettled;
    downloadsSettled.setSingleShot(true);
    downloadsSettled.setInterval(std::chrono::seconds(5));
    QObject::connect(&downloadsWatcher, &QFileSystemWatcher::directoryChanged, &desk, [&downloadsSettled] {
        downloadsSettled.start();
    });
    QObject::connect(&downloadsSettled, &QTimer::timeout, &desk, [&desk, downloads, started, &installersSeen] {
        if (!desk.watchesDownloads() || splitrock::core::onNetwork(downloads))
            return;
        const QFileInfoList files = QDir(downloads).entryInfoList({QStringLiteral("*.exe"), QStringLiteral("*.msi"),
                                                                   QStringLiteral("*.EXE"), QStringLiteral("*.MSI")},
                                                                  QDir::Files, QDir::Time);
        for (const QFileInfo &file : files) {
            if (file.lastModified() < started || installersSeen.contains(file.fileName()))
                continue;
            installersSeen.insert(file.fileName());
            desk.seeInstaller(file.fileName());
        }
    });

    // Tidy up Downloads: what Downloads and the Desktop hold, with each look at
    // the drive and when a download has settled.
    QStringList tidied;
    const QString desktop = parser.isSet(desktopOption) ? parser.value(desktopOption)
                                                        : QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    for (const QString &folder : {downloads, desktop}) {
        if (!folder.isEmpty() && !splitrock::core::onNetwork(folder) && QFileInfo(folder).isDir() && QDir(folder) != QDir::home() && !tidied.contains(folder))
            tidied.append(folder);
    }
    // Counted apart from Core's own work, which a slow drive then never holds
    // up, and one count at a time.
    QThreadPool counters;
    counters.setMaxThreadCount(1);
    bool counting = false;
    const auto measureTidy = [&desk, &counters, &counting, tidied] {
        QStringList now = tidied;
        // One may have been mounted since.
        now.removeIf([](const QString &folder) { return splitrock::core::onNetwork(folder); });
        if (!desk.watchesTidy() || now.isEmpty() || counting)
            return;
        counting = true;
        desk.beginLook(QStringLiteral("downloads"));
        counters.start([&desk, &counting, now] {
            const qint64 held = heldKb(now);
            QMetaObject::invokeMethod(&desk, [&desk, &counting, held] {
                counting = false;
                desk.seeTidy(held);
            }, Qt::QueuedConnection);
        });
    };
    QTimer::singleShot(std::chrono::minutes(5), &desk, measureTidy);
    QObject::connect(&every, &QTimer::timeout, &desk, measureTidy);
    QObject::connect(&downloadsSettled, &QTimer::timeout, &desk, measureTidy);

    // The desktop's settings: compared with Core's copies five seconds after
    // a file changes, and with each look at the drive. A settings
    // file is replaced when written, not edited, so the folder is watched,
    // and each file again whenever it comes back.
    const QString settingsFolder = parser.isSet(folderOption) ? parser.value(folderOption) + QStringLiteral("/settings")
                                                              : splitrock::SettingsHistory::defaultFolder();
    splitrock::SettingsHistory settingsHistory(settingsFolder,
                                               QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation));
    settingsHistory.setStarted(QDateTime::currentDateTime());
    QFileSystemWatcher desktopWatcher;
    const QString coreSettings = parser.isSet(settingsOption) ? parser.value(settingsOption) : Core::defaultSettings();
    QTimer settingsSettled;
    settingsSettled.setSingleShot(true);
    settingsSettled.setInterval(std::chrono::seconds(5));
        const auto watchSettings = [&desktopWatcher, &settingsHistory] {
        if (!desktopWatcher.directories().contains(settingsHistory.configHome()) && QFileInfo(settingsHistory.configHome()).isDir())
            desktopWatcher.addPath(settingsHistory.configHome());
        for (const QString &file : splitrock::SettingsHistory::watched()) {
            const QString path = settingsHistory.pathOf(file);
            if (!desktopWatcher.files().contains(path) && QFile::exists(path))
                desktopWatcher.addPath(path);
        }
    };
    const auto compareSettings = [&desk, &settingsHistory, &watchSettings, coreSettings] {
        // Core switched off as a whole keeps no copies either.
        if (!QSettings(splitrock::soundSettings(coreSettings), QSettings::IniFormat).value(QStringLiteral("Enabled"), true).toBool())
            return;
        const auto changed = settingsHistory.look(QDateTime::currentDateTime());
        // Programs save beside the settings all day long. Only a look that
        // found something is said, or the eyes would never be still.
        if (!changed.isEmpty())
            desk.beginLook(QStringLiteral("settings"));
        desk.seeSettings(int(changed.size()), settingsHistory.count());
        if (!changed.isEmpty()) {
            qInfo().noquote() << QStringLiteral("Core: %1 settings changed").arg(changed.size());
            desk.historyMoved();
        }
        watchSettings();
    };
    freshSettings = [&settingsHistory, coreSettings] {
        if (QSettings(splitrock::soundSettings(coreSettings), QSettings::IniFormat).value(QStringLiteral("Enabled"), true).toBool())
            settingsHistory.look(QDateTime::currentDateTime());
    };
    settingUp = [&desk, &settingsHistory, coreSettings](bool begins) {
        if (!QSettings(coreSettings, QSettings::IniFormat).value(QStringLiteral("Enabled"), true).toBool())
            return false;
        const QDateTime now = QDateTime::currentDateTime();
        bool quiet = true;
        if (begins)
            quiet = settingsHistory.beginSetUp(now);
        else
            settingsHistory.endSetUp(now);
        desk.historyMoved();
        return quiet;
    };
    // Started once and not anew: programs save beside the settings all day
    // long, and a folder that never rests would never be compared.
    const auto settle = [&settingsSettled] {
        if (!settingsSettled.isActive())
            settingsSettled.start();
    };
    QObject::connect(&desktopWatcher, &QFileSystemWatcher::directoryChanged, &desk, settle);
    QObject::connect(&desktopWatcher, &QFileSystemWatcher::fileChanged, &desk, settle);
    QObject::connect(&settingsSettled, &QTimer::timeout, &desk, compareSettings);
    QObject::connect(&every, &QTimer::timeout, &desk, compareSettings);
    QTimer::singleShot(std::chrono::seconds(15), &desk, compareSettings);

    // Protector's alerts, from the register on the system bus.
    ProtectorWatch protector(QDBusConnection::systemBus(), [&desk](const QVariantMap &alert) { desk.seeProtector(alert); });
    protector.start();

    // Devices: a first list of each kind once the session has settled, then
    // whenever the system bus says something about them changed.
    DeviceWatcher devices(QDBusConnection::systemBus(), [&desk](DeviceKind kind, const QList<Device> &present) {
        desk.seeDevices(kind, present);
    }, [&desk](const QStringList &filesystems) { desk.seeFilesystems(filesystems); });
    // A card that waits for the welcome to end; nothing is looked at while
    // none does.
    QTimer waiting;
    waiting.setInterval(std::chrono::seconds(5));
    QObject::connect(&waiting, &QTimer::timeout, &desk, [&desk] {
        if (desk.openWaits())
            desk.openWaiting();
    });
    waiting.start();
    QTimer::singleShot(std::chrono::seconds(30), &desk, [&devices, &desk] {
        if (desk.watchesDevices() || desk.awaitsSavedThings())
            devices.start();
    });
    // Game controllers and screens are read from the kernel's own folders,
    // which cost a few small reads: when a node comes or goes in /dev/input,
    // and every half minute, since a screen plugged in says so nowhere Core
    // can watch without the desktop's own display service.
    const auto listLocal = [&desk] {
        if (!desk.watchesDevices())
            return;
        desk.seeDevices(DeviceKind::Controller, controllersIn());
        desk.seeDevices(DeviceKind::Screen, screensIn());
    };
    QFileSystemWatcher inputWatcher;
    if (QFileInfo(QStringLiteral("/dev/input")).isDir())
        inputWatcher.addPath(QStringLiteral("/dev/input"));
    QTimer inputSettled;
    inputSettled.setSingleShot(true);
    inputSettled.setInterval(std::chrono::seconds(3));
    QObject::connect(&inputWatcher, &QFileSystemWatcher::directoryChanged, &desk, [&inputSettled] { inputSettled.start(); });
    QObject::connect(&inputSettled, &QTimer::timeout, &desk, listLocal);
    QTimer localEvery;
    localEvery.setInterval(std::chrono::seconds(30));
    QObject::connect(&localEvery, &QTimer::timeout, &desk, listLocal);
    QTimer::singleShot(std::chrono::seconds(30), &desk, [&localEvery, listLocal] {
        listLocal();
        localEvery.start();
    });

    // Nothing opens apps at sign-in but the desktop's own session restore:
    // Core neither offers Workspace Memory's bring-back, nor opens accepted
    // automations or offers new ones, nor opens layouts marked for sign-in
    // (docs/CORE.md § Workspace Memory). Layouts open when the person asks.

    // Settings, such as how readily Core speaks, take effect when they are
    // written. The folder is watched, since a settings file is replaced, not
    // edited, when it is saved.
    const QString settingsFile = parser.isSet(settingsOption) ? parser.value(settingsOption) : Core::defaultSettings();
    QFileSystemWatcher settingsWatcher({QFileInfo(settingsFile).absolutePath()});
    QDateTime settingsSaved = QFileInfo(settingsFile).lastModified();
    QObject::connect(&settingsWatcher, &QFileSystemWatcher::directoryChanged, &desk,
                     [&desk, settingsFile, &settingsSaved] {
                         const QDateTime saved = QFileInfo(settingsFile).lastModified();
                         if (saved == settingsSaved)
                             return;
                         settingsSaved = saved;
                         desk.reconsider();
                     });
    // The person opened Core's eyes again: everything that waits for a
    // schedule is looked at now.
    QObject::connect(&desk, &Core::awakeChanged, &desk, [&devices, &desk, compareSettings, lookForUpdates, measureTidy, listLocal](bool on) {
        if (!on)
            return;
        desk.historyMoved();
        compareSettings();
        measureTidy();
        lookForUpdates();
        if (desk.watchesDevices()) {
            devices.start();
            listLocal();
        }
    });
    // What changed lately, ready before anyone asks for it, and read again
    // when the package log says something was installed or updated.
    QTimer::singleShot(std::chrono::seconds(45), &desk, [&desk] { desk.historyMoved(); });
    QObject::connect(&settled, &QTimer::timeout, &desk, [&desk] { desk.historyMoved(); });
    // An update ending is seen two minutes after the last change.
    const auto changed = [&settled, watchMarks] {
        watchMarks();
        settled.start();
    };
    QObject::connect(&logWatcher, &QFileSystemWatcher::fileChanged, &desk, changed);
    QObject::connect(&logWatcher, &QFileSystemWatcher::directoryChanged, &desk, changed);

    return app.exec();
}

#include "main.moc"
