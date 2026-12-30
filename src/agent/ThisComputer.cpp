// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/ThisComputer.h"

#include "agent/Loop.h"
#include "agent/Words.h"
#include "app/Chore.h"
#include "app/NeverWritten.h"
#include "app/Notebook.h"
#include "tools/Capabilities.h"

#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace splitrock::agent {

namespace {

struct Place {
    const char *service;
    const char *path;
    const char *interface;
};
constexpr Place CorePlace{"io.github.carlsonjm.splitrock.Core", "/Core", "io.github.carlsonjm.SplitRock.Core"};
constexpr Place BrokerPlace{"io.github.carlsonjm.splitrock.Broker", "/Broker", "io.github.carlsonjm.SplitRock.Broker"};

QDBusMessage message(const Place &place, const QString &method, const QVariantList &arguments)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QLatin1String(place.service), QLatin1String(place.path), QLatin1String(place.interface), method);
    m.setArguments(arguments);
    return m;
}

void ask(QObject *owner, const QDBusConnection &bus, const Place &place, const QString &method, const QVariantList &arguments, int limit,
         const std::function<void(const QVariant &, const QString &)> &answer)
{
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message(place, method, arguments), limit), owner);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, owner, [answer](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() != QDBusMessage::ReplyMessage)
            answer({}, QStringLiteral("It didn't answer."));
        else
            answer(tools::fromBus(reply.arguments().value(0)), {});
    });
}

QJsonObject no(const QString &why)
{
    return {{QStringLiteral("problem"), why}};
}

Sight::Would refuse(const QString &why)
{
    return {why, {}, {}};
}

// The Helpers by the ids the model is given, as Core opens them, and as the
// person knows them.
struct Helper {
    const char *id;
    const char *opens;
    const char *name;
};
constexpr Helper Helpers[] = {
    {"update", "update", "Check for updates"}, {"space", "space", "Free up space"},      {"install", "install", "Install an app"},
    {"uninstall", "install", "Remove an app"}, {"tidy", "tidy", "Tidy up Downloads"},    {"health", "health", "Health check"},
    {"changes", "changes", "What changed"},    {"restore", "restore", "Restore points"},   {"fix", "fix", "Fix a problem"},
};

// What the model may look at when something doesn't work. Updates and one part
// of the system aren't here: every repair of theirs takes the password, so they
// are Fix a problem's.
const QStringList &faultAreas()
{
    static const QStringList areas{QStringLiteral("sound"),   QStringLiteral("network"), QStringLiteral("bluetooth"), QStringLiteral("printing"),
                                   QStringLiteral("screens"), QStringLiteral("desktop"), QStringLiteral("files"),     QStringLiteral("cards"),
                                   QStringLiteral("apps"),    QStringLiteral("starts")};
    return areas;
}

// Nothing runs that couldn't be written down first.
const QString NotWritten = QStringLiteral("It couldn't be written down first, so it wasn't made.");

// A change Core itself made, which goes back through it.
constexpr char ByCore[] = "core:";

QString own(const QString &id)
{
    static const QString prefix = QStringLiteral("own-");
    return id.startsWith(prefix) ? id.mid(prefix.size()) : QString();
}

} // namespace

Eyes::Eyes(const Setup &setup, const ChangeRunner *runner, QObject *parent)
    : QObject(parent)
    , m_setup(setup)
    , m_changes(setup.changes)
    , m_runner(runner)
{
    if (m_setup.applications.isEmpty())
        m_setup.applications = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
}

bool Eyes::there(const QString &service) const
{
    if (!m_setup.bus.isConnected())
        return false;
    return m_setup.bus.interface()->isServiceRegistered(service).value()
        || m_setup.bus.interface()->activatableServiceNames().value().contains(service);
}

QStringList Eyes::offers() const
{
    QStringList here{QStringLiteral("settings_look"), QStringLiteral("settings_change"), QStringLiteral("files_list"),
                     QStringLiteral("files_move"), QStringLiteral("apps_find")};
    if (there(QLatin1String(CorePlace.service)))
        here += {QStringLiteral("core_overview"), QStringLiteral("core_history"), QStringLiteral("history_put_back"),
                 QStringLiteral("layouts_list"), QStringLiteral("layouts_open"), QStringLiteral("helper_open")};
    if (!m_setup.program.isEmpty())
        here += {QStringLiteral("health_check"), QStringLiteral("space_look"), QStringLiteral("updates_look")};
    if (QFileInfo(m_setup.mend.value(0)).isExecutable())
        here += {QStringLiteral("fault_look"), QStringLiteral("repair_make")};
    // Notes, where it is and describes its tools.
    if (there(QStringLiteral("io.github.carlsonjm.gooseberry")) && there(QLatin1String(BrokerPlace.service))) {
        tools::Capabilities capabilities;
        capabilities.read();
        if (capabilities.tool(QStringLiteral("notes.search")) && capabilities.tool(QStringLiteral("notes.read")))
            here += {QStringLiteral("notes_search"), QStringLiteral("notes_read")};
        if (capabilities.tool(QStringLiteral("notes.create")))
            here += QStringLiteral("notes_create");
    }
    return here;
}

QString Eyes::areasSay() const
{
    static const QHash<QString, QString> says{
        {QStringLiteral("look"), QStringLiteral("look: light or dark theme.")},
        {QStringLiteral("pointer"), QStringLiteral("pointer: mouse pointer.")},
        {QStringLiteral("startup"), QStringLiteral("startup: apps that open at sign-in.")},
        {QStringLiteral("power"), QStringLiteral("power: fans and speed.")},
    };
    QStringList lines;
    for (const QString &area : areas())
        lines.append(says.value(area));
    return lines.join(QLatin1Char(' '));
}

void Eyes::call(const char *where, const QString &method, const QVariantList &arguments, const Answer &answer)
{
    ask(this, m_setup.bus, qstrcmp(where, "core") == 0 ? CorePlace : BrokerPlace, method, arguments, 15000, answer);
}

void Eyes::findNotes(const QString &words, const std::function<void(const QJsonValue &)> &done)
{
    constexpr qsizetype MostTries = 5, MostNotes = 5;
    struct Found {
        QJsonObject note;
        int hits = 0;
    };
    const auto tries = std::make_shared<QStringList>();
    if (const QString whole = words.simplified(); !whole.isEmpty() && whole.size() <= 200)
        tries->append(whole);
    for (const QString &word : Words::telling(words)) {
        if (tries->size() < MostTries && !tries->contains(word, Qt::CaseInsensitive))
            tries->append(word);
    }
    const auto found = std::make_shared<QList<Found>>();
    const auto next = std::make_shared<std::function<void(qsizetype)>>();
    *next = [this, tries, found, next, done](qsizetype i) {
        if (i >= tries->size()) {
            // Those with more of the words first, and the newest of them.
            std::stable_sort(found->begin(), found->end(), [](const Found &a, const Found &b) { return a.hits > b.hits; });
            QJsonArray list;
            for (const Found &each : found->mid(0, MostNotes))
                list.append(each.note);
            done(list);
            QMetaObject::invokeMethod(this, [next] { *next = {}; }, Qt::QueuedConnection);
            return;
        }
        notes(QStringLiteral("notes.search"), {{QStringLiteral("words"), tries->at(i)}}, [this, i, found, next, done](const QJsonValue &given) {
            if (!given.isArray()) {
                // Notes isn't answering, and won't for the next word.
                done(given);
                QMetaObject::invokeMethod(this, [next] { *next = {}; }, Qt::QueuedConnection);
                return;
            }
            for (const QJsonValue &value : given.toArray()) {
                const QJsonObject note = value.toObject();
                const QJsonValue id = note.value(QStringLiteral("id"));
                const auto same = std::find_if(found->begin(), found->end(), [&id](const Found &f) { return f.note.value(QStringLiteral("id")) == id; });
                const QString line = note.value(QStringLiteral("excerpt")).toString();
                if (same != found->end()) {
                    ++same->hits;
                    if (same->note.value(QStringLiteral("line")).toString().isEmpty() && !line.isEmpty())
                        same->note.insert(QStringLiteral("line"), line);
                    continue;
                }
                QJsonObject plain{{QStringLiteral("id"), id}, {QStringLiteral("title"), note.value(QStringLiteral("title"))}};
                if (!line.isEmpty())
                    plain.insert(QStringLiteral("line"), line);
                if (const QString folder = note.value(QStringLiteral("folder")).toString(); !folder.isEmpty())
                    plain.insert(QStringLiteral("folder"), folder);
                found->append({plain, 1});
            }
            (*next)(i + 1);
        });
    };
    (*next)(0);
}

