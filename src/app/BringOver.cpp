// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/BringOver.h"

#include "app/AppInstall.h"
#include "app/Product.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QProcess>
#include <QUrl>

#include <algorithm>
#include <memory>

namespace splitrock {

namespace {

// The setup as the card offers it: a row for each group of the parts
// split-rock-bring knows, in the order the desktop shows them.
struct Group {
    QString id;
    QString title;
    QString detail;
    QStringList parts;
};

const QList<Group> &groups()
{
    static const QList<Group> all{
        {QStringLiteral("wallpaper"), QStringLiteral("Wallpaper"), QStringLiteral("As it was there"), {QStringLiteral("wallpaper")}},
        {QStringLiteral("look"), QStringLiteral("Look and colors"), QStringLiteral("Colors, pointer, icons, motion"), {QStringLiteral("look")}},
        {QStringLiteral("dock"), QStringLiteral("Dock and top bar"), QStringLiteral("Apps, folders, clock"), {QStringLiteral("dock")}},
        {QStringLiteral("cards"), QStringLiteral("Cards and layouts"), QStringLiteral("Workspaces too"),
         {QStringLiteral("cards"), QStringLiteral("layouts"), QStringLiteral("workspaces")}},
        {QStringLiteral("status"), QStringLiteral("Search and Status"), QStringLiteral("And Notes colors"),
         {QStringLiteral("status"), QStringLiteral("notes"), QStringLiteral("browser")}},
        {QStringLiteral("keys"), QStringLiteral("Keys and comfort"), QStringLiteral("Shortcuts, night light"),
         {QStringLiteral("keys"), QStringLiteral("keyboard"), QStringLiteral("comfort")}},
    };
    return all;
}

QString counted(qint64 count, const QString &one, const QString &many)
{
    return count == 1 ? QStringLiteral("1 %1").arg(one) : QStringLiteral("%1 %2").arg(QLocale(QLocale::English).toString(count), many);
}

// "Heroic and Lutris", "Heroic, Lutris and 3 more".
QString listed(const QStringList &names, int most = 4)
{
    if (names.size() < 2)
        return names.value(0);
    if (names.size() > most)
        return QStringLiteral("%1 and %2 more").arg(names.mid(0, most - 1).join(QStringLiteral(", "))).arg(names.size() - most + 1);
    return QStringLiteral("%1 and %2").arg(names.mid(0, names.size() - 1).join(QStringLiteral(", ")), names.last());
}

qint64 kilobytes(const QJsonValue &bytes)
{
    return (static_cast<qint64>(bytes.toDouble()) + 1023) / 1024;
}

QVariantMap result(const QString &icon, const QString &title, const QString &detail, const QString &list = QString())
{
    return {{QStringLiteral("icon"), icon}, {QStringLiteral("title"), title}, {QStringLiteral("detail"), detail},
            {QStringLiteral("list"), list}};
}

// The Flathub app that does a program's job here, when it isn't here yet.
QString flathubApp(const QJsonObject &program)
{
    const QJsonObject instead = program.value(QStringLiteral("instead")).toObject();
    if (program.value(QStringLiteral("verdict")).toString() == QLatin1String("no") || !instead.value(QStringLiteral("app")).toString().isEmpty()
        || instead.value(QStringLiteral("from")).toString() != QLatin1String("flathub"))
        return {};
    return instead.value(QStringLiteral("ref")).toString();
}

} // namespace

BringOver::BringOver(QObject *parent)
    : Chore(parent)
    , m_program{QStringLiteral(SPLIT_ROCK_BRING)}
    , m_signOut{QStringLiteral("qdbus6"), QStringLiteral("org.kde.LogoutPrompt"), QStringLiteral("/LogoutPrompt"),
                QStringLiteral("promptLogout")}
    , m_appScript(AppInstall::flathubScript())
{
}

BringOver::~BringOver()
{
    if (m_running) {
        // Asked to stop, it takes its half-copied file away first.
        m_running->disconnect(this);
        m_running->terminate();
        m_running->waitForFinished(5000);
    }
    letGo();
}

bool BringOver::busy() const
{
    static const QSet<QString> working{QStringLiteral("looking"), QStringLiteral("opening"), QStringLiteral("reading"),
                                       QStringLiteral("copying"), QStringLiteral("undoing")};
    return working.contains(stage());
}

bool BringOver::onlyLooking() const
{
    return stage() == QLatin1String("looking") || stage() == QLatin1String("reading");
}

void BringOver::close()
{
    if (!canClose())
        return;
    // Reading holds the drive open, so it ends before the drive is let go.
    // What runs while looking may be closing one, and ends by itself.
    if (QProcess *process = std::exchange(m_running, nullptr); process && stage() == QLatin1String("reading")) {
        process->kill();
        process->waitForFinished(1000);
    }
    letGo();
    setStage(QString());
}

void BringOver::notNow()
{
    for (const QVariant &drive : std::as_const(m_drives)) {
        // Told to restart first, they are asked again after it.
        if (drive.toMap().value(QStringLiteral("awaited")).toBool() && !drive.toMap().value(QStringLiteral("elsewhere")).toBool()) {
            QProcess later;
            later.setProgram(m_program.first());
            later.setArguments(m_program.mid(1) << QStringLiteral("later"));
            later.startDetached();
        }
    }
    close();
}

void BringOver::ask(const QStringList &arguments, const Answer &done, const QString &secret)
{
    auto *process = new QProcess(this);
    m_running = process;
    // The last whole line is the answer; the lines before it say how far it
    // has got.
    auto last = std::make_shared<QJsonObject>();
    const auto take = [this, process, last] {
        while (process->canReadLine()) {
            const QJsonObject line = QJsonDocument::fromJson(process->readLine()).object();
            if (line.contains(QStringLiteral("total")))
                moved(line);
            else if (!line.isEmpty())
                *last = line;
        }
    };
    const auto end = [this, process, last, take, done] {
        process->deleteLater();
        if (m_running != process)
            return;
        take();
        m_running = nullptr;
        if (last->isEmpty())
            last->insert(QStringLiteral("refused"), QStringLiteral("Something went wrong, so it stopped. What came over so far is kept."));
        done(*last);
    };
    connect(process, &QProcess::readyReadStandardOutput, this, take);
    connect(process, &QProcess::finished, this, end);
    connect(process, &QProcess::errorOccurred, this, [end](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            end();
    });
    process->setProcessChannelMode(QProcess::SeparateChannels);
    process->setStandardErrorFile(QProcess::nullDevice());
    QStringList program = m_program;
    const QString name = program.isEmpty() ? QString() : program.takeFirst();
    process->start(name, program + arguments);
    if (!secret.isEmpty())
        process->write(secret.toUtf8() + '\n');
    process->closeWriteChannel();
}

void BringOver::moved(const QJsonObject &line)
{
    if (stage() != QLatin1String("copying"))
        return;
    // In kilobytes, which an int counts to 2 TB.
    setProgress(int(std::min<qint64>(kilobytes(line.value(QStringLiteral("done"))), INT_MAX)),
                int(std::min<qint64>(kilobytes(line.value(QStringLiteral("total"))), INT_MAX)));
    const QString item = line.value(QStringLiteral("item")).toString();
    if (!item.isEmpty() && item != now())
        setNow(item);
}

QString BringOver::progressWords() const
{
    if (m_adding)
        return QStringLiteral("%1 of %2").arg(done() + 1).arg(total());
    return total() > 0 ? QStringLiteral("%1 of %2").arg(size(done()), size(total())) : QString();
}

void BringOver::fail(const QString &why)
{
    m_why = why;
    setStage(QStringLiteral("failed"));
}

void BringOver::check()
{
    if (busy())
        return;
    m_problem.clear();
    m_why.clear();
    m_people.clear();
    m_person = {};
    m_results.clear();
    m_made.clear();
    m_asked.clear();
    m_added.clear();
    m_signIn = false;
    setStage(QStringLiteral("looking"));
    // One still open is closed first, so it is found again as it is.
    letGo([this](bool) { find(); });
}

void BringOver::find()
{
    ask({QStringLiteral("brought")}, [this](const QJsonObject &before) {
        m_earlier.clear();
        for (const QJsonValue &each : before.value(QStringLiteral("brought")).toArray()) {
            const QJsonObject one = each.toObject();
            const bool files = one.value(QStringLiteral("kind")).toString() == QLatin1String("files");
            const QString id = one.value(QStringLiteral("id")).toString();
            QStringList items;
            for (const QJsonValue &item : one.value(QStringLiteral("items")).toArray())
                items.append(item.toString());
            const QDate day = QDate::fromString(id.left(8), QStringLiteral("yyyyMMdd"));
            m_earlier.append(QVariantMap{
                {QStringLiteral("id"), id},
                {QStringLiteral("title"), QStringLiteral("%1 from %2, %3").arg(files ? QStringLiteral("Files") : QStringLiteral("Your setup"),
                                                                               one.value(QStringLiteral("system")).toString(),
                                                                               QLocale(QLocale::English).toString(day, QStringLiteral("MMM d")))},
                {QStringLiteral("detail"), one.value(QStringLiteral("waiting")).toBool()
                                               ? QStringLiteral("Waits for your next sign-in") : listed(items)}});
        }
        ask({QStringLiteral("drives")}, [this](const QJsonObject &found) {
            if (found.contains(QStringLiteral("refused"))) {
                fail(found.value(QStringLiteral("refused")).toString());
                return;
            }
            m_drives.clear();
            for (const QJsonValue &each : found.value(QStringLiteral("drives")).toArray()) {
                const QJsonObject drive = each.toObject();
                const QString kind = drive.value(QStringLiteral("filesystem")).toString();
                const QString label = drive.value(QStringLiteral("label")).toString();
                if (drive.value(QStringLiteral("elsewhere")).toBool()) {
                    m_drives.append(QVariantMap{
                        {QStringLiteral("device"), drive.value(QStringLiteral("device")).toString()},
                        {QStringLiteral("usb"), true},
                        {QStringLiteral("awaited"), true},
                        {QStringLiteral("elsewhere"), true},
                        {QStringLiteral("title"), label.isEmpty() ? QStringLiteral("USB drive") : label},
                        {QStringLiteral("detail"), QStringLiteral("Open in someone else's account")},
                        {QStringLiteral("locked"), false}});
                    continue;
                }
                if (const QJsonArray saves = drive.value(QStringLiteral("saves")).toArray(); !saves.isEmpty()) {
                    const QString model = drive.value(QStringLiteral("model")).toString();
                    qint64 kb = 0;
                    QStringList from;
                    QDate day;
                    for (const QJsonValue &one : saves) {
                        kb += kilobytes(one.toObject().value(QStringLiteral("size")));
                        const QString system = one.toObject().value(QStringLiteral("system")).toString();
                        if (!from.contains(system))
                            from.append(system);
                        day = std::max(day, QDateTime::fromSecsSinceEpoch(one.toObject().value(QStringLiteral("saved")).toInteger()).date());
                    }
                    const QDate today = QDate::currentDate();
                    m_drives.append(QVariantMap{
                        {QStringLiteral("device"), drive.value(QStringLiteral("device")).toString()},
                        {QStringLiteral("usb"), true},
                        {QStringLiteral("awaited"), drive.value(QStringLiteral("awaited")).toBool()},
                        {QStringLiteral("from"), listed(from)},
                        {QStringLiteral("title"), !label.isEmpty() ? label : !model.isEmpty() ? model : QStringLiteral("USB drive")},
                        {QStringLiteral("detail"), QStringLiteral("%1 from %2, saved %3")
                                                       .arg(size(kb), listed(from),
                                                            day == today ? QStringLiteral("today")
                                                                : day == today.addDays(-1) ? QStringLiteral("yesterday")
                                                                : QLocale(QLocale::English).toString(day, QStringLiteral("MMM d")))},
                        {QStringLiteral("locked"), false}});
                    continue;
                }
                const bool windows = kind == QLatin1String("ntfs") || kind == QLatin1String("BitLocker");
                // What is on a drive isn't known until it is open, so it is
                // called only what can be seen: its own name, or its kind.
                m_drives.append(QVariantMap{
                    {QStringLiteral("device"), drive.value(QStringLiteral("device")).toString()},
                    {QStringLiteral("windows"), kind == QLatin1String("BitLocker")},
                    {QStringLiteral("title"), !label.isEmpty() ? label : windows ? QStringLiteral("Windows drive") : QStringLiteral("Linux drive")},
                    {QStringLiteral("detail"), QStringLiteral("%1 · %2").arg(size(kilobytes(drive.value(QStringLiteral("size")))),
                                                                             windows ? QStringLiteral("Files, and your desktop's look")
                                                                                     : QStringLiteral("Files, and your setup where Shuffle is on it"))},
                    {QStringLiteral("locked"), drive.value(QStringLiteral("locked")).toBool()}});
            }
            setStage(QStringLiteral("drives"));
        });
    });
}

void BringOver::openDrive(const QString &device)
{
    if (stage() != QLatin1String("drives"))
        return;
    for (const QVariant &each : std::as_const(m_drives)) {
        if (each.toMap().value(QStringLiteral("device")).toString() != device)
            continue;
        m_drive = each.toMap();
        m_problem.clear();
        if (wasLocked())
            setStage(QStringLiteral("unlock"));
        else
            open(QString());
        return;
    }
}

void BringOver::unlock(const QString &secret)
{
    if (stage() == QLatin1String("unlock") && !secret.trimmed().isEmpty())
        // Windows' key is read off a phone or a page, with stray spaces.
        open(recoveryKey() ? secret.trimmed() : secret);
}

void BringOver::open(const QString &secret)
{
    m_problem.clear();
    const QString from = stage();
    setStage(QStringLiteral("opening"));
    ask({QStringLiteral("open"), m_drive.value(QStringLiteral("device")).toString()}, [this, from](const QJsonObject &answer) {
        if (answer.contains(QStringLiteral("refused"))) {
            m_problem = answer.value(QStringLiteral("refused")).toString();
            setStage(from);
            return;
        }
        m_folder = answer.value(QStringLiteral("folder")).toString();
        read();
    }, secret);
}

void BringOver::read()
{
    setStage(QStringLiteral("reading"));
    ask({QStringLiteral("look"), m_folder}, [this](const QJsonObject &found) {
        m_freeKb = kilobytes(found.value(QStringLiteral("free")));
        m_roomKb = kilobytes(found.value(QStringLiteral("room")));
        m_people.clear();
        m_elsewhere.clear();
        for (const QJsonValue &each : found.value(QStringLiteral("elsewhere")).toArray())
            m_elsewhere.append(each.toString());
        QString shut;
        for (const QJsonValue &each : found.value(QStringLiteral("people")).toArray()) {
            const QJsonObject person = each.toObject();
            if (!person.value(QStringLiteral("readable")).toBool())
                shut = person.value(QStringLiteral("name")).toString();
            else if (!person.value(QStringLiteral("items")).toArray().isEmpty() || !person.value(QStringLiteral("setup")).toArray().isEmpty())
                m_people.append(person);
        }
        if (m_people.isEmpty()) {
            m_problem = found.contains(QStringLiteral("refused")) ? found.value(QStringLiteral("refused")).toString()
                : shut.isEmpty() ? QStringLiteral("Nobody's things are on that drive.")
                                 : QStringLiteral("%1's files belong to another account and can't be read from yours.").arg(shut);
            letGo([this](bool) { setStage(QStringLiteral("drives")); });
        } else if (m_people.size() == 1) {
            show(m_people.first());
        } else {
            setStage(QStringLiteral("people"));
        }
    });
}

QVariantList BringOver::people() const
{
    QVariantList out;
    for (const QJsonObject &person : m_people)
        out.append(QVariantMap{{QStringLiteral("id"), person.value(QStringLiteral("id")).toString()},
                               {QStringLiteral("name"), person.value(QStringLiteral("name")).toString()}});
    return out;
}

void BringOver::pickPerson(const QString &id)
{
    if (stage() != QLatin1String("people"))
        return;
    for (const QJsonObject &person : std::as_const(m_people)) {
        if (person.value(QStringLiteral("id")).toString() == id) {
            show(person);
            return;
        }
    }
}

void BringOver::show(const QJsonObject &person)
{
    m_person = person;
    m_items.clear();
    m_parts.clear();
    m_apps.clear();
    // Everything of the person's own; an app's whole profile, with its saved
    // passwords, only when they say so.
    for (const QJsonValue &each : person.value(QStringLiteral("items")).toArray()) {
        const QJsonObject item = each.toObject();
        if (item.value(QStringLiteral("kind")).toString() != QLatin1String("app"))
            m_items.insert(item.value(QStringLiteral("id")).toString());
    }
    // An app that does the same job is added unless they untick it; one that
    // does it differently only when its program was kept on the taskbar.
    for (const QJsonValue &each : person.value(QStringLiteral("programs")).toArray()) {
        const QJsonObject program = each.toObject();
        if (const QString app = flathubApp(program); !app.isEmpty()
            && (program.value(QStringLiteral("verdict")).toString() == QLatin1String("works") || program.value(QStringLiteral("pinned")).toBool()))
            m_apps.insert(app);
    }
    const QVariantList offered = parts();
    for (const QVariant &part : offered)
        m_parts.insert(part.toMap().value(QStringLiteral("id")).toString());
    m_problem.clear();
    setStage(QStringLiteral("files"));
}

// What an app's things are, for a row that is ticked only by name.
static QString appDetail(const QJsonObject &item, bool appsNext)
{
    const QString id = item.value(QStringLiteral("id")).toString();
    const bool here = item.value(QStringLiteral("here")).toBool();
    if (id == QLatin1String("app/keys"))
        return QStringLiteral("What you sign in to servers and sign your work with, and your name in Git");
    if (id == QLatin1String("app/flathub")) {
        QStringList names;
        for (const QJsonValue &each : item.value(QStringLiteral("names")).toArray())
            names.append(each.toString());
        return (appsNext ? QStringLiteral("%1. The apps themselves are on the next page")
                         : QStringLiteral("%1. Add each app here to use them")).arg(listed(names));
    }
    if (id == QLatin1String("app/thunderbird"))
        return here ? QStringLiteral("Mail, accounts and passwords. What's here now is kept beside it")
                    : QStringLiteral("Mail, accounts and passwords");
    QString detail = item.value(QStringLiteral("default")).toBool() ? QStringLiteral("The browser you used. Bookmarks, passwords, open tabs and sign-ins")
                                                                    : QStringLiteral("Bookmarks, passwords, open tabs and sign-ins");
    if (here)
        detail += QStringLiteral(". What's here now is kept beside it");
    else if (item.value(QStringLiteral("waits")).toBool())
        detail += QStringLiteral(". They wait until Output is added here");
    return detail;
}

QVariantList BringOver::files() const
{
    QVariantList out;
    for (const QJsonValue &each : m_person.value(QStringLiteral("items")).toArray()) {
        const QJsonObject item = each.toObject();
        const QString id = item.value(QStringLiteral("id")).toString();
        const bool asked = item.value(QStringLiteral("kind")).toString() == QLatin1String("app");
        const qint64 count = item.value(QStringLiteral("files")).toInteger();
        const qint64 projects = item.value(QStringLiteral("projects")).toInteger();
        QString detail;
        if (asked)
            detail = appDetail(item, !programs().isEmpty());
        else if (projects > 0)
            detail = QStringLiteral("%1, kept whole").arg(counted(projects, QStringLiteral("project"), QStringLiteral("projects")));
        else
            detail = counted(count, QStringLiteral("file"), QStringLiteral("files"));
        if (const qint64 online = item.value(QStringLiteral("online")).toInteger(); online > 0)
            detail += QStringLiteral(". %1 only in OneDrive").arg(counted(online, QStringLiteral("more is"), QStringLiteral("more are")));
        if (const qint64 unread = item.value(QStringLiteral("unread")).toInteger(); unread > 0)
            detail += QStringLiteral(". %1 can't be read").arg(unread);
        out.append(QVariantMap{{QStringLiteral("id"), id},
                               {QStringLiteral("title"), item.value(QStringLiteral("title")).toString()},
                               {QStringLiteral("detail"), detail},
                               {QStringLiteral("size"), size(kilobytes(item.value(QStringLiteral("size"))))},
                               {QStringLiteral("chosen"), m_items.contains(id)},
                               {QStringLiteral("asked"), asked}});
    }
    return out;
}

QVariantList BringOver::stays() const
{
    return m_person.value(QStringLiteral("stays")).toArray().toVariantList();
}

QVariantList BringOver::parts() const
{
    QSet<QString> have;
    for (const QJsonValue &each : m_person.value(QStringLiteral("setup")).toArray())
        have.insert(each.toObject().value(QStringLiteral("id")).toString());
    const bool windows = this->windows();
    QVariantList out;
    for (const Group &group : groups()) {
        if (!std::any_of(group.parts.cbegin(), group.parts.cend(), [&have](const QString &part) { return have.contains(part); }))
            continue;
        QString title = group.title;
        QString detail = group.detail;
        if (windows && group.id == QLatin1String("wallpaper")) {
            title = QStringLiteral("Your picture");
            detail = QStringLiteral("From your Windows desktop");
        } else if (windows && group.id == QLatin1String("look")) {
            title = QStringLiteral("Dark or light");
            detail = QStringLiteral("As Windows was set");
        } else if (windows && group.id == QLatin1String("dock")) {
            title = QStringLiteral("Your taskbar's apps");
            detail = QStringLiteral("At the end of the dock");
        }
        out.append(QVariantMap{{QStringLiteral("id"), group.id}, {QStringLiteral("title"), title}, {QStringLiteral("detail"), detail},
                               {QStringLiteral("chosen"), m_parts.contains(group.id)}});
    }
    return out;
}

// Whoever erases the old drive next has only this to go by, so many are named.
QString BringOver::outside() const
{
    QStringList said;
    QStringList linked;
    for (const QJsonValue &each : m_person.value(QStringLiteral("linked")).toArray())
        linked.append(each.toString());
    if (!linked.isEmpty())
        said.append(linked.size() == 1 ? QStringLiteral("%1 is a link to somewhere else, so it isn't here.").arg(linked.first())
                                       : QStringLiteral("%1 are links to somewhere else, so they aren't here.").arg(listed(linked, 12)));
    if (!m_elsewhere.isEmpty())
        said.append(QStringLiteral("Outside your own folder, the old drive also has %1. Copy what you need from it in Files.").arg(listed(m_elsewhere, 12)));
    return said.join(QLatin1Char(' '));
}

QVariantList BringOver::programs() const
{
    QVariantList out;
    for (const QJsonValue &each : m_person.value(QStringLiteral("programs")).toArray()) {
        const QJsonObject program = each.toObject();
        const QJsonObject instead = program.value(QStringLiteral("instead")).toObject();
        const QString name = instead.value(QStringLiteral("name")).toString();
        const QString app = flathubApp(program);
        const bool here = !instead.value(QStringLiteral("app")).toString().isEmpty();
        const bool same = program.value(QStringLiteral("same")).toBool();
        const bool works = program.value(QStringLiteral("verdict")).toString() == QLatin1String("works");
        out.append(QVariantMap{{QStringLiteral("id"), program.value(QStringLiteral("id")).toString()},
                               {QStringLiteral("title"), program.value(QStringLiteral("name")).toString()},
                               {QStringLiteral("detail"), here ? QStringLiteral("%1, already here").arg(name)
                                                              // The name is the old drive's own word, so what is
                                                              // really added is said beside it.
                                                              : !windows() && !app.isEmpty() ? QStringLiteral("From Flathub: %1").arg(app)
                                                              : same && works && !app.isEmpty() ? QStringLiteral("The same app")
                                                                                               : program.value(QStringLiteral("line")).toString()},
                               {QStringLiteral("trailing"), app.isEmpty() || same ? QString() : name},
                               {QStringLiteral("adds"), !app.isEmpty()},
                               {QStringLiteral("byHand"), !windows() && instead.isEmpty()},
                               {QStringLiteral("chosen"), m_apps.contains(app)}});
    }
    return out;
}

void BringOver::chooseProgram(const QString &id, bool chosen)
{
    if (stage() != QLatin1String("programs"))
        return;
    for (const QJsonValue &each : m_person.value(QStringLiteral("programs")).toArray()) {
        const QString app = flathubApp(each.toObject());
        if (each.toObject().value(QStringLiteral("id")).toString() == id && !app.isEmpty())
            chosen ? void(m_apps.insert(app)) : void(m_apps.remove(app));
    }
    Q_EMIT changed();
}

QStringList BringOver::chosenItems() const
{
    QStringList out;
    for (const QJsonValue &each : m_person.value(QStringLiteral("items")).toArray()) {
        const QString id = each.toObject().value(QStringLiteral("id")).toString();
        if (m_items.contains(id))
            out.append(id);
    }
    return out;
}

QStringList BringOver::chosenParts() const
{
    QStringList out;
    for (const QJsonValue &each : m_person.value(QStringLiteral("setup")).toArray()) {
        const QString id = each.toObject().value(QStringLiteral("id")).toString();
        if (std::any_of(groups().cbegin(), groups().cend(),
                        [&](const Group &group) { return m_parts.contains(group.id) && group.parts.contains(id); }))
            out.append(id);
    }
    return out;
}

qint64 BringOver::chosenKb() const
{
    // Added up before it is rounded, as what came is: many small folders
    // aren't a kilobyte each.
    double bytes = 0;
    for (const QJsonValue &each : m_person.value(QStringLiteral("items")).toArray()) {
        const QJsonObject item = each.toObject();
        if (m_items.contains(item.value(QStringLiteral("id")).toString()))
            // What an earlier try brought already needs no more room.
            bytes += item.value(QStringLiteral("size")).toDouble() - item.value(QStringLiteral("same")).toDouble();
    }
    return kilobytes(bytes);
}

double BringOver::usedShare() const
{
    return m_roomKb > 0 ? std::clamp(1.0 - double(m_freeKb) / double(m_roomKb), 0.0, 1.0) : 0;
}

double BringOver::chosenShare() const
{
    return m_roomKb > 0 ? std::clamp(double(chosenKb()) / double(m_roomKb), 0.0, 1.0 - usedShare()) : 0;
}

bool BringOver::anything() const
{
    return !m_items.isEmpty() || !m_parts.isEmpty() || !m_apps.isEmpty();
}

QString BringOver::picture() const
{
    const QString path = m_person.value(QStringLiteral("picture")).toString();
    return path.isEmpty() ? QString() : QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);
}

