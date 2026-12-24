// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Chore.h"

#include <QJsonObject>
#include <QSet>
#include <QVariantList>

namespace splitrock {

// The Bring your things card: files, and the way a desktop was set up, from
// another system on the same computer (docs/BRING.md).
//
// split-rock-bring finds and copies, as the person, and answers in lines of
// JSON; this shows what it found, holds what is ticked, and runs it. The old
// system is only read, nothing here is replaced, and the drive is locked
// again when the card is done with it.
//
// A locked drive's own password goes from the card's field to the program
// that opens the drive, and nowhere else: it isn't kept, logged or put on a
// command line.
//
// Its stages: looking, drives, unlock, opening, reading, people, files,
// setup, copying, done, confirm (taking back waits for a yes), undoing,
// undone or failed.
class BringOver : public Chore
{
    Q_OBJECT
    // Each: device, title, detail and locked.
    Q_PROPERTY(QVariantList drives READ drives NOTIFY changed)
    // What came over before and can be taken back: id, title and detail.
    Q_PROPERTY(QVariantList earlier READ earlier NOTIFY changed)
    // Each: id and name.
    Q_PROPERTY(QVariantList people READ people NOTIFY changed)
    // Each: id, title, detail, size, chosen and taken (it can't come).
    Q_PROPERTY(QVariantList files READ files NOTIFY changed)
    // Each: id, title, detail and chosen.
    Q_PROPERTY(QVariantList parts READ parts NOTIFY changed)
    // The old desktop's own picture, as a file's address, and the icons of
    // the apps in its dock, for the small picture of it.
    Q_PROPERTY(QString picture READ picture NOTIFY changed)
    Q_PROPERTY(QStringList dock READ dock NOTIFY changed)
    // The system the things come from, such as CachyOS; empty until opened.
    Q_PROPERTY(QString system READ system NOTIFY changed)
    Q_PROPERTY(bool shuffle READ shuffle NOTIFY changed)
    // The drive picked is locked the way Windows locks one.
    Q_PROPERTY(bool recoveryKey READ recoveryKey NOTIFY changed)
    // It was locked, so it is locked again afterwards.
    Q_PROPERTY(bool wasLocked READ wasLocked NOTIFY changed)
    // It was let go of afterwards; something else may hold it open.
    Q_PROPERTY(bool closed READ closed NOTIFY changed)
    // What went wrong on this step, for the step itself to say.
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(QString why READ why NOTIFY changed)
    // The files ticked, in words, and as shares of this computer's drive.
    Q_PROPERTY(QString chosenSize READ chosenSize NOTIFY changed)
    Q_PROPERTY(QString freeAfter READ freeAfter NOTIFY changed)
    Q_PROPERTY(double usedShare READ usedShare NOTIFY changed)
    Q_PROPERTY(double chosenShare READ chosenShare NOTIFY changed)
    Q_PROPERTY(bool fits READ fits NOTIFY changed)
    Q_PROPERTY(bool anything READ anything NOTIFY changed)
    // Once copied: how much, and what there is to say: icon, title, detail
    // and list (a file to open).
    Q_PROPERTY(QString cameSize READ cameSize NOTIFY changed)
    Q_PROPERTY(QVariantList results READ results NOTIFY changed)
    // The setup waits for the next sign-in, to come or to go back.
    Q_PROPERTY(bool signInNeeded READ signInNeeded NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    // How far the copying is: "43 GB of 144 GB".
    Q_PROPERTY(QString progressWords READ progressWords NOTIFY progressChanged)

public:
    explicit BringOver(QObject *parent = nullptr);
    ~BringOver() override;

    bool busy() const override;
    void close() override;

    QVariantList drives() const { return m_drives; }
    QVariantList earlier() const { return m_earlier; }
    QVariantList people() const;
    QVariantList files() const;
    QVariantList parts() const;
    QString picture() const;
    QStringList dock() const;
    QString system() const { return m_person.value(QStringLiteral("system")).toString(); }
    bool shuffle() const;
    bool recoveryKey() const { return m_drive.value(QStringLiteral("windows")).toBool(); }
    bool wasLocked() const { return m_drive.value(QStringLiteral("locked")).toBool(); }
    bool closed() const { return m_closed; }
    QString problem() const { return m_problem; }
    QString why() const { return m_why; }
    QString chosenSize() const { return size(chosenKb()); }
    QString freeAfter() const { return size(m_freeKb - chosenKb()); }
    double usedShare() const;
    double chosenShare() const;
    bool fits() const { return chosenKb() <= m_freeKb; }
    bool anything() const;
    QString cameSize() const { return size(m_cameKb); }
    QVariantList results() const { return m_results; }
    bool signInNeeded() const { return m_signIn; }
    bool canUndo() const { return !m_made.isEmpty(); }
    QString progressWords() const;

    // Looks for other systems' drives, and what came over before.
    Q_INVOKABLE void check();
    // Picks a drive: a locked one asks for its password first.
    Q_INVOKABLE void openDrive(const QString &device);
    Q_INVOKABLE void unlock(const QString &secret);
    Q_INVOKABLE void pickPerson(const QString &id);
    Q_INVOKABLE void choose(const QString &item, bool chosen);
    Q_INVOKABLE void choosePart(const QString &part, bool chosen);
    // The next step, and the one before; back from the first lets go of the
    // drive.
    Q_INVOKABLE void next();
    Q_INVOKABLE void back();
    Q_INVOKABLE void start();
    // Stops copying: whole files stay, and starting again carries on.
    Q_INVOKABLE void stop();
    // Takes back what this card just brought, or, after a yes, something
    // from before.
    Q_INVOKABLE void undo();
    Q_INVOKABLE void askTakeBack(const QString &id);
    Q_INVOKABLE void openList(const QString &path);
    Q_INVOKABLE void signOut();

    // The program that finds and copies; tests give a stand-in.
    void setProgram(const QStringList &program) { m_program = program; }
    void setSignOut(const QStringList &program) { m_signOut = program; }

private:
    using Answer = std::function<void(const QJsonObject &)>;
    // Runs split-rock-bring with the secret on its input, and hands on its
    // last line; each line before it goes to progress.
    void ask(const QStringList &arguments, const Answer &done, const QString &secret = QString());
    void moved(const QJsonObject &line);
    void find();
    void open(const QString &secret);
    void read();
    void show(const QJsonObject &person);
    // Closes the drive, locking it again: on its own as the card goes away,
    // or waited for, with then given whether it could be.
    void letGo();
    void letGo(const std::function<void(bool closed)> &then);
    void bringSetup();
    void finish(const QJsonObject &setup);
    void ended(const QString &refused, bool closed);
    void takeBack(const QStringList &ids);
    void fail(const QString &why);
    qint64 chosenKb() const;
    QStringList chosenItems() const;
    QStringList chosenParts() const;

    QStringList m_program;
    QStringList m_signOut;
    QProcess *m_running = nullptr;
    QVariantList m_drives;
    QVariantList m_earlier;
    QVariantMap m_drive;
    QString m_folder;
    QList<QJsonObject> m_people;
    QJsonObject m_person;
    QSet<QString> m_items;
    QSet<QString> m_parts;
    qint64 m_freeKb = 0;
    qint64 m_roomKb = 0;
    qint64 m_cameKb = 0;
    QJsonObject m_copied;
    QVariantList m_results;
    // The brings made, oldest first, and those a yes is waited for.
    QStringList m_made;
    QStringList m_asked;
    QString m_id;
    bool m_signIn = false;
    bool m_closed = true;
    int m_kept = 0;
    QString m_problem;
    QString m_why;
};

} // namespace splitrock