void Eyes::notes(const QString &tool, const QVariantMap &args, const std::function<void(const QJsonValue &)> &done)
{
    call("broker", QStringLiteral("Call"), {tool, args, QStringLiteral("core")}, [done](const QVariant &value, const QString &problem) {
        const QVariantMap reply = value.toMap();
        if (!problem.isEmpty() || !reply.value(QStringLiteral("ok")).toBool()) {
            const QString why = reply.value(QStringLiteral("problem")).toString();
            done(no(why.isEmpty() ? QStringLiteral("Notes didn't answer.") : why));
            return;
        }
        // A look never leaves a card behind.
        if (reply.value(QStringLiteral("card")).toBool()) {
            done(no(QStringLiteral("That isn't a look.")));
            return;
        }
        done(QJsonValue::fromVariant(reply.value(QStringLiteral("result"))));
    });
}

void Eyes::helperLook(const QStringList &arguments, const std::function<void(const QByteArray &)> &done)
{
    run(m_setup.program, arguments, done);
}

void Eyes::fault(const QString &area, const std::function<void(const Repairs::Look &)> &done)
{
    // A look asks programs that may be what hangs, so all of it is ended.
    run(QStringLiteral("timeout"), QStringList{QStringLiteral("--kill-after=5"), QStringLiteral("60")} + m_setup.mend + QStringList{QStringLiteral("look"), area},
        [area, done](const QByteArray &printed) { done(Repairs::read(area, QString::fromUtf8(printed))); });
}

QStringList Eyes::repairNames(const QVariantMap &args)
{
    const QString of = args.value(QStringLiteral("of")).toString().trimmed();
    return of.isEmpty() ? QStringList() : QStringList{of};
}

QString Eyes::repairInWords(const QString &repair, const QStringList &names)
{
    QString words = Repairs::would(repair, names);
    if (words.endsWith(QLatin1Char('.')))
        words.chop(1);
    return words;
}

QString Eyes::faultPlainly(const Repairs::Look &look)
{
    if (!look.whole)
        return {};
    static const QHash<QString, QString> named{{QStringLiteral("sound"), QStringLiteral("the sound")}, {QStringLiteral("network"), QStringLiteral("the Wi-Fi and the internet")},
                                               {QStringLiteral("bluetooth"), QStringLiteral("Bluetooth")}, {QStringLiteral("printing"), QStringLiteral("printing")},
                                               {QStringLiteral("screens"), QStringLiteral("the screens")}};
    // What was read that may be the cause, though it isn't a fault.
    const QString fact = look.facts.value(0);
    if (look.problems.isEmpty())
        return QStringLiteral("Core looked at %1 and sees nothing wrong with it.%2 It may be the app you're using, or something that changed lately.")
            .arg(named.value(look.area, QStringLiteral("it")), fact.isEmpty() ? QString() : QLatin1Char(' ') + fact);
    QString words = look.problems.first().words;
    if (look.problems.size() > 1)
        words += QLatin1Char(' ') + look.problems.at(1).words;
    const Repairs::Repair *repair = look.offers.isEmpty() || !look.offers.first().names.isEmpty() ? nullptr : Repairs::find(look.offers.first().repair);
    if (repair) {
        const QString does = repair->title.at(0).toLower() + repair->title.mid(1);
        words += QStringLiteral(" Core can %1%2%3.").arg(does, repair->admin ? QStringLiteral(" with your password") : QString(),
                                                        repair->undoes ? QStringLiteral(", and you can undo that") : QString());
    } else if (const QString advice = look.problems.first().advice; !advice.isEmpty()) {
        words += QLatin1Char(' ') + advice;
    }
    return words;
}

QJsonValue Eyes::faultInWords(const Repairs::Look &look)
{
    if (!look.whole)
        return no(QStringLiteral("That couldn't be looked at just now."));
    QJsonArray wrong, fits, password;
    for (const Repairs::Problem &problem : look.problems)
        wrong.append(problem.advice.isEmpty() ? problem.words : problem.words + QStringLiteral(" What the person can do: ") + problem.advice);
    for (const Repairs::Offer &offer : look.offers) {
        const Repairs::Repair *repair = Repairs::find(offer.repair);
        if (!repair || offer.names.size() > 1)
            continue;
        const QString does = repairInWords(offer.repair, offer.names);
        if (repair->admin) {
            password.append(does);
            continue;
        }
        QJsonObject one{{QStringLiteral("repair"), offer.repair}};
        if (!offer.names.isEmpty())
            one.insert(QStringLiteral("of"), offer.names.first());
        one.insert(QStringLiteral("does"), does);
        fits.append(one);
    }
    QJsonObject told{{QStringLiteral("wrong"), wrong.isEmpty() ? QJsonValue(QStringLiteral("Nothing that Core can see.")) : QJsonValue(wrong)}};
    if (!look.facts.isEmpty())
        told.insert(QStringLiteral("also"), QJsonArray::fromStringList(look.facts));
    if (!fits.isEmpty())
        told.insert(QStringLiteral("repairs for repair_make, the likeliest first"), fits);
    if (!password.isEmpty())
        told.insert(QStringLiteral("repairs that need the password, so only in the window helper_open opens with fix, about %1").arg(look.area), password);
    return told;
}

void Eyes::run(const QString &program, const QStringList &arguments, const std::function<void(const QByteArray &)> &done)
{
    auto *process = new QProcess(this);
    auto *limit = new QTimer(process);
    limit->setSingleShot(true);
    connect(limit, &QTimer::timeout, process, &QProcess::kill);
    connect(process, &QProcess::finished, this, [process, done] {
        process->deleteLater();
        done(process->exitStatus() == QProcess::NormalExit ? process->readAllStandardOutput() : QByteArray());
    });
    connect(process, &QProcess::errorOccurred, this, [process, done](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        done({});
    });
    // What a look says of its own troubles isn't the model's to read.
    process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    limit->start(160000);
    process->start(program, arguments, QIODevice::ReadOnly);
}

QString Eyes::batteryLasts(const QString &status, double energy, double power, double charge, double current)
{
    // As it is being used now, to the half hour: nobody knows it closer.
    const double hours = status != QLatin1String("Discharging") ? 0 : power > 0 ? energy / power : current != 0 ? charge / std::abs(current) : 0;
    if (hours < 0.25 || hours > 48)
        return {};
    const int halves = std::max(1, int(std::lround(hours * 2)));
    if (halves == 1)
        return QStringLiteral(", about half an hour left");
    if (halves == 3)
        return QStringLiteral(", about an hour and a half left");
    return halves % 2 ? QStringLiteral(", about %1 and a half hours left").arg(halves / 2) : halves == 2 ? QStringLiteral(", about an hour left") : QStringLiteral(", about %1 hours left").arg(halves / 2);
}

