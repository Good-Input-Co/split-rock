// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/Job.h"

#include "app/NeverWritten.h"

#include <QRandomGenerator>

#include <algorithm>
#include <utility>

namespace splitrock::agent {

namespace {

QString newToken()
{
    QByteArray bytes(16, Qt::Uninitialized);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(bytes.data()), bytes.size() / 4);
    return QString::fromLatin1(bytes.toHex());
}

QString kindOf(const QString &tool)
{
    static const QHash<QString, QString> kinds{{QStringLiteral("settings_change"), QStringLiteral("change")},
                                               {QStringLiteral("files_move"), QStringLiteral("change")},
                                               {QStringLiteral("history_put_back"), QStringLiteral("back")},
                                               {QStringLiteral("repair_make"), QStringLiteral("repair")},
                                               {QStringLiteral("notes_create"), QStringLiteral("note")},
                                               {QStringLiteral("layouts_open"), QStringLiteral("open")},
                                               {QStringLiteral("helper_open"), QStringLiteral("window")}};
    return kinds.value(tool);
}

} // namespace

Job::Job(Mind *mind, Sight *sight, Hands *hands, QObject *parent)
    : QObject(parent)
    , m_sight(sight)
    , m_hands(hands)
    , m_loop(mind, sight)
{
    m_limit.setSingleShot(true);
    m_limit.setInterval(PlanMinutes * 60 * 1000);
    connect(&m_limit, &QTimer::timeout, this, [this] {
        // A plan nobody answered is a no. One that is kept waits for them
        // without holding the engine, and is worked out again when they come.
        if (m_keeping)
            setDown(QStringLiteral("This plan has waited a while. Core looks again before it does anything."));
        else
            no(m_current, m_token);
    });
    connect(&m_loop, &Loop::looked, this, [this](const QString &what) {
        if (!m_kept.looks.contains(what)) {
            m_kept.looks.append(what);
            save();
        }
        Q_EMIT looked(m_current, what);
    });
    connect(&m_loop, &Loop::planned, this, &Job::show);
    connect(&m_loop, &Loop::ended, this, [this](const QString &outcome, const QString &words) {
        if (m_loop.cutOff() && m_keeping && !m_stopping) {
            // The engine went, as it does when the computer is shut down with
            // a job under way.
            setDown(QStringLiteral("The model stopped before this was finished. Core can pick it up from here."));
            return;
        }
        const uint id = std::exchange(m_current, 0);
        const QVariantMap result{{QStringLiteral("outcome"), outcome},
                                 {QStringLiteral("text"), words},
                                 {QStringLiteral("changes"), m_loop.changes()},
                                 {QStringLiteral("besides"), m_loop.besides()},
                                 // Core's own word on it, whatever the text says.
                                 {QStringLiteral("changed"), m_loop.changed()},
                                 {QStringLiteral("canPutBack"), !m_changes.value(id).isEmpty()}};
        const bool held = m_keeping && m_left;
        if (held) {
            m_kept.state = QStringLiteral("ended");
            m_kept.result = result;
            // An answer can hold what a note does.
            if (!neverWrittenReason(words).isEmpty())
                m_kept.result.insert(QStringLiteral("text"), QStringLiteral("The answer has what looks like a password or a code in it, and those are never written down. Ask again to see it."));
            save();
        } else if (m_keeping) {
            m_store->drop(m_kept.key);
        }
        letGo();
        Q_EMIT ended(id, result);
        if (held)
            Q_EMIT waiting(outcome);
    });
}

void Job::letGo()
{
    ++m_round;
    m_current = 0;
    m_token.clear();
    m_plan.clear();
    m_made.clear();
    m_limit.stop();
    m_checking = m_pickedUp = m_keeping = m_left = false;
    m_kept = {};
    m_keptFor = 0;
    m_from = 0;
}

void Job::save()
{
    if (m_keeping)
        m_store->save(m_kept);
}

