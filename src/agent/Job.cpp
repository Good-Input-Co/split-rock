// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/Job.h"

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
                                               {QStringLiteral("notes_create"), QStringLiteral("note")},
                                               {QStringLiteral("layouts_open"), QStringLiteral("open")},
                                               {QStringLiteral("helper_open"), QStringLiteral("window")}};
    return kinds.value(tool);
}

} // namespace

Job::Job(Mind *mind, Sight *sight, Hands *hands, QObject *parent)
    : QObject(parent)
    , m_hands(hands)
    , m_loop(mind, sight)
{
    m_limit.setSingleShot(true);
    m_limit.setInterval(PlanMinutes * 60 * 1000);
    // A plan nobody answered is a no.
    connect(&m_limit, &QTimer::timeout, this, [this] { no(m_current, m_token); });
    connect(&m_loop, &Loop::looked, this, [this](const QString &what) { Q_EMIT looked(m_current, what); });
    connect(&m_loop, &Loop::planned, this, &Job::show);
    connect(&m_loop, &Loop::ended, this, [this](const QString &outcome, const QString &words) {
        const uint id = std::exchange(m_current, 0);
        m_token.clear();
        m_plan.clear();
        m_limit.stop();
        Q_EMIT ended(id, {{QStringLiteral("outcome"), outcome},
                          {QStringLiteral("text"), words},
                          {QStringLiteral("changes"), m_loop.changes()},
                          {QStringLiteral("besides"), m_loop.besides()},
                          // Core's own word on it, whatever the text says.
                          {QStringLiteral("changed"), m_loop.changed()},
                          {QStringLiteral("canPutBack"), !m_changes.value(id).isEmpty()}});
    });
}

bool Job::start(uint id, const QString &ask, const QString &through)
{
    if (busy() || id == 0)
        return false;
    m_current = id;
    m_ask = ask;
    m_through = through;
    m_stopping = false;
    m_loop.start(ask);
    return true;
}

void Job::show(const QList<Step> &steps)
{
    m_plan = steps;
    m_made.clear();
    m_token = newToken();
    m_limit.start();
    QVariantList shown;
    for (const Step &step : steps) {
        QVariantMap row{{QStringLiteral("words"), Loop::inWords(step)}, {QStringLiteral("kind"), kindOf(step.tool)}};
        if (const QStringList names = step.hold.value(QStringLiteral("names")).toStringList(); !names.isEmpty())
            row.insert(QStringLiteral("names"), names);
        shown.append(row);
    }
    Q_EMIT planned(m_current, {{QStringLiteral("token"), m_token}, {QStringLiteral("steps"), shown}});
}

bool Job::yes(uint id, const QString &plan)
{
    if (id == 0 || id != m_current || m_making || plan.isEmpty() || plan != m_token)
        return false;
    // The token is spent before anything is made.
    m_token.clear();
    m_limit.stop();
    m_making = true;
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
        m_loop.answer(true, made);
        if (m_stopping)
            m_loop.stop();
        return;
    }
    const auto went = [this, at](const Made &how) {
        m_made.append(how);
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
    m_hands->make(step, m_ask, went);
}

void Job::stop(uint id)
{
    if (id == 0 || id != m_current)
        return;
    m_stopping = true;
    if (m_making)
        return;
    m_token.clear();
    m_loop.stop();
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