QJsonValue Eyes::overview(const QVariant &sees) const
{
    QJsonObject now;
    const DeviceFacts device = DeviceFacts::read();
    const auto add = [&now](const char *name, const QString &value) {
        if (!value.trimmed().isEmpty())
            now.insert(QLatin1String(name), value.trimmed());
    };
    // A model left to guess the day guesses one it learned from.
    add("today", QLocale::c().toString(QDate::currentDate(), QStringLiteral("dddd d MMMM yyyy")));
    add("computer", QStringLiteral("%1 %2").arg(device.maker, device.model).simplified());
    add("processor", device.processor);
    add("memory", device.memory);
    add("system", device.system);
    // Each thing Core watches, as its corner says it.
    for (const QVariant &value : sees.toList()) {
        const QVariantMap seen = value.toMap();
        const QString id = seen.value(QStringLiteral("id")).toString();
        // How full the drive is, is read below, whole.
        if (id == QLatin1String("storage") || id == QLatin1String("settings") || id == QLatin1String("focus") || !seen.value(QStringLiteral("on")).toBool())
            continue;
        QString says = seen.value(QStringLiteral("value")).toString();
        // Only how many, so a model that isn't told where to look guesses.
        static const QRegularExpression some(QStringLiteral("^[1-9][0-9]* problems?$"));
        if (id == QLatin1String("health") && some.match(says).hasMatch())
            says += QStringLiteral(". health_check says what");
        now.insert(seen.value(QStringLiteral("title")).toString().toLower(), says);
    }
    if (const QStorageInfo home(QDir::homePath()); home.isValid() && home.bytesTotal() > 0) {
        const qint64 all = home.bytesTotal() / 1024, left = home.bytesAvailable() / 1024;
        const auto said = [](qint64 kb) { return Chore::size(kb); };
        add("drive", QStringLiteral("%1% full, %2 free of %3").arg(100 - std::lround(100.0 * double(left) / double(all))).arg(said(left), said(all)));
    }
    // The battery, as the kernel says it.
    for (const QString &name : QDir(QStringLiteral("/sys/class/power_supply")).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const auto read = [&name](const char *what) {
            QFile file(QStringLiteral("/sys/class/power_supply/") + name + QLatin1Char('/') + QLatin1String(what));
            return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
        };
        if (read("type") != QLatin1String("Battery") || read("scope") == QLatin1String("Device") || read("capacity").isEmpty())
            continue;
        add("battery", QStringLiteral("%1%, %2").arg(read("capacity"), read("status").toLower())
                           + batteryLasts(read("status"), read("energy_now").toDouble(), read("power_now").toDouble(), read("charge_now").toDouble(), read("current_now").toDouble()));
        break;
    }
    if (areas().contains(QStringLiteral("power")))
        add("power profile", m_changes.look(QStringLiteral("power")).value(QStringLiteral("profile")).toMap().value(QStringLiteral("now")).toString());
    return now;
}

QJsonValue Eyes::appsHere(const QString &words) const
{
    static const QRegularExpression space(QStringLiteral("\\W+"), QRegularExpression::UseUnicodePropertiesOption);
    QStringList wanted;
    for (const QString &word : words.toLower().split(space, Qt::SkipEmptyParts)) {
        if (word.size() > 2)
            wanted.append(word);
    }
    QJsonArray found;
    QStringList seen;
    for (const QString &folder : m_setup.applications) {
        QDirIterator files(folder, {QStringLiteral("*.desktop")}, QDir::Files, QDirIterator::Subdirectories);
        while (files.hasNext() && found.size() < 20) {
            QFile file(files.next());
            if (seen.contains(files.fileName()) || !file.open(QIODevice::ReadOnly))
                continue;
            seen.append(files.fileName());
            QHash<QByteArray, QString> entry;
            bool inside = false;
            for (const QByteArray &line : file.read(65536).split('\n')) {
                if (line.startsWith('['))
                    inside = line.trimmed() == "[Desktop Entry]";
                else if (const qsizetype at = line.indexOf('='); inside && at > 0)
                    entry.insert(line.left(at).trimmed(), QString::fromUtf8(line.mid(at + 1)).trimmed());
            }
            if (entry.value("Type") != QLatin1String("Application") || entry.value("NoDisplay") == QLatin1String("true")
                || entry.value("Hidden") == QLatin1String("true"))
                continue;
            const QString about = entry.value("GenericName").isEmpty() ? entry.value("Comment") : entry.value("GenericName");
            const QString all = (entry.value("Name") + QLatin1Char(' ') + about + QLatin1Char(' ') + entry.value("Keywords")).toLower();
            if (std::any_of(wanted.cbegin(), wanted.cend(), [&all](const QString &word) { return all.contains(word); }))
                found.append(QJsonObject{{QStringLiteral("name"), entry.value("Name").left(80)}, {QStringLiteral("about"), about.left(120)}, {QStringLiteral("installed"), true}});
        }
    }
    QJsonObject result{{QStringLiteral("installed"), found}};
    if (found.isEmpty())
        result.insert(QStringLiteral("note"), QStringLiteral("No app here fits those words. The install window, helper_open with install, looks for new ones."));
    return result;
}

void Eyes::history(const std::function<void(const QVariantList &)> &done)
{
    call("core", QStringLiteral("History"), {}, [done](const QVariant &value, const QString &) { done(value.toList()); });
}

QString Eyes::inShort(const QStringList &opens, const QStringList &stays)
{
    return QStringLiteral("These open at sign-in: %1. These don't: %2. There are no others.")
        .arg(opens.isEmpty() ? QStringLiteral("none") : opens.join(QStringLiteral(", ")), stays.isEmpty() ? QStringLiteral("none") : stays.join(QStringLiteral(", ")));
}

Eyes::Back Eyes::otherWay(const QString &title)
{
    // "Put back: scale 175% to 200%" reads as the change itself, and does the
    // opposite. So each says where it ends up.
    static const QRegularExpression moved(QStringLiteral("\\AMoved (.+) to (.+)\\z"));
    if (const auto m = moved.match(title); m.hasMatch()) {
        static const QRegularExpression several(QStringLiteral("\\A\\d+ files\\z"));
        const bool many = several.match(m.captured(1)).hasMatch();
        return {QStringLiteral("Put %1 back where %2, out of %3").arg(m.captured(1), many ? QStringLiteral("they were") : QStringLiteral("it was"), m.captured(2)),
                QStringLiteral("%1 %2.").arg(m.captured(1), many ? QStringLiteral("are back where they were") : QStringLiteral("is back where it was"))};
    }
    static const QString no = QStringLiteral(" no longer opens at sign-in"), yes = QStringLiteral(" opens at sign-in");
    if (title.endsWith(no))
        return {title.chopped(no.size()) + QStringLiteral(" opens at sign-in again"), title.chopped(no.size()) + QStringLiteral(" opens at sign-in again.")};
    if (title.endsWith(yes))
        return {title.chopped(yes.size()) + no, title.chopped(yes.size()) + no + QLatin1Char('.')};
    static const QRegularExpression turned(QStringLiteral("\\A(.+) turned (on|off)\\z"));
    if (const auto m = turned.match(title); m.hasMatch()) {
        const QString to = m.captured(2) == QLatin1String("on") ? QStringLiteral("off") : QStringLiteral("on");
        return {QStringLiteral("%1 turned back %2").arg(m.captured(1), to), QStringLiteral("%1 is back %2.").arg(m.captured(1), to)};
    }
    static const QRegularExpression keys(QStringLiteral("\\AKeyboard shortcut: (\\S+), from (.+) to nothing\\z"));
    if (const auto m = keys.match(title); m.hasMatch()) {
        const QString both = Words::keys(m.captured(1)), app = m.captured(2) == QLatin1String("Dolphin") ? QStringLiteral("Files") : m.captured(2);
        return {QStringLiteral("Have %1 open %2 again").arg(both, app), QStringLiteral("%1 opens %2 again.").arg(capital(both), app)};
    }
    // "Built-in screen: scale 175% to 200%", with what it is ahead of the two.
    static const QRegularExpression values(QStringLiteral("\\A([^:]+: )((?:\\p{Ll}+ )*)(\\S.*?) to (\\S.*)\\z"));
    if (const auto m = values.match(title); m.hasMatch()) {
        const QString about = m.captured(1) + m.captured(2);
        return {QStringLiteral("%1%2 back to %3").arg(about, m.captured(4), m.captured(3)),
                Loop::whose(m.captured(1), m.captured(2)) + (m.captured(1) == QLatin1String("Colours: ") ? QStringLiteral("are back to %1.") : QStringLiteral("is back to %1.")).arg(m.captured(3))};
    }
    return {QStringLiteral("Undo this: ") + title, QStringLiteral("This is undone: ") + title + QLatin1Char('.')};
}

