// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "agent/Changes.h"
#include "agent/Computer.h"
#include "app/ChangeRunner.h"

#include <QDBusConnection>
#include <QTimer>
#include <QObject>

#include <memory>

namespace splitrock::agent {

// The real computer behind the agent's tools (docs/AGENT.md § What it can
// reach). It looks through Core, the Helpers' own looks and the broker's
// Notes, and works changes out itself.
//
// Eyes and hands are two objects, so that the loop, which is given only the
// eyes, holds nothing that can change anything.
class Eyes : public QObject, public Sight
{
    Q_OBJECT

public:
    struct Setup {
        Changes::Setup changes;
        QDBusConnection bus = QDBusConnection::sessionBus();
        // split-rock, for the Helpers' looks.
        QString program;
        // Where the desktop's app menu entries are; empty for the system's own.
        QStringList applications;
    };

    // runner is read for what was changed here; nothing is made through it.
    Eyes(const Setup &setup, const ChangeRunner *runner, QObject *parent = nullptr);

    QStringList offers() const override;
    QStringList areas() const override { return m_changes.areas(); }
    QString areasSay() const override;
    void look(const QString &tool, const QVariantMap &args, const std::function<void(const QJsonValue &)> &done) override;
    void would(const QString &tool, const QVariantMap &args, const std::function<void(const Would &)> &done) override;

    const Changes &changes() const { return m_changes; }
    // A change Core found by itself, as its step in a plan says it.
    static QString backInWords(const QVariantMap &change);

private:
    using Answer = std::function<void(const QVariant &value, const QString &problem)>;
    void call(const char *where, const QString &method, const QVariantList &arguments, const Answer &answer);
    // Notes finds only the very words it is given, so a whole question is
    // looked for by the words that say what it is about.
    void findNotes(const QString &words, const std::function<void(const QJsonValue &)> &done);
    void notes(const QString &tool, const QVariantMap &args, const std::function<void(const QJsonValue &)> &done);
    void helperLook(const QStringList &arguments, const std::function<void(const QByteArray &)> &done);
    void history(const std::function<void(const QVariantList &)> &done);
    QJsonValue overview(const QVariant &sees) const;
    QJsonValue appsHere(const QString &words) const;
    bool there(const QString &service) const;

    Setup m_setup;
    Changes m_changes;
    const ChangeRunner *m_runner;
};

// What makes a step the person said yes to, and puts it back. A setting or a
// move goes through ChangeRunner, so What changed has it, with why: the
// person's own words. Every other step is another part's own: Notes saves a
// note, Core opens a Helper or a layout.
class ThisComputersHands : public QObject, public Hands
{
    Q_OBJECT

public:
    ThisComputersHands(const Eyes *eyes, ChangeRunner *runner, const QDBusConnection &bus, QObject *parent = nullptr);

    void make(const Step &step, const QString &asked, const Mark &mark, const std::function<void(const Made &)> &done) override;
    void settle(const Step &step, const QString &ref, const std::function<void(const Made &)> &done) override;
    void putBack(const QString &change, const std::function<void(const QString &)> &done) override;

private Q_SLOTS:
    // How a change Core made ended.
    void coreEnded(const QStringList &ids, bool ok, const QString &said, const QString &undo);

private:
    void run(const ChangeProposal &change, const Mark &mark, const std::function<void(const Made &)> &done);
    void settleNow(const Step &step, const QString &ref, const std::function<void(const Made &)> &done);
    void settleNote(const QString &text, const std::function<void(const Made &)> &done);
    // Core's own PutBack and UndoChange, for a change it found by itself.
    void coreChange(const QString &method, const QVariant &what, const std::function<void(bool ok, const QString &said, const QString &undo)> &done);
    void askCore(const QString &method, const QVariant &what, int tries);

    const Eyes *m_eyes;
    ChangeRunner *m_runner;
    QDBusConnection m_bus;
    std::function<void(const ChangeRunner::Record &)> m_made;
    std::function<void(const ChangeRunner::Record &)> m_undone;
    std::function<void(bool, const QString &, const QString &)> m_coreDone;
    QStringList m_coreIds;
    QTimer m_coreLimit;
};

} // namespace splitrock::agent
