// SPDX-License-Identifier: GPL-2.0-or-later
#include "app/Helpers.h"

#include "app/ChangeRunner.h"
#include "app/Notebook.h"
#include "app/Product.h"

#include <QDate>
#include <QDebug>

#include <algorithm>

namespace splitrock {

Helpers::Helpers(const QString &store, QObject *parent)
    : QObject(parent)
{
    m_runner = new ChangeRunner(store.isEmpty() ? ChangeRunner::defaultStore() : store, this);
    m_update = new SystemUpdate(this);
    addChore(QStringLiteral("update"), m_update);
    m_space = new SpaceCleanup(this);
    addChore(QStringLiteral("space"), m_space);
    m_install = new AppInstall(this);
    addChore(QStringLiteral("install"), m_install);
    m_restore = new RestorePoints(this);
    addChore(QStringLiteral("restore"), m_restore);
    m_health = new HealthCheck(this);
    addChore(QStringLiteral("health"), m_health);
    m_fix = new FixProblem(this);
    addChore(QStringLiteral("fix"), m_fix);
    // Its changes go in the same record as every other card's, and it writes
    // down each repair as it is made. Mending apps reads all of them, so it
    // has longer than one change of a setting.
    auto *mending = new ChangeRunner(store.isEmpty() ? ChangeRunner::defaultStore() : store, this);
    mending->setTimeLimit(20 * 60 * 1000);
    m_fix->repairs()->setRunner(mending);
    writesDown(m_fix->repairs());
    m_health->setTurnOff([this](const QString &entry, const std::function<void(bool, const QString &)> &done) {
        QString why;
        const auto made = [done](const Repairs::Outcome &outcome) {
            done(outcome.verdict != Repairs::Verdict::NotMade && outcome.verdict != Repairs::Verdict::DidntHelp, outcome.said);
        };
        if (!m_fix->repairs()->make(QString(HealthCheck::StartOff), {entry}, made, &why))
            done(false, why);
    });
    connect(mending, &ChangeRunner::made, this, &Helpers::changesChanged);
    connect(mending, &ChangeRunner::undone, this, &Helpers::changesChanged);
    m_protector = new ProtectorHelper(this);
    addChore(QStringLiteral("protector"), m_protector);
    m_pc = new PcCheck(this);
    addChore(QStringLiteral("pc"), m_pc);
    m_report = new ProblemReport(this);
    addChore(QStringLiteral("report"), m_report);
    m_tidy = new TidyUp(this);
    addChore(QStringLiteral("tidy"), m_tidy);
    m_bring = new BringOver(this);
    addChore(QStringLiteral("bring"), m_bring);
    m_backup = new Backup(this);
    addChore(QStringLiteral("backup"), m_backup);
    m_recent = new RecentChanges(this);
    m_recent->setRecords([this] { return m_runner->records(); });
    addChore(QStringLiteral("changes"), m_recent);
    connect(m_runner, &ChangeRunner::undone, this, [this](const ChangeRunner::Record &record) {
        const bool ok = record.status == QLatin1String("undone");
        if (m_notebook)
            m_notebook->markChange(record.id, ok ? QStringLiteral("Undone %1").arg(QDate::currentDate().toString(Qt::ISODate))
                                                 : QStringLiteral("Undo failed"));
        Q_EMIT changesChanged();
        m_recent->refreshOwn();
    });
    connect(m_runner, &ChangeRunner::made, this, [this](const ChangeRunner::Record &record) {
        const bool ok = record.status == QLatin1String("done");
        if (m_notebook)
            m_notebook->markChange(record.id, ok ? QStringLiteral("Done") : QStringLiteral("Failed"));
        Q_EMIT changesChanged();
        m_recent->putBackDone(record);
        m_install->changeMade(record.id, record.output);
    });
    // Clearing what a gone browser left is a change to the person's own
    // files, with its Undo.
    m_install->setMakeChange([this](const ChangeProposal &change) {
        const QString id = m_runner->make(change, [this](const ChangeRunner::Record &record) {
            if (!m_notebook)
                return true;
            return m_notebook->recordChange(record.id, record.proposal.title, QStringLiteral("Asked for on a card of %1's own").arg(productName()),
                                            QStringLiteral("Press Undo in What changed"), QStringLiteral("Making"));
        });
        if (!id.isEmpty())
            Q_EMIT changesChanged();
        return id;
    });
}

Helpers::~Helpers() = default;

void Helpers::addChore(const QString &name, Chore *chore)
{
    m_chores.append({name, chore});
    connect(chore, &Chore::changed, this, &Helpers::choreChanged);
    writesDown(chore);
}

void Helpers::writesDown(Chore *chore)
{
    // Written down, with how to undo it, before the Helper changes anything.
    chore->setWriteDown([this](const QString &id, const QString &title, const QString &undo, QString *error) {
        if (!m_notebook)
            return true;
        return m_notebook->recordChange(id, title, QStringLiteral("Asked for on a card of %1's own").arg(productName()),
                                        undo, QStringLiteral("Making"), error);
    });
    // How it went, in the notebook beside what was written down.
    chore->setReport([this](const QString &id, bool ok, const QString &, const QString &) {
        if (m_notebook && !id.isEmpty())
            m_notebook->markChange(id, ok ? QStringLiteral("Done") : QStringLiteral("Failed"));
    });
}

QString Helpers::chore() const
{
    // The busy one first: it can't be closed, so it is the one shown.
    for (const auto &[name, chore] : m_chores) {
        if (chore->busy() && !chore->stage().isEmpty())
            return name;
    }
    for (const auto &[name, chore] : m_chores) {
        if (!chore->stage().isEmpty())
            return name;
    }
    return QString();
}

bool Helpers::choreBusy() const
{
    return std::any_of(m_chores.cbegin(), m_chores.cend(), [](const auto &c) { return c.second->busy(); });
}

bool Helpers::changing() const
{
    return m_runner->busy();
}

bool Helpers::turnOff(const QString &entry)
{
    if (!openChore(QStringLiteral("health")))
        return false;
    m_health->thenTurnOff(entry);
    return true;
}

bool Helpers::openChore(const QString &asked, const QString &query)
{
    // Removing one app by its desktop file id, Your apps and adding the app
    // store are Install an app's to do.
    const bool uninstall = asked == QLatin1String("uninstall");
    const bool yours = asked == QLatin1String("apps");
    const bool store = asked == QLatin1String("appstore");
    const QString name = uninstall || yours || store ? QStringLiteral("install") : asked;
    const auto found = std::find_if(m_chores.cbegin(), m_chores.cend(), [&name](const auto &c) { return c.first == name; });
    if (found == m_chores.cend())
        return false;
    // Never two at once: what one changes, the other may be looking at.
    if (m_runner->busy())
        return false;
    for (const auto &[other, chore] : m_chores) {
        if (other != name && !chore->canClose())
            return false;
    }
    if (found->second->busy())
        return true;
    for (const auto &[other, chore] : m_chores) {
        if (other != name)
            chore->close();
    }
    if (name == QLatin1String("update"))
        m_update->check();
    else if (name == QLatin1String("space"))
        m_space->check();
    else if (uninstall)
        m_install->removeApp(query);
    else if (yours)
        m_install->listYours();
    else if (store)
        m_install->askStore();
    else if (name == QLatin1String("install"))
        query.isEmpty() ? m_install->ask() : m_install->search(query);
    else if (name == QLatin1String("restore"))
        m_restore->check();
    else if (name == QLatin1String("health"))
        m_health->check();
    else if (name == QLatin1String("fix"))
        m_fix->check(query);
    else if (name == QLatin1String("protector"))
        m_protector->check();
    else if (name == QLatin1String("pc"))
        m_pc->check();
    else if (name == QLatin1String("report"))
        m_report->check();
    else if (name == QLatin1String("changes"))
        m_recent->checkAt(query);
    else if (name == QLatin1String("tidy"))
        m_tidy->check();
    else if (name == QLatin1String("bring"))
        m_bring->check();
    else if (name == QLatin1String("backup"))
        m_backup->check();
    return true;
}

bool Helpers::undoChange(const QString &id)
{
    QString error;
    if (m_recent->undoLosesNewer(id))
        error = RecentChanges::undoLosesNewerWords();
    if (!error.isEmpty() || !m_runner->undo(id, &error)) {
        qWarning().noquote() << QStringLiteral("%1: couldn't undo %2: %3").arg(productName(), id, error);
        return false;
    }
    Q_EMIT changesChanged();
    return true;
}

bool Helpers::putBack(const QString &id)
{
    if (choreBusy() || m_runner->busy())
        return false;
    if (!m_recent->putBack(id))
        return false;
    // Read afresh, so Undo brings back what the setting is now.
    const std::optional<ChangeProposal> change = m_recent->putBackAll({id});
    if (!change)
        return false;
    const QString made = m_runner->make(*change, [this](const ChangeRunner::Record &record) {
        if (!m_notebook)
            return true;
        return m_notebook->recordChange(record.id, record.proposal.title,
                                        QStringLiteral("Put back from What changed, on a card of %1's own").arg(productName()),
                                        record.proposal.undo, QStringLiteral("Making"));
    });
    if (made.isEmpty())
        return false;
    m_recent->puttingBack(id);
    Q_EMIT changesChanged();
    return true;
}

} // namespace splitrock