QString Eyes::backInWords(const QVariantMap &change)
{
    // Each setting by its name and the value it returns to, where Core says
    // them; otherwise Core's own line about the way back.
    QStringList back;
    for (const QVariant &value : change.value(QStringLiteral("settings")).toList()) {
        const QVariantMap setting = value.toMap();
        const QString name = setting.value(QStringLiteral("name")).toString().simplified();
        const QString was = setting.value(QStringLiteral("was")).toString().simplified();
        if (setting.value(QStringLiteral("putBack")).toBool() && !name.isEmpty() && !was.isEmpty())
            back.append(QStringLiteral("%1 goes back to %2").arg(name.left(80), was.left(80)));
    }
    const QString title = change.value(QStringLiteral("title")).toString();
    if (!back.isEmpty())
        return back.join(QStringLiteral(", ")) + QStringLiteral(". This undoes: ") + title;
    QString way = change.value(QStringLiteral("way")).toString().simplified();
    if (way.endsWith(QLatin1Char('.')))
        way.chop(1);
    return otherWay(title).would + (way.isEmpty() ? QString() : QStringLiteral(". ") + way);
}

void Eyes::look(const QString &tool, const QVariantMap &args, const std::function<void(const QJsonValue &)> &done)
{
    if (tool == QLatin1String("core_overview")) {
        call("core", QStringLiteral("Sees"), {}, [this, done](const QVariant &value, const QString &) { done(overview(value)); });
    } else if (tool == QLatin1String("core_history")) {
        history([done](const QVariantList &changes) {
            QJsonArray list;
            for (const QVariant &value : changes.mid(0, 30)) {
                const QVariantMap change = value.toMap();
                const QString action = change.value(QStringLiteral("action")).toString();
                const QDateTime at = QDateTime::fromString(change.value(QStringLiteral("at")).toString(), Qt::ISODate);
                QString detail = change.value(QStringLiteral("detail")).toString().left(160);
                // What it is like to live with, which is how a person says it.
                static const QRegularExpression scale(QStringLiteral("\\bscale (\\d+)% to (\\d+)%"));
                if (const auto size = scale.match(change.value(QStringLiteral("title")).toString() + QLatin1Char(' ') + detail); size.hasMatch())
                    detail += (detail.isEmpty() ? QString() : QStringLiteral(". "))
                        + (size.captured(2).toInt() > size.captured(1).toInt() ? QStringLiteral("This made everything on it bigger, which is felt at once") : QStringLiteral("This made everything on it smaller, which is felt at once"));
                QJsonObject line{{QStringLiteral("id"), change.value(QStringLiteral("id")).toString()},
                                 {QStringLiteral("when"), at.isValid() ? change.value(QStringLiteral("day")).toString() + at.toLocalTime().toString(QStringLiteral(" HH:mm")) : change.value(QStringLiteral("day")).toString()},
                                 {QStringLiteral("title"), change.value(QStringLiteral("title")).toString()},
                                 {QStringLiteral("what"), change.value(QStringLiteral("title")).toString()
                                      + (detail.isEmpty() ? QString() : QStringLiteral(": ") + detail)},
                                 {QStringLiteral("can put back"), action == QLatin1String("undo") || action == QLatin1String("putback")}};
                list.append(line);
            }
            done(list);
        });
    } else if (tool == QLatin1String("settings_look")) {
        QVariantMap now = m_changes.look(args.value(QStringLiteral("area")).toString());
        // A small model counts one that is on among those that are off.
        if (args.value(QStringLiteral("area")) == QLatin1String("startup") && !now.contains(QStringLiteral("problem"))) {
            QStringList opens, stays;
            for (auto it = now.cbegin(); it != now.cend(); ++it) {
                const QVariantMap app = it->toMap();
                const QString is = app.value(QStringLiteral("is")).toString();
                (app.value(QStringLiteral("now")) == QLatin1String("on") ? opens : stays).append((is.isEmpty() ? it.key() : is).left(60));
            }
            now.insert(QStringLiteral("in short"), inShort(opens, stays));
        }
        done(QJsonObject::fromVariantMap(now));
    } else if (tool == QLatin1String("fault_look")) {
        // Not "area", which is narrowed to the settings this computer has.
        const QString area = args.value(QStringLiteral("part")).toString();
        if (!faultAreas().contains(area)) {
            done(no(QStringLiteral("There is no such area.")));
            return;
        }
        fault(area, [done](const Repairs::Look &look) { done(faultInWords(look)); });
    } else if (tool == QLatin1String("files_list")) {
        done(QJsonObject::fromVariantMap(m_changes.files(args.value(QStringLiteral("folder")).toString())));
    } else if (tool == QLatin1String("files_named")) {
        // Core's own look, never offered to the model.
        done(QJsonObject::fromVariantMap(m_changes.named(Words::telling(args.value(QStringLiteral("words")).toString()))));
    } else if (tool == QLatin1String("apps_find")) {
        done(appsHere(args.value(QStringLiteral("words")).toString()));
    } else if (tool == QLatin1String("notes_search")) {
        findNotes(args.value(QStringLiteral("words")).toString(), done);
    } else if (tool == QLatin1String("notes_read")) {
        notes(QStringLiteral("notes.read"), {{QStringLiteral("id"), args.value(QStringLiteral("id"))}}, done);
    } else if (tool == QLatin1String("layouts_list")) {
        call("core", QStringLiteral("Layouts"), {}, [done](const QVariant &value, const QString &) {
            QJsonArray list;
            for (const QVariant &each : value.toList()) {
                const QVariantMap layout = each.toMap();
                QStringList apps;
                for (const QVariant &group : layout.value(QStringLiteral("groups")).toList())
                    apps += group.toMap().value(QStringLiteral("names")).toStringList();
                list.append(QJsonObject{{QStringLiteral("name"), layout.value(QStringLiteral("name")).toString()}, {QStringLiteral("apps"), QJsonArray::fromStringList(apps)}});
            }
            done(list);
        });
    } else if (tool == QLatin1String("health_check")) {
        helperLook({QStringLiteral("--health-facts")}, [done](const QByteArray &printed) {
            QJsonArray list;
            for (const QByteArray &line : printed.split('\n')) {
                const QList<QByteArray> parts = line.split('\t');
                if (parts.size() < 3)
                    continue;
                list.append(QJsonObject{{QStringLiteral("what"), QString::fromUtf8(parts.at(2))},
                                        {QStringLiteral("state"), parts.at(0) == "good" ? QStringLiteral("fine") : QString::fromUtf8(parts.at(0))},
                                        {QStringLiteral("detail"), QString::fromUtf8(parts.value(3)).left(300)}});
            }
            done(list.isEmpty() ? QJsonValue(no(QStringLiteral("The Health check couldn't finish."))) : QJsonValue(list));
        });
    } else if (tool == QLatin1String("space_look")) {
        helperLook({QStringLiteral("--look"), QStringLiteral("space")}, [done](const QByteArray &printed) {
            const QJsonObject found = QJsonDocument::fromJson(printed).object().value(QStringLiteral("found")).toObject();
            if (found.isEmpty()) {
                done(no(QStringLiteral("What fills the drive couldn't be read.")));
                return;
            }
            const auto gb = [](const QJsonValue &kb) { return QStringLiteral("%1 GB").arg(kb.toDouble() / 1e6, 0, 'f', 1); };
            QJsonArray clear;
            for (const QJsonValue &value : found.value(QStringLiteral("items")).toArray()) {
                const QJsonObject item = value.toObject();
                clear.append(QJsonObject{{QStringLiteral("what"), item.value(QStringLiteral("title"))}, {QStringLiteral("size"), gb(item.value(QStringLiteral("kb")))}});
            }
            done(QJsonObject{{QStringLiteral("free"), gb(found.value(QStringLiteral("freeKb")))},
                             {QStringLiteral("drive"), gb(found.value(QStringLiteral("diskKb")))},
                             {QStringLiteral("can be cleared"), clear}});
        });
    } else if (tool == QLatin1String("updates_look")) {
        helperLook({QStringLiteral("--look"), QStringLiteral("update")}, [done](const QByteArray &printed) {
            const QJsonObject found = QJsonDocument::fromJson(printed).object().value(QStringLiteral("found")).toObject();
            if (found.isEmpty()) {
                done(no(QStringLiteral("The updates waiting couldn't be read.")));
                return;
            }
            // The apps people know by name. The rest are the system's parts.
            QJsonArray list;
            for (const QJsonValue &value : found.value(QStringLiteral("named")).toArray())
                list.append(QJsonObject{{QStringLiteral("name"), value.toObject().value(QStringLiteral("name"))}});
            done(list);
        });
    } else {
        done(no(QStringLiteral("That isn't offered here.")));
    }
}