QStringList BringOver::dock() const
{
    QStringList out;
    for (const QJsonValue &each : m_person.value(QStringLiteral("pins")).toArray()) {
        QStringList names;
        for (const QJsonValue &name : each.toArray())
            names.append(QString::fromLatin1(QUrl::toPercentEncoding(name.toString())));
        out.append(QStringLiteral("image://appicon/") + names.join(QLatin1Char('|')));
    }
    return out;
}

bool BringOver::shuffle() const
{
    for (const QJsonValue &each : m_person.value(QStringLiteral("setup")).toArray()) {
        if (each.toObject().value(QStringLiteral("id")).toString() == QLatin1String("dock"))
            return !windows();
    }
    return false;
}

void BringOver::choose(const QString &item, bool chosen)
{
    if (stage() != QLatin1String("files"))
        return;
    for (const QVariant &each : files()) {
        const QVariantMap file = each.toMap();
        if (file.value(QStringLiteral("id")).toString() == item) {
            chosen ? void(m_items.insert(item)) : void(m_items.remove(item));
            Q_EMIT changed();
        }
    }
}

void BringOver::choosePart(const QString &part, bool chosen)
{
    if (stage() != QLatin1String("setup"))
        return;
    chosen ? void(m_parts.insert(part)) : void(m_parts.remove(part));
    Q_EMIT changed();
}