void Job::prepare(uint id, const QString &ask, const QString &through)
{
    m_kept = {};
    m_kept.key = KeptJobs::newKey();
    m_kept.words = ask;
    m_keptFor = id;
    m_from = 0;
    m_left = false;
    // Only what the person asked in their own window, and never words that
    // hold a password or a key.
    m_keeping = m_store && through.isEmpty() && neverWrittenReason(ask).isEmpty() && m_store->save(m_kept);
}

void Job::forget()
{
    if (m_keeping)
        m_store->drop(m_kept.key);
    letGo();
}

void Job::neverBegan(uint id)
{
    if (id != m_keptFor || m_current != 0)
        return;
    if (!m_keeping || !m_left) {
        forget();
        return;
    }
    letGo();
    Q_EMIT waiting(QStringLiteral("set_down"));
}

bool Job::start(uint id, const QString &ask, const QString &through, const Talk &talk)
{
    if (busy() || id == 0)
        return false;
    if (m_keptFor != id)
        prepare(id, ask, through);
    m_current = id;
    m_ask = ask;
    m_through = through;
    m_stopping = false;
    m_loop.start(ask, talk);
    return true;
}

std::optional<Talk::Exchange> Job::setAside(uint id)
{
    // What is left of a job that was cut off is answered yes or no: some of it
    // may be made already.
    if (id == 0 || id != m_current || m_token.isEmpty() || m_making || m_pickedUp)
        return std::nullopt;
    const Talk::Exchange told{m_ask, m_loop.found(), m_loop.note(), m_loop.shownCalls()};
    m_loop.setDown(true);
    forget();
    return told;
}

bool Job::heard(uint id, const QString &words)
{
    if (id == 0 || id != m_current || m_token.isEmpty() || m_making || m_pickedUp)
        return false;
    const Reply reply = replyIn(words);
    if (reply == Reply::Neither)
        return false;
    // After the caller has its number.
    QMetaObject::invokeMethod(this, [this, id, reply, token = m_token] {
        if (id != m_current || token != m_token || m_making)
            return;
        if (reply == Reply::Leaves)
            no(id, token);
        else
            present(QStringLiteral("Tap Do it, and I will."));
    }, Qt::QueuedConnection);
    return true;
}

QVariantMap Job::row(const KeptStep &step)
{
    QVariantMap row{{QStringLiteral("words"), Loop::inWords(step.step)}, {QStringLiteral("kind"), kindOf(step.step.tool)}};
    if (const QStringList names = step.step.hold.value(QStringLiteral("names")).toStringList(); !names.isEmpty())
        row.insert(QStringLiteral("names"), names);
    if (step.step.hold.value(QStringLiteral("changed")).toBool())
        row.insert(QStringLiteral("changed"), true);
    if (step.settled()) {
        row.insert(QStringLiteral("went"), step.made.went);
        row.insert(QStringLiteral("says"), step.made.says);
    }
    return row;
}

void Job::show(const QList<Step> &steps)
{
    m_plan = steps;
    m_from = m_kept.steps.size();
    for (const Step &step : steps)
        m_kept.steps.append({step, {}, false, {}});
    m_kept.agreed = false;
    present();
}

void Job::present(const QString &says)
{
    m_kept.state = QStringLiteral("plan");
    save();
    if (m_left) {
        // Nobody is there to read it. It is worked out again when they come.
        setDown({});
        Q_EMIT waiting(QStringLiteral("plan"));
        return;
    }
    m_made.clear();
    m_token = newToken();
    m_limit.start();
    QVariantList before, shown;
    for (qsizetype i = 0; i < m_kept.steps.size(); ++i)
        (i < m_from ? before : shown).append(row(m_kept.steps.at(i)));
    QVariantMap plan{{QStringLiteral("token"), m_token}, {QStringLiteral("steps"), shown}, {QStringLiteral("kept"), m_keeping}};
    if (const QString words = m_pickedUp ? QString() : says.isEmpty() ? m_loop.found() : says; !words.isEmpty())
        plan.insert(QStringLiteral("found"), words);
    if (m_pickedUp) {
        // One the person had only closed the window on, unanswered, is the
        // plan it was.
        plan.insert(QStringLiteral("cutOff"), m_kept.agreed || m_from > 0 || !leftSome());
        plan.insert(QStringLiteral("before"), before);
    }
    Q_EMIT planned(m_current, plan);
}