void Eyes::would(const QString &tool, const QVariantMap &args, const std::function<void(const Would &)> &done)
{
    const auto arg = [&args](const char *name) { return args.value(QLatin1String(name)).toString(); };
    if (tool == QLatin1String("settings_change") || tool == QLatin1String("files_move")) {
        const Changes::Worked worked = tool == QLatin1String("settings_change") ? m_changes.setting(arg("area"), arg("name"), arg("value"))
                                                                                : m_changes.move(arg("from"), arg("match"), arg("to"), arg("except"));
        if (!worked.change) {
            done({worked.refused, worked.already, {}});
            return;
        }
        QStringList takes;
        for (const QString &name : worked.names)
            takes.append(worked.from + QLatin1Char('/') + name);
        done({{}, {}, {tool, args, worked.change->what, {{QStringLiteral("seen"), worked.seen}, {QStringLiteral("takes"), takes}, {QStringLiteral("into"), worked.to}, {QStringLiteral("choices"), worked.choices}, {QStringLiteral("so"), worked.so}, {QStringLiteral("names"), worked.names.size() > Changes::NamesInWords ? worked.names : QStringList()}}}});
        return;
    }
    if (tool == QLatin1String("history_put_back")) {
        const QString id = arg("id");
        history([this, id, args, tool, done](const QVariantList &changes) {
            for (const QVariant &value : changes) {
                const QVariantMap change = value.toMap();
                if (change.value(QStringLiteral("id")).toString() != id)
                    continue;
                const QString action = change.value(QStringLiteral("action")).toString();
                const QString title = change.value(QStringLiteral("title")).toString();
                // One from before changes stopped being made as the
                // administrator needs the administrator to go back.
                const std::optional<ChangeRunner::Record> record = m_runner ? m_runner->record(own(id)) : std::nullopt;
                const bool asThePerson = record && record->pre <= 0 && record->proposal.elevation().isEmpty();
                if (action == QLatin1String("undo") && asThePerson) {
                    done({{}, {}, {tool, args, otherWay(title).would, {{QStringLiteral("own"), own(id)}, {QStringLiteral("so"), otherWay(title).so}}}});
                } else if (action == QLatin1String("putback") && !change.value(QStringLiteral("password")).toBool()) {
                    // A setting someone changed, which Core found and can put
                    // back: its words for the way back, whole.
                    done({{}, {}, {tool, args, Eyes::backInWords(change), {{QStringLiteral("core"), id}, {QStringLiteral("so"), otherWay(title).so}}}});
                } else if (!action.isEmpty()) {
                    done(refuse(QStringLiteral("That one goes back from What changed, on the person's own tap: open it with helper_open, changes.")));
                } else {
                    done(refuse(QStringLiteral("That change has no way to be put back from here.")));
                }
                return;
            }
            done(refuse(QStringLiteral("There is no change with that id. Read core_history.")));
        });
        return;
    }
    if (tool == QLatin1String("repair_make")) {
        const Repairs::Repair *repair = Repairs::find(arg("repair"));
        const QStringList names = repairNames(args);
        if (!repair || !faultAreas().contains(repair->area)) {
            done(refuse(QStringLiteral("There is no such repair. Use a name fault_look gave.")));
            return;
        }
        // Whoever types the password sees what it is for, in a window that says
        // so, and never as one row of a plan a model made.
        if (repair->admin) {
            done(refuse(QStringLiteral("That repair needs the password, so the person makes it themselves: call helper_open with fix, about %1.").arg(repair->area)));
            return;
        }
        // Only what fits what is wrong here now.
        fault(repair->area, [id = repair->id, area = repair->area, names, tool, args, done](const Repairs::Look &look) {
            if (!look.whole)
                done(refuse(QStringLiteral("That couldn't be looked at just now, so nothing can be repaired from here.")));
            else if (!look.offered(id, names))
                done(refuse(QStringLiteral("That repair doesn't fit what is wrong here. Call fault_look with %1 for the ones that do.").arg(area)));
            else
                done({{}, {}, {tool, args, repairInWords(id, names), {{QStringLiteral("name"), Repairs::would(id, names).section(QStringLiteral(". "), 0, 0)}}}});
        });
        return;
    }
    if (tool == QLatin1String("notes_create")) {
        const QString text = arg("text").trimmed();
        if (text.isEmpty()) {
            done(refuse(QStringLiteral("The note has no words.")));
            return;
        }
        if (const QString why = neverWrittenReason(text); !why.isEmpty()) {
            done(refuse(why));
            return;
        }
        const QString folder = arg("folder").trimmed();
        // The whole note, as it will be written.
        done({{}, {}, {tool, args, QStringLiteral("New note%1: “%2”").arg(folder.isEmpty() ? QString() : QStringLiteral(" in ") + folder, text), {{QStringLiteral("so"), QStringLiteral("The note is saved.")}}}});
        return;
    }
    if (tool == QLatin1String("layouts_open")) {
        const QString name = arg("name");
        call("core", QStringLiteral("Layouts"), {}, [name, args, tool, done](const QVariant &value, const QString &) {
            QStringList names;
            for (const QVariant &each : value.toList()) {
                const QVariantMap layout = each.toMap();
                const QString called = layout.value(QStringLiteral("name")).toString();
                if (called.compare(name, Qt::CaseInsensitive) == 0) {
                    done({{}, {}, {tool, args, QStringLiteral("Open the layout ") + called, {{QStringLiteral("id"), layout.value(QStringLiteral("id"))}, {QStringLiteral("so"), QStringLiteral("Your %1 layout is open.").arg(called)}}}});
                    return;
                }
                names.append(called);
            }
            done(refuse(QStringLiteral("There is no layout called %1. Layouts: ").arg(name.left(80)) + (names.isEmpty() ? QStringLiteral("none") : names.join(QStringLiteral(", ")))
                        + QLatin1Char('.')));
        });
        return;
    }
    if (tool == QLatin1String("helper_open")) {
        const QString id = arg("helper");
        const QString app = arg("about").simplified();
        for (const Helper &helper : Helpers) {
            if (id != QLatin1String(helper.id))
                continue;
            const bool apps = qstrcmp(helper.opens, "install") == 0;
            if (apps && app.isEmpty()) {
                done(refuse(QStringLiteral("Say which app, in about.")));
                return;
            }
            const QString name = QLatin1String(helper.name);
            const bool asks = apps || (id == QLatin1String("fix") && !app.isEmpty());
            done({{}, {}, {tool, args, asks ? QStringLiteral("Open %1, for %2").arg(name, app) : QStringLiteral("Open %1").arg(name),
                           {{QStringLiteral("opens"), QLatin1String(helper.opens)},
                            {QStringLiteral("so"), QStringLiteral("%1 is open, and nothing is done yet. You finish it there.").arg(name)},
                            {QStringLiteral("query"), !asks ? QString() : id == QLatin1String("uninstall") ? QStringLiteral("uninstall ") + app : app}}}});
            return;
        }
    }
    done(refuse(QStringLiteral("That isn't offered here.")));
}