void BringOver::next()
{
    if ((stage() != QLatin1String("files") && stage() != QLatin1String("programs")) || !fits())
        return;
    m_problem.clear();
    if (stage() == QLatin1String("files") && !programs().isEmpty())
        setStage(QStringLiteral("programs"));
    else
        parts().isEmpty() ? start() : setStage(QStringLiteral("setup"));
}

void BringOver::back()
{
    m_problem.clear();
    if (stage() == QLatin1String("setup") && !programs().isEmpty())
        setStage(QStringLiteral("programs"));
    else if (stage() == QLatin1String("setup") || stage() == QLatin1String("programs"))
        setStage(QStringLiteral("files"));
    else if (stage() == QLatin1String("files") && m_people.size() > 1)
        setStage(QStringLiteral("people"));
    else if (stage() == QLatin1String("unlock") || stage() == QLatin1String("confirm")) {
        m_drive.clear();
        m_asked.clear();
        setStage(QStringLiteral("drives"));
    } else if (stage() == QLatin1String("files") || stage() == QLatin1String("people")
               || (stage() == QLatin1String("failed") && m_folder.isEmpty()))
        // The drive is let go of first, so it is looked for again as it is.
        check();
    else if (stage() == QLatin1String("failed"))
        setStage(QStringLiteral("files"));
}

