// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/Backup.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <memory>

namespace splitrock {

namespace {

// The apps' own settings, everything whose name starts with a dot, as one.
const QString Settings = QStringLiteral(".");
const QString ById = QStringLiteral("/dev/disk/by-uuid");

QString text(const QJsonObject &from, const char *key)
{
    return from.value(QLatin1String(key)).toString();
}

double number(const QJsonObject &from, const char *key)
{
    return from.value(QLatin1String(key)).toDouble();
}

QString bytes(double much)
{
    constexpr double Terabyte = 1024.0 * 1024 * 1024 * 1024;
    // Drives are sold by the terabyte: 931 GB is still told in gigabytes.
    if (much >= Terabyte)
        return QStringLiteral("%1 TB").arg(much / Terabyte, 0, 'f', 1);
    return much > 0 && much < 1024 ? QStringLiteral("1 KB") : Chore::size(qint64(much / 1024));
}

QString counted(qint64 count, const QString &one, const QString &many)
{
    return count == 1 ? QStringLiteral("1 %1").arg(one)
                      : QStringLiteral("%1 %2").arg(QLocale(QLocale::English).toString(count), many);
}

QDateTime moment(const QString &iso)
{
    // restic's times carry finer fractions than Qt reads.
    static const QRegularExpression fine(QStringLiteral("\\.(\\d{3})\\d+"));
    return QDateTime::fromString(QString(iso).replace(fine, QStringLiteral(".\\1")), Qt::ISODateWithMs).toLocalTime();
}

QString clock(const QDateTime &time)
{
    return QLocale().toString(time.time(), QLocale::ShortFormat);
}

QString upper(QString words)
{
    if (!words.isEmpty())
        words[0] = words[0].toUpper();
    return words;
}

// A folder of the home as the card draws it.
QString iconFor(const QString &name)
{
    if (name == Settings)
        return QStringLiteral("settings");
    const QString path = QDir::home().filePath(name);
    static const QList<std::pair<QStandardPaths::StandardLocation, QString>> known{
        {QStandardPaths::PicturesLocation, QStringLiteral("pictures")}, {QStandardPaths::MoviesLocation, QStringLiteral("videos")},
        {QStandardPaths::DocumentsLocation, QStringLiteral("documents")}, {QStandardPaths::MusicLocation, QStringLiteral("music")},
        {QStandardPaths::DesktopLocation, QStringLiteral("desktop")}, {QStandardPaths::DownloadLocation, QStringLiteral("downloads")}};
    for (const auto &[place, icon] : known) {
        if (!name.isEmpty() && QStandardPaths::writableLocation(place) == path)
            return icon;
    }
    return name.isEmpty() ? QStringLiteral("documents") : QStringLiteral("folder");
}

QString nameOf(const QString &part)
{
    return part == Settings ? QStringLiteral("Your apps' settings") : part.isEmpty() ? QStringLiteral("Files in no folder") : part;
}

QString above(const QString &path)
{
    const qsizetype cut = path.lastIndexOf(QLatin1Char('/'));
    return cut < 0 ? QString() : path.left(cut);
}

} // namespace

Backup::Backup(QObject *parent)
    : Chore(parent)
    , m_program{QStringLiteral(SPLIT_ROCK_BACKUP)}
{
    // A drive that comes or goes while the card waits for one is seen.
    m_plugged.setSingleShot(true);
    m_plugged.setInterval(1500);
    connect(&m_plugs, &QFileSystemWatcher::directoryChanged, &m_plugged, qOverload<>(&QTimer::start));
    connect(&m_plugged, &QTimer::timeout, this, [this] {
        static const QStringList waits{QStringLiteral("none"), QStringLiteral("away"), QStringLiteral("cut"),
                                       QStringLiteral("found"), QStringLiteral("safe"), QStringLiteral("home")};
        if (!waits.contains(stage()))
            return;
        // Unplugged after Unplug safely, as asked.
        if (stage() == QLatin1String("safe"))
            return;
        m_triedOpening = false;
        m_passedBy = false;
        dropLooks();
        if (stage() == QLatin1String("none") && m_replacing)
            findDrives(true);
        else
            readStatus();
    });
    // The daily backup is running: how it went is looked at until it ends.
    m_waiting.setSingleShot(true);
    m_waiting.setInterval(3000);
    connect(&m_waiting, &QTimer::timeout, this, [this] {
        if (stage() == QLatin1String("running") && m_elsewhere)
            readStatus();
    });
}

Backup::~Backup()
{
    dropLooks();
    if (m_job) {
        // Asked to stop, it leaves the backup in order first.
        m_job->disconnect(this);
        m_job->terminate();
        m_job->waitForFinished(10000);
    }
    letGo();
}

bool Backup::busy() const
{
    static const QSet<QString> working{QStringLiteral("looking"), QStringLiteral("starting"), QStringLiteral("closing"),
                                       QStringLiteral("making"), QStringLiteral("checking"), QStringLiteral("changing"),
                                       QStringLiteral("opening"), QStringLiteral("bringing"), QStringLiteral("undoing"),
                                       QStringLiteral("stopping")};
    return working.contains(stage()) || (stage() == QLatin1String("running") && !m_elsewhere);
}

// Copying and checking take hours on a slow drive, and nothing another Helper
// does harms them: what changes under a backup is in the next one.
bool Backup::carriesOn() const
{
    return (stage() == QLatin1String("running") && !m_elsewhere) || stage() == QLatin1String("checking");
}

QString Backup::behindWords() const
{
    if (!behind())
        return {};
    if (m_behind == QLatin1String("checking"))
        return QStringLiteral("Checking");
    return m_total > 0 ? QStringLiteral("%1%").arg(int(share() * 100)) : QStringLiteral("Running");
}

void Backup::close()
{
    // A look is dropped where it is.
    if (behind() || !canClose())
        return;
    dropLooks();
    if (m_long) {
        // The drive stays open for it.
        m_behind = stage();
        if (!m_plugs.directories().isEmpty())
            m_plugs.removePaths(m_plugs.directories());
        setStage(QString());
        Q_EMIT progressChanged();
        return;
    }
    m_waiting.stop();
    forget();
    letGo();
    if (!m_plugs.directories().isEmpty())
        m_plugs.removePaths(m_plugs.directories());
    setStage(QString());
}

// Forgets the backup files were being brought back from, and its password.
void Backup::forget()
{
    m_secret.fill(QLatin1Char('\0'));
    m_secret.clear();
    m_wrong = 0;
    m_newComputer = false;
    m_kept = false;
    m_came = {};
    m_inside.clear();
    m_weights.clear();
    m_open.clear();
    m_chosen.clear();
    m_date.clear();
}

// What went on behind the closed card is over. How it went is written down, for
// Core to say and for the card to show when it opens.
bool Backup::endedBehind()
{
    m_long = false;
    if (!behind())
        return false;
    m_behind.clear();
    m_measured = {};
    letGo();
    Q_EMIT changed();
    Q_EMIT progressChanged();
    return true;
}

// Closes the drives this card opened, so they can be unplugged any time. A disk
// inside the computer stays open: nobody unplugs it, and the daily run can't open
// it again without an administrator.
void Backup::letGo()
{
    const auto inside = [this](const QString &device) {
        for (const QJsonValue &value : std::as_const(m_drives)) {
            const QJsonObject drive = value.toObject();
            if (text(drive, "device") == device)
                return !drive.value(QStringLiteral("outside")).toBool(true);
        }
        return false;
    };
    for (const QString &device : std::exchange(m_opened, {})) {
        if (inside(device))
            continue;
        if (!m_program.isEmpty())
            QProcess::startDetached(m_program.first(), m_program.mid(1) + QStringList{QStringLiteral("close"), device});
    }
}

void Backup::dropLooks()
{
    const QSet<QProcess *> looks = std::exchange(m_looks, {});
    for (QProcess *look : looks) {
        look->disconnect(this);
        connect(look, &QProcess::finished, look, &QObject::deleteLater);
        look->terminate();
    }
}

void Backup::ask(const QStringList &arguments, const Answer &done, const QString &secret, bool look)
{
    auto *process = new QProcess(this);
    if (look)
        m_looks.insert(process);
    else
        m_job = process;
    // The last whole line is the answer; the lines before it say how far it
    // has got.
    auto last = std::make_shared<QJsonObject>();
    auto over = std::make_shared<bool>(false);
    const auto take = [this, process, last] {
        while (process->canReadLine()) {
            const QJsonObject line = QJsonDocument::fromJson(process->readLine()).object();
            if (line.contains(QStringLiteral("step")))
                moved(line);
            else if (!line.isEmpty())
                *last = line;
        }
    };
    const auto end = [this, process, last, over, take, done] {
        if (std::exchange(*over, true))
            return;
        take();
        m_looks.remove(process);
        if (m_job == process)
            m_job = nullptr;
        process->deleteLater();
        if (last->isEmpty())
            *last = {{QStringLiteral("error"), QStringLiteral("failed")},
                     {QStringLiteral("words"), QStringLiteral("Something went wrong, so it stopped.")}};
        done(*last);
    };
    connect(process, &QProcess::readyReadStandardOutput, this, take);
    connect(process, &QProcess::finished, this, end);
    connect(process, &QProcess::errorOccurred, this, [end](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            end();
    });
    process->setStandardErrorFile(QProcess::nullDevice());
    process->start(m_program.value(0), m_program.mid(1) + arguments);
    if (!secret.isEmpty())
        process->write(secret.toUtf8() + '\n');
    process->closeWriteChannel();
}

void Backup::moved(const QJsonObject &line)
{
    m_done = number(line, "done");
    m_total = number(line, "total");
    if (m_done > 0 && !m_clock.isValid())
        m_clock.start();
    const QString at = text(line, "now").section(QLatin1Char('/'), 0, 0);
    if (!at.isEmpty() && at != m_at) {
        m_at = at;
        Q_EMIT changed();
    }
    Q_EMIT progressChanged();
}

// On to a stage, with whatever was still being looked at for the last one
// dropped.
void Backup::moveOn(const QString &next)
{
    dropLooks();
    m_done = m_total = 0;
    m_at.clear();
    m_clock.invalidate();
    m_why.clear();
    if (stage() == next)
        Q_EMIT changed();
    else
        setStage(next);
    Q_EMIT progressChanged();
}

void Backup::say(const QString &note, bool bad)
{
    m_note = note;
    m_noteBad = bad;
}

void Backup::fail(const QJsonObject &answer)
{
    moveOn(QStringLiteral("failed"));
    m_why = text(answer, "words");
    Q_EMIT changed();
}

// ----------------------------------------------------------- how things are

void Backup::check()
{
    if (busy())
        return;
    if (behind()) {
        if (QFileInfo::exists(ById) && m_plugs.directories().isEmpty())
            m_plugs.addPath(ById);
        setStage(std::exchange(m_behind, {}));
        if (m_measured.isEmpty())
            measure();
        Q_EMIT progressChanged();
        return;
    }
    forget();
    say({});
    m_replacing = false;
    m_passedBy = false;
    m_triedOpening = false;
    m_measured = {};
    m_found = {};
    m_backups = {};
    m_dates = {};
    if (QFileInfo::exists(ById) && m_plugs.directories().isEmpty())
        m_plugs.addPath(ById);
    moveOn(QStringLiteral("looking"));
    readStatus();
}

void Backup::readStatus()
{
    ask({QStringLiteral("status")}, [this](const QJsonObject &answer) {
        if (answer.contains(QStringLiteral("error"))) {
            fail(answer);
            return;
        }
        m_status = text(answer, "backup").isEmpty() ? QJsonObject() : answer;
        if (m_status.isEmpty()) {
            findDrives(false);
            return;
        }
        if (here() || m_triedOpening || m_status.value(QStringLiteral("running")).toBool()) {
            settle();
            return;
        }
        // The drive may be in, but not open: the desktop doesn't open one by
        // itself.
        m_triedOpening = true;
        ask({QStringLiteral("drives")}, [this](const QJsonObject &found) {
            m_drives = found.value(QStringLiteral("drives")).toArray();
            for (const QJsonValue &value : std::as_const(m_drives)) {
                const QJsonObject one = value.toObject();
                const QString device = text(one, "device");
                if (text(one, "id").isEmpty() || text(one, "id") != text(m_status, "drive") || !text(one, "folder").isEmpty())
                    continue;
                m_opened.append(device);
                ask({QStringLiteral("open"), device}, [this, device](const QJsonObject &opened) {
                    if (opened.contains(QStringLiteral("folder"))) {
                        readStatus();
                    } else {
                        m_opened.removeAll(device);
                        settle();
                    }
                }, {}, true);
                return;
            }
            settle();
        }, {}, true);
    }, {}, true);
}

// Which of the card's stages says how the backup is.
void Backup::settle()
{
    m_elsewhere = m_status.value(QStringLiteral("running")).toBool();
    if (m_elsewhere) {
        if (stage() != QLatin1String("running"))
            moveOn(QStringLiteral("running"));
        m_waiting.start();
        return;
    }
    const QString failed = text(m_status, "failed");
    const bool halfway = cameOut() || failed == QLatin1String("cut") || first();
    if (!here()) {
        moveOn(halfway ? QStringLiteral("cut") : QStringLiteral("away"));
        measure();
        return;
    }
    if (failed == QLatin1String("full"))
        moveOn(QStringLiteral("full"));
    else if (m_status.value(QStringLiteral("sound")).toBool(true) == false || failed == QLatin1String("damaged"))
        moveOn(QStringLiteral("damaged"));
    else {
        moveOn(halfway ? QStringLiteral("cut") : QStringLiteral("home"));
        sayTrouble();
        if (!halfway)
            lookForOthers();
    }
    loadDates();
}

// What stops the daily backup and has no screen of its own, such as a drive
// that can only be read.
void Backup::sayTrouble()
{
    static const QSet<QString> itself{QString(), QStringLiteral("stopped"), QStringLiteral("busy"), QStringLiteral("unplugged"),
                                     QStringLiteral("cut")};
    if (itself.contains(text(m_status, "failed")))
        return;
    m_why = text(m_status, "why");
    // The backup itself went well then.
    if (text(m_status, "failed") != QLatin1String("no-password"))
        m_why.prepend(QStringLiteral("The last try didn't finish. "));
    Q_EMIT changed();
}

void Backup::loadDates()
{
    ask({QStringLiteral("dates"), text(m_status, "backup")}, [this](const QJsonObject &answer) {
        if (answer.contains(QStringLiteral("dates"))) {
            m_dates = answer.value(QStringLiteral("dates")).toArray();
            m_room = number(answer, "room");
            Q_EMIT changed();
        } else if (text(answer, "error") == QLatin1String("damaged")) {
            moveOn(QStringLiteral("damaged"));
        }
    }, {}, true);
}

void Backup::measure()
{
    ask({QStringLiteral("size")}, [this](const QJsonObject &answer) {
        if (!answer.contains(QStringLiteral("size")))
            return;
        m_measured = answer;
        Q_EMIT changed();
    }, {}, true);
}

QString Backup::dayWords(const QDateTime &time, const QDateTime &now)
{
    if (!time.isValid())
        return {};
    const qint64 days = time.date().daysTo(now.date());
    const QLocale english(QLocale::English);
    if (days == 0)
        return QStringLiteral("today");
    if (days == 1)
        return QStringLiteral("yesterday");
    if (days > 0 && days < 14)
        return english.toString(time.date(), QStringLiteral("dddd, MMMM d"));
    return english.toString(time.date(), time.date().year() == now.date().year() ? QStringLiteral("MMMM d") : QStringLiteral("MMMM d, yyyy"));
}

QString Backup::lastDay() const
{
    return dayWords(moment(text(last(), "time")));
}

QString Backup::lastTime() const
{
    return last().isEmpty() ? QString() : clock(moment(text(last(), "time")));
}

QString Backup::lastSize() const
{
    return last().isEmpty() ? QString() : bytes(number(last(), "size"));
}

int Backup::lastDays() const
{
    return last().isEmpty() ? -1 : std::max(0, int(moment(text(last(), "time")).date().daysTo(QDate::currentDate())));
}

QString Backup::drive() const
{
    if (!m_replacing && !m_status.isEmpty()) {
        const QString label = text(m_status, "label");
        return label.isEmpty() ? QStringLiteral("the drive") : label;
    }
    const QJsonObject one = pickedDrive();
    const QString name = text(one, "label").isEmpty() ? text(one, "model") : text(one, "label");
    return name.isEmpty() ? QStringLiteral("the drive") : name;
}

QStringList Backup::missed() const
{
    QStringList names;
    for (const QJsonValue &one : m_status.value(QStringLiteral("missed")).toArray())
        names.append(one.toString());
    return names;
}

QString Backup::checkedWords() const
{
    const QString at = text(m_status, "checked");
    return at.isEmpty() ? QString() : QStringLiteral("Last checked %1. Every file is whole").arg(dayWords(moment(at)));
}

QVariantList Backup::dates() const
{
    QVariantList rows;
    for (const QJsonValue &value : m_dates) {
        const QJsonObject one = value.toObject();
        const QDateTime at = moment(text(one, "time"));
        // The first one is all new.
        const double added = number(one, "added");
        rows.append(QVariantMap{{QStringLiteral("date"), text(one, "date")}, {QStringLiteral("title"), upper(dayWords(at))},
                                {QStringLiteral("detail"), added > 0 ? QStringLiteral("%1 · %2 new").arg(clock(at), bytes(added)) : clock(at)},
                                {QStringLiteral("day"), at.date().day()}});
    }
    return rows;
}

QString Backup::freeWords() const
{
    const double free = number(m_status, "free"), whole = number(m_status, "size");
    return whole > 0 ? QStringLiteral("%1 free of %2").arg(bytes(free), bytes(whole)) : QString();
}

QString Backup::roomWords() const
{
    return m_room > 0 ? QStringLiteral("This backup: %1").arg(bytes(m_room)) : QString();
}

double Backup::backupShare() const
{
    const double whole = number(m_status, "size");
    return whole > 0 ? std::min(1.0, m_room / whole) : 0;
}

double Backup::otherShare() const
{
    const double whole = number(m_status, "size");
    return whole > 0 ? std::max(0.0, 1 - number(m_status, "free") / whole - backupShare()) : 0;
}

QString Backup::otherWords() const
{
    const double other = otherShare() * number(m_status, "size");
    // A little is only the drive's own book-keeping.
    return m_room > 0 && other > number(m_status, "size") * 0.02 ? bytes(other) : QString();
}

QVariantList Backup::oldest() const
{
    // The newest never goes; of the rest, up to two.
    const QVariantList all = dates();
    return all.mid(std::max<qsizetype>(1, all.size() - 2));
}

QString Backup::shortWords() const
{
    return m_short.isEmpty() ? QString()
                             : QStringLiteral("With room to spare, your files need %1, and it has %2 free").arg(bytes(number(m_short, "needed")), bytes(number(m_short, "free")));
}

QVariantList Backup::lost() const
{
    QVariantList rows;
    for (const QJsonValue &value : m_status.value(QStringLiteral("lost")).toArray()) {
        const QJsonObject one = value.toObject();
        rows.append(QVariantMap{{QStringLiteral("title"), text(one, "path")}, {QStringLiteral("detail"), upper(dayWords(moment(text(one, "time"))))}});
    }
    return rows;
}

QString Backup::lostText() const
{
    QStringList lines;
    for (const QVariant &row : lost())
        lines.append(QStringLiteral("%1 (%2)").arg(row.toMap().value(QStringLiteral("title")).toString(), row.toMap().value(QStringLiteral("detail")).toString()));
    return lines.join(QLatin1Char('\n'));
}

QString Backup::reachedWords() const
{
    const QJsonArray reached = m_status.value(QStringLiteral("reached")).toArray();
    return reached.size() == 2 && reached.at(0).toDouble() > 0
        ? QStringLiteral("%1 of %2").arg(bytes(reached.at(0).toDouble()), bytes(reached.at(1).toDouble())) : QString();
}

// ------------------------------------------------------------- setting one up

void Backup::findDrives(bool quietly)
{
    ask({QStringLiteral("drives")}, [this, quietly](const QJsonObject &answer) {
        if (answer.contains(QStringLiteral("error"))) {
            fail(answer);
            return;
        }
        m_drives = {};
        QStringList holds;
        for (const QJsonValue &value : answer.value(QStringLiteral("drives")).toArray()) {
            const QJsonObject one = value.toObject();
            if (m_replacing && !text(one, "id").isEmpty() && text(one, "id") == text(m_status, "drive"))
                continue;
            m_drives.append(one);
            if (!one.value(QStringLiteral("backups")).toArray().isEmpty())
                holds.append(text(one, "folder"));
        }
        const auto still = std::any_of(m_drives.begin(), m_drives.end(), [this](const QJsonValue &v) { return text(v.toObject(), "device") == m_device; });
        if (!still)
            m_device.clear();
        const auto toNone = [this, quietly] {
            if (!quietly || stage() != QLatin1String("none"))
                moveOn(QStringLiteral("none"));
            else
                Q_EMIT changed();
            measure();
        };
        if (holds.isEmpty() || m_replacing || m_passedBy) {
            toNone();
            return;
        }
        findBackups(holds, [this, toNone](const QJsonArray &backups) {
            if (backups.isEmpty()) {
                toNone();
                return;
            }
            offer(backups);
            moveOn(QStringLiteral("found"));
        });
    }, {}, true);
}

void Backup::findBackups(const QStringList &folders, const std::function<void(const QJsonArray &)> &done)
{
    if (folders.isEmpty()) {
        done({});
        return;
    }
    ask({QStringLiteral("find"), folders.first()}, [this, folders, done](const QJsonObject &found) {
        findBackups(folders.mid(1), [done, here = found.value(QStringLiteral("backups")).toArray()](const QJsonArray &others) {
            QJsonArray all = here;
            for (const QJsonValue &one : others)
                all.append(one);
            done(all);
        });
    }, {}, true);
}

// The newest first, and picked.
void Backup::offer(const QJsonArray &found)
{
    QList<QJsonObject> rows;
    for (const QJsonValue &one : found)
        rows.append(one.toObject());
    std::stable_sort(rows.begin(), rows.end(), [](const QJsonObject &a, const QJsonObject &b) { return moment(text(a, "last")) > moment(text(b, "last")); });
    m_backups = {};
    for (const QJsonObject &one : std::as_const(rows))
        m_backups.append(one);
    if (!rows.isEmpty())
        pickBackup(text(rows.first(), "backup"));
}

void Backup::pickBackup(const QString &backup)
{
    for (const QJsonValue &one : std::as_const(m_backups)) {
        if (text(one.toObject(), "backup") == backup)
            m_found = one.toObject();
    }
    for (const QJsonValue &one : std::as_const(m_drives)) {
        const QString folder = text(one.toObject(), "folder");
        if (!folder.isEmpty() && text(m_found, "backup").startsWith(folder + QLatin1Char('/')))
            m_device = text(one.toObject(), "device");
    }
    Q_EMIT changed();
}

// Another person's, or this one's from before the computer was set up anew,
// may be on the same drive.
void Backup::lookForOthers()
{
    const QString own = text(m_status, "backup");
    ask({QStringLiteral("find"), above(above(own))}, [this, own](const QJsonObject &found) {
        QJsonArray others;
        for (const QJsonValue &one : found.value(QStringLiteral("backups")).toArray()) {
            if (text(one.toObject(), "backup") != own)
                others.append(one);
        }
        offer(others);
        Q_EMIT changed();
    }, {}, true);
}

void Backup::showOthers()
{
    if (stage() == QLatin1String("home") && !m_backups.isEmpty())
        moveOn(QStringLiteral("found"));
}

QVariantList Backup::drives() const
{
    QVariantList rows;
    const double files = number(m_measured, "size"), need = files > 0 ? files + number(m_measured, "spare") : 0;
    const QString picked = text(pickedDrive(), "device");
    for (const QJsonValue &value : m_drives) {
        const QJsonObject one = value.toObject();
        const double free = number(one, "free");
        const bool open = !text(one, "folder").isEmpty();
        const double holds = open ? free : number(one, "size");
        QString why;
        if (one.value(QStringLiteral("locked")).toBool())
            why = QStringLiteral("Locked. Open it in Files first");
        else if (one.value(QStringLiteral("readOnly")).toBool() || (open && !one.value(QStringLiteral("writable")).toBool()))
            why = QStringLiteral("Files can't be written to it");
        else if (need > 0 && holds < need)
            why = QStringLiteral("Too small. It needs %1 free").arg(bytes(need));
        const QString label = text(one, "label"), model = text(one, "model");
        const QString title = !label.isEmpty() ? label : !model.isEmpty() ? model : QStringLiteral("A drive with no name");
        rows.append(QVariantMap{{QStringLiteral("device"), text(one, "device")}, {QStringLiteral("title"), title},
                                {QStringLiteral("size"), bytes(number(one, "size"))},
                                {QStringLiteral("detail"), !why.isEmpty() ? why : open ? QStringLiteral("%1 free").arg(bytes(free))
                                    : one.value(QStringLiteral("outside")).toBool() ? QStringLiteral("Plugged in") : QStringLiteral("Inside this computer")},
                                {QStringLiteral("ok"), why.isEmpty()}, {QStringLiteral("open"), open}, {QStringLiteral("picked"), text(one, "device") == picked}});
    }
    return rows;
}

// The drive the person picked, or else the one with the most room that can
// be unplugged.
QJsonObject Backup::pickedDrive() const
{
    QJsonObject best;
    const double need = number(m_measured, "size");
    const auto fits = [need](const QJsonObject &one) {
        const bool open = !text(one, "folder").isEmpty();
        return !one.value(QStringLiteral("locked")).toBool() && !one.value(QStringLiteral("readOnly")).toBool()
            && (!open || one.value(QStringLiteral("writable")).toBool()) && number(one, open ? "free" : "size") >= need;
    };
    const auto better = [](const QJsonObject &a, const QJsonObject &b) {
        const bool out = a.value(QStringLiteral("outside")).toBool(), other = b.value(QStringLiteral("outside")).toBool();
        return out != other ? out : number(a, "size") > number(b, "size");
    };
    for (const QJsonValue &value : m_drives) {
        const QJsonObject one = value.toObject();
        if (!fits(one))
            continue;
        if (text(one, "device") == m_device)
            return one;
        if (best.isEmpty() || better(one, best))
            best = one;
    }
    return best;
}

void Backup::pickDrive(const QString &device)
{
    m_device = device;
    Q_EMIT changed();
}

QString Backup::needed() const
{
    return m_measured.isEmpty() ? QString() : bytes(number(m_measured, "size"));
}

QVariantList Backup::parts() const
{
    // The biggest folders by name, the rest as one, and the settings last.
    constexpr int Shown = 7;
    QVariantList rows;
    QJsonObject settings;
    qint64 restFiles = 0, restNew = 0, folders = 0;
    double restSize = 0;
    const auto row = [this](const QString &name, const QString &title, qint64 files, double much, qint64 fresh) {
        // restic goes through the home by name, one after the other.
        const bool under = stage() == QLatin1String("running") && !m_at.isEmpty() && !name.isEmpty() && name != QLatin1String("*");
        const bool atSettings = m_at.startsWith(QLatin1Char('.'));
        QString state;
        if (under && (name == Settings ? atSettings : m_at == name))
            state = QStringLiteral("now");
        else if (under && (name == Settings ? !atSettings && m_at > name : !atSettings && name.toUtf8() < m_at.toUtf8()))
            state = QStringLiteral("done");
        return QVariantMap{{QStringLiteral("name"), title}, {QStringLiteral("icon"), name == QLatin1String("*") ? QStringLiteral("folder") : iconFor(name)},
                           {QStringLiteral("files"), counted(files, QStringLiteral("file"), QStringLiteral("files"))},
                           {QStringLiteral("size"), bytes(much)}, {QStringLiteral("fresh"), fresh}, {QStringLiteral("state"), state}};
    };
    for (const QJsonValue &value : m_measured.value(QStringLiteral("parts")).toArray()) {
        const QJsonObject one = value.toObject();
        const QString name = text(one, "name");
        if (name == Settings) {
            settings = one;
        } else if (rows.size() < Shown) {
            rows.append(row(name, nameOf(name), qint64(number(one, "files")), number(one, "size"), qint64(number(one, "new"))));
        } else {
            ++folders;
            restFiles += qint64(number(one, "files"));
            restNew += qint64(number(one, "new"));
            restSize += number(one, "size");
        }
    }
    if (folders > 0)
        rows.append(row(QStringLiteral("*"), counted(folders, QStringLiteral("more folder"), QStringLiteral("more folders")), restFiles, restSize, restNew));
    if (!settings.isEmpty())
        rows.append(row(Settings, nameOf(Settings), qint64(number(settings, "files")), number(settings, "size"), qint64(number(settings, "new"))));
    return rows;
}

void Backup::next()
{
    openPicked(false);
}

void Backup::lookOnDrive()
{
    openPicked(true);
}

// On to the password, or only to see whether somebody's backup is on it.
void Backup::openPicked(bool look)
{
    if (stage() != QLatin1String("none"))
        return;
    say({});
    const QJsonObject one = pickedDrive();
    m_device = text(one, "device");
    if (m_device.isEmpty())
        return;
    if (!look && !text(one, "folder").isEmpty()) {
        moveOn(QStringLiteral("password"));
        return;
    }
    // Plugged in, but not open yet: what is on it shows only now.
    moveOn(QStringLiteral("opening"));
    ask({QStringLiteral("open"), m_device}, [this, look](const QJsonObject &answer) {
        if (answer.contains(QStringLiteral("error"))) {
            moveOn(QStringLiteral("none"));
            m_why = text(answer, "words");
            Q_EMIT changed();
            return;
        }
        m_opened.append(m_device);
        ask({QStringLiteral("drives")}, [this, look](const QJsonObject &found) {
            QString holds;
            m_drives = found.value(QStringLiteral("drives")).toArray();
            for (const QJsonValue &value : std::as_const(m_drives)) {
                const QJsonObject drive = value.toObject();
                if (text(drive, "device") == m_device && !drive.value(QStringLiteral("backups")).toArray().isEmpty())
                    holds = text(drive, "folder");
            }
            // It holds a backup already, or turns out to have too little room.
            if (!holds.isEmpty() && !m_replacing) {
                m_passedBy = false;
                findDrives(false);
            } else if (look) {
                say(QStringLiteral("There's no backup on %1. The files on it are as they were.").arg(drive()));
                moveOn(QStringLiteral("none"));
                measure();
            } else {
                moveOn(text(pickedDrive(), "device") == m_device ? QStringLiteral("password") : QStringLiteral("none"));
            }
        });
    });
}

QString Backup::instead() const
{
    return m_status.isEmpty() ? QString() : QStringLiteral("instead");
}

void Backup::start(const QString &password)
{
    if (stage() != QLatin1String("password"))
        return;
    QStringList arguments{QStringLiteral("start"), text(pickedDrive(), "folder")};
    if (!instead().isEmpty())
        arguments.append(instead());
    moveOn(QStringLiteral("starting"));
    ask(arguments, [this](const QJsonObject &answer) {
        if (answer.contains(QStringLiteral("error"))) {
            if (text(answer, "error") != QLatin1String("short")) {
                fail(answer);
                return;
            }
            moveOn(QStringLiteral("password"));
            m_why = text(answer, "words");
            Q_EMIT changed();
            return;
        }
        m_replacing = false;
        m_status = {{QStringLiteral("backup"), text(answer, "backup")}, {QStringLiteral("here"), true},
                    {QStringLiteral("label"), text(pickedDrive(), "label").isEmpty() ? text(pickedDrive(), "model") : text(pickedDrive(), "label")}};
        m_dates = {};
        m_room = 0;
        run();
    }, password);
}

void Backup::back()
{
    if (busy())
        return;
    if (stage() == QLatin1String("password")) {
        moveOn(QStringLiteral("none"));
        measure();
    } else if (stage() == QLatin1String("open")) {
        m_wrong = 0;
        moveOn(QStringLiteral("found"));
    } else if (stage() == QLatin1String("pick") && m_newComputer) {
        forget();
        moveOn(QStringLiteral("found"));
    } else {
        check();
    }
}

void Backup::useAnother()
{
    if (busy())
        return;
    say({});
    m_replacing = true;
    m_device.clear();
    moveOn(QStringLiteral("looking"));
    findDrives(false);
}

// ----------------------------------------------------------------- backing up

void Backup::backUp()
{
    if (busy() || m_status.isEmpty())
        return;
    run();
}

void Backup::run()
{
    m_elsewhere = false;
    m_short = {};
    say({});
    const bool firstOne = first();
    moveOn(QStringLiteral("running"));
    if (m_measured.isEmpty())
        measure();
    m_long = true;
    ask({QStringLiteral("run")}, [this, firstOne](const QJsonObject &answer) {
        if (endedBehind())
            return;
        const QString error = text(answer, "error");
        if (error.isEmpty()) {
            say(firstOne ? QStringLiteral("Your first backup is done.") : QStringLiteral("Backed up just now."));
        } else if (error == QLatin1String("stopped")) {
            say(QStringLiteral("Stopped. What was copied stays, and the next backup carries on."));
        } else if (error == QLatin1String("full")) {
            if (answer.contains(QStringLiteral("needed")))
                m_short = answer;
        } else if (error != QLatin1String("unplugged") && error != QLatin1String("damaged") && error != QLatin1String("away")
                   && error != QLatin1String("busy") && error != QLatin1String("no-password")) {
            fail(answer);
            return;
        }
        m_measured = {};
        // How it stands now, by what the program wrote down.
        const bool halted = error == QLatin1String("full");
        ask({QStringLiteral("status")}, [this, halted](const QJsonObject &status) {
            if (!text(status, "backup").isEmpty())
                m_status = status;
            if (halted)
                m_status.insert(QStringLiteral("failed"), QStringLiteral("full"));
            settle();
        }, {}, true);
    });
}

void Backup::stop()
{
    static const QSet<QString> stops{QStringLiteral("running"), QStringLiteral("checking"), QStringLiteral("bringing")};
    if (stops.contains(stage()) && m_job)
        m_job->terminate();
}

QString Backup::progressWords() const
{
    if (m_total <= 0)
        return stage() == QLatin1String("running") ? QStringLiteral("Looking through your files") : QString();
    return QStringLiteral("%1 of %2").arg(bytes(m_done), bytes(m_total));
}

QString Backup::leftWords() const
{
    // Not before there is something to go by.
    if (!m_clock.isValid() || m_clock.elapsed() < 15000 || share() < 0.02)
        return {};
    const double minutes = m_clock.elapsed() * (1 - share()) / share() / 60000;
    if (minutes < 1)
        return QStringLiteral("Less than a minute left");
    if (minutes < 90)
        return QStringLiteral("About %1 min left").arg(qRound(minutes));
    return QStringLiteral("About %1 hours left").arg(qRound(minutes / 60));
}

void Backup::unplug()
{
    if (busy() || !here())
        return;
    const QString device = text(m_status, "device");
    moveOn(QStringLiteral("closing"));
    ask({QStringLiteral("close"), device}, [this, device](const QJsonObject &answer) {
        if (answer.contains(QStringLiteral("error"))) {
            say(text(answer, "words"), true);
            moveOn(QStringLiteral("home"));
            loadDates();
            return;
        }
        m_opened.removeAll(device);
        say({});
        moveOn(QStringLiteral("safe"));
        sayTrouble();
    });
}

void Backup::makeRoom()
{
    const QVariantList old = oldest();
    if (stage() != QLatin1String("full") || old.isEmpty())
        return;
    QStringList arguments{QStringLiteral("remove")};
    for (const QVariant &one : old)
        arguments.append(one.toMap().value(QStringLiteral("date")).toString());
    moveOn(QStringLiteral("making"));
    ask(arguments, [this](const QJsonObject &answer) {
        if (answer.contains(QStringLiteral("error")))
            fail(answer);
        else
            run();
    });
}

void Backup::checkEveryFile()
{
    if (stage() != QLatin1String("home"))
        return;
    say({});
    moveOn(QStringLiteral("checking"));
    m_long = true;
    ask({QStringLiteral("check"), QStringLiteral("all")}, [this](const QJsonObject &answer) {
        if (endedBehind())
            return;
        const QString error = text(answer, "error");
        if (error.isEmpty())
            say(QStringLiteral("Every file in the backup is whole."));
        else if (error == QLatin1String("stopped"))
            say(QStringLiteral("Stopped. Nothing was changed."));
        else if (error != QLatin1String("damaged") && error != QLatin1String("unplugged")) {
            fail(answer);
            return;
        }
        readStatus();
    });
}

void Backup::askNewPassword()
{
    if (stage() == QLatin1String("home"))
        moveOn(QStringLiteral("change"));
}

void Backup::changePassword(const QString &password)
{
    if (stage() != QLatin1String("change"))
        return;
    moveOn(QStringLiteral("changing"));
    ask({QStringLiteral("password")}, [this](const QJsonObject &answer) {
        if (answer.contains(QStringLiteral("error"))) {
            fail(answer);
            return;
        }
        const bool open = answer.value(QStringLiteral("old_opens")).toBool();
        say(open ? QStringLiteral("The new password is set, but the old one still opens it. Change it again to shut the old one out.")
                 : QStringLiteral("The new password is set. The old one doesn't open it any more."), open);
        moveOn(QStringLiteral("home"));
        loadDates();
    }, password);
}

void Backup::askToEnd()
{
    static const QSet<QString> from{QStringLiteral("home"), QStringLiteral("away"), QStringLiteral("cut"), QStringLiteral("full"),
                                    QStringLiteral("damaged")};
    if (from.contains(stage()))
        moveOn(QStringLiteral("ending"));
}

void Backup::end(bool withFiles)
{
    if (stage() != QLatin1String("ending"))
        return;
    // By its name now: the card is about no drive once this is done.
    const QString from = drive();
    say({});
    moveOn(QStringLiteral("stopping"));
    QStringList arguments{QStringLiteral("stop")};
    if (withFiles && here())
        arguments.append(QStringLiteral("delete"));
    ask(arguments, [this, from, deleted = arguments.size() > 1](const QJsonObject &answer) {
        if (answer.contains(QStringLiteral("error"))) {
            fail(answer);
            return;
        }
        const QString left = text(answer, "left").section(QLatin1Char('/'), -1);
        say(!left.isEmpty() ? QStringLiteral("Backups have stopped, but part of the old one is still on %1. In Files, delete “%2” from its Backups folder.").arg(from, left)
            : deleted ? QStringLiteral("Backups have stopped, and the one on %1 is deleted.").arg(from)
                      : QStringLiteral("Backups have stopped. The one on %1 stays, and its password still opens it.").arg(from), !left.isEmpty());
        m_status = {};
        m_dates = {};
        m_room = 0;
        m_measured = {};
        m_device.clear();
        m_replacing = false;
        // Not offered straight back.
        m_passedBy = true;
        findDrives(false);
    });
}

// -------------------------------------------------------------- getting back

QString Backup::foundName() const
{
    return nameIn(m_found);
}

QString Backup::foundDetail() const
{
    return lastOf(m_found);
}

QString Backup::nameIn(const QJsonObject &one)
{
    return one.isEmpty() ? QString() : QStringLiteral("%1 on %2").arg(text(one, "person"), text(one, "computer"));
}

QString Backup::lastOf(const QJsonObject &one)
{
    const QDateTime at = moment(text(one, "last"));
    return at.isValid() ? QStringLiteral("Last backed up %1, %2").arg(dayWords(at), clock(at)) : QStringLiteral("It never finished a backup");
}

QVariantList Backup::backups() const
{
    QSet<QString> drives;
    const auto driveOf = [](const QJsonObject &one) { return above(above(text(one, "backup"))); };
    for (const QJsonValue &one : m_backups)
        drives.insert(driveOf(one.toObject()));
    QVariantList rows;
    for (const QJsonValue &value : m_backups) {
        const QJsonObject one = value.toObject();
        QString detail = lastOf(one);
        // Which drive, where there are more.
        for (const QJsonValue &drive : m_drives) {
            if (drives.size() > 1 && text(drive.toObject(), "folder") == driveOf(one))
                detail += QStringLiteral(" · On %1").arg(text(drive.toObject(), "label").isEmpty() ? text(drive.toObject(), "model") : text(drive.toObject(), "label"));
        }
        rows.append(QVariantMap{{QStringLiteral("backup"), text(one, "backup")}, {QStringLiteral("title"), nameIn(one)}, {QStringLiteral("detail"), detail},
                                {QStringLiteral("picked"), text(one, "backup") == text(m_found, "backup")}});
    }
    return rows;
}

void Backup::notThese()
{
    if (stage() != QLatin1String("found"))
        return;
    if (hasOwn()) {
        check();
        return;
    }
    m_passedBy = true;
    moveOn(QStringLiteral("none"));
    measure();
}

void Backup::getThemBack()
{
    if (stage() == QLatin1String("found"))
        moveOn(QStringLiteral("open"));
}

void Backup::open(const QString &password)
{
    if (stage() != QLatin1String("open") || password.isEmpty())
        return;
    moveOn(QStringLiteral("opening"));
    m_secret = password;
    m_backup = text(m_found, "backup");
    ask({QStringLiteral("dates"), m_backup}, [this](const QJsonObject &answer) {
        const QString error = text(answer, "error");
        m_dates = answer.value(QStringLiteral("dates")).toArray();
        if (error == QLatin1String("password")) {
            m_secret.clear();
            ++m_wrong;
            moveOn(QStringLiteral("open"));
            return;
        }
        if (!error.isEmpty() || m_dates.isEmpty()) {
            fail(error.isEmpty() ? QJsonObject{{QStringLiteral("words"), QStringLiteral("There is no finished backup in it.")}} : answer);
            return;
        }
        m_newComputer = true;
        m_date = text(m_dates.first().toObject(), "date");
        showItems();
    }, m_secret);
}

void Backup::pickDate(const QString &date)
{
    if (stage() != QLatin1String("home"))
        return;
    forget();
    say({});
    m_backup = text(m_status, "backup");
    m_date = date;
    showItems();
}

// The top of the date picked, all of it ticked, then how much is in each.
void Backup::showItems()
{
    moveOn(QStringLiteral("opening"));
    ask({QStringLiteral("look"), m_backup, m_date}, [this](const QJsonObject &answer) {
        if (answer.contains(QStringLiteral("error"))) {
            fail(answer);
            return;
        }
        const QJsonArray found = answer.value(QStringLiteral("items")).toArray();
        m_inside.insert(QString(), found);
        for (const QJsonValue &one : found) {
            const QString name = text(one.toObject(), "name");
            // The apps' settings go beside the ones here, so only a new
            // computer starts with them ticked.
            if (m_newComputer || !name.startsWith(QLatin1Char('.')))
                m_chosen.insert(name);
        }
        moveOn(QStringLiteral("pick"));
        ask({QStringLiteral("weigh"), m_backup, m_date}, [this](const QJsonObject &weighed) {
            for (const QJsonValue &one : weighed.value(QStringLiteral("items")).toArray())
                m_weights.insert(text(one.toObject(), "name"), one.toObject());
            // An empty folder isn't in the answer.
            for (const QJsonValue &one : m_inside.value(QString())) {
                if (weighed.contains(QStringLiteral("items")) && !m_weights.contains(text(one.toObject(), "name")))
                    m_weights.insert(text(one.toObject(), "name"), {{QStringLiteral("files"), 0}, {QStringLiteral("size"), 0}});
            }
            Q_EMIT changed();
        }, m_secret, true);
    }, m_secret);
}

void Backup::lookIn(const QString &folder)
{
    ask({QStringLiteral("look"), m_backup, m_date, folder}, [this, folder](const QJsonObject &answer) {
        if (answer.contains(QStringLiteral("items")))
            m_inside.insert(folder, answer.value(QStringLiteral("items")).toArray());
        else
            m_open.remove(folder);
        Q_EMIT changed();
    }, m_secret, true);
}

void Backup::lookInside(const QString &path)
{
    if (stage() != QLatin1String("pick"))
        return;
    if (!m_open.remove(path)) {
        m_open.insert(path);
        if (!m_inside.contains(path))
            lookIn(path);
    }
    Q_EMIT changed();
}

QStringList Backup::settingsPaths() const
{
    QStringList paths;
    for (const QJsonValue &one : m_inside.value(QString())) {
        if (text(one.toObject(), "name").startsWith(QLatin1Char('.')))
            paths.append(text(one.toObject(), "name"));
    }
    return paths;
}

int Backup::ticked(const QString &path) const
{
    for (QString at = path; !at.isEmpty(); at = above(at)) {
        if (m_chosen.contains(at))
            return 2;
    }
    return std::any_of(m_chosen.cbegin(), m_chosen.cend(), [&path](const QString &one) { return one.startsWith(path + QLatin1Char('/')); }) ? 1 : 0;
}

void Backup::toggle(const QString &path)
{
    if (stage() != QLatin1String("pick"))
        return;
    if (path == Settings) {
        const QStringList all = settingsPaths();
        const bool on = std::all_of(all.cbegin(), all.cend(), [this](const QString &one) { return m_chosen.contains(one); });
        for (const QString &one : all) {
            if (on)
                m_chosen.remove(one);
            else
                m_chosen.insert(one);
        }
        Q_EMIT changed();
        return;
    }
    if (ticked(path) != 2) {
        m_chosen.removeIf([&path](const QString &one) { return one.startsWith(path + QLatin1Char('/')); });
        m_chosen.insert(path);
        // A folder with all of it ticked is the folder itself.
        for (QString in = above(path); !in.isEmpty(); in = above(in)) {
            const QJsonArray inside = m_inside.value(in);
            if (!std::all_of(inside.begin(), inside.end(), [this, &in](const QJsonValue &one) {
                    return m_chosen.contains(in + QLatin1Char('/') + text(one.toObject(), "name"));
                }))
                break;
            m_chosen.removeIf([&in](const QString &one) { return one.startsWith(in + QLatin1Char('/')); });
            m_chosen.insert(in);
        }
        Q_EMIT changed();
        return;
    }
    // Out of a folder that is ticked whole: the rest of it stays ticked.
    QString whole = path;
    while (!m_chosen.contains(whole))
        whole = above(whole);
    m_chosen.remove(whole);
    while (whole != path) {
        const QString on = whole + QLatin1Char('/') + path.mid(whole.size() + 1).section(QLatin1Char('/'), 0, 0);
        for (const QJsonValue &one : m_inside.value(whole)) {
            const QString other = whole + QLatin1Char('/') + text(one.toObject(), "name");
            if (other != on)
                m_chosen.insert(other);
        }
        whole = on;
    }
    Q_EMIT changed();
}

qint64 Backup::weight(const QString &path) const
{
    if (!path.contains(QLatin1Char('/')))
        return m_weights.contains(path) ? qint64(number(m_weights.value(path), "size")) : -1;
    for (const QJsonValue &one : m_inside.value(above(path))) {
        const QJsonObject item = one.toObject();
        if (text(item, "name") == path.section(QLatin1Char('/'), -1))
            return text(item, "kind") == QLatin1String("dir") ? -1 : qint64(number(item, "size"));
    }
    return -1;
}

QString Backup::chosenSize() const
{
    double sum = 0;
    for (const QString &one : m_chosen) {
        const qint64 much = weight(one);
        if (much < 0)
            return {};
        sum += double(much);
    }
    return m_chosen.isEmpty() ? QString() : bytes(sum);
}

void Backup::addRows(const QString &folder, int depth, QVariantList *rows) const
{
    QList<QJsonObject> found;
    for (const QJsonValue &one : m_inside.value(folder)) {
        if (!folder.isEmpty() || !text(one.toObject(), "name").startsWith(QLatin1Char('.')))
            found.append(one.toObject());
    }
    const auto isFolder = [](const QJsonObject &one) { return text(one, "kind") == QLatin1String("dir"); };
    // Folders first, by size at the top once it is known, by name below.
    std::sort(found.begin(), found.end(), [this, depth, isFolder](const QJsonObject &a, const QJsonObject &b) {
        if (isFolder(a) != isFolder(b))
            return isFolder(a);
        if (depth == 0) {
            const qint64 one = weight(text(a, "name")), other = weight(text(b, "name"));
            if (one != other)
                return one > other;
        }
        return text(a, "name").compare(text(b, "name"), Qt::CaseInsensitive) < 0;
    });
    for (const QJsonObject &one : std::as_const(found)) {
        const QString name = text(one, "name"), path = folder.isEmpty() ? name : folder + QLatin1Char('/') + name;
        const qint64 much = weight(path);
        QString detail;
        if (isFolder(one))
            detail = depth > 0 ? QStringLiteral("Folder")
                : m_weights.contains(name) ? counted(qint64(number(m_weights.value(name), "files")), QStringLiteral("file"), QStringLiteral("files")) : QString();
        else
            detail = upper(dayWords(moment(text(one, "changed"))));
        const bool open = m_open.contains(path);
        rows->append(QVariantMap{{QStringLiteral("path"), path}, {QStringLiteral("title"), name}, {QStringLiteral("detail"), detail},
                                 {QStringLiteral("size"), much < 0 ? QString() : bytes(double(much))},
                                 {QStringLiteral("icon"), !isFolder(one) ? QStringLiteral("documents") : depth == 0 ? iconFor(name) : QStringLiteral("folder")},
                                 {QStringLiteral("folder"), isFolder(one)}, {QStringLiteral("ticked"), ticked(path)},
                                 {QStringLiteral("open"), open}, {QStringLiteral("depth"), depth}});
        if (open)
            addRows(path, depth + 1, rows);
    }
}

QVariantList Backup::items() const
{
    QVariantList rows;
    if (stage() != QLatin1String("pick"))
        return rows;
    addRows({}, 0, &rows);
    const QStringList settings = settingsPaths();
    if (!settings.isEmpty()) {
        double sum = 0;
        int on = 0;
        for (const QString &one : settings) {
            sum += number(m_weights.value(one), "size");
            on += m_chosen.contains(one);
        }
        rows.append(QVariantMap{{QStringLiteral("path"), Settings}, {QStringLiteral("title"), nameOf(Settings)},
                                {QStringLiteral("detail"), QStringLiteral("Go into a folder of their own where an app has some already")},
                                {QStringLiteral("size"), m_weights.isEmpty() ? QString() : bytes(sum)}, {QStringLiteral("icon"), QStringLiteral("settings")},
                                {QStringLiteral("folder"), false}, {QStringLiteral("ticked"), on == settings.size() ? 2 : on > 0 ? 1 : 0},
                                {QStringLiteral("open"), false}, {QStringLiteral("depth"), 0}});
    }
    return rows;
}

QString Backup::dateWords() const
{
    for (const QJsonValue &one : m_dates) {
        if (text(one.toObject(), "date") == m_date) {
            const QDateTime at = moment(text(one.toObject(), "time"));
            return QStringLiteral("%1, %2").arg(dayWords(at), clock(at));
        }
    }
    return {};
}

void Backup::bringBack()
{
    if (stage() != QLatin1String("pick") || m_chosen.isEmpty())
        return;
    QStringList paths(m_chosen.cbegin(), m_chosen.cend());
    paths.sort();
    say({});
    moveOn(QStringLiteral("bringing"));
    ask(QStringList{QStringLiteral("restore"), m_backup, m_date} + paths, [this](const QJsonObject &answer) {
        const QString error = text(answer, "error");
        if (error.isEmpty()) {
            m_came = answer;
            moveOn(QStringLiteral("back"));
            return;
        }
        if (error == QLatin1String("stopped"))
            say(QStringLiteral("Stopped. Nothing here has changed, and it carries on from there."));
        else if (error == QLatin1String("no-room-here"))
            say(QStringLiteral("They need %1, and this computer has %2 free. Untick something, or free up space.")
                    .arg(bytes(number(answer, "needed")), bytes(number(answer, "free"))), true);
        else if (error == QLatin1String("unplugged"))
            say(QStringLiteral("The drive came out. Nothing here has changed. Plug it back in, and it carries on."), true);
        else {
            fail(answer);
            return;
        }
        moveOn(QStringLiteral("pick"));
    }, m_secret);
}

QVariantList Backup::places() const
{
    QVariantList rows;
    QStringList tops;
    for (const QString &one : m_chosen) {
        const QString top = one.section(QLatin1Char('/'), 0, 0);
        const QString name = top.startsWith(QLatin1Char('.')) ? Settings : top;
        if (!tops.contains(name))
            tops.append(name);
    }
    std::sort(tops.begin(), tops.end(), [](const QString &a, const QString &b) {
        return (a == Settings) != (b == Settings) ? b == Settings : a.compare(b, Qt::CaseInsensitive) < 0;
    });
    for (const QString &top : std::as_const(tops)) {
        const QJsonObject weighed = m_weights.value(top);
        const bool whole = m_chosen.contains(top);
        const QJsonArray all = m_inside.value(QString());
        const bool folder = std::any_of(all.begin(), all.end(), [&top](const QJsonValue &one) {
            return text(one.toObject(), "name") == top && text(one.toObject(), "kind") == QLatin1String("dir");
        });
        const QString detail = top == Settings ? (aside().isEmpty() ? QStringLiteral("For the apps you have here") : QStringLiteral("Some are in a folder of their own"))
            : !whole ? QStringLiteral("What you ticked")
            : folder && !weighed.isEmpty() ? counted(qint64(number(weighed, "files")), QStringLiteral("file"), QStringLiteral("files"))
                                           : QString();
        rows.append(QVariantMap{{QStringLiteral("title"), nameOf(top)}, {QStringLiteral("icon"), top == Settings || folder ? iconFor(top) : QStringLiteral("documents")},
                                {QStringLiteral("detail"), detail}, {QStringLiteral("size"), whole && !weighed.isEmpty() ? bytes(number(weighed, "size")) : QString()},
                                {QStringLiteral("path"), top == Settings ? aside() : folder && QFileInfo(QDir::home().filePath(top)).isDir() ? top : QString()}});
    }
    return rows;
}

QVariantList Backup::beside() const
{
    QVariantList rows;
    for (const QJsonValue &one : m_came.value(QStringLiteral("beside")).toArray()) {
        const QString path = one.toString();
        static const QRegularExpression mark(QStringLiteral(" \\(from backup [^)]*\\)"));
        QString was = path.section(QLatin1Char('/'), -1);
        was.remove(mark);
        rows.append(QVariantMap{{QStringLiteral("title"), path.section(QLatin1Char('/'), -1)},
                                {QStringLiteral("detail"), QStringLiteral("Beside %1, which is different here").arg(was)},
                                {QStringLiteral("path"), above(path)}});
    }
    return rows;
}

QStringList Backup::missing() const
{
    QStringList names;
    for (const QJsonValue &one : m_came.value(QStringLiteral("missing")).toArray())
        names.append(one.toString());
    return names;
}

QStringList Backup::shut() const
{
    QStringList folders;
    for (const QJsonValue &one : m_came.value(QStringLiteral("shut")).toArray()) {
        const QString folder = above(one.toString());
        folders.append(folder.isEmpty() ? QStringLiteral("Your home folder") : folder);
    }
    folders.removeDuplicates();
    return folders;
}

void Backup::undo()
{
    if (stage() != QLatin1String("back") || !canUndo())
        return;
    const QString id = text(m_came, "id");
    moveOn(QStringLiteral("undoing"));
    ask({QStringLiteral("undo"), id}, [this](const QJsonObject &answer) {
        if (answer.contains(QStringLiteral("error"))) {
            fail(answer);
            return;
        }
        m_came = {};
        const int stayed = int(answer.value(QStringLiteral("kept")).toArray().size());
        say(stayed == 0 ? QStringLiteral("What came back went to the Trash, as one folder.")
                        : QStringLiteral("What came back went to the Trash, as one folder. %1 stayed, since you've changed it here.")
                              .arg(counted(stayed, QStringLiteral("file"), QStringLiteral("files"))));
        moveOn(QStringLiteral("pick"));
    });
}

void Backup::keepGoing()
{
    if (stage() != QLatin1String("back") || !m_newComputer || m_kept || m_job)
        return;
    QStringList arguments{QStringLiteral("use"), m_backup};
    if (!instead().isEmpty())
        arguments.append(instead());
    ask(arguments, [this](const QJsonObject &answer) {
        m_kept = !answer.contains(QStringLiteral("error"));
        say(m_kept ? QString() : text(answer, "words"), !m_kept);
        Q_EMIT changed();
    }, m_secret);
}

void Backup::show(const QString &path)
{
    QProcess::startDetached(QStringLiteral("xdg-open"), {QDir::home().filePath(path)});
}

} // namespace splitrock
