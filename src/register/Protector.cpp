// SPDX-License-Identifier: GPL-2.0-or-later
#include "register/Protector.h"

#include "app/ShuffleSettings.h"
#include "register/HomeCopies.h"
#include "register/Upkeep.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

#include <memory>
#include <optional>
#include <sys/stat.h>
#include <unistd.h>

namespace splitrock::reg {

namespace {

// Whether what is dated DATE came with the restore point the computer was
// started from, as the kernel's own line tells.
bool cameWithRestorePoint(const QDateTime &date, const QString &proc)
{
    static const QRegularExpression point(QStringLiteral(R"(subvol=\S*/\d+/snapshot)"));
    static const QRegularExpression started(QStringLiteral(R"((?:^|\n)btime (\d+))"));
    QFile line(proc + QStringLiteral("/cmdline"));
    if (!line.open(QIODevice::ReadOnly) || !point.match(QString::fromUtf8(line.readAll())).hasMatch())
        return false;
    QFile stat(proc + QStringLiteral("/stat"));
    const QRegularExpressionMatch at = started.match(stat.open(QIODevice::ReadOnly) ? QString::fromLatin1(stat.readAll()) : QString());
    return at.hasMatch() && date.toSecsSinceEpoch() < at.captured(1).toLongLong();
}

const QString SecretsKey = QStringLiteral("split-rock-secrets");
// A watched file moved or given another name, which is not a read: then read
// under the new name, the read watch would never see it.
const QString MovedKey = QStringLiteral("split-rock-secrets-moved");

QJsonObject readJson(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

bool writeJson(const QString &path, const QJsonObject &object)
{
    QFile file(path + QStringLiteral(".new"));
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(object).toJson()) <= 0)
        return false;
    file.close();
    QFile::remove(path);
    return QFile::rename(path + QStringLiteral(".new"), path);
}

// A download still arriving: browsers write to a name of their own and
// rename it when it is whole.
bool partial(const QString &name)
{
    static const QStringList endings{QStringLiteral(".part"), QStringLiteral(".crdownload"), QStringLiteral(".download"),
                                     QStringLiteral(".partial"), QStringLiteral(".tmp"), QStringLiteral(".opdownload")};
    for (const QString &ending : endings) {
        if (name.endsWith(ending, Qt::CaseInsensitive))
            return true;
    }
    return name.startsWith(QLatin1Char('.'));
}

QString familyWords(const QString &family)
{
    if (family == QLatin1String("keys"))
        return QStringLiteral("your SSH or signing keys");
    if (family == QLatin1String("keyring"))
        return QStringLiteral("the desktop's saved passwords");
    return QStringLiteral("a browser's saved passwords and sign-ins");
}

QJsonArray actions(std::initializer_list<const char *> names)
{
    QJsonArray list;
    for (const char *name : names)
        list.append(QString::fromLatin1(name));
    return list;
}

int runQuick(const QStringList &command, QString *output)
{
    if (command.isEmpty())
        return -2;
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(command.first(), command.mid(1));
    if (!process.waitForStarted(3000))
        return -2;
    process.closeWriteChannel();
    if (!process.waitForFinished(15000)) {
        process.kill();
        process.waitForFinished(1000);
        return -1;
    }
    if (output)
        *output = QString::fromUtf8(process.readAll());
    return process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
}

} // namespace

// Whether the open file holds exactly size bytes with that SHA-256. Never
// more than size + 1 bytes are read, whatever happens to the file meanwhile.
bool sameContents(int fd, qint64 size, const QString &sha256)
{
    if (size < 0 || ::lseek(fd, 0, SEEK_SET) != 0)
        return false;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    char buffer[65536];
    qint64 total = 0;
    while (total <= size) {
        const qint64 want = std::min<qint64>(sizeof buffer, size + 1 - total);
        const ssize_t got = ::read(fd, buffer, size_t(want));
        if (got < 0 && errno == EINTR)
            continue;
        if (got <= 0)
            break;
        hash.addData(QByteArrayView(buffer, got));
        total += got;
    }
    return total == size && QString::fromLatin1(hash.result().toHex()) == sha256;
}

Protector::Protector(Record *record, Options options, QObject *parent)
    : QObject(parent)
    , m_record(record)
    , m_options(std::move(options))
    , m_quarantine(m_options.folder + QStringLiteral("/set-aside"))
{
    if (!m_options.quick)
        m_options.quick = runQuick;
}

int Protector::quick(const QStringList &command, QString *output) const
{
    return m_options.quick(command, output);
}

void Protector::load()
{
    QDir().mkpath(m_options.folder);
    QFile::setPermissions(m_options.folder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    m_settings = readJson(m_options.folder + QStringLiteral("/settings.json"));
    const QJsonObject known = readJson(m_options.folder + QStringLiteral("/known.json"));
    m_startupKnown = known.contains(QStringLiteral("startup"));
    const QJsonObject startup = known.value(QStringLiteral("startup")).toObject();
    for (auto it = startup.begin(); it != startup.end(); ++it)
        m_startup.insert(it.key(), it.value().toString());
    m_accountsKnown = known.contains(QStringLiteral("accounts"));
    const QJsonObject accounts = known.value(QStringLiteral("accounts")).toObject();
    for (auto it = accounts.begin(); it != accounts.end(); ++it)
        m_accounts.insert(it.key(), uint(it.value().toInt()));
    m_alerts = readJson(m_options.folder + QStringLiteral("/alerts.json")).value(QStringLiteral("open")).toArray();
    m_weekly = known.value(QStringLiteral("weekly")).toObject();
    const QJsonObject upkeep = known.value(QStringLiteral("upkeep")).toObject();
    m_upkeepOpen = upkeep.value(QStringLiteral("open")).toObject();
    for (const QJsonValue &key : upkeep.value(QStringLiteral("kept")).toArray())
        m_upkeepKept.insert(key.toString());
    m_driveSaid = upkeep.value(QStringLiteral("drives")).toObject();
    const QJsonArray putBack = known.value(QStringLiteral("putBack")).toArray();
    for (const QJsonValue &value : putBack) {
        const QJsonObject one = value.toObject();
        m_putBack.append({one.value(QStringLiteral("path")).toString(), qint64(one.value(QStringLiteral("size")).toDouble(-1)),
                          one.value(QStringLiteral("sha256")).toString()});
    }
}

void Protector::save() const
{
    writeJson(m_options.folder + QStringLiteral("/settings.json"), m_settings);
    QJsonObject startup;
    for (auto it = m_startup.cbegin(); it != m_startup.cend(); ++it)
        startup.insert(it.key(), it.value());
    QJsonObject accounts;
    for (auto it = m_accounts.cbegin(); it != m_accounts.cend(); ++it)
        accounts.insert(it.key(), int(it.value()));
    QJsonArray putBack;
    for (const PutBack &one : m_putBack)
        putBack.append(QJsonObject{{QStringLiteral("path"), one.path},
                                   {QStringLiteral("size"), double(one.size)},
                                   {QStringLiteral("sha256"), one.sha256}});
    QJsonArray kept;
    for (const QString &key : m_upkeepKept)
        kept.append(key);
    QJsonObject known{{QStringLiteral("weekly"), m_weekly},
                      {QStringLiteral("putBack"), putBack},
                      {QStringLiteral("upkeep"), QJsonObject{{QStringLiteral("open"), m_upkeepOpen},
                                                            {QStringLiteral("kept"), kept},
                                                            {QStringLiteral("drives"), m_driveSaid}}}};
    if (m_startupKnown)
        known.insert(QStringLiteral("startup"), startup);
    if (m_accountsKnown)
        known.insert(QStringLiteral("accounts"), accounts);
    writeJson(m_options.folder + QStringLiteral("/known.json"), known);
    writeJson(m_options.folder + QStringLiteral("/alerts.json"), QJsonObject{{QStringLiteral("open"), m_alerts}});
}

bool Protector::on(const QString &sense) const
{
    return m_settings.value(sense).toBool(true);
}

QList<Home> Protector::homes() const
{
    return readHomes(m_options.passwd);
}

void Protector::tightenAsTheSystemSays()
{
    const QString root = m_options.systemRoot;
    QFile release(root + QStringLiteral("/etc/os-release"));
    if (!release.open(QIODevice::ReadOnly))
        return;
    static const QRegularExpression id(QStringLiteral("^ID=\"?inputos\"?$"), QRegularExpression::MultilineOption);
    if (!id.match(QString::fromUtf8(release.readAll())).hasMatch())
        return;
    if (!QFileInfo::exists(m_options.tightening + QStringLiteral("/sysctl.conf")))
        return;
    const QStringList kinds{QStringLiteral("sysctl"), QStringLiteral("modprobe")};
    for (const QString &kind : kinds) {
        // Any link, to the file or to /dev/null, or a file of the person's
        // own, is a choice already made.
        if (QFileInfo(root + QStringLiteral("/etc/%1.d/60-split-rock-protector.conf").arg(kind)).isSymLink()
            || QFileInfo::exists(root + QStringLiteral("/etc/%1.d/60-split-rock-protector.conf").arg(kind)))
            return;
    }
    for (const QString &kind : kinds) {
        QDir().mkpath(root + QStringLiteral("/etc/%1.d").arg(kind));
        if (!QFile::link(m_options.tightening + QStringLiteral("/%1.conf").arg(kind),
                         root + QStringLiteral("/etc/%1.d/60-split-rock-protector.conf").arg(kind)))
            return;
    }
    quick({QStringLiteral("sysctl"), QStringLiteral("--system")});
    m_record->write(QJsonObject{{QStringLiteral("id"), m_record->newId()},
                                {QStringLiteral("kind"), QStringLiteral("change")},
                                {QStringLiteral("step"), QStringLiteral("done")},
                                {QStringLiteral("job"), QStringLiteral("tightening")},
                                {QStringLiteral("arguments"), QJsonArray{QStringLiteral("on")}},
                                {QStringLiteral("uid"), 0},
                                {QStringLiteral("for"), -1},
                                {QStringLiteral("title"), QStringLiteral("System tightening on, as inputOS starts")},
                                {QStringLiteral("undo"), QStringLiteral("Protector: System tightening, Turn off")}});
}

void Protector::start()
{
    load();
    tightenAsTheSystemSays();
    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString &) {
        // Folders and files are looked at again together; a burst of
        // changes is one look.
        QTimer::singleShot(200, this, &Protector::lookAtDownloads);
    });
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
        // A folder's watch says only what comes and goes, not a file written
        // over in place: a put-back download has a watch of its own, so cp
        // onto it is checked.
        const bool putBack = std::any_of(m_putBack.cbegin(), m_putBack.cend(), [&path](const PutBack &one) { return one.path == path; });
        if (putBack)
            QTimer::singleShot(200, this, &Protector::lookAtDownloads);
        else if (path.endsWith(QLatin1String("passwd")))
            QTimer::singleShot(500, this, &Protector::lookAtAccounts);
        else
            QTimer::singleShot(500, this, &Protector::lookAtStartup);
    });
    m_poll = new QTimer(this);
    m_poll->setInterval(m_options.poll);
    connect(m_poll, &QTimer::timeout, this, [this] {
        lookAtStartup();
        lookAtAccounts();
        lookAtDownloads();
        watchSecrets();
        // The weekly check runs by itself when a week has passed.
        const QDateTime last = QDateTime::fromString(m_weekly.value(QStringLiteral("time")).toString(), Qt::ISODate);
        if (!m_checking && (!last.isValid() || last.daysTo(QDateTime::currentDateTimeUtc()) >= 7))
            weeklyCheck([](int) {});
    });
    m_poll->start();
    m_findDownloads = new QTimer(this);
    m_findDownloads->setInterval(m_options.findDownloads);
    connect(m_findDownloads, &QTimer::timeout, this, &Protector::findDownloads);
    m_findDownloads->start();
    for (const PutBack &one : std::as_const(m_putBack)) {
        if (QFileInfo::exists(one.path))
            m_watcher->addPath(one.path);
    }
    // Upkeep looks a few minutes after the system starts, once the boot's
    // own services have settled, then every hour.
    m_running.start();
    m_upkeep = new QTimer(this);
    m_upkeep->setInterval(m_options.upkeepPoll);
    connect(m_upkeep, &QTimer::timeout, this, &Protector::lookAtUpkeep);
    QTimer::singleShot(m_options.upkeepFirst, this, [this] {
        lookAtUpkeep();
        m_upkeep->start();
    });
    m_audit = new QTimer(this);
    m_audit->setInterval(m_options.auditPoll);
    connect(m_audit, &QTimer::timeout, this, &Protector::readAudit);

    lookAtStartup();
    lookAtAccounts();
    lookAtDownloads();
    watchSecrets();
    if (m_options.passwd.startsWith(QLatin1Char('/')))
        m_watcher->addPath(m_options.passwd);
    save();
}