ThisComputersHands::ThisComputersHands(const Eyes *eyes, ChangeRunner *runner, const QDBusConnection &bus, QObject *parent)
    : QObject(parent)
    , m_eyes(eyes)
    , m_runner(runner)
    , m_bus(bus)
{
    connect(m_runner, &ChangeRunner::made, this, [this](const ChangeRunner::Record &record) {
        if (const auto done = std::exchange(m_made, {}))
            done(record);
    });
    m_coreLimit.setSingleShot(true);
    m_coreLimit.setInterval(120000);
    connect(&m_coreLimit, &QTimer::timeout, this, [this] { coreEnded(m_coreIds, false, QStringLiteral("Core didn't say how it went. What changed has it."), {}); });
    m_bus.connect(QLatin1String(CorePlace.service), QLatin1String(CorePlace.path), QLatin1String(CorePlace.interface), QStringLiteral("ChangeEnded"), this,
                  SLOT(coreEnded(QStringList, bool, QString, QString)));
    connect(m_runner, &ChangeRunner::undone, this, [this](const ChangeRunner::Record &record) {
        if (const auto done = std::exchange(m_undone, {}))
            done(record);
    });
}

void ThisComputersHands::run(const ChangeProposal &change, const Mark &mark, const std::function<void(const Made &)> &done)
{
    if (m_made || m_undone || m_runner->busy() || (m_repairs && m_repairs->busy())) {
        done({QStringLiteral("failed"), QStringLiteral("Another change is still being made."), {}});
        return;
    }
    m_made = [done](const ChangeRunner::Record &record) {
        const QString checked = record.checked.trimmed().left(200);
        const QString change = record.canUndo() ? record.id : QString();
        if (record.status == QLatin1String("done")) {
            done({QStringLiteral("done"), checked.isEmpty() ? QStringLiteral("Made.") : QStringLiteral("Checked: %1.").arg(checked), change});
            return;
        }
        const QString why = record.output.trimmed().section(QLatin1Char('\n'), -1).left(300);
        done({QStringLiteral("failed"),
              QStringLiteral("It was tried, and it did not take.") + (why.isEmpty() ? QString() : QStringLiteral(" The computer said: ") + why), change});
    };
    bool written = true;
    if (m_runner->make(change, [&mark, &written](const ChangeRunner::Record &record) { return written = mark(record.id); }).isEmpty()) {
        m_made = {};
        done({QStringLiteral("failed"), written ? QStringLiteral("It wasn't made, since it couldn't be made safely here.") : NotWritten, {}});
    }
}

void ThisComputersHands::repair(const Step &step, const Mark &mark, const std::function<void(const Made &)> &done)
{
    const auto failed = [done](const QString &why) { done({QStringLiteral("failed"), why, {}}); };
    const Repairs::Repair *repair = Repairs::find(step.args.value(QStringLiteral("repair")).toString());
    const QStringList names = Eyes::repairNames(step.args);
    // Exactly what the person read, and never one that asks for the password.
    if (!repair || repair->admin || step.words.isEmpty() || Eyes::repairInWords(repair->id, names) != step.words) {
        failed(QStringLiteral("It isn't the repair you were shown, so it wasn't made."));
        return;
    }
    if (!m_repairs) {
        m_repairs = new Repairs(this);
        m_repairs->setMend(m_eyes->mend());
        // Beside the other changes made here, with the time a repair may take.
        auto *runner = new ChangeRunner(m_runner->store(), m_repairs);
        runner->setTimeLimit(20 * 60 * 1000);
        m_repairs->setRunner(runner);
    }
    if (m_made || m_undone || m_runner->busy() || m_repairs->busy()) {
        failed(QStringLiteral("Another change is still being made."));
        return;
    }
    if (!mark(QStringLiteral("repair"))) {
        failed(NotWritten);
        return;
    }
    // It looks again itself, and refuses one that no longer fits. What it says
    // at the end is the only word on whether it helped.
    const auto made = [done](const Repairs::Outcome &outcome) {
        const bool fell = outcome.verdict == Repairs::Verdict::Partly || outcome.verdict == Repairs::Verdict::DidntHelp;
        done({outcome.verdict == Repairs::Verdict::NotMade ? QStringLiteral("failed") : QStringLiteral("done"), outcome.said,
              outcome.canPutBack ? outcome.change : QString(), fell});
    };
    QString why;
    if (!m_repairs->make(repair->id, names, made, &why))
        failed(why);
}