bool Job::yes(uint id, const QString &plan)
{
    if (id == 0 || id != m_current || m_making || plan.isEmpty() || plan != m_token)
        return false;
    // The token is spent before anything is made.
    m_token.clear();
    m_limit.stop();
    m_making = true;
    m_kept.state = QStringLiteral("making");
    m_kept.agreed = true;
    save();
    makeNext();
    return true;
}

bool Job::no(uint id, const QString &plan)
{
    if (id == 0 || id != m_current || m_making || plan.isEmpty() || plan != m_token)
        return false;
    m_token.clear();
    m_limit.stop();
    m_plan.clear();
    const bool rest = leftSome();
    m_kept.steps.resize(m_from);
    m_kept.state = QStringLiteral("looking");
    if (m_pickedUp) {
        m_loop.leave(m_ask, settled(), rest ? QStringLiteral("cannot") : QStringLiteral("done"));
        return true;
    }
    save();
    m_loop.answer(false, {});
    return true;
}

bool Job::countsOn(const Step &step, const Step &before)
{
    if (step.tool != QLatin1String("files_move") || before.tool != QLatin1String("files_move"))
        return false;
    const auto folder = [](const Step &s, const char *which) {
        QString name = s.args.value(QLatin1String(which)).toString().trimmed();
        if (name.startsWith(QLatin1String("~/")))
            name = name.mid(2);
        while (name.endsWith(QLatin1Char('/')))
            name.chop(1);
        return name.toLower();
    };
    return folder(step, "from") == folder(before, "to");
}

void Job::makeNext()
{
    const int at = int(m_made.size());
    if (at >= m_plan.size()) {
        m_making = false;
        const QList<Made> made = std::exchange(m_made, {});
        m_plan.clear();
        m_kept.state = QStringLiteral("looking");
        save();
        if (std::exchange(m_pickedUp, false)) {
            // The model that made this plan is long gone. A new one is told
            // what is settled, and sees whether anything the person asked for
            // is still to do.
            if (m_stopping)
                m_loop.leave(m_ask, settled(), QStringLiteral("stopped"));
            else
                m_loop.resume(m_ask, settled());
            return;
        }
        m_loop.answer(true, made);
        if (m_stopping)
            m_loop.stop();
        return;
    }
    const auto went = [this, at](const Made &how) {
        m_made.append(how);
        m_kept.steps[m_from + at].made = how;
        save();
        if (!how.change.isEmpty())
            m_changes[m_current].append(how.change);
        Q_EMIT made(m_current, at, {{QStringLiteral("went"), how.went}, {QStringLiteral("says"), how.says}});
        QMetaObject::invokeMethod(this, &Job::makeNext, Qt::QueuedConnection);
    };
    Step step = m_plan.at(at);
    if (!m_through.isEmpty())
        step.hold.insert(QStringLiteral("through"), m_through);
    if (m_stopping) {
        went({QStringLiteral("skipped"), QStringLiteral("You stopped it first."), {}});
        return;
    }
    // One step that fails doesn't keep the others from being made, unless they
    // count on it.
    for (int i = 0; i < at; ++i) {
        if (m_made.at(i).went != QLatin1String("done") && countsOn(step, m_plan.at(i))) {
            went({QStringLiteral("skipped"), QStringLiteral("An earlier step it counts on wasn't made."), {}});
            return;
        }
    }
    Q_EMIT making(m_current, at);
    // Written down as begun before it is, and what is about to run just
    // before it does, or it isn't made: after a cut, that is all there is to
    // tell a step that was made from one that wasn't.
    KeptStep &kept = m_kept.steps[m_from + at];
    kept.begun = true;
    if (m_keeping && !m_store->save(m_kept)) {
        went({QStringLiteral("failed"), QStringLiteral("It couldn't be written down first, so it wasn't made."), {}});
        return;
    }
    m_hands->make(step, m_ask, [this, at](const QString &ref) {
        m_kept.steps[m_from + at].ref = ref;
        return !m_keeping || m_store->save(m_kept);
    }, went);
}