void BringOver::start()
{
    static const QSet<QString> from{QStringLiteral("files"), QStringLiteral("programs"), QStringLiteral("setup")};
    if (!from.contains(stage()) || !anything() || !fits())
        return;
    m_problem.clear();
    m_results.clear();
    m_copied = {};
    m_cameKb = 0;
    m_added.clear();
    m_notAdded.clear();
    m_signIn = false;
    m_id = QStringLiteral("bring-%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    QString unrecorded;
    if (!writeDown(m_id, QStringLiteral("Brought things over from %1").arg(system()),
                   QStringLiteral("Open Bring your things and choose Undo beside what came over. Files go to the Trash, and "
                                  "settings go back at the next sign-in. Apps that were added stay: remove them in Your apps."),
                   &unrecorded)) {
        fail(QStringLiteral("Nothing was brought over: it couldn't be written in the notebook first. %1").arg(unrecorded));
        return;
    }
    clearProgress();
    setStage(QStringLiteral("copying"));
    const QStringList items = chosenItems();
    if (items.isEmpty()) {
        addApps();
        return;
    }
    ask(QStringList{QStringLiteral("copy"), m_folder, m_person.value(QStringLiteral("id")).toString()} + items,
        [this](const QJsonObject &answer) {
            const QString id = answer.value(QStringLiteral("id")).toString();
            if (!id.isEmpty())
                m_made.append(id);
            if (answer.value(QStringLiteral("result")).toString() == QLatin1String("done")) {
                m_copied = answer;
                m_cameKb = done();
                addApps();
                return;
            }
            const QString why = answer.value(answer.contains(QStringLiteral("refused")) ? QStringLiteral("refused")
                                                                                       : QStringLiteral("why")).toString();
            report(m_id, false, QStringLiteral("Bringing things over stopped"), why);
            // Back where it can be started again, which carries on.
            m_problem = why;
            // A drive that was pulled out has to be found and opened again.
            if (answer.value(QStringLiteral("gone")).toBool()) {
                setStage(QStringLiteral("looking"));
                letGo([this](bool) { find(); });
                return;
            }
            setStage(QStringLiteral("files"));
        });
}

void BringOver::stop()
{
    if (m_adding) {
        m_toAdd.clear();
        setNow(QStringLiteral("Finishing this one, then the rest are left"));
        return;
    }
    // Only the copying stops part way; the setup is one short step.
    if (stage() == QLatin1String("copying") && m_running && m_copied.isEmpty() && !chosenItems().isEmpty())
        m_running->terminate();
}

void BringOver::addApps()
{
    m_toAdd.clear();
    QSet<QString> listed;
    for (const QJsonValue &each : m_person.value(QStringLiteral("programs")).toArray()) {
        const QString app = flathubApp(each.toObject());
        if (!m_apps.contains(app) || listed.contains(app))
            continue;
        listed.insert(app);
        m_toAdd.append({app, each.toObject().value(QStringLiteral("instead")).toObject().value(QStringLiteral("name")).toString()});
    }
    if (m_toAdd.isEmpty()) {
        bringSetup();
        return;
    }
    m_adding = true;
    setProgress(0, int(m_toAdd.size()));
    addNextApp();
}

void BringOver::addNextApp()
{
    if (m_toAdd.isEmpty()) {
        m_adding = false;
        clearProgress();
        // The dock's pins come after, so they find the apps just added.
        bringSetup();
        return;
    }
    const auto [app, name] = m_toAdd.takeFirst();
    setNow(QStringLiteral("Adding %1").arg(name));
    // One at a time: one that can't be added leaves the others be.
    run(asPerson(m_appScript, {QStringLiteral("flathub"), app}), 60 * 60000, [this, name = name](int exitCode, const QString &) {
        (exitCode == 0 ? m_added : m_notAdded).append(name);
        setProgress(std::min(done() + 1, std::max(0, total() - 1)), total());
        addNextApp();
    });
}

void BringOver::bringSetup()
{
    const QStringList parts = chosenParts();
    if (parts.isEmpty()) {
        finish({});
        return;
    }
    setNow(QStringLiteral("Your desktop"));
    ask(QStringList{QStringLiteral("setup"), m_folder, m_person.value(QStringLiteral("id")).toString()} + parts,
        [this](const QJsonObject &answer) { finish(answer); });
}

void BringOver::finish(const QJsonObject &setup)
{
    const QString refused = setup.value(QStringLiteral("refused")).toString();
    if (const QString id = setup.value(QStringLiteral("id")).toString(); !id.isEmpty()) {
        m_made.append(id);
        m_signIn = true;
        m_results.append(result(QStringLiteral("sliders"), windows() ? QStringLiteral("Your desktop waits for your next sign-in")
                                                                     : QStringLiteral("Your setup waits for your next sign-in"),
                                QStringLiteral("It goes in place before the desktop starts")));
    } else if (!refused.isEmpty()) {
        m_results.append(result(QStringLiteral("alert"), QStringLiteral("Your setup didn't come"), refused));
    }
    if (!m_added.isEmpty())
        m_results.append(result(QStringLiteral("apps"),
                                m_added.size() == 1 ? QStringLiteral("One app was added") : QStringLiteral("%1 apps were added").arg(m_added.size()),
                                listed(m_added)));
    if (!m_notAdded.isEmpty())
        m_results.append(result(QStringLiteral("alert"),
                                m_notAdded.size() == 1 ? QStringLiteral("One app couldn't be added")
                                                       : QStringLiteral("%1 apps couldn't be added").arg(m_notAdded.size()),
                                QStringLiteral("%1. Try again with Install an app").arg(listed(m_notAdded))));
    // A program with nothing here for it was said beside it, as it was picked.
    QStringList lost;
    if (!windows() && setup.value(QStringLiteral("parts")).toArray().contains(QStringLiteral("dock"))) {
        for (const QJsonValue &each : setup.value(QStringLiteral("missing")).toArray())
            lost.append(each.toObject().value(QStringLiteral("name")).toString());
    }
    if (!lost.isEmpty())
        m_results.append(result(QStringLiteral("apps"),
                                lost.size() == 1 ? QStringLiteral("One app from your old dock isn't here")
                                                 : QStringLiteral("%1 apps from your old dock aren't here").arg(lost.size()),
                                QStringLiteral("%1. Pin %2 again once installed")
                                    .arg(listed(lost, 12), lost.size() == 1 ? QStringLiteral("it") : QStringLiteral("them"))));
    if (const qint64 beside = m_copied.value(QStringLiteral("beside")).toInteger(); beside > 0) {
        const QString example = m_copied.value(QStringLiteral("example")).toString();
        m_results.append(result(QStringLiteral("folder"),
                                beside == 1 ? QStringLiteral("One thing was different here, so both stayed")
                                            : QStringLiteral("%1 were different here, so both stayed")
                                                  .arg(counted(beside, QStringLiteral("thing"), QStringLiteral("things"))),
                                example.isEmpty() ? QStringLiteral("The old one is beside yours, with “from %1” in its name").arg(system())
                                                  : QStringLiteral("The old one came in as “%1”").arg(example)));
    }
    if (const qint64 shorter = m_copied.value(QStringLiteral("shortened")).toInteger(); shorter > 0)
        m_results.append(result(QStringLiteral("folder"),
                                shorter == 1 ? QStringLiteral("One name was made shorter")
                                             : QStringLiteral("%1 were made shorter").arg(counted(shorter, QStringLiteral("name"), QStringLiteral("names"))),
                                shorter == 1 ? QStringLiteral("It was too long for this computer. The list has the old one")
                                             : QStringLiteral("They were too long for this computer. The list has the old ones"),
                                m_copied.value(QStringLiteral("names")).toString()));
    bool said = false;
    qint64 online = 0;
    for (const QJsonValue &each : m_person.value(QStringLiteral("items")).toArray()) {
        const QJsonObject item = each.toObject();
        if (!m_items.contains(item.value(QStringLiteral("id")).toString()))
            continue;
        online += item.value(QStringLiteral("online")).toInteger();
        // Two of them are here now, so say how to get to the other.
        if (m_copied.isEmpty() || !item.value(QStringLiteral("here")).toBool())
            continue;
        const QString id = item.value(QStringLiteral("id")).toString();
        if (id == QLatin1String("app/output"))
            m_results.append(result(QStringLiteral("person"), QStringLiteral("Your old Output is a profile of its own"),
                                    QStringLiteral("Pick it in Output's profile menu, on a new tab")));
        else if (id == QLatin1String("app/thunderbird"))
            m_results.append(result(QStringLiteral("person"), QStringLiteral("Thunderbird opens your old mail now"),
                                    QStringLiteral("What was here is kept: Help, Troubleshooting Information, about:profiles")));
        else if (!said) {
            said = true;
            m_results.append(result(QStringLiteral("person"), QStringLiteral("Firefox opens your old one now"),
                                    QStringLiteral("What was here is kept. Type about:profiles in its address bar to go back to it")));
        }
    }
    online = m_copied.isEmpty() ? 0 : std::min(online, m_copied.value(QStringLiteral("left")).toInteger());
    if (online > 0)
        m_results.append(result(QStringLiteral("folder"),
                                online == 1 ? QStringLiteral("One file is only in OneDrive")
                                            : QStringLiteral("%1 are only in OneDrive").arg(counted(online, QStringLiteral("file"), QStringLiteral("files"))),
                                QStringLiteral("They were never on the PC. They're listed, and still at onedrive.com"),
                                m_copied.value(QStringLiteral("list")).toString()));
    if (const qint64 left = m_copied.value(QStringLiteral("left")).toInteger() - online; left > 0)
        m_results.append(result(QStringLiteral("alert"),
                                left == 1 ? QStringLiteral("One thing couldn't come") : QStringLiteral("%1 couldn't come")
                                    .arg(counted(left, QStringLiteral("thing"), QStringLiteral("things"))),
                                QStringLiteral("The list says which, and why"), m_copied.value(QStringLiteral("list")).toString()));
    if (const qint64 unsaved = m_copied.value(QStringLiteral("unsaved")).toInteger(); unsaved > 0)
        m_results.append(result(QStringLiteral("alert"),
                                unsaved == 1 ? QStringLiteral("One thing was never on the USB drive") : QStringLiteral("%1 were never on the USB drive")
                                    .arg(counted(unsaved, QStringLiteral("thing"), QStringLiteral("things"))),
                                QStringLiteral("The list says which, and why"), m_copied.value(QStringLiteral("list")).toString()));
    // Whoever empties the USB drive next should know.
    QStringList waiting;
    for (const QJsonValue &name : m_copied.value(QStringLiteral("waiting")).toArray())
        waiting.append(name.toString());
    if (!waiting.isEmpty())
        m_results.append(result(QStringLiteral("alert"),
                                waiting.size() == 1 ? QStringLiteral("%1's things are still on the USB drive").arg(waiting.first())
                                                    : QStringLiteral("%1 more people's things are still on the USB drive").arg(waiting.size()),
                                QStringLiteral("Ask them before you empty it")));
    letGo([this, refused](bool closed) { ended(refused, closed); });
}

void BringOver::ended(const QString &refused, bool closed)
{
    if (!closed)
        m_results.prepend(result(QStringLiteral("alert"), QStringLiteral("The old drive is still open"),
                                 QStringLiteral("Something is using it. Eject it in Files when you're done")));
    m_closed = closed;
    const bool ok = refused.isEmpty() || !m_copied.isEmpty();
    if (ok)
        setStage(QStringLiteral("done"));
    else
        fail(refused);
    report(m_id, ok, ok ? QStringLiteral("Your things came over") : QStringLiteral("Bringing things over didn't finish"),
           QStringLiteral("%1 ran its own Bring your things card, which the person started.").arg(productName()));
}

void BringOver::letGo()
{
    // On its own, so the card needn't wait for the drive; nothing here
    // depends on it any more.
    if (!m_folder.isEmpty() && !m_program.isEmpty())
        QProcess::startDetached(m_program.first(),
                                m_program.mid(1) + QStringList{QStringLiteral("close"), m_drive.value(QStringLiteral("device")).toString()});
    m_folder.clear();
}

void BringOver::letGo(const std::function<void(bool)> &then)
{
    if (m_folder.isEmpty()) {
        then(true);
        return;
    }
    m_folder.clear();
    ask({QStringLiteral("close"), m_drive.value(QStringLiteral("device")).toString()},
        [then](const QJsonObject &answer) { then(!answer.contains(QStringLiteral("refused"))); });
}

void BringOver::undo()
{
    if (stage() == QLatin1String("done"))
        takeBack(m_made);
    else if (stage() == QLatin1String("confirm"))
        takeBack(m_asked);
}

void BringOver::askTakeBack(const QString &id)
{
    if (stage() != QLatin1String("drives"))
        return;
    m_asked = {id};
    setStage(QStringLiteral("confirm"));
}

void BringOver::takeBack(const QStringList &ids)
{
    if (stage() != QLatin1String("undoing")) {
        m_signIn = false;
        m_kept = 0;
        m_results.clear();
        setStage(QStringLiteral("undoing"));
    }
    if (ids.isEmpty()) {
        m_made.clear();
        m_asked.clear();
        if (m_kept > 0)
            m_results.append(result(QStringLiteral("folder"),
                                    m_kept == 1 ? QStringLiteral("One file stayed") : QStringLiteral("%1 files stayed").arg(m_kept),
                                    QStringLiteral("You've worked on them since, or they couldn't go to the Trash")));
        if (!m_added.isEmpty())
            m_results.append(result(QStringLiteral("apps"), QStringLiteral("The apps that were added stayed"),
                                    QStringLiteral("%1. Remove any in Your apps").arg(listed(m_added))));
        m_added.clear();
        setStage(QStringLiteral("undone"));
        return;
    }
    // The newest first, as they were laid over each other.
    ask({QStringLiteral("undo"), ids.last()}, [this, ids](const QJsonObject &answer) {
        if (answer.contains(QStringLiteral("refused"))) {
            fail(answer.value(QStringLiteral("refused")).toString());
            return;
        }
        m_kept += answer.value(QStringLiteral("kept")).toInt();
        m_signIn = m_signIn || answer.value(QStringLiteral("result")).toString() == QLatin1String("waiting");
        takeBack(ids.mid(0, ids.size() - 1));
    });
}

void BringOver::openList(const QString &path)
{
    if (QFileInfo(path).isFile())
        QProcess::startDetached(QStringLiteral("xdg-open"), {path});
}

void BringOver::signOut()
{
    // The desktop's own prompt, which counts down and can be cancelled.
    if (!m_signOut.isEmpty())
        QProcess::startDetached(m_signOut.first(), m_signOut.mid(1));
}

} // namespace splitrock