void ThisComputersHands::make(const Step &step, const QString &asked, const Mark &mark, const std::function<void(const Made &)> &done)
{
    const auto arg = [&step](const char *name) { return step.args.value(QLatin1String(name)).toString(); };
    const auto held = [&step](const char *name) { return step.hold.value(QLatin1String(name)).toString(); };
    const auto failed = [done](const QString &why) { done({QStringLiteral("failed"), why, {}}); };
    if (step.tool == QLatin1String("settings_change") || step.tool == QLatin1String("files_move")) {
        // Worked out again, now: exactly what the person saw, or nothing.
        const bool setting = step.tool == QLatin1String("settings_change");
        const Changes::Worked worked = setting ? m_eyes->changes().setting(arg("area"), arg("name"), arg("value"))
                                               : m_eyes->changes().move(arg("from"), arg("match"), arg("to"), arg("except"));
        if (!worked.already.isEmpty() && setting) {
            done({QStringLiteral("done"), QStringLiteral("It was already so by then."), {}});
            return;
        }
        if (!worked.change || worked.seen != held("seen") || worked.change->what != step.words) {
            failed(setting ? QStringLiteral("The setting changed since you were asked, so it was left alone.")
                           : QStringLiteral("The files changed since you were asked, so nothing was moved."));
            return;
        }
        ChangeProposal change = *worked.change;
        // The person's own words, for What changed, unless they hold what is
        // never written down.
        const QString words = asked.simplified().left(160);
        const bool shown = !words.isEmpty() && neverWrittenReason(words).isEmpty();
        if (const QString through = held("through"); !through.isEmpty())
            change.why = QStringLiteral("Asked through %1").arg(through) + (shown ? QStringLiteral(": “%1”").arg(words) : QStringLiteral("."));
        else if (shown)
            change.why = QStringLiteral("You asked: “%1”").arg(words);
        run(change, mark, [done, worked, setting](Made made) {
            if (made.went == QLatin1String("failed") && !setting && !made.change.isEmpty()) {
                // Some may have moved before the one that didn't.
                const qsizetype there = std::count_if(worked.names.cbegin(), worked.names.cend(), [&worked](const QString &name) {
                    return QFileInfo::exists(worked.to + QLatin1Char('/') + name) && !QFileInfo::exists(worked.from + QLatin1Char('/') + name);
                });
                const QString why = made.says.section(QStringLiteral(" The computer said: "), 1);
                made.says = (there == 0 ? QStringLiteral("It was tried, and nothing was moved.")
                                        : QStringLiteral("It stopped partway: %1 of %2 were moved.").arg(there).arg(worked.names.size()))
                    + (why.isEmpty() ? QString() : QStringLiteral(" The computer said: ") + why);
            }
            done(made);
        });
        return;
    }
    if (step.tool == QLatin1String("repair_make")) {
        repair(step, mark, done);
        return;
    }
    if (const QString id = held("core"); step.tool == QLatin1String("history_put_back") && !id.isEmpty()) {
        // The history is read again: the same change, with the same way back,
        // or nothing.
        ask(this, m_bus, CorePlace, QStringLiteral("History"), {}, 15000, [this, id, words = step.words, mark, failed, done](const QVariant &value, const QString &) {
            for (const QVariant &each : value.toList()) {
                const QVariantMap change = each.toMap();
                if (change.value(QStringLiteral("id")).toString() != id || Eyes::backInWords(change) != words)
                    continue;
                if (!mark(QStringLiteral("core"))) {
                    failed(NotWritten);
                    return;
                }
                coreChange(QStringLiteral("PutBack"), QStringList{id}, [failed, done](bool ok, const QString &said, const QString &undo) {
                    if (ok)
                        done({QStringLiteral("done"), QStringLiteral("Put back."), undo.isEmpty() ? QString() : QLatin1String(ByCore) + undo});
                    else
                        failed(said.isEmpty() ? QStringLiteral("It couldn't be put back.") : said);
                });
                return;
            }
            failed(QStringLiteral("That changed again since you were asked, so it was left alone."));
        });
        return;
    }
    if (step.tool == QLatin1String("history_put_back")) {
        if (!mark(QStringLiteral("own"))) {
            failed(NotWritten);
            return;
        }
        putBack(held("own"), [done](const QString &why) {
            done(why.isEmpty() ? Made{QStringLiteral("done"), QStringLiteral("Put back."), {}} : Made{QStringLiteral("failed"), why, {}});
        });
        return;
    }
    if (step.tool == QLatin1String("notes_create")) {
        // The broker gives a card, and runs it once: the person's yes was to
        // these very words.
        QVariantMap args{{QStringLiteral("text"), arg("text")}};
        if (!arg("folder").trimmed().isEmpty())
            args.insert(QStringLiteral("folder"), arg("folder").trimmed());
        const QDBusConnection bus = m_bus;
        ask(this, bus, BrokerPlace, QStringLiteral("Call"), {QStringLiteral("notes.create"), args, QStringLiteral("core")}, 15000,
            [this, bus, args, mark, failed, done](const QVariant &value, const QString &problem) {
                const QVariantMap card = value.toMap();
                if (!problem.isEmpty() || !card.value(QStringLiteral("card")).toBool()) {
                    const QString why = card.value(QStringLiteral("problem")).toString();
                    failed(why.isEmpty() ? QStringLiteral("Notes didn't answer.") : why);
                    return;
                }
                if (card.value(QStringLiteral("args")).toMap().value(QStringLiteral("text")) != args.value(QStringLiteral("text"))) {
                    failed(QStringLiteral("Notes would have written something else, so nothing was saved."));
                    return;
                }
                if (!mark(QStringLiteral("note"))) {
                    failed(NotWritten);
                    return;
                }
                ask(this, bus, BrokerPlace, QStringLiteral("Run"), {card.value(QStringLiteral("token"))}, 15000,
                    [failed, done](const QVariant &value, const QString &problem) {
                        const QVariantMap ran = value.toMap();
                        const QString why = ran.value(QStringLiteral("problem")).toString();
                        if (!problem.isEmpty() || !ran.value(QStringLiteral("ok")).toBool())
                            failed(why.isEmpty() ? QStringLiteral("Notes didn't answer.") : why);
                        else
                            done({QStringLiteral("done"), QStringLiteral("Saved in Notes."), {}});
                    });
            });
        return;
    }
    if ((step.tool == QLatin1String("layouts_open") || step.tool == QLatin1String("helper_open")) && !mark(QStringLiteral("open"))) {
        failed(NotWritten);
        return;
    }
    if (step.tool == QLatin1String("layouts_open")) {
        ask(this, m_bus, CorePlace, QStringLiteral("OpenLayout"), {held("id")}, 60000, [failed, done](const QVariant &value, const QString &problem) {
            if (problem.isEmpty() && value.toBool())
                done({QStringLiteral("done"), QStringLiteral("Opened."), {}});
            else
                failed(QStringLiteral("The layout didn't open."));
        });
        return;
    }
    if (step.tool == QLatin1String("helper_open")) {
        ask(this, m_bus, CorePlace, QStringLiteral("OpenAction"), {held("opens"), held("query")}, 15000, [failed, done](const QVariant &value, const QString &problem) {
            if (problem.isEmpty() && value.toBool())
                done({QStringLiteral("done"), QStringLiteral("The window is open. You finish it there; nothing has been done yet."), {}});
            else
                failed(QStringLiteral("The window didn't open."));
        });
        return;
    }
    failed(QStringLiteral("That isn't offered here."));
}

void ThisComputersHands::settle(const Step &step, const QString &ref, const std::function<void(const Made &)> &done)
{
    // The last command of a change can outlive the program that ran it, so
    // nothing is looked at until it is over.
    const bool change = step.tool == QLatin1String("settings_change") || step.tool == QLatin1String("files_move");
    const QString id = change ? ref : ref == QLatin1String("own") ? step.hold.value(QStringLiteral("own")).toString() : QString();
    m_runner->whenOver(id, !change, [this, step, ref, done] { settleNow(step, ref, done); });
}