void Job::stop(uint id)
{
    if (id == 0 || id != m_current)
        return;
    m_stopping = true;
    if (m_making)
        return;
    m_token.clear();
    if (m_pickedUp) {
        ++m_round;
        m_checking = false;
        m_limit.stop();
        m_loop.leave(m_ask, settled(), QStringLiteral("stopped"));
        return;
    }
    m_loop.stop();
}

void Job::leave(uint id)
{
    if (!keeps(id)) {
        stop(id);
        return;
    }
    m_left = true;
    // A plan waits for the person without holding the engine. Anything else
    // goes on until there is something to tell them.
    if (id == m_current && !m_making && (m_checking || !m_token.isEmpty()))
        setDown({});
}

void Job::setDown(const QString &why)
{
    const uint id = m_current;
    const bool told = m_left && !why.isEmpty();
    save();
    m_loop.setDown();
    letGo();
    Q_EMIT ended(id, {{QStringLiteral("outcome"), QStringLiteral("set_down")},
                      {QStringLiteral("text"), why},
                      {QStringLiteral("changed"), !m_changes.value(id).isEmpty()},
                      {QStringLiteral("canPutBack"), false}});
    if (told)
        Q_EMIT waiting(QStringLiteral("set_down"));
}

Job::Settled Job::settled() const
{
    Settled all;
    for (const KeptStep &s : m_kept.steps) {
        if (s.settled())
            all.append({s.step, s.made});
        else if (!s.ref.isEmpty())
            all.append({s.step, {QStringLiteral("unsure"), QStringLiteral("It was cut off, and it wasn't looked at since. What changed has it if it was made."), {}}});
    }
    return all;
}

bool Job::pickUp(uint id, const Kept &kept)
{
    if (busy() || id == 0 || !m_store)
        return false;
    letGo();
    m_current = m_keptFor = id;
    m_kept = kept;
    m_keeping = m_pickedUp = m_checking = true;
    m_stopping = false;
    m_ask = kept.words;
    m_through.clear();
    recall(id, kept);
    QMetaObject::invokeMethod(this, [this, round = m_round] {
        if (round == m_round)
            checkNext(0);
    }, Qt::QueuedConnection);
    return true;
}

void Job::recall(uint id, const Kept &kept)
{
    for (const KeptStep &s : kept.steps) {
        if (!s.made.change.isEmpty())
            m_changes[id].append(s.made.change);
    }
}