namespace {
// Text from files a person or a download controls (a file's name, a
// launcher's Name or Exec) is shown under Protector's name: one plain line,
// with no control characters, never longer than it needs to be.
QString plainLine(const QString &text, int most)
{
    QString line;
    line.reserve(qMin(text.size(), qsizetype(most)));
    for (const QChar c : text) {
        if (c.category() == QChar::Other_Control || c.category() == QChar::Other_Format || c == QChar::LineSeparator
            || c == QChar::ParagraphSeparator)
            line += QLatin1Char(' ');
        else
            line += c;
    }
    line = line.simplified();
    return line.size() > most ? line.left(most - 1) + QChar(0x2026) : line;
}
}

int Protector::counted(const QString &key)
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    Burst &burst = m_bursts[key];
    if (!burst.since.isValid() || burst.since.secsTo(now) >= 3600)
        burst = Burst{now, 0};
    return ++burst.count;
}

QJsonObject Protector::raise(QJsonObject alert)
{
    for (const auto &[key, most] : {std::pair{QStringLiteral("title"), 160}, std::pair{QStringLiteral("body"), 600},
                                    std::pair{QStringLiteral("file"), 200}, std::pair{QStringLiteral("name"), 200},
                                    std::pair{QStringLiteral("program"), 300}, std::pair{QStringLiteral("signature"), 120},
                                    std::pair{QStringLiteral("command"), 300}}) {
        if (alert.contains(key))
            alert.insert(key, plainLine(alert.value(key).toString(), most));
    }
    // A path is kept whole, since it names what Stop acts on, but never
    // longer than a path can be.
    if (alert.value(QStringLiteral("path")).toString().size() > 4096)
        alert.insert(QStringLiteral("path"), alert.value(QStringLiteral("path")).toString().left(4096));
    // At most twenty of one kind for one person an hour, then one line
    // saying more came: nothing anyone plants can wash the record away.
    {
        const QString key = QStringLiteral("%1|%2|%3").arg(alert.value(QStringLiteral("for")).toInt(-1))
                                .arg(alert.value(QStringLiteral("rule")).toString(), alert.value(QStringLiteral("level")).toString());
        const QDateTime now = QDateTime::currentDateTimeUtc();
        const int count = counted(key);
        if (count > MaxPerHour) {
            if (count == MaxPerHour + 1) {
                QJsonObject more{{QStringLiteral("id"), m_record->newId()},
                                 {QStringLiteral("kind"), QStringLiteral("protector")},
                                 {QStringLiteral("step"), QStringLiteral("alert")},
                                 {QStringLiteral("rule"), alert.value(QStringLiteral("rule"))},
                                 {QStringLiteral("for"), alert.value(QStringLiteral("for"))},
                                 {QStringLiteral("level"), alert.value(QStringLiteral("level"))},
                                 {QStringLiteral("time"), now.toString(Qt::ISODate)},
                                 {QStringLiteral("title"), QStringLiteral("Protector saw many more of these this hour")},
                                 {QStringLiteral("body"), QStringLiteral("More than %1 warnings of one kind came in an hour, so "
                                                                         "Protector stopped saying each one. Look in Protector.")
                                                              .arg(MaxPerHour)}};
                m_record->write(more);
                Q_EMIT alerted(more);
            }
            return {};
        }
    }
    alert.insert(QStringLiteral("id"), m_record->newId());
    alert.insert(QStringLiteral("time"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    QJsonObject line = alert;
    line.insert(QStringLiteral("kind"), QStringLiteral("protector"));
    line.insert(QStringLiteral("step"), QStringLiteral("alert"));
    m_record->write(line);
    if (alert.value(QStringLiteral("level")).toString() != QLatin1String("noted")) {
        m_alerts.prepend(alert);
        while (m_alerts.size() > 200)
            m_alerts.removeLast();
    }
    save();
    Q_EMIT alerted(alert);
    return alert;
}

void Protector::close(const QString &alertId)
{
    for (qsizetype i = 0; i < m_alerts.size(); ++i) {
        if (m_alerts.at(i).toObject().value(QStringLiteral("id")).toString() == alertId) {
            const int owner = m_alerts.at(i).toObject().value(QStringLiteral("for")).toInt(-1);
            m_alerts.removeAt(i);
            save();
            Q_EMIT closed(alertId, owner);
            return;
        }
    }
    save();
}

QString Protector::describe(const QString &job, const QStringList &arguments, uint uid, bool done) const
{
    if (job == QLatin1String("home-bring") && arguments.size() == 2 && isHomePath(arguments.at(1)) && !arguments.at(1).isEmpty()) {
        const QString name = QStringLiteral("“%1”").arg(plainLine(QFileInfo(arguments.at(1)).fileName(), 120));
        return (done ? QStringLiteral("Brought back %1 from an hourly copy") : QStringLiteral("Bring back %1 from an hourly copy")).arg(name);
    }
    (void)uid;
    if ((job != QLatin1String("quarantine-restore") && job != QLatin1String("quarantine-delete")) || arguments.size() != 1)
        return {};
    for (const Quarantine::Item &item : m_quarantine.items()) {
        if (item.id != arguments.first() || (uid != 0 && item.person != uid))
            continue;
        // Quoted, so a name made to read as words stays a name.
        const QString name = QStringLiteral("“%1”").arg(plainLine(QFileInfo(item.original).fileName(), 120));
        if (job == QLatin1String("quarantine-restore"))
            return QStringLiteral("Put back %1").arg(name);
        return (done ? QStringLiteral("Deleted %1 for good") : QStringLiteral("Delete %1 for good")).arg(name);
    }
    return {};
}

int Protector::describedFor(const QString &job, const QStringList &arguments, uint uid) const
{
    if (describe(job, arguments, uid, true).isEmpty())
        return -1;
    // A file brought back is the person's own.
    if (job == QLatin1String("home-bring"))
        return int(uid);
    for (const Quarantine::Item &item : m_quarantine.items()) {
        if (item.id == arguments.first())
            return int(item.person);
    }
    return -1;
}

void Protector::closeAbout(const QString &itemId)
{
    QStringList ids;
    for (const QJsonValue &value : std::as_const(m_alerts)) {
        if (value.toObject().value(QStringLiteral("item")).toString() == itemId)
            ids.append(value.toObject().value(QStringLiteral("id")).toString());
    }
    for (const QString &id : std::as_const(ids))
        close(id);
}

QJsonObject Protector::findAlert(const QString &id) const
{
    for (const QJsonValue &value : m_alerts) {
        if (value.toObject().value(QStringLiteral("id")).toString() == id)
            return value.toObject();
    }
    return {};
}

bool Protector::visible(const QJsonObject &entry, uint uid) const
{
    const int owner = entry.value(QStringLiteral("for")).toInt(-1);
    return uid == 0 || owner < 0 || uint(owner) == uid;
}

// --- Startup ---------------------------------------------------------------

void Protector::lookAtStartup()
{
    if (!on(QStringLiteral("startup")))
        return;
    const QList<Home> people = homes();
    const QList<StartupEntry> now = startupEntries(people, m_options.systemRoot);
    // Watching each folder, so a new entry is seen when it lands.
    if (m_watcher) {
        QStringList watch;
        for (const Home &home : people)
            watch << home.home + QStringLiteral("/.config/autostart") << home.home + QStringLiteral("/.config/systemd/user");
        watch << m_options.systemRoot + QStringLiteral("/etc/xdg/autostart")
              << m_options.systemRoot + QStringLiteral("/etc/systemd/system");
        for (const QString &folder : watch) {
            if (QFileInfo(folder).isDir() && !m_watcher->directories().contains(folder))
                m_watcher->addPath(folder);
        }
    }
    QHash<QString, QString> seen;
    for (const StartupEntry &entry : now) {
        seen.insert(entry.path, entry.sha256);
        if (!m_startupKnown)
            continue;
        const auto known = m_startup.constFind(entry.path);
        if (known != m_startup.constEnd() && known.value() == entry.sha256)
            continue;
        const bool changed = known != m_startup.constEnd();
        // A sign-in script that only sets harmless variables, as Shuffle's
        // own do, is noted, not said.
        if (entry.quiet) {
            // Within the same hourly allowance as warnings, so rewriting
            // such a script over and over can't wash the record away.
            if (counted(QStringLiteral("%1|startup|noted").arg(entry.uid)) <= MaxPerHour)
                m_record->write(QJsonObject{{QStringLiteral("id"), m_record->newId()},
                                        {QStringLiteral("kind"), QStringLiteral("protector")},
                                        {QStringLiteral("step"), QStringLiteral("noted")},
                                        {QStringLiteral("rule"), QStringLiteral("startup")},
                                        {QStringLiteral("for"), entry.uid},
                                        {QStringLiteral("path"), entry.path.left(4096)},
                                        {QStringLiteral("title"),
                                         QStringLiteral("%1 sets settings at sign-in").arg(entry.name.left(200))}});
            continue;
        }
        // A file one of inputOS's own packages put there, unchanged (an app
        // the stick or an update installs, as Clock's): recorded, not said.
        // Anything a package from outside that list brings is still said.
        if (entry.where == QLatin1String("system")) {
            const QString ours = ourPackageOf(entry.path, m_options.systemRoot, entry.sha256);
            if (!ours.isEmpty()) {
                if (counted(QStringLiteral("-1|startup|noted")) <= MaxPerHour)
                    m_record->write(QJsonObject{{QStringLiteral("id"), m_record->newId()},
                                                {QStringLiteral("kind"), QStringLiteral("protector")},
                                                {QStringLiteral("step"), QStringLiteral("noted")},
                                                {QStringLiteral("rule"), QStringLiteral("startup")},
                                                {QStringLiteral("for"), -1},
                                                {QStringLiteral("path"), entry.path.left(4096)},
                                                {QStringLiteral("title"),
                                                 QStringLiteral("%1 starts with the computer (came with %2)")
                                                     .arg(entry.name.left(200), ours.left(200))}});
                continue;
            }
        }
        const QString program = programOf(entry.command);
        const bool installed = installedProgram(program);
        QJsonObject alert{{QStringLiteral("rule"), QStringLiteral("startup")},
                          {QStringLiteral("for"), entry.uid},
                          {QStringLiteral("path"), entry.path},
                          {QStringLiteral("name"), entry.name},
                          {QStringLiteral("program"), program},
                          {QStringLiteral("command"), entry.command},
                          {QStringLiteral("where"), entry.where}};
        if (entry.where == QLatin1String("system")) {
            alert.insert(QStringLiteral("level"), QStringLiteral("island"));
            alert.insert(QStringLiteral("title"), changed ? QStringLiteral("A background service was changed")
                                                          : QStringLiteral("A new background service was added"));
            alert.insert(QStringLiteral("body"),
                         QStringLiteral("“%1” now starts with the computer, for everyone on it. If you didn't add it, "
                                        "stop it; you can put it back from Protector.")
                             .arg(entry.name));
        } else if (installed) {
            alert.insert(QStringLiteral("level"), QStringLiteral("ticker"));
            alert.insert(QStringLiteral("title"), QStringLiteral("%1 will start when you sign in").arg(entry.name));
            alert.insert(QStringLiteral("body"),
                         QStringLiteral("An app you installed set itself to start each time you sign in."));
        } else {
            alert.insert(QStringLiteral("level"), QStringLiteral("island"));
            alert.insert(QStringLiteral("title"), QStringLiteral("A program you may not know will start when you sign in"));
            alert.insert(QStringLiteral("body"),
                         QStringLiteral("“%1” runs a program from outside the app store and the system: %2. If you didn't "
                                        "set this up, stop it; you can put it back from Protector.")
                             .arg(entry.name, program.isEmpty() ? QStringLiteral("unknown") : program));
        }
        alert.insert(QStringLiteral("actions"), actions({"keep", "stop"}));
        if (raise(alert).isEmpty()) {
            // Past the hour's allowance: not known yet, so a later look says
            // it once there is room.
            if (changed)
                seen.insert(entry.path, known.value());
            else
                seen.remove(entry.path);
        }
    }
    m_startup = seen;
    m_startupKnown = true;

    // A library forced into every program at its start: how rootkits hide.
    // The file is empty or missing on a desktop.
    QFile preload(m_options.systemRoot + QStringLiteral("/etc/ld.so.preload"));
    const QString preloaded = preload.open(QIODevice::ReadOnly) ? QString::fromUtf8(preload.readAll()).trimmed() : QString();
    bool preloadSaid = true;
    if (!preloaded.isEmpty() && preloaded != m_preload) {
        preloadSaid = !raise(QJsonObject{
            {QStringLiteral("rule"), QStringLiteral("preload")},
            {QStringLiteral("for"), -1},
            {QStringLiteral("level"), QStringLiteral("island")},
            {QStringLiteral("path"), preload.fileName()},
            {QStringLiteral("program"), preloaded.section(QLatin1Char('\n'), 0, 0)},
            {QStringLiteral("title"), QStringLiteral("Something is loading itself into every program")},
            {QStringLiteral("body"),
             QStringLiteral("%1 is set to load into every program that starts. Hidden malware does this; ordinary apps "
                            "don't. Get help before you sign in to anything.")
                 .arg(preloaded.section(QLatin1Char('\n'), 0, 0))},
            {QStringLiteral("actions"), actions({"keep"})}}).isEmpty();
    }
    if (preloadSaid)
        m_preload = preloaded;
    save();
}

// --- Accounts --------------------------------------------------------------

void Protector::lookAtAccounts()
{
    const QMap<QString, uint> now = readAccounts(m_options.passwd);
    if (now.isEmpty())
        return;
    QMap<QString, uint> known = now;
    if (m_accountsKnown) {
        for (auto it = now.cbegin(); it != now.cend(); ++it) {
            if (m_accounts.contains(it.key()))
                continue;
            const bool admin = it.value() == 0;
            const bool person = it.value() >= 1000 && it.value() < 60000;
            if (!admin && !person)
                continue;
            const QJsonObject said = raise(QJsonObject{
                {QStringLiteral("rule"), QStringLiteral("account")},
                {QStringLiteral("for"), -1},
                {QStringLiteral("level"), admin ? QStringLiteral("island") : QStringLiteral("ticker")},
                {QStringLiteral("name"), it.key()},
                {QStringLiteral("title"), admin ? QStringLiteral("A second administrator account appeared")
                                                : QStringLiteral("A new account, %1, was added").arg(it.key())},
                {QStringLiteral("body"),
                 admin ? QStringLiteral("“%1” has the administrator's full rights. If you didn't make it, get help before "
                                        "signing in again.")
                             .arg(it.key())
                       : QStringLiteral("Someone can now sign in to this computer as %2. If you didn't add them, remove "
                                        "the account in %1.")
                             .arg(accountsPlace(), it.key())},
                {QStringLiteral("actions"), actions({"keep"})}});
            // Past the hour's allowance: said on a later look.
            if (said.isEmpty())
                known.remove(it.key());
        }
    }
    m_accounts = known;
    m_accountsKnown = true;
    save();
}

// --- Upkeep ----------------------------------------------------------------

void Protector::lookAtUpkeep()
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    // What is wrong now, by what it is about.
    QMap<QString, QJsonObject> wrong;
    const auto startAgain = [](const QString &unit) {
        return QJsonObject{{QStringLiteral("job"), QStringLiteral("start-service")},
                           {QStringLiteral("arguments"), QJsonArray{unit}},
                           {QStringLiteral("text"), QStringLiteral("Start it again")}};
    };

    // Services of the system's own that stopped working. The hourly
    // copies' own is said as the copies stopping.
    QString output;
    bool copiesFailed = false;
    if (quick({QStringLiteral("systemctl"), QStringLiteral("--failed"), QStringLiteral("--no-legend"),
               QStringLiteral("--plain"), QStringLiteral("--type=service")},
              &output)
        == 0) {
        for (const FailedService &service : failedServices(output)) {
            if (service.unit == QLatin1String("snapper-timeline.service")) {
                copiesFailed = true;
                continue;
            }
            wrong.insert(QStringLiteral("service:") + service.unit,
                         QJsonObject{{QStringLiteral("level"), QStringLiteral("ticker")},
                                     {QStringLiteral("name"), service.unit},
                                     {QStringLiteral("title"), QStringLiteral("“%1” stopped working").arg(service.description)},
                                     {QStringLiteral("body"),
                                      QStringLiteral("A part of the system that runs in the background (%1) stopped. Starting "
                                                     "it again usually brings it back; if it stops again, Health check "
                                                     "shows what it said last.")
                                          .arg(service.unit)},
                                     {QStringLiteral("fix"), startAgain(service.unit)}});
        }
    }

    // The hourly copies of the homes, where the installer set them up: none
    // newer than three hours, once the register has run that long, means a
    // file changed since can't be brought back.
    if (QFileInfo::exists(m_options.systemRoot + QStringLiteral("/etc/snapper/configs/home"))
        && (copiesFailed || m_running.elapsed() / 1000 >= m_options.copiesLateSecs)) {
        const QDateTime newest = newestCopy(m_options.snapshots);
        if (copiesFailed || !newest.isValid() || newest.secsTo(now) > m_options.copiesLateSecs) {
            QJsonObject copies{{QStringLiteral("level"), QStringLiteral("island")},
                               {QStringLiteral("title"), QStringLiteral("The hourly copies of your files stopped")},
                               {QStringLiteral("body"),
                                newest.isValid()
                                    ? QStringLiteral("The newest is from %1, so a file changed or deleted since then can't "
                                                     "be brought back from Protector.")
                                          .arg(QLocale::c().toString(newest.toLocalTime(), QStringLiteral("d MMM, h:mm ap")))
                                    : QStringLiteral("There are none yet, so a file changed or deleted can't be brought back "
                                                     "from Protector.")}};
            if (copiesFailed)
                copies.insert(QStringLiteral("fix"), startAgain(QStringLiteral("snapper-timeline.service")));
            wrong.insert(QStringLiteral("copies"), copies);
        }
    }

    // Errors the drive's file system counted: more than were said before.
    output.clear();
    if (quick({QStringLiteral("btrfs"), QStringLiteral("device"), QStringLiteral("stats"), m_options.drive}, &output) == 0) {
        const QMap<QString, qint64> errors = driveErrors(output);
        for (auto it = errors.cbegin(); it != errors.cend(); ++it) {
            if (it.value() <= qint64(m_driveSaid.value(it.key()).toDouble(0)))
                continue;
            wrong.insert(QStringLiteral("drive:") + it.key(),
                         QJsonObject{{QStringLiteral("level"), QStringLiteral("island")},
                                     {QStringLiteral("errors"), double(it.value())},
                                     {QStringLiteral("title"), QStringLiteral("The drive is reporting errors")},
                                     {QStringLiteral("body"),
                                      QStringLiteral("The system's drive (%1) counted %2 read or write errors. Copy your "
                                                     "files somewhere safe soon, then open Health check.")
                                          .arg(it.key())
                                          .arg(it.value())}});
        }
    }

    // An update cut off part way: pacman's lock left behind for ten minutes
    // with no package manager running. A restore point holds the lock of the
    // change it was taken for: started from one, an older lock came with it.
    const QFileInfo lock(m_options.pacmanLock);
    // One kept for good that still starts by its number can be written to, and
    // is as any other computer.
    const auto keptForGood = [this] {
        QString root;
        quick({QStringLiteral("btrfs"), QStringLiteral("property"), QStringLiteral("get"), QStringLiteral("-ts"),
               QStringLiteral("/"), QStringLiteral("ro")},
              &root);
        return root.trimmed() == QLatin1String("ro=false");
    };
    if (lock.exists() && lock.lastModified().secsTo(now) > 600
        && (!cameWithRestorePoint(lock.lastModified(), m_options.proc) || keptForGood())
        && !packageManagerRunning(m_options.proc, m_options.procOwner)) {
        wrong.insert(QStringLiteral("update-cut"),
                     QJsonObject{{QStringLiteral("level"), QStringLiteral("island")},
                                 {QStringLiteral("title"), QStringLiteral("An update was cut off")},
                                 {QStringLiteral("body"),
                                  QStringLiteral("An update stopped part way, so nothing can be installed or updated until "
                                                 "it's put right. Open Update to do that.")}});
    }

    // A change stopped because no restore point could be taken, which
    // split-rock-admin remembers until one is: said ten minutes on, when
    // nobody at a card has put it right, or nobody was there.
    // On a drive with no room for that, it is remembered in memory.
    QFileInfo noPoint(m_options.systemRoot + QStringLiteral("/run/split-rock-points/no-restore-point"));
    if (!noPoint.exists())
        noPoint.setFile(m_options.systemRoot + QStringLiteral("/var/lib/split-rock/no-restore-point"));
    if (noPoint.exists() && noPoint.lastModified().secsTo(now) > 600) {
        QFile file(noPoint.filePath());
        const QByteArray reason = file.open(QIODevice::ReadOnly) ? file.read(200).trimmed() : QByteArray("broken");
        // Empty: the drive had no room to write the reason.
        const bool full = reason.isEmpty() || reason == "full";
        QJsonObject alert{{QStringLiteral("level"), QStringLiteral("island")},
                          {QStringLiteral("title"), QStringLiteral("Restore points have stopped")},
                          {QStringLiteral("body"),
                           full ? QStringLiteral("The drive is too full to take one, so a change stopped before it changed "
                                                 "anything, and updates and installs will too. Free up some space.")
                                : QStringLiteral("One couldn't be taken, so a change stopped before it changed anything, and "
                                                 "updates and installs will too until they're repaired.")}};
        if (!full)
            alert.insert(QStringLiteral("fix"), QJsonObject{{QStringLiteral("job"), QStringLiteral("restore-repair")},
                                                            {QStringLiteral("arguments"), QJsonArray()},
                                                            {QStringLiteral("text"), QStringLiteral("Repair restore points")}});
        wrong.insert(QStringLiteral("no-restore-point"), alert);
    }

    // What cleared is closed, and may be said again; what is new is said.
    const QStringList open = m_upkeepOpen.keys();
    for (const QString &key : open) {
        if (wrong.contains(key) && !findAlert(m_upkeepOpen.value(key).toString()).isEmpty())
            continue;
        const QString id = m_upkeepOpen.value(key).toString();
        m_upkeepOpen.remove(key);
        if (!findAlert(id).isEmpty())
            close(id);
    }
    for (auto it = m_upkeepKept.begin(); it != m_upkeepKept.end();) {
        if (wrong.contains(*it))
            ++it;
        else
            it = m_upkeepKept.erase(it);
    }
    for (auto it = wrong.cbegin(); it != wrong.cend(); ++it) {
        if (m_upkeepOpen.contains(it.key()) || m_upkeepKept.contains(it.key()))
            continue;
        QJsonObject alert = it.value();
        alert.insert(QStringLiteral("rule"), QStringLiteral("upkeep"));
        alert.insert(QStringLiteral("key"), it.key());
        alert.insert(QStringLiteral("for"), -1);
        alert.insert(QStringLiteral("actions"), actions({"keep"}));
        const QJsonObject said = raise(alert);
        if (!said.isEmpty())
            m_upkeepOpen.insert(it.key(), said.value(QStringLiteral("id")));
    }
    save();
}

void Protector::afterChange(const QString &job)
{
    // A service started again shows within seconds whether it stayed up.
    if (job == QLatin1String("start-service") || job == QLatin1String("restore-repair"))
        QTimer::singleShot(5000, this, &Protector::lookAtUpkeep);
}

// --- Downloads -------------------------------------------------------------

QStringList Protector::scanner() const
{
    if (!m_options.scanner.isEmpty())
        return m_options.scanner;
    if (QFileInfo::exists(QStringLiteral("/run/clamav/clamd.ctl")) && !QStandardPaths::findExecutable(QStringLiteral("clamdscan")).isEmpty())
        return {QStringLiteral("clamdscan"), QStringLiteral("--no-summary"), QStringLiteral("-")};
    if (!QStandardPaths::findExecutable(QStringLiteral("clamscan")).isEmpty())
        return {QStringLiteral("clamscan"), QStringLiteral("--no-summary"), QStringLiteral("--stdout"), QStringLiteral("-")};
    return {};
}

void Protector::lookAtDownloads()
{
    lookAtDownloadsOf(false);
}

void Protector::findDownloads()
{
    lookAtDownloadsOf(true);
}

void Protector::lookAtDownloadsOf(bool onlyNew)
{
    if (!on(QStringLiteral("downloads")) || scanner().isEmpty())
        return;
    for (const Home &home : homes()) {
        const QString folder = downloadsOf(home);
        const QFileInfo info(folder);
        if (!info.isDir() || info.isSymLink())
            continue;
        const bool known = m_folders.contains(folder);
        if (onlyNew && known)
            continue;
        // Only at the first look since start is what a folder holds taken as
        // already there; a folder that appears later holds new downloads.
        const bool fresh = !known && !m_downloadsLooked;
        if (!known) {
            m_folders.insert(folder, home.uid);
            if (m_watcher)
                m_watcher->addPath(folder);
        }
        const QDir dir(folder);
        for (const QFileInfo &file : dir.entryInfoList(QDir::Files | QDir::Hidden | QDir::System)) {
            if (file.isSymLink() || partial(file.fileName()))
                continue;
            const QString path = file.absoluteFilePath();
            Seen now{file.size(), file.lastModified()};
            // Read before it is replaced: an iterator into the hash wouldn't
            // survive the insert, and every changed file would look unchanged.
            const std::optional<Seen> before = m_seen.contains(path) ? std::optional<Seen>(m_seen.value(path)) : std::nullopt;
            m_seen.insert(path, now);
            // What was already there when Protector first looked is not a
            // new download.
            if (fresh || (before && before->size == now.size && before->modified == now.modified))
                continue;
            if (m_waiting.contains(path))
                continue;
            m_waiting.insert(path);
            const uint uid = home.uid;
            QTimer::singleShot(m_options.settle, this, [this, path, uid, now] {
                m_waiting.remove(path);
                const QFileInfo again(path);
                if (!again.exists() || again.isSymLink())
                    return;
                if (again.size() != now.size || again.lastModified() != now.modified) {
                    // Still arriving: looked at again when it settles.
                    m_seen.remove(path);
                    lookAtDownloads();
                    return;
                }
                check(path, uid);
            });
        }
    }
    m_downloadsLooked = true;
}

void Protector::check(const QString &path, uint uid)
{
    if (scanner().isEmpty())
        return;
    if (m_queue.size() >= MaxQueue) {
        // Past the limit, a file is noted as not checked, once a burst,
        // and forgotten, so a later look checks it once the queue drains.
        m_seen.remove(path);
        if (!m_overflowNoted) {
            m_overflowNoted = true;
            m_record->write(QJsonObject{{QStringLiteral("id"), m_record->newId()},
                                        {QStringLiteral("kind"), QStringLiteral("protector")},
                                        {QStringLiteral("step"), QStringLiteral("noted")},
                                        {QStringLiteral("rule"), QStringLiteral("download-unchecked")},
                                        {QStringLiteral("for"), int(uid)},
                                        {QStringLiteral("title"), QStringLiteral("Too many downloads at once; some weren't checked")}});
        }
        return;
    }
    m_queue.append({path, uid});
    checkNext();
}

void Protector::checkNext()
{
    if (m_scanning)
        return;
    if (m_queue.isEmpty()) {
        if (m_overflowNoted) {
            // Drained: what was skipped is looked at again.
            m_overflowNoted = false;
            QTimer::singleShot(0, this, &Protector::lookAtDownloads);
        }
        return;
    }
    const auto [path, uid] = m_queue.takeFirst();
    const QStringList command = scanner();
    QString why;
    const int fd = command.isEmpty() ? -1 : Quarantine::openPlain(path, &why);
    if (fd < 0) {
        QTimer::singleShot(0, this, &Protector::checkNext);
        return;
    }
    struct stat st {};
    ::fstat(fd, &st);
    // The very file the person put back isn't checked again: same contents,
    // by hash. Anything else at that path is a new download.
    const auto putBack = std::find_if(m_putBack.begin(), m_putBack.end(), [&path](const PutBack &one) { return one.path == path; });
    // Hashed only when the size is the one put back, so the work is never
    // more than a file already checked once.
    if (putBack != m_putBack.end() && putBack->size != qint64(st.st_size)) {
        if (m_watcher)
            m_watcher->removePath(path);
        m_putBack.erase(putBack);
        save();
    } else if (putBack != m_putBack.end()) {
        const bool read = sameContents(fd, putBack->size, putBack->sha256);
        ::lseek(fd, 0, SEEK_SET);
        if (read) {
            ::close(fd);
            QTimer::singleShot(0, this, &Protector::checkNext);
            return;
        }
        if (m_watcher)
            m_watcher->removePath(path);
        m_putBack.erase(putBack);
        save();
    }
    const quint64 device = st.st_dev;
    const quint64 inode = st.st_ino;
    m_scanning = true;
    auto *process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    process->setProgram(command.first());
    process->setArguments(command.mid(1));
    // The scanner reads the file Protector opened, never the name, which
    // could be swapped for a link meanwhile.
    process->setChildProcessModifier([fd] { ::dup2(fd, 0); });
    // A check that hangs is stopped, and the file noted as not checked.
    auto *limit = new QTimer(process);
    limit->setSingleShot(true);
    connect(limit, &QTimer::timeout, process, &QProcess::kill);
    connect(process, &QProcess::finished, this, [this, process, path, uid, fd, device, inode](int exitCode, QProcess::ExitStatus status) {
        ::close(fd);
        const QString output = QString::fromUtf8(process->readAll().right(8192));
        process->deleteLater();
        m_scanning = false;
        scanned(path, uid, status == QProcess::NormalExit ? exitCode : -1, output, device, inode);
        checkNext();
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, fd](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        ::close(fd);
        process->deleteLater();
        m_scanning = false;
        QTimer::singleShot(0, this, &Protector::checkNext);
    });
    limit->start(5 * 60 * 1000);
    process->start();
}

void Protector::scanned(const QString &path, uint uid, int exitCode, const QString &output, quint64 device, quint64 inode)
{
    const QDate today = QDate::currentDate();
    if (m_checkedOn != today) {
        m_checkedOn = today;
        m_checkedToday = 0;
    }
    ++m_checkedToday;
    const QString name = QFileInfo(path).fileName();
    if (exitCode == 0) {
        Q_EMIT checked(path, false);
        // The source rule: an installer or script from the web is one no
        // app store looked at, so it is said once, plainly, though nothing
        // known was found in it.
        if (isInstaller(name))
            raise(QJsonObject{
                {QStringLiteral("rule"), QStringLiteral("installer")},
                {QStringLiteral("for"), int(uid)},
                {QStringLiteral("level"), QStringLiteral("ticker")},
                {QStringLiteral("file"), name},
                {QStringLiteral("path"), path},
                {QStringLiteral("title"), QStringLiteral("“%1” is an installer from the web").arg(name)},
                {QStringLiteral("body"),
                 QStringLiteral("Apps from Flathub and inputOS's own shelf are checked before they reach you; this one "
                                "isn't. Protector found nothing known in it, but run it only if you trust where it came "
                                "from. Most apps are in Install an app.")},
                {QStringLiteral("actions"), actions({"keep"})}});
        return;
    }
    if (exitCode != 1) {
        // The scanner couldn't read it (too large, or its lists are
        // missing): said in the record, not as an alarm, within the hour's
        // allowance.
        if (counted(QStringLiteral("%1|download-unchecked|noted").arg(uid)) <= MaxPerHour)
            m_record->write(QJsonObject{{QStringLiteral("id"), m_record->newId()},
                                    {QStringLiteral("kind"), QStringLiteral("protector")},
                                    {QStringLiteral("step"), QStringLiteral("noted")},
                                    {QStringLiteral("rule"), QStringLiteral("download-unchecked")},
                                    {QStringLiteral("for"), int(uid)},
                                    {QStringLiteral("title"), QStringLiteral("%1 couldn't be checked").arg(name)},
                                    {QStringLiteral("output"), output.trimmed().right(400)}});
        return;
    }
    static const QRegularExpression found(QStringLiteral(R"(:\s*(\S+)\s+FOUND)"));
    const QString signature = found.match(output).captured(1);
    const QString id = m_record->newId();
    Quarantine::Item item;
    QString why;
    // Only the very file that was checked is set aside.
    const bool taken = m_quarantine.take(id, QStringLiteral("download"), path, uid, signature, &item, &why,
                                         Quarantine::Same{device, inode});
    Q_EMIT checked(path, true);
    if (taken) {
        raise(QJsonObject{
            {QStringLiteral("rule"), QStringLiteral("malware")},
            {QStringLiteral("for"), int(uid)},
            {QStringLiteral("level"), QStringLiteral("island")},
            {QStringLiteral("file"), name},
            {QStringLiteral("path"), path},
            {QStringLiteral("signature"), signature},
            {QStringLiteral("item"), id},
            {QStringLiteral("title"), QStringLiteral("Protector set a harmful download aside")},
            {QStringLiteral("body"),
             QStringLiteral("“%1” matches %2, a known harmful program, so it was moved where it can't run. Nothing else "
                            "was touched. You can put it back from Protector.")
                 .arg(name, signature.isEmpty() ? QStringLiteral("a listed signature") : signature)},
            {QStringLiteral("actions"), actions({"open"})}});
    } else {
        raise(QJsonObject{
            {QStringLiteral("rule"), QStringLiteral("malware")},
            {QStringLiteral("for"), int(uid)},
            {QStringLiteral("level"), QStringLiteral("island")},
            {QStringLiteral("file"), name},
            {QStringLiteral("path"), path},
            {QStringLiteral("signature"), signature},
            {QStringLiteral("title"), QStringLiteral("A harmful download couldn't be set aside")},
            {QStringLiteral("body"),
             QStringLiteral("“%1” matches %2, a known harmful program, but it couldn't be moved (%3). Don't open it; delete "
                            "it from Downloads.")
                 .arg(name, signature.isEmpty() ? QStringLiteral("a listed signature") : signature, why)},
            {QStringLiteral("actions"), actions({"keep"})}});
    }
}

// --- Saved passwords and keys ----------------------------------------------

void Protector::watchSecrets()
{
    if (!on(QStringLiteral("secrets"))) {
        m_secretsWhy = QStringLiteral("off");
        return;
    }
    QString output;
    if (quick(m_options.auditctl + QStringList{QStringLiteral("-s")}, &output) != 0) {
        m_secretsWhy = QStringLiteral("Needs the system's audit service, which isn't running.");
        return;
    }
    m_secretsWhy.clear();
    if (!m_rulesLoaded && !m_options.auditRules.isEmpty() && QFileInfo::exists(m_options.auditRules))
        m_rulesLoaded = quick(m_options.auditctl + QStringList{QStringLiteral("-R"), m_options.auditRules}) == 0;
    // Watches an earlier run of the register left name its process, which
    // is gone: they go, so each file has one watch, made for this one.
    if (!m_secretRulesCleared) {
        quick(m_options.auditctl + QStringList{QStringLiteral("-D"), QStringLiteral("-k"), SecretsKey});
        quick(m_options.auditctl + QStringList{QStringLiteral("-D"), QStringLiteral("-k"), MovedKey});
        m_secretRulesCleared = true;
    }
    // The register's own looks at a file (it checks each name a read gave)
    // would match the watch and feed it, so the kernel leaves this process
    // out by its number, which no other program can take; a program that
    // borrows the register's name or file still has its own.
    const QString self = QStringLiteral("pid!=%1").arg(::getpid());
    for (const Home &home : homes()) {
        for (const SecretFile &file : secretFiles(home)) {
            if (m_secretWatches.contains(file.path))
                continue;
            if (quick(m_options.auditctl
                          + QStringList{QStringLiteral("-a"), QStringLiteral("always,exit"), QStringLiteral("-F"),
                                        QStringLiteral("path=") + file.path, QStringLiteral("-F"),
                                        QStringLiteral("perm=r"), QStringLiteral("-F"), self, QStringLiteral("-k"),
                                        SecretsKey})
                == 0) {
                m_secretWatches.insert(file.path);
                // Its moves and second names too. Where the system has no
                // plain rename or link call (aarch64), the ones it has.
                const QStringList moved{QStringLiteral("-F"), QStringLiteral("path=") + file.path, QStringLiteral("-F"), self,
                                        QStringLiteral("-k"), MovedKey};
                const QStringList head{QStringLiteral("-a"), QStringLiteral("always,exit"), QStringLiteral("-F"),
                                       QStringLiteral("arch=b64")};
                const auto calls = [](std::initializer_list<const char *> names) {
                    QStringList list;
                    for (const char *name : names)
                        list << QStringLiteral("-S") << QString::fromLatin1(name);
                    return list;
                };
                if (quick(m_options.auditctl + head + calls({"rename", "renameat", "renameat2", "link", "linkat"}) + moved) != 0)
                    quick(m_options.auditctl + head + calls({"renameat", "renameat2", "linkat"}) + moved);
            }
        }
    }
    if (m_auditAt < 0)
        m_auditAt = QFileInfo(m_options.auditLog).size();
    if (m_audit && !m_audit->isActive())
        m_audit->start();
}

void Protector::readAudit()
{
    if (!on(QStringLiteral("secrets")))
        return;
    QFile log(m_options.auditLog);
    if (!log.open(QIODevice::ReadOnly))
        return;
    if (m_auditAt < 0 || m_auditAt > log.size())
        m_auditAt = 0;
    if (!log.seek(m_auditAt))
        return;
    QByteArray chunk = log.read(4 * 1024 * 1024);
    // Only whole lines; the rest waits for the next look.
    const qsizetype end = chunk.lastIndexOf('\n');
    if (end < 0)
        return;
    chunk.truncate(end + 1);
    m_auditAt += chunk.size();
    const QJsonObject allowed = m_settings.value(QStringLiteral("allowed")).toObject();
    const QList<Home> people = homes();
    // Only a read of a file Protector watches is news. The kernel matches a
    // watch by inode number on the filesystem, and on btrfs every compartment
    // (home, logs, Flatpak apps) numbers its files from the same start, so
    // a keyed event can be another compartment's file with the same number:
    // /var/log/lastlog, or Flatpak's objects. So a read counts only when its
    // name is the watched path itself, or a name relative to an open folder
    // that ends in the watched file's own name and has its inode.
    // First by the file itself: stat(2) follows links and odd spellings, and
    // its device differs per btrfs compartment, so every name for a watched
    // file matches it and no other compartment's file does.
    QHash<QString, QString> watchedInodes;
    QHash<QPair<quint64, quint64>, QString> watchedFiles;
    for (const QString &path : std::as_const(m_secretWatches)) {
        struct stat st {};
        if (::stat(QFile::encodeName(path).constData(), &st) == 0) {
            watchedInodes.insert(QString::number(st.st_ino), path);
            watchedFiles.insert({quint64(st.st_dev), quint64(st.st_ino)}, path);
        }
    }
    const QString self = QString::number(::getpid());
    QList<AuditRead> reads = parseAudit(chunk, SecretsKey);
    for (AuditRead read : parseAudit(chunk, MovedKey)) {
        read.moved = true;
        reads.append(read);
    }
    for (AuditRead read : std::as_const(reads)) {
        // Never the register's own look, which the kernel already leaves
        // out; checking it would make another.
        if (read.pid == self)
            continue;
        struct stat st {};
        const QString byFile = ::stat(QFile::encodeName(read.path).constData(), &st) == 0
            ? watchedFiles.value({quint64(st.st_dev), quint64(st.st_ino)}) : QString();
        if (!byFile.isEmpty()) {
            read.path = byFile;
        } else if (!m_secretWatches.contains(read.path)) {
            const QString watched = read.inode.isEmpty() || read.name.startsWith(QLatin1Char('/'))
                ? QString() : watchedInodes.value(read.inode);
            if (watched.isEmpty() || QFileInfo(read.name).fileName() != QFileInfo(watched).fileName())
                continue;
            read.path = watched;
        }
        const QString family = familyOf(read.path);
        if (allowedReader(family, read.exe, allowed.value(family).toVariant().toStringList()))
            continue;
        if (family == QLatin1String("browser") && ownKitRead(read.exe, read.path, read.inode))
            continue;
        int owner = -1;
        for (const Home &home : people) {
            if (read.path.startsWith(home.home + QLatin1Char('/')))
                owner = int(home.uid);
        }
        // A program that isn't installed, allowed with Keep: only by the
        // person it was allowed for, reading their own files, and only while
        // no one else can change it.
        if (!installedProgram(read.exe) && owner == int(read.uid)
            && allowed.value(family).toArray().contains(QStringLiteral("%1:%2").arg(read.uid).arg(read.exe))
            && onlyItsOwnerWrites(read.exe, read.uid))
            continue;
        const QString said = family + QLatin1Char('|') + read.exe;
        if (m_said.value(said) == QDate::currentDate())
            continue;
        m_said.insert(said, QDate::currentDate());
        const bool installed = installedProgram(read.exe);
        const QString program = QFileInfo(read.exe).fileName();
        raise(QJsonObject{
            {QStringLiteral("rule"), QStringLiteral("secrets")},
            {QStringLiteral("for"), owner},
            {QStringLiteral("level"), QStringLiteral("island")},
            {QStringLiteral("family"), family},
            {QStringLiteral("program"), read.exe},
            {QStringLiteral("uid"), int(read.uid)},
            {QStringLiteral("path"), read.path},
            {QStringLiteral("title"),
             (read.moved ? QStringLiteral("%1 moved %2") : QStringLiteral("%1 read %2")).arg(program, familyWords(family))},
            {QStringLiteral("body"),
             (read.moved ? QStringLiteral("%1 (%2) moved %3 or gave it a second name, which only the program it belongs to "
                                          "should do; read under another name, it would go unseen. ")
                         : QStringLiteral("%1 (%2) opened %3, which only the program they belong to should read. "))
                     .arg(program, read.exe, read.path)
                 + QStringLiteral("Programs that steal passwords do exactly this. If you don't know why it did, get help "
                                  "before signing in to anything.")
                 + (installed ? QString()
                              : QStringLiteral(" It runs from a folder of yours, not from the system, so if you allow "
                                               "it, it may read only your own files, and only while no one else can "
                                               "change it."))},
            {QStringLiteral("actions"), actions({"keep", "open"})}});
    }
}

// --- The weekly check ------------------------------------------------------

void Protector::weeklyCheck(std::function<void(int)> done)
{
    if (m_options.lynis.isEmpty() || QStandardPaths::findExecutable(m_options.lynis.first()).isEmpty()) {
        done(2);
        return;
    }
    m_checking = true;
    const QString report = m_options.folder + QStringLiteral("/weekly-check.dat");
    auto *process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    process->setProgram(m_options.lynis.first());
    process->setArguments(m_options.lynis.mid(1)
                          + QStringList{QStringLiteral("audit"), QStringLiteral("system"), QStringLiteral("--quick"),
                                        QStringLiteral("--no-colors"), QStringLiteral("--cronjob"),
                                        QStringLiteral("--report-file"), report, QStringLiteral("--log-file"),
                                        m_options.folder + QStringLiteral("/weekly-check.log")});
    auto *limit = new QTimer(process);
    limit->setSingleShot(true);
    connect(limit, &QTimer::timeout, process, &QProcess::kill);
    limit->start(30 * 60 * 1000);
    connect(process, &QProcess::finished, this, [this, process, report, done](int exitCode, QProcess::ExitStatus) {
        process->deleteLater();
        m_checking = false;
        const CheckReport read = readCheckReport(report);
        m_weekly = read.toJson();
        m_weekly.insert(QStringLiteral("time"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        save();
        m_record->write(QJsonObject{{QStringLiteral("id"), m_record->newId()},
                                    {QStringLiteral("kind"), QStringLiteral("protector")},
                                    {QStringLiteral("step"), QStringLiteral("noted")},
                                    {QStringLiteral("rule"), QStringLiteral("weekly-check")},
                                    {QStringLiteral("for"), -1},
                                    {QStringLiteral("title"), QStringLiteral("Security check")},
                                    {QStringLiteral("index"), read.index},
                                    {QStringLiteral("warnings"), QJsonArray::fromStringList(read.warnings)}});
        done(read.read ? 0 : (exitCode == 0 ? 1 : exitCode));
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, done](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        m_checking = false;
        process->deleteLater();
        done(-2);
    });
    process->start();
    process->closeWriteChannel();
}

// --- Jobs ------------------------------------------------------------------

void Protector::run(const QString &job, const QStringList &arguments, uint uid, std::function<void(const QString &)> line,
                    std::function<void(int)> done)
{
    const auto refuse = [&line, &done](const QString &why) {
        line(QStringLiteral("refused: ") + why);
        done(2);
    };
    const auto own = [this, uid](const QString &id) -> std::optional<Quarantine::Item> {
        for (const Quarantine::Item &item : m_quarantine.items()) {
            if (item.id == id && (uid == 0 || item.person == uid))
                return item;
        }
        return std::nullopt;
    };

    if (job == QLatin1String("quarantine-restore") || job == QLatin1String("quarantine-delete")) {
        if (arguments.size() != 1)
            return refuse(QStringLiteral("takes one item"));
        const auto item = own(arguments.first());
        if (!item)
            return refuse(QStringLiteral("there is no such item of yours"));
        QString why;
        QString where;
        const bool restore = job == QLatin1String("quarantine-restore");
        qint64 size = -1;
        const bool ok = restore ? m_quarantine.restore(item->id, &where, &why, &size) : m_quarantine.remove(item->id, &why);
        if (!ok)
            return refuse(why);
        closeAbout(item->id);
        if (restore && item->kind == QLatin1String("download")) {
            m_putBack.removeIf([&where](const PutBack &one) { return one.path == where; });
            if (size >= 0)
                m_putBack.append({where, size, item->sha256});
            if (m_watcher)
                m_watcher->addPath(where);
            // At most the last 200 put back are kept, the oldest going first.
            while (m_putBack.size() > 200) {
                if (m_watcher)
                    m_watcher->removePath(m_putBack.first().path);
                m_putBack.removeFirst();
            }
            save();
        }
        if (restore && item->kind == QLatin1String("startup")) {
            // Known again, so its return isn't news.
            const QList<StartupEntry> now = startupEntries(homes(), m_options.systemRoot);
            for (const StartupEntry &entry : now)
                m_startup.insert(entry.path, entry.sha256);
            save();
        }
        // The register's own entry for this run names the file
        // (Protector::describe), so What changed shows it once.
        line(restore ? QStringLiteral("put back at %1").arg(where) : QStringLiteral("deleted"));
        return done(0);
    }

    if (job == QLatin1String("protector-set")) {
        static const QStringList senses{QStringLiteral("downloads"), QStringLiteral("startup"), QStringLiteral("secrets")};
        if (arguments.size() != 2 || !senses.contains(arguments.at(0))
            || (arguments.at(1) != QLatin1String("on") && arguments.at(1) != QLatin1String("off")))
            return refuse(QStringLiteral("takes downloads, startup or secrets, and on or off"));
        m_settings.insert(arguments.at(0), arguments.at(1) == QLatin1String("on"));
        save();
        if (arguments.at(1) == QLatin1String("on")) {
            if (arguments.at(0) == QLatin1String("startup")) {
                // Compared with what it knew before it was switched off, so
                // nothing planted meanwhile is taken as known.
                m_startupKnown = !m_startup.isEmpty();
                lookAtStartup();
            } else if (arguments.at(0) == QLatin1String("downloads")) {
                lookAtDownloads();
            } else {
                watchSecrets();
            }
        } else if (arguments.at(0) == QLatin1String("secrets") && m_audit) {
            m_audit->stop();
        }
        line(QStringLiteral("%1 %2").arg(arguments.at(0), arguments.at(1)));
        return done(0);
    }

    if (job == QLatin1String("protector-seen")) {
        if (arguments.size() != 1)
            return refuse(QStringLiteral("takes one alert"));
        const QJsonObject alert = findAlert(arguments.first());
        if (alert.isEmpty() || !visible(alert, uid))
            return refuse(QStringLiteral("there is no such alert of yours"));
        // Only one whose file is already set aside, or the notice about a
        // downloaded installer, which decides nothing: anything that still
        // needs a decision keeps its password.
        const QString item = alert.value(QStringLiteral("item")).toString();
        const QString rule = alert.value(QStringLiteral("rule")).toString();
        const bool setAside = rule == QLatin1String("malware") && !item.isEmpty() && m_quarantine.has(item);
        if (!setAside && rule != QLatin1String("installer"))
            return refuse(QStringLiteral("only a warning about a file set aside can be marked as seen"));
        close(alert.value(QStringLiteral("id")).toString());
        line(QStringLiteral("seen"));
        return done(0);
    }

    if (job == QLatin1String("protector-keep") || job == QLatin1String("startup-off")) {
        if (arguments.size() != 1)
            return refuse(QStringLiteral("takes one alert"));
        const QJsonObject alert = findAlert(arguments.first());
        if (alert.isEmpty() || !visible(alert, uid))
            return refuse(QStringLiteral("there is no such alert of yours"));
        const QString rule = alert.value(QStringLiteral("rule")).toString();
        if (job == QLatin1String("protector-keep")) {
            if (rule == QLatin1String("secrets")) {
                // That program may read that family from now on.
                QJsonObject allowed = m_settings.value(QStringLiteral("allowed")).toObject();
                const QString family = alert.value(QStringLiteral("family")).toString();
                QJsonArray programs = allowed.value(family).toArray();
                const QString program = alert.value(QStringLiteral("program")).toString();
                // A program in a home folder anything there could replace:
                // allowed only for the account that ran it, and only if no
                // one else can change it now (checked again at every read).
                if (installedProgram(program)) {
                    programs.append(program);
                } else if (alert.contains(QStringLiteral("uid"))) {
                    const uint reader = uint(alert.value(QStringLiteral("uid")).toInt());
                    if (onlyItsOwnerWrites(program, reader))
                        programs.append(QStringLiteral("%1:%2").arg(reader).arg(program));
                }
                allowed.insert(family, programs);
                m_settings.insert(QStringLiteral("allowed"), allowed);
            }
            if (rule == QLatin1String("upkeep")) {
                // Not said again until it clears; a drive, until it counts
                // more errors than these.
                const QString key = alert.value(QStringLiteral("key")).toString();
                if (key.startsWith(QLatin1String("drive:")))
                    m_driveSaid.insert(key.mid(6), alert.value(QStringLiteral("errors")));
                else
                    m_upkeepKept.insert(key);
                m_upkeepOpen.remove(key);
            }
            close(alert.value(QStringLiteral("id")).toString());
            m_record->write(QJsonObject{{QStringLiteral("id"), alert.value(QStringLiteral("id"))},
                                        {QStringLiteral("kind"), QStringLiteral("protector")},
                                        {QStringLiteral("step"), QStringLiteral("kept")},
                                        {QStringLiteral("uid"), int(uid)}});
            line(QStringLiteral("kept"));
            return done(0);
        }
        if (rule != QLatin1String("startup"))
            return refuse(QStringLiteral("only something set to start can be stopped"));
        const QString path = alert.value(QStringLiteral("path")).toString();
        // Only an entry Protector itself found where things are set to
        // start, as it is now: never a path an alert was made to carry.
        bool listed = false;
        for (const StartupEntry &entry : startupEntries(homes(), m_options.systemRoot))
            listed = listed || entry.path == path;
        if (!listed)
            return refuse(QStringLiteral("it is no longer set to start"));
        const QString id = m_record->newId();
        QString why;
        Quarantine::Item item;
        const int owner = alert.value(QStringLiteral("for")).toInt(-1);
        if (!m_quarantine.take(id, QStringLiteral("startup"), path, owner < 0 ? 0u : uint(owner), QString(), &item, &why))
            return refuse(why);
        m_startup.remove(path);
        close(alert.value(QStringLiteral("id")).toString());
        m_record->write(QJsonObject{{QStringLiteral("id"), alert.value(QStringLiteral("id"))},
                                    {QStringLiteral("kind"), QStringLiteral("protector")},
                                    {QStringLiteral("step"), QStringLiteral("stopped")},
                                    {QStringLiteral("uid"), int(uid)},
                                    {QStringLiteral("item"), id},
                                    {QStringLiteral("undo"), QStringLiteral("Put it back from Protector")}});
        line(QStringLiteral("set aside as %1").arg(id));
        return done(0);
    }

    if (job == QLatin1String("home-copies") || job == QLatin1String("home-look") || job == QLatin1String("home-bring")) {
        // The caller's own home, below the folder the copies are of.
        std::optional<Home> mine;
        for (const Home &home : homes()) {
            if (home.uid == uid)
                mine = home;
        }
        const QString copied = QDir::cleanPath(m_options.copied) + QLatin1Char('/');
        if (!mine || uid == 0 || !mine->home.startsWith(copied))
            return refuse(QStringLiteral("your home has no hourly copies"));
        const QString home = mine->home.mid(copied.size());
        if (job == QLatin1String("home-copies")) {
            if (!arguments.isEmpty())
                return refuse(QStringLiteral("takes nothing"));
            QJsonArray list;
            for (const HomeCopy &copy : homeCopies(m_options.snapshots, home))
                list.append(QJsonObject{{QStringLiteral("number"), copy.number},
                                        {QStringLiteral("time"), copy.time.toString(Qt::ISODate)}});
            line(QString::fromUtf8(QJsonDocument(list).toJson(QJsonDocument::Compact)));
            return done(0);
        }
        bool number = false;
        const int n = arguments.value(0).toInt(&number);
        if (!number || n <= 0 || arguments.value(0) != QString::number(n))
            return refuse(QStringLiteral("takes a copy's number"));
        if (job == QLatin1String("home-look")) {
            if (arguments.size() > 2)
                return refuse(QStringLiteral("takes a copy and a folder"));
            QString why;
            const QJsonArray entries = lookInCopy(m_options.snapshots, n, home, arguments.value(1), uid, &why);
            if (!why.isEmpty())
                return refuse(why);
            line(QString::fromUtf8(QJsonDocument(entries).toJson(QJsonDocument::Compact)));
            return done(0);
        }
        if (arguments.size() != 2 || arguments.at(1).isEmpty() || !isHomePath(arguments.at(1)))
            return refuse(QStringLiteral("takes a copy and a file"));
        // Saved passwords and keys aren't brought back without a word: a
        // copy of one is a file Protector doesn't watch.
        // By the shapes of their names and places, whether or not the file
        // is there today: an old profile's saved logins are as secret as
        // the one in use.
        const QString path = mine->home + QLatin1Char('/') + arguments.at(1);
        bool secret = isSecretPath(arguments.at(1));
        for (const SecretFile &file : secretFiles(*mine))
            secret = secret || file.path == path || QFileInfo(file.path).fileName() == QFileInfo(path).fileName();
        if (secret)
            return refuse(QStringLiteral("saved passwords and keys aren't brought back here"));
        // At most sixty an hour for each person: the record stays readable.
        QList<QDateTime> &brought = m_brought[uid];
        const QDateTime now = QDateTime::currentDateTimeUtc();
        brought.removeIf([&now](const QDateTime &when) { return when.secsTo(now) > 3600; });
        if (brought.size() >= 60)
            return refuse(QStringLiteral("sixty files were brought back this hour; try again later"));
        if (m_options.bring.isEmpty())
            return refuse(QStringLiteral("this computer can't bring files back"));
        if (m_bringing.contains(uid))
            return refuse(QStringLiteral("a file is already being brought back; try again when it's done"));
        brought.append(now);
        m_bringing.insert(uid);
        auto *process = new QProcess(this);
        process->setProcessChannelMode(QProcess::MergedChannels);
        process->setProgram(m_options.bring.first());
        process->setArguments(m_options.bring.mid(1)
                              + QStringList{m_options.snapshots, QString::number(n), home, mine->home, arguments.at(1),
                                            QString::number(mine->uid), QString::number(mine->gid)});
        // Once it is the person's, any program of theirs can stop it or keep
        // it waiting, so it has two minutes and is then ended.
        auto *limit = new QTimer(process);
        limit->setSingleShot(true);
        limit->setInterval(m_options.bringLimitMs);
        connect(limit, &QTimer::timeout, process, [process] { process->kill(); });
        connect(process, &QProcess::finished, this, [this, process, uid, line, done](int exitCode, QProcess::ExitStatus status) {
            for (const QString &one : QString::fromUtf8(process->readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts))
                line(one.left(4500));
            if (status != QProcess::NormalExit)
                line(QStringLiteral("It took too long and was stopped. Nothing was written over."));
            m_bringing.remove(uid);
            process->deleteLater();
            done(status == QProcess::NormalExit ? exitCode : -1);
        });
        connect(process, &QProcess::errorOccurred, this, [this, process, uid, line, done](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart)
                return;
            m_bringing.remove(uid);
            process->deleteLater();
            line(QStringLiteral("It couldn't be brought back here."));
            done(-2);
        });
        process->start();
        limit->start();
        return;
    }

    if (job == QLatin1String("weekly-check")) {
        if (m_checking)
            return refuse(QStringLiteral("a check is already running"));
        weeklyCheck([line, done](int exitCode) {
            if (exitCode == 2)
                line(QStringLiteral("Lynis isn't installed."));
            done(exitCode);
        });
        return;
    }
    refuse(QStringLiteral("Protector has no job %1").arg(job));
}

QJsonObject Protector::state(uint uid) const
{
    const auto sense = [this](const QString &name, bool available, const QString &why) {
        return QJsonObject{{QStringLiteral("on"), on(name)},
                           {QStringLiteral("available"), available},
                           {QStringLiteral("why"), available ? QString() : why}};
    };
    QJsonArray setAside;
    for (const Quarantine::Item &item : m_quarantine.items()) {
        if (uid != 0 && item.person != uid)
            continue;
        QJsonObject shown = item.toJson();
        shown.insert(QStringLiteral("name"), QFileInfo(item.original).fileName());
        setAside.append(shown);
    }
    // The switches take five programs to read, and the register answers on
    // one thread, so they are read at most every half minute, and again
    // after any change.
    if (!m_switchesRead.isValid() || m_switchesRead.elapsed() > SwitchesFor) {
        m_switches = readSwitches();
        m_switchesRead.start();
    }
    QJsonObject state = m_switches;
    state.insert(QStringLiteral("downloads"),
                 sense(QStringLiteral("downloads"), !scanner().isEmpty(), QStringLiteral("ClamAV isn't installed.")));
    state.insert(QStringLiteral("startup"), sense(QStringLiteral("startup"), true, QString()));
    state.insert(QStringLiteral("secrets"), sense(QStringLiteral("secrets"), m_secretsWhy.isEmpty() || m_secretsWhy == QLatin1String("off"), m_secretsWhy));
    state.insert(QStringLiteral("checkedToday"), m_checkedOn == QDate::currentDate() ? m_checkedToday : 0);
    state.insert(QStringLiteral("watchedFiles"), int(m_secretWatches.size()));
    state.insert(QStringLiteral("setAside"), setAside);
    state.insert(QStringLiteral("weekly"), m_weekly);
    state.insert(QStringLiteral("checking"), m_checking);
    // The hourly copies of the caller's own home: how many, and the newest.
    const QString copied = QDir::cleanPath(m_options.copied) + QLatin1Char('/');
    for (const Home &home : homes()) {
        if (home.uid != uid || uid == 0 || !home.home.startsWith(copied))
            continue;
        const QList<HomeCopy> copies = homeCopies(m_options.snapshots, home.home.mid(copied.size()));
        state.insert(QStringLiteral("copies"),
                     QJsonObject{{QStringLiteral("count"), int(copies.size())},
                                 {QStringLiteral("newest"), copies.isEmpty() ? QString() : copies.first().time.toString(Qt::ISODate)}});
    }
    return state;
}

void Protector::switchesChanged()
{
    m_switchesRead.invalidate();
}

QJsonObject Protector::readSwitches() const
{
    QString output;
    const QString root = m_options.systemRoot;
    const bool sshd = QFileInfo::exists(root + QStringLiteral("/usr/lib/systemd/system/sshd.service"));
    // On when anything of the SSH server's is running or set to start,
    // its socket included: what is really listening, not one switch.
    bool remote = false;
    for (const QString &unit : {QStringLiteral("sshd.service"), QStringLiteral("sshd.socket")}) {
        for (const QString &ask : {QStringLiteral("is-active"), QStringLiteral("is-enabled")}) {
            output.clear();
            if (sshd && quick({QStringLiteral("systemctl"), ask, unit}, &output) == 0
                && (output.trimmed() == QLatin1String("active") || output.trimmed() == QLatin1String("enabled")))
                remote = true;
        }
    }
    const bool ufw = QFileInfo::exists(root + QStringLiteral("/usr/bin/ufw"));
    output.clear();
    const bool firewall = ufw && quick({QStringLiteral("ufw"), QStringLiteral("status")}, &output) == 0
        && output.contains(QLatin1String("Status: active"));
    // On is a link from /etc to the shipped file; off is a link to
    // /dev/null; no link at all is never chosen, and off.
    const bool tightenable = QFileInfo::exists(m_options.tightening + QStringLiteral("/sysctl.conf"));
    const QFileInfo link(root + QStringLiteral("/etc/sysctl.d/60-split-rock-protector.conf"));
    const bool tight = tightenable && link.isSymLink() && link.symLinkTarget() != QLatin1String("/dev/null");
    return QJsonObject{
        {QStringLiteral("firewall"), QJsonObject{{QStringLiteral("on"), firewall}, {QStringLiteral("available"), ufw}}},
        // Keys only while Protector's own settings are there: a server left
        // running without them (0.2.test3 R6) may take passwords.
        {QStringLiteral("remoteLogin"), QJsonObject{{QStringLiteral("on"), remote}, {QStringLiteral("available"), sshd},
                                                    {QStringLiteral("keysOnly"), QFileInfo::exists(root + QStringLiteral("/etc/ssh/sshd_config.d/00-split-rock.conf"))}}},
        {QStringLiteral("tightening"), QJsonObject{{QStringLiteral("on"), tight}, {QStringLiteral("available"), tightenable}}},
    };
}

QJsonArray Protector::alerts(uint uid) const
{
    QJsonArray mine;
    for (const QJsonValue &value : m_alerts) {
        if (visible(value.toObject(), uid))
            mine.append(value);
    }
    return mine;
}

} // namespace splitrock::reg