void ThisComputersHands::settleNow(const Step &step, const QString &ref, const std::function<void(const Made &)> &done)
{
    const auto held = [&step](const char *name) { return step.hold.value(QLatin1String(name)).toString(); };
    const Made notMade;
    const auto unsure = [](const QString &says) { return Made{QStringLiteral("unsure"), QStringLiteral("It was cut off, and Core can't tell whether it was done. ") + says, {}}; };
    const bool setting = step.tool == QLatin1String("settings_change");
    if (setting || step.tool == QLatin1String("files_move")) {
        const std::optional<ChangeRunner::Record> record = m_runner->record(ref);
        // The record is written before anything runs, so without one nothing
        // did.
        if (!record) {
            done(notMade);
            return;
        }
        const QString way = record->canUndo() ? record->id : QString();
        if (record->status == QLatin1String("undone")) {
            done({QStringLiteral("failed"), QStringLiteral("It was put back since."), {}});
            return;
        }
        // How many of the files are where they were to go, and not where they
        // were.
        const QStringList takes = step.hold.value(QStringLiteral("takes")).toStringList();
        const QString into = held("into");
        const qsizetype there = std::count_if(takes.cbegin(), takes.cend(), [&into](const QString &path) {
            return !into.isEmpty() && !QFileInfo::exists(path) && QFileInfo::exists(into + QLatin1Char('/') + path.section(QLatin1Char('/'), -1));
        });
        const QString count = QStringLiteral("%1 of %2 were moved").arg(there).arg(takes.size());
        if (record->status != QLatin1String("making")) {
            // Its end was written down, though not in the job.
            if (record->status == QLatin1String("done"))
                done({QStringLiteral("done"), record->checked.trimmed().isEmpty() ? QStringLiteral("Made.") : QStringLiteral("Checked: %1.").arg(record->checked.trimmed().left(200)), way});
            else
                done({QStringLiteral("failed"), setting ? QStringLiteral("It was tried, and it did not take.") : QStringLiteral("It stopped partway: %1.").arg(count), way});
            return;
        }
        bool made = false, some = false;
        if (setting) {
            const auto arg = [&step](const char *name) { return step.args.value(QLatin1String(name)).toString(); };
            made = !m_eyes->changes().setting(arg("area"), arg("name"), arg("value")).already.isEmpty();
        } else {
            made = there == takes.size() && there > 0;
            some = there > 0;
        }
        m_runner->settle(ref, made, [done, made, some, setting, one = takes.size() == 1, count, notMade](const std::optional<ChangeRunner::Record> &settled) {
            const QString back = settled && settled->canUndo() ? settled->id : QString();
            if (made)
                done({QStringLiteral("done"), setting ? QStringLiteral("It was cut off, and it had been made.") : one ? QStringLiteral("It was cut off, and the file had been moved.") : QStringLiteral("It was cut off, and every file had been moved."), back});
            else if (some)
                done({QStringLiteral("partly"), QStringLiteral("It was cut off partway: %1.").arg(count), back});
            else
                done(notMade);
        });
        return;
    }
    if (step.tool == QLatin1String("history_put_back") && ref == QLatin1String("own")) {
        const std::optional<ChangeRunner::Record> record = m_runner->record(held("own"));
        if (record && record->status == QLatin1String("undone"))
            done({QStringLiteral("done"), QStringLiteral("Put back."), {}});
        else if (record && record->status == QLatin1String("undoFailed"))
            done({QStringLiteral("failed"), QStringLiteral("Not all of it could be put back."), {}});
        else
            done(unsure(QStringLiteral("What changed has it, with its way back.")));
        return;
    }
    if (step.tool == QLatin1String("history_put_back")) {
        // Core makes this one, and goes on when this program stops. Where it
        // still offers the same way back, it hasn't happened.
        ask(this, m_bus, CorePlace, QStringLiteral("History"), {}, 15000, [id = held("core"), words = step.words, unsure, notMade, done](const QVariant &value, const QString &) {
            for (const QVariant &each : value.toList()) {
                const QVariantMap change = each.toMap();
                if (change.value(QStringLiteral("id")).toString() == id && change.value(QStringLiteral("action")).toString() == QLatin1String("putback")
                    && Eyes::backInWords(change) == words) {
                    done(notMade);
                    return;
                }
            }
            done(unsure(QStringLiteral("What changed has it.")));
        });
        return;
    }
    if (step.tool == QLatin1String("repair_make")) {
        done(unsure(QStringLiteral("Fix a problem shows how it is now.")));
        return;
    }
    if (step.tool == QLatin1String("notes_create")) {
        settleNote(step.args.value(QStringLiteral("text")).toString().trimmed(), done);
        return;
    }
    done(unsure(QStringLiteral("It only opens a window, so you can open it yourself.")));
}

void ThisComputersHands::settleNote(const QString &text, const std::function<void(const Made &)> &done)
{
    // Only the very same words are the note. Anything less, and it may still
    // have been saved and changed since, so it isn't saved a second time.
    const Made unsure{QStringLiteral("unsure"), QStringLiteral("It was cut off, and Core didn't find the note. Look in Notes before you ask for it again."), {}};
    const QString words = text.simplified().section(QLatin1Char(' '), 0, 5).left(200);
    const auto notes = [this](const QString &tool, const QVariantMap &args, const std::function<void(const QVariant &)> &found) {
        ask(this, m_bus, BrokerPlace, QStringLiteral("Call"), {tool, args, QStringLiteral("core")}, 15000,
            [found](const QVariant &value, const QString &) { found(value.toMap().value(QStringLiteral("result"))); });
    };
    notes(QStringLiteral("notes.search"), {{QStringLiteral("words"), words}}, [notes, text, unsure, done](const QVariant &value) {
        QStringList ids;
        for (const QVariant &note : value.toList().mid(0, 10))
            ids.append(note.toMap().value(QStringLiteral("id")).toString());
        auto look = std::make_shared<std::function<void(qsizetype)>>();
        *look = [notes, text, unsure, done, ids, look](qsizetype i) {
            if (i >= ids.size()) {
                const auto last = std::exchange(*look, {});
                done(unsure);
                return;
            }
            notes(QStringLiteral("notes.read"), {{QStringLiteral("id"), ids.at(i)}}, [text, done, look, i](const QVariant &note) {
                if (note.toMap().value(QStringLiteral("text")).toString().trimmed() == text) {
                    const auto last = std::exchange(*look, {});
                    done({QStringLiteral("done"), QStringLiteral("It was cut off, and the note is in Notes."), {}});
                } else {
                    (*look)(i + 1);
                }
            });
        };
        (*look)(0);
    });
}

void ThisComputersHands::coreChange(const QString &method, const QVariant &what, const std::function<void(bool, const QString &, const QString &)> &done)
{
    if (m_coreDone) {
        done(false, QStringLiteral("Another change is still being made."), {});
        return;
    }
    // ChangeEnded says how it went; the answer says only whether it was taken.
    m_coreDone = done;
    m_coreIds = what.toStringList();
    m_coreLimit.start();
    // A change just put back may not be in its history yet, and one refused was
    // not begun, so undoing asks again for a few seconds.
    askCore(method, what, method == QLatin1String("UndoChange") ? 3 : 1);
}

void ThisComputersHands::askCore(const QString &method, const QVariant &what, int tries)
{
    ask(this, m_bus, CorePlace, method, {what}, 15000, [this, method, what, tries](const QVariant &value, const QString &problem) {
        if (!m_coreDone || m_coreIds != what.toStringList() || (problem.isEmpty() && value.toBool()))
            return;
        if (problem.isEmpty() && tries > 1) {
            QTimer::singleShot(2000, this, [this, method, what, tries] {
                if (m_coreDone && m_coreIds == what.toStringList())
                    askCore(method, what, tries - 1);
            });
            return;
        }
        coreEnded(m_coreIds, false, QStringLiteral("Core couldn't take it. It goes back from What changed."), {});
    });
}

void ThisComputersHands::coreEnded(const QStringList &ids, bool ok, const QString &said, const QString &undo)
{
    if (!m_coreDone || ids != m_coreIds)
        return;
    m_coreLimit.stop();
    std::exchange(m_coreDone, {})(ok, said, undo);
}

void ThisComputersHands::putBack(const QString &change, const std::function<void(const QString &)> &done)
{
    if (change.startsWith(QLatin1String(ByCore))) {
        coreChange(QStringLiteral("UndoChange"), change.mid(qstrlen(ByCore)), [done](bool ok, const QString &said, const QString &) {
            done(ok ? QString() : said.isEmpty() ? QStringLiteral("It couldn't be put back.") : said);
        });
        return;
    }
    if (m_made || m_undone || m_runner->busy() || (m_repairs && m_repairs->busy())) {
        done(QStringLiteral("Another change is still being made."));
        return;
    }
    m_undone = [done](const ChangeRunner::Record &record) {
        done(record.status == QLatin1String("undone")
                 ? QString()
                 : QStringLiteral("Not all of it could be put back. %1").arg(record.output.trimmed().section(QLatin1Char('\n'), -1).left(300)).trimmed());
    };
    QString why;
    if (!m_runner->undo(change, &why)) {
        m_undone = {};
        done(why.isEmpty() ? QStringLiteral("It couldn't be put back.") : why);
    }
}

} // namespace splitrock::agent