void Job::checkNext(qsizetype at)
{
    while (at < m_kept.steps.size() && m_kept.steps.at(at).settled())
        ++at;
    if (at >= m_kept.steps.size()) {
        showLeft();
        return;
    }
    const int round = m_round;
    const auto next = [this, round](qsizetype to) {
        save();
        QMetaObject::invokeMethod(this, [this, round, to] {
            if (round == m_round)
                checkNext(to);
        }, Qt::QueuedConnection);
    };
    const KeptStep step = m_kept.steps.at(at);
    if (step.begun && !step.ref.isEmpty()) {
        // It ran, or was about to. What is there now says which.
        m_hands->settle(step.step, step.ref, [this, round, at, next](const Made &how) {
            if (round != m_round)
                return;
            KeptStep &s = m_kept.steps[at];
            if (how.went.isEmpty()) {
                s.begun = false;
                s.ref.clear();
            } else if (how.went == QLatin1String("partly")) {
                // What is made stays made, and the rest is a step of its own.
                const KeptStep rest{s.step, {}, false, {}};
                s.made = {QStringLiteral("done"), how.says, how.change};
                m_kept.steps.insert(at + 1, rest);
            } else {
                s.made = how;
            }
            if (!how.change.isEmpty())
                m_changes[m_current].append(how.change);
            next(at);
        });
        return;
    }
    // Never made. It is worked out again as things are now, and the person is
    // asked about that.
    m_sight->would(step.step.tool, step.step.args, [this, round, at, next, was = step.step](const Sight::Would &would) {
        if (round != m_round)
            return;
        KeptStep &s = m_kept.steps[at];
        s.begun = false;
        if (!would.already.isEmpty()) {
            s.made = {QStringLiteral("done"), QStringLiteral("It was already so by then."), {}};
        } else if (!would.refused.isEmpty()) {
            s.made = {QStringLiteral("failed"), QStringLiteral("It no longer fits how things are now, so it was left alone."), {}};
        } else {
            s.step = {was.tool, was.args, would.step.words, would.step.hold};
            const auto seen = [](const Step &each) { return each.hold.value(QStringLiteral("seen")).toString(); };
            if (was.hold.value(QStringLiteral("changed")).toBool() || (m_kept.agreed && (s.step.words != was.words || seen(s.step) != seen(was))))
                s.step.hold.insert(QStringLiteral("changed"), true);
        }
        next(at + 1);
    });
}

void Job::showLeft()
{
    m_checking = false;
    const auto left = std::stable_partition(m_kept.steps.begin(), m_kept.steps.end(), [](const KeptStep &s) { return s.settled(); });
    m_from = left - m_kept.steps.begin();
    m_plan.clear();
    for (auto it = left; it != m_kept.steps.end(); ++it)
        m_plan.append(it->step);
    present();
}

QString Job::startOver(uint id, const QString &plan)
{
    if (id == 0 || id != m_current || plan.isEmpty() || plan != m_token || !m_pickedUp || !m_kept.steps.isEmpty())
        return {};
    const QString words = m_ask;
    forget();
    return words;
}

QVariantMap Job::snapshot() const
{
    QVariantList before, steps;
    for (qsizetype i = 0; i < m_kept.steps.size(); ++i) {
        const KeptStep &s = m_kept.steps.at(i);
        QVariantMap shown = row(s);
        if (m_making && s.begun && !s.settled())
            shown.insert(QStringLiteral("went"), QStringLiteral("making"));
        (i < m_from ? before : steps).append(shown);
    }
    return {{QStringLiteral("words"), m_kept.words},
            {QStringLiteral("looks"), m_kept.looks},
            {QStringLiteral("state"), m_making ? QStringLiteral("making") : m_current == 0 ? QStringLiteral("starting") : QStringLiteral("looking")},
            {QStringLiteral("before"), before},
            {QStringLiteral("steps"), steps}};
}

bool Job::putBack(uint id)
{
    if (busy() || m_changes.value(id).isEmpty())
        return false;
    m_puttingBack = true;
    putNextBack(id, int(m_changes.value(id).size()), {}, {});
    return true;
}

void Job::putNextBack(uint id, int left, const QStringList &kept, const QStringList &problems)
{
    if (left == 0) {
        m_puttingBack = false;
        // What couldn't be put back can be tried again.
        m_changes.insert(id, kept);
        Q_EMIT putBackEnded(id, {{QStringLiteral("ok"), problems.isEmpty()},
                                 {QStringLiteral("text"), problems.isEmpty() ? QStringLiteral("Put back as it was.") : problems.join(QLatin1Char('\n'))}});
        return;
    }
    const QString change = m_changes.value(id).at(left - 1);
    m_hands->putBack(change, [this, id, left, kept, problems, change](const QString &why) {
        QMetaObject::invokeMethod(this, [=, this] {
            putNextBack(id, left - 1, why.isEmpty() ? kept : QStringList{change} + kept, why.isEmpty() ? problems : problems + QStringList{why});
        }, Qt::QueuedConnection);
    });
}

} // namespace splitrock::agent
