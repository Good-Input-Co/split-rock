// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/FixProblem.h"

#include "app/PackageNames.h"
#include "app/PcCheck.h"
#include "app/Product.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDate>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>

#include <algorithm>

namespace splitrock {
namespace {

const QString Part = QStringLiteral("part");
const QString Starts = QStringLiteral("starts");
// The suite's Search, where it is installed (Tettegouche, on its own bus name).
const QString Search = QStringLiteral("io.github.carlsonjm.Tettegouche");

bool searchHere()
{
    const QDBusConnection bus = QDBusConnection::sessionBus();
    return bus.isConnected() && bus.interface()->isServiceRegistered(Search);
}

struct Kind {
    QString id;
    QString title;
    QString detail;
    // Said of the look: "Looking at" these words.
    QString looking;
    // What people type for it.
    QString words;
    // Whether the page's first list has it. One that isn't opens from
    // elsewhere, as from the Health check.
    bool listed = true;
};

const QList<Kind> &kinds()
{
    static const QList<Kind> list{
        {QStringLiteral("sound"), QStringLiteral("Sound"), QStringLiteral("Nothing plays, or it is too quiet"), QStringLiteral("the sound"),
         QStringLiteral("sound audio speaker speakers volume mute muted hear quiet silent music loud microphone")},
        {QStringLiteral("network"), QStringLiteral("Wi-Fi and internet"), QStringLiteral("Won't connect, or keeps dropping"),
         QStringLiteral("Wi-Fi and the internet"),
         QStringLiteral("wifi wi-fi wireless internet network online offline connect connection web drops dropping router")},
        {QStringLiteral("bluetooth"), QStringLiteral("Bluetooth"), QStringLiteral("Headphones or a mouse won't connect"), QStringLiteral("Bluetooth"),
         QStringLiteral("bluetooth headphones earbuds mouse pair pairing headset")},
        {QStringLiteral("printing"), QStringLiteral("Printing"), QStringLiteral("Nothing comes out"), QStringLiteral("printing"),
         QStringLiteral("print printer printers printing prints")},
        {QStringLiteral("screens"), QStringLiteral("Screens"), QStringLiteral("One stays dark, or sits in the wrong place"), QStringLiteral("the screens"),
         QStringLiteral("screen screens monitor display dark black resolution external second blank hdmi tv")},
        {QStringLiteral("desktop"), QStringLiteral("Panels and windows"), QStringLiteral("Something froze, vanished or looks wrong"),
         QStringLiteral("panels and windows"),
         QStringLiteral("panel panels dock bar desktop frozen froze freeze stuck icons menu plasma window windows glitch vanished")},
        {QStringLiteral("cards"), QStringLiteral("Shuffle's cards"), QStringLiteral("Cards don't show, or don't move"), QStringLiteral("Shuffle's cards"),
         QStringLiteral("cards card stack spread workspace swipe shuffle")},
        {QStringLiteral("files"), QStringLiteral("Finding files"), QStringLiteral("Search misses files you have"), QStringLiteral("file search"),
         QStringLiteral("find finding files file index missing document documents")},
        {QStringLiteral("updates"), QStringLiteral("Updates and the clock"), QStringLiteral("Updates refuse, or the time is wrong"),
         QStringLiteral("updates and the clock"),
         QStringLiteral("updates updating upgrade clock time date signature signatures keyring pacman")},
        {QStringLiteral("apps"), QStringLiteral("Flathub apps"), QStringLiteral("One won't open, or lost its files"), QStringLiteral("your Flathub apps"),
         QStringLiteral("flathub flatpak flatpaks app apps")},
        {Part, QStringLiteral("One app or part"), QStringLiteral("It broke after an update"), QStringLiteral("what changed lately"),
         QStringLiteral("broke broken after update version downgrade older crash crashes crashing")},
        {Starts, QStringLiteral("What starts at sign-in"), QStringLiteral("Something is gone, but still tried"), QStringLiteral("what starts at sign-in"),
         QStringLiteral("startup autostart sign-in signin login"), false},
    };
    return list;
}

const Kind *kind(const QString &id)
{
    const auto it = std::find_if(kinds().cbegin(), kinds().cend(), [&id](const Kind &k) { return k.id == id; });
    return it == kinds().cend() ? nullptr : &*it;
}

// "yesterday", "on Tuesday", "on 24 December".
QString when(const QString &day)
{
    const QDate date = QDate::fromString(day, Qt::ISODate);
    const qint64 ago = date.daysTo(QDate::currentDate());
    if (!date.isValid() || ago < 0)
        return QStringLiteral("lately");
    if (ago == 0)
        return QStringLiteral("today");
    if (ago == 1)
        return QStringLiteral("yesterday");
    return QStringLiteral("on %1").arg(QLocale(QLocale::English).toString(date, ago < 7 ? QStringLiteral("dddd") : QStringLiteral("d MMMM")));
}

QString withoutStop(QString words)
{
    if (words.endsWith(QLatin1Char('.')))
        words.chop(1);
    return words;
}

// The app a package's launcher opens, or two notes for the sound.
void attemptForReal(const QString &area, const QString &package)
{
    if (area == QLatin1String("sound"))
        return PcCheck::playNotes();
    QProcess::startDetached(QStringLiteral("/bin/sh"),
                            {QStringLiteral("-c"),
                             QStringLiteral("desktop=$(pacman -Qlq -- \"$1\" 2>/dev/null | grep '^/usr/share/applications/.*\\.desktop$' | head -n 1)\n"
                                            "[ -n \"$desktop\" ] || exit 1\n"
                                            "id=$(basename \"$desktop\" .desktop)\n"
                                            "if command -v kstart >/dev/null 2>&1; then exec kstart --application \"$id\"; fi\n"
                                            "exec gtk-launch \"$id\""),
                             QStringLiteral("open"), package});
}

} // namespace

FixProblem::FixProblem(QObject *parent)
    : Chore(parent)
    , m_repairs(new Repairs(this))
    , m_shuffle(shuffleInstalled())
    , m_search(searchHere())
    , m_attempt(attemptForReal)
    , m_namesScript(launcherNamesScript())
{
}

bool FixProblem::busy() const
{
    return m_repairs->busy() || Chore::busy() || stage() == QLatin1String("reading") || stage() == QLatin1String("looking");
}

bool FixProblem::onlyLooking() const
{
    return stage() == QLatin1String("reading") || stage() == QLatin1String("looking");
}

void FixProblem::close()
{
    if (!canClose())
        return;
    ++m_turn;
    m_repairs->stopLooking();
    Chore::close();
}

QStringList FixProblem::areasFor(const QString &text)
{
    static const QRegularExpression between(QStringLiteral("[^a-z0-9'-]+"));
    const QStringList typed = text.toLower().split(between, Qt::SkipEmptyParts);
    QList<std::pair<int, QString>> found;
    for (const Kind &k : kinds()) {
        const QStringList words = k.words.split(QLatin1Char(' '));
        int hits = 0;
        for (const QString &word : typed) {
            if (word.size() > 2 && words.contains(word))
                ++hits;
        }
        if (hits > 0)
            found.append({hits, k.id});
    }
    std::stable_sort(found.begin(), found.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QStringList ids;
    for (const auto &[hits, id] : found)
        ids.append(id);
    return ids;
}

QString FixProblem::areaName(const QString &area)
{
    const Kind *k = kind(area);
    return k ? k->title : QString();
}

QVariantList FixProblem::areaList() const
{
    QVariantList list;
    for (const Kind &k : kinds()) {
        // Shuffle's cards are only where Shuffle is.
        if (!k.listed || (k.id == QLatin1String("cards") && !m_shuffle))
            continue;
        list.append(QVariantMap{{QStringLiteral("id"), k.id}, {QStringLiteral("title"), k.title}, {QStringLiteral("detail"), k.detail}});
    }
    return list;
}

QString FixProblem::nameOf(const QString &package) const
{
    const QString name = packageName(package, m_names);
    return name.isEmpty() ? package : name;
}

QVariantList FixProblem::partList() const
{
    QVariantList list;
    for (const Repairs::Changed &c : m_changed)
        list.append(QVariantMap{{QStringLiteral("package"), c.package},
                                {QStringLiteral("title"), nameOf(c.package)},
                                {QStringLiteral("detail"), QStringLiteral("%1 to %2, %3").arg(c.before, c.now, when(c.day))},
                                {QStringLiteral("icon"), m_icons.value(c.package)}});
    return list;
}

QString FixProblem::key(const Repairs::Offer &offer)
{
    return (QStringList{offer.repair} + offer.names).join(QLatin1Char(' '));
}

QVariantMap FixProblem::describe(const Repairs::Offer &offer) const
{
    const Repairs::Repair *r = Repairs::find(offer.repair);
    if (!r)
        return {};
    QString title = r->title;
    const QString name = r->area == Starts ? offer.names.value(0).section(QLatin1Char('.'), 0, -2) : nameOf(offer.names.value(0));
    // Both at once, so a name that holds a "%2" stays as it is.
    if (offer.names.size() > 1)
        title = title.arg(name, offer.names.at(1));
    else if (!offer.names.isEmpty())
        title = title.arg(name);
    // Where no restore point is ever taken, none is promised.
    const bool point = r->point && m_repairs->takesPoints();
    const bool none = r->point && !point;
    return {{QStringLiteral("key"), key(offer)},
            {QStringLiteral("title"), title},
            {QStringLiteral("does"), r->does},
            {QStringLiteral("back"), none ? QStringLiteral("This computer takes no restore points, so it can't be put back in one step.") : r->back},
            {QStringLiteral("oneWay"), r->oneWay || none},
            {QStringLiteral("password"), r->admin},
            {QStringLiteral("point"), point}};
}

// What fits and hasn't been tried. Of a part's earlier versions only the
// newest: each further back fits the rest of the system less.
QList<Repairs::Offer> FixProblem::left() const
{
    QList<Repairs::Offer> list;
    bool back = false;
    for (const Repairs::Offer &offer : m_look.offers) {
        if (m_tried.contains(key(offer)))
            continue;
        if (offer.repair == QLatin1String("package-back") && std::exchange(back, true))
            continue;
        list.append(offer);
    }
    // For one that broke in an update, the version before comes first.
    std::stable_partition(list.begin(), list.end(), [](const Repairs::Offer &o) { return o.repair == QLatin1String("package-back"); });
    return list;
}

QVariantMap FixProblem::repairMap() const
{
    return m_offer ? describe(*m_offer) : QVariantMap();
}

QVariantList FixProblem::otherList() const
{
    QVariantList list;
    for (const Repairs::Offer &offer : left()) {
        if (!m_offer || key(offer) != key(*m_offer))
            list.append(describe(offer));
    }
    return list;
}

QVariantList FixProblem::seenList() const
{
    QVariantList list;
    for (const Repairs::Seen &s : m_look.seen)
        list.append(QVariantMap{{QStringLiteral("id"), s.id}, {QStringLiteral("title"), s.title}, {QStringLiteral("detail"), s.detail}, {QStringLiteral("state"), s.state}});
    return list;
}

QString FixProblem::verdict() const
{
    if (stage() != QLatin1String("done"))
        return {};
    switch (m_outcome.verdict) {
    case Repairs::Verdict::Helped:
        return QStringLiteral("helped");
    case Repairs::Verdict::Partly:
        return QStringLiteral("partly");
    case Repairs::Verdict::DidntHelp:
        return QStringLiteral("no");
    case Repairs::Verdict::CantTell:
        return QStringLiteral("ask");
    case Repairs::Verdict::NotMade:
        break;
    }
    return QStringLiteral("stopped");
}

bool FixProblem::recorded() const
{
    return stage() == QLatin1String("done") && m_outcome.verdict != Repairs::Verdict::NotMade && (!m_outcome.change.isEmpty() || m_outcome.post >= 0);
}

QVariantMap FixProblem::attemptMap() const
{
    if (stage() != QLatin1String("done") || m_outcome.verdict == Repairs::Verdict::NotMade)
        return {};
    if (m_area == QLatin1String("sound"))
        return {{QStringLiteral("title"), QStringLiteral("Do you hear it?")},
                {QStringLiteral("detail"), QStringLiteral("Two short notes, on the speakers in use")},
                {QStringLiteral("button"), QStringLiteral("Play the notes")}};
    // A launcher named it, so there is something to open.
    if (m_area == Part && m_names.contains(m_package))
        return {{QStringLiteral("title"), QStringLiteral("Does it work now?")},
                {QStringLiteral("detail"), QStringLiteral("Open %1 and look").arg(nameOf(m_package))},
                {QStringLiteral("button"), QStringLiteral("Open %1").arg(nameOf(m_package))}};
    return {};
}

QString FixProblem::heading() const
{
    const QString at = stage();
    if (at == QLatin1String("home"))
        return QStringLiteral("What's gone wrong?");
    if (at == QLatin1String("reading"))
        return QStringLiteral("Looking at what changed lately");
    if (at == QLatin1String("parts"))
        return m_changed.isEmpty() ? QStringLiteral("No app changed lately that can go back alone") : QStringLiteral("Which one broke?");
    if (at == QLatin1String("looking"))
        return QStringLiteral("Looking at %1").arg(m_area == Part ? nameOf(m_package) : kind(m_area)->looking);
    if (at == QLatin1String("found")) {
        if (!m_look.whole)
            return QStringLiteral("This couldn't be looked at");
        if (!m_look.problems.isEmpty())
            return withoutStop(m_look.problems.first().words);
        if (m_area == Part) {
            for (const Repairs::Changed &c : m_changed) {
                if (c.package == m_package)
                    return QStringLiteral("%1 changed %2").arg(nameOf(c.package), when(c.day));
            }
            return nameOf(m_package);
        }
        return m_offer || m_look.facts.isEmpty() ? QStringLiteral("Nothing looks wrong from here") : withoutStop(m_look.facts.first());
    }
    if (at == QLatin1String("next"))
        return repairMap().value(QStringLiteral("title")).toString() + QLatin1Char('?');
    if (at == QLatin1String("running"))
        return repairMap().value(QStringLiteral("title")).toString();
    if (at == QLatin1String("undoing"))
        return QStringLiteral("Putting it back");
    if (at == QLatin1String("undone"))
        return m_said;
    if (at == QLatin1String("spent"))
        return QStringLiteral("There is nothing more to try here");
    if (at == QLatin1String("done"))
        return m_outcome.verdict == Repairs::Verdict::NotMade ? QStringLiteral("Nothing was changed") : withoutStop(m_outcome.said.section(QStringLiteral(". "), 0, 0));
    return {};
}

QString FixProblem::sub() const
{
    const QString at = stage();
    if (at == QLatin1String("home"))
        return QStringLiteral("Pick what is closest. %1 looks first, and changes nothing until you say so.").arg(productName());
    if (at == QLatin1String("reading") || at == QLatin1String("looking"))
        return QStringLiteral("It only reads; nothing changes.");
    if (at == QLatin1String("parts"))
        return m_changed.isEmpty() ? QStringLiteral("What changed lists everything that did, and a restore point takes it all back together.")
                                   : QStringLiteral("These changed in the last two weeks, and the version before of each is still here.");
    if (at == QLatin1String("found")) {
        if (!m_look.whole)
            return QStringLiteral("What answers for it didn't answer. Try again, or restart the computer.");
        QStringList words;
        for (qsizetype i = 1; i < m_look.problems.size(); ++i)
            words.append(m_look.problems.at(i).words);
        for (const Repairs::Problem &p : m_look.problems) {
            if (!p.advice.isEmpty())
                words.append(p.advice);
        }
        if (m_look.problems.isEmpty() && m_area != Part && m_offer)
            words.append(QStringLiteral("If something does to you, this is the gentlest one to try."));
        // What the look only mentions, but the headline and the tiles.
        for (const QString &fact : m_look.facts) {
            if (m_area != Part && withoutStop(fact) != heading())
                words.append(fact);
        }
        if (m_area == Part) {
            for (const Repairs::Changed &c : m_changed) {
                if (c.package == m_package)
                    words.append(QStringLiteral("From %1 to %2. The version before is still here.").arg(c.before, c.now));
            }
            if (words.isEmpty() && m_look.facts.size() > 1)
                words.append(m_look.facts.at(1));
            else if (words.isEmpty())
                words = m_look.facts;
        }
        return words.join(QLatin1Char(' '));
    }
    if (at == QLatin1String("next"))
        return m_tried.isEmpty() ? QStringLiteral("Nothing has changed yet.") : QStringLiteral("The next one to try. It isn't made until you say so.");
    if (at == QLatin1String("running"))
        return repairMap().value(QStringLiteral("password")).toBool() ? QStringLiteral("The system asks for your password first, in its own window.")
                                                                      : QStringLiteral("Then %1 looks again, to see if it helped.").arg(productName());
    if (at == QLatin1String("undone"))
        return QStringLiteral("Nothing else was changed.");
    if (at == QLatin1String("spent"))
        return QStringLiteral("Every repair for this has been tried. These go further.");
    if (at == QLatin1String("done"))
        // Nothing above it here says what "one" is.
        if (m_outcome.verdict == Repairs::Verdict::NotMade)
            return QString(m_outcome.said).replace(QStringLiteral("One is taken before"), QStringLiteral("A restore point is taken before"));
        return m_outcome.said.section(QStringLiteral(". "), 1);
    return {};
}

void FixProblem::check(const QString &asked)
{
    if (busy())
        return;
    ++m_turn;
    m_area.clear();
    m_package.clear();
    m_offer.reset();
    m_tried.clear();
    m_look = {};
    m_outcome = {};
    const QString words = asked.trimmed();
    // One part, by its package: "part:krita".
    if (words.startsWith(QLatin1String("part:"))) {
        const QString package = words.mid(5);
        m_area = Part;
        m_package = package;
        // What changed lately says when it did, and what it is called.
        return readParts([this, package] { lookAt(Part, package); });
    }
    const QStringList areas = kind(words) ? QStringList{words} : areasFor(words);
    if (!areas.isEmpty())
        return pick(areas.first());
    setStage(QStringLiteral("home"));
    Q_EMIT changed();
}

void FixProblem::home()
{
    if (!canClose())
        return;
    if (onlyLooking()) {
        ++m_turn;
        m_repairs->stopLooking();
        stopRunning(true);
        setStage(QStringLiteral("home"));
    }
    check();
}

void FixProblem::back()
{
    if (!canClose())
        return;
    // From one app, back to the list it was picked from.
    if (m_area != Part || m_package.isEmpty() || m_changed.isEmpty() || onlyLooking())
        return home();
    m_package.clear();
    m_offer.reset();
    m_look = {};
    setStage(QStringLiteral("parts"));
    Q_EMIT changed();
}

void FixProblem::say()
{
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(Search, QStringLiteral("/Launcher"), Search, QStringLiteral("toggleToType")));
    if (canClose())
        close();
}

void FixProblem::readParts(std::function<void()> then)
{
    const int turn = ++m_turn;
    setStage(QStringLiteral("reading"));
    const bool started = m_repairs->lookChanged([this, turn, then](const QList<Repairs::Changed> &changed) {
        if (turn != m_turn)
            return;
        m_changed = changed;
        QStringList packages;
        for (const Repairs::Changed &c : changed)
            packages.append(c.package);
        if (!m_package.isEmpty())
            packages.append(m_package);
        run(asPerson(QStringLiteral("printf '%s\\n' \"$@\" | ") + m_namesScript, packages), 30000,
            [this, turn, then](int, const QString &output) {
                if (turn != m_turn)
                    return;
                const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
                m_names = readLauncherNames(lines);
                m_icons = readLauncherIcons(lines);
                then();
            },
            {}, AtTimeLimit::WholeGroup);
    });
    if (!started)
        setStage(QStringLiteral("home"));
}

void FixProblem::pick(const QString &area)
{
    if (busy() || !kind(area) || (area == QLatin1String("cards") && !m_shuffle))
        return;
    m_tried.clear();
    m_offer.reset();
    if (area != Part)
        return lookAt(area, {});
    m_area = Part;
    m_package.clear();
    readParts([this] {
        setStage(QStringLiteral("parts"));
        Q_EMIT changed();
    });
}

void FixProblem::pickPart(const QString &package)
{
    if (busy())
        return;
    m_tried.clear();
    lookAt(Part, package);
}

void FixProblem::lookAt(const QString &area, const QString &package)
{
    const int turn = ++m_turn;
    m_area = area;
    m_package = package;
    m_look = {};
    m_offer.reset();
    const bool started = m_repairs->look(area,
                                         [this, turn](const Repairs::Look &look) {
                                             if (turn != m_turn)
                                                 return;
                                             m_look = look;
                                             const QList<Repairs::Offer> fits = left();
                                             if (!fits.isEmpty())
                                                 m_offer = fits.first();
                                             setStage(QStringLiteral("found"));
                                             Q_EMIT changed();
                                         },
                                         package);
    setStage(started ? QStringLiteral("looking") : QStringLiteral("home"));
    Q_EMIT changed();
}

void FixProblem::choose(const QString &wanted)
{
    if (busy())
        return;
    for (const Repairs::Offer &offer : left()) {
        if (key(offer) != wanted)
            continue;
        m_offer = offer;
        setStage(QStringLiteral("next"));
        Q_EMIT changed();
        return;
    }
}

void FixProblem::make(bool without)
{
    const bool asked = stage() == QLatin1String("found") || stage() == QLatin1String("next") || (without && noPoint());
    if (busy() || !asked || !m_offer)
        return;
    const Repairs::Repair *r = Repairs::find(m_offer->repair);
    QString why;
    const bool started = m_repairs->make(
        m_offer->repair, m_offer->names,
        [this](const Repairs::Outcome &outcome) {
            m_outcome = outcome;
            if (outcome.verdict != Repairs::Verdict::NotMade)
                m_tried.append(key(*m_offer));
            if (outcome.after.whole)
                m_look = outcome.after;
            else if (outcome.before.whole)
                m_look = outcome.before;
            setStage(QStringLiteral("done"));
            Q_EMIT changed();
        },
        &why, r && r->point && (without || !m_repairs->takesPoints()));
    if (!started) {
        m_outcome = {};
        m_outcome.said = why;
        setStage(QStringLiteral("done"));
    } else {
        setStage(QStringLiteral("running"));
    }
    Q_EMIT changed();
}

void FixProblem::undo()
{
    if (busy() || !canUndo())
        return;
    const bool started = m_repairs->putBack(m_outcome, [this](bool, const QString &said) {
        m_said = withoutStop(said);
        setStage(QStringLiteral("undone"));
        Q_EMIT changed();
    });
    if (started)
        setStage(QStringLiteral("undoing"));
    Q_EMIT changed();
}

void FixProblem::giveUp()
{
    if (busy())
        return;
    setStage(QStringLiteral("spent"));
    Q_EMIT changed();
}

void FixProblem::tryIt()
{
    if (!attemptMap().isEmpty())
        m_attempt(m_area, m_package);
}

} // namespace splitrock
