// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "agent/Changes.h"
#include "agent/Computer.h"
#include "app/ChangeRunner.h"
#include "repair/Repairs.h"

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
        // split-rock-mend, which looks at what doesn't work and, for the
        // hands, makes the repairs (docs/REPAIRS.md).
        QStringList mend{QStringLiteral(SPLIT_ROCK_MEND)};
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
    const QStringList &mend() const { return m_setup.mend; }
    // Looks at one area with the program that looks, and reads it as Repairs
    // does. The eyes hold no Repairs, which could also make one.
    void fault(const QString &area, const std::function<void(const Repairs::Look &)> &done);
    // What the model is told of a look at what doesn't work.
    static QJsonValue faultInWords(const Repairs::Look &look);
    // The same for a person, as Ask's answer: what is wrong and what Core can
    // do about it. Empty where the look didn't finish.
    static QString faultPlainly(const Repairs::Look &look);
    // How long the battery lasts at what is being used now, or nothing.
    static QString batteryLasts(const QString &status, double energy, double power, double charge, double current);
    // The one name a repair takes here, or none.
    static QStringList repairNames(const QVariantMap &args);
    // A repair as the person says yes to it: what it does and its way back.
    static QString repairInWords(const QString &repair, const QStringList &names);
    // A change Core found by itself, as its step in a plan says it.
    static QString backInWords(const QVariantMap &change);
    // What putting back a change by this title would do, by where it ends up,
    // and what is so once it is done.
    struct Back {
        QString would;
        QString so;
    };
    static Back otherWay(const QString &title);
    // Which apps open at sign-in and which don't, in one line.
    static QString inShort(const QStringList &opens, const QStringList &stays);

private:
    using Answer = std::function<void(const QVariant &value, const QString &problem)>;
    void call(const char *where, const QString &method, const QVariantList &arguments, const Answer &answer);
    // Notes finds only the very words it is given, so a whole question is
    // looked for by the words that say what it is about.
    void findNotes(const QString &words, const std::function<void(const QJsonValue &)> &done);
    void notes(const QString &tool, const QVariantMap &args, const std::function<void(const QJsonValue &)> &done);
    void run(const QString &program, const QStringList &arguments, const std::function<void(const QByteArray &)> &done);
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
    void repair(const Step &step, const Mark &mark, const std::function<void(const Made &)> &done);
    // Core's own PutBack and UndoChange, for a change it found by itself.
    void coreChange(const QString &method, const QVariant &what, const std::function<void(bool ok, const QString &said, const QString &undo)> &done);
    void askCore(const QString &method, const QVariant &what, int tries);

    const Eyes *m_eyes;
    ChangeRunner *m_runner;
    // Made for the first repair.
    Repairs *m_repairs = nullptr;
    QDBusConnection m_bus;
    std::function<void(const ChangeRunner::Record &)> m_made;
    std::function<void(const ChangeRunner::Record &)> m_undone;
    std::function<void(bool, const QString &, const QString &)> m_coreDone;
    QStringList m_coreIds;
    QTimer m_coreLimit;
};

} // namespace splitrock::agent
