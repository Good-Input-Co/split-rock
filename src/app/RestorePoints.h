// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Chore.h"

#include <QDateTime>
#include <QVariantList>
#include <QVariantMap>

namespace splitrock {

// The Restore points card: the restore points this computer took, newest
// first, each said as what was about to happen ("Before updating the
// computer"), and the way back to one.
//
// Going back is the computer's own: its startup menu lists restore points
// where it was set up to, and starting one leaves nothing changed until the
// person keeps it. The card says where to tap and restarts; once the computer
// runs on a restore point, it says so, and Keep this has the computer's own
// restore tool put it back for good. Split Rock never rolls the system back itself
// (docs/DECISIONS.md, Upkeep has cards of its own).
//
// Its stages: looking, ready, nothing, denied (listing them needs the
// password), unreadable (snapper itself doesn't work, which is not that there
// are none), returns (an update was cut off, and the next start goes to the
// one from before it by itself), chosen, booted, keeping, kept (it waits for a restart), confirmClear and confirmDelete (asking before a
// delete, which can't be undone) and deleting.
class RestorePoints : public Chore
{
    Q_OBJECT
    // Each: number, date, when (in words), what, kind (update, install,
    // remove, timeline, boot or other), and own: taken by Split Rock, rather
    // than by the system before each package change.
    Q_PROPERTY(QVariantList points READ pointList NOTIFY changed)
    Q_PROPERTY(QVariantMap chosen READ chosenMap NOTIFY changed)
    // limine, grub or empty: which startup menu lists the restore points.
    Q_PROPERTY(QString menu READ menu NOTIFY changed)
    Q_PROPERTY(QString menuFolder READ menuFolder NOTIFY changed)
    // The way to keep a restore point, once started: a program's name, or
    // empty when the computer has none.
    Q_PROPERTY(QString keepTool READ keepTool NOTIFY changed)
    // The restore point the computer runs on now, or -1.
    Q_PROPERTY(int bootedFrom READ bootedFrom NOTIFY changed)
    // The one every start goes to since an update was cut off, until it is
    // kept; 0 where none does.
    Q_PROPERTY(int returns READ returns NOTIFY changed)
    Q_PROPERTY(bool configured READ configured NOTIFY changed)
    // The person's own files are kept apart from the system's, so going back
    // leaves them as they are.
    Q_PROPERTY(bool homeSeparate READ homeSeparate NOTIFY changed)
    Q_PROPERTY(QString newest READ newest NOTIFY changed)
    // How the system clears old restore points by itself, in words; empty
    // when it doesn't.
    Q_PROPERTY(QString keeping READ keeping NOTIFY changed)
    // How many of them Split Rock took.
    Q_PROPERTY(int ownCount READ ownCount NOTIFY changed)
    // The computer can be asked to start the chosen one, without its menu.
    Q_PROPERTY(bool starts READ starts NOTIFY changed)
    // The steps to go back to the chosen one.
    Q_PROPERTY(QStringList steps READ steps NOTIFY changed)
    // Why the list wasn't shown after Show them, in words; empty otherwise.
    Q_PROPERTY(QString notShown READ notShown NOTIFY changed)
    // How many restore points Clear older ones would delete: all but the
    // newest Kept, and never the one the computer was started from.
    Q_PROPERTY(int olderCount READ olderCount NOTIFY changed)
    Q_PROPERTY(int kept READ kept CONSTANT)
    // How many the confirm step is about to delete.
    Q_PROPERTY(int deletingCount READ deletingCount NOTIFY changed)
    // What the last delete did, or why it didn't, in words; empty otherwise.
    Q_PROPERTY(QString note READ note NOTIFY changed)
    // Keep this was tried and didn't work: the computer's own tool is offered.
    Q_PROPERTY(bool keepFailed READ keepFailed NOTIFY changed)

public:
    struct Point {
        int number = 0;
        QDateTime date;
        QString what;
        QString kind;
        bool own = false;
        QVariantMap toMap() const;
    };

    struct Look {
        bool configured = false;
        // The last one couldn't be taken, or the next can't be.
        bool stopped = false;
        bool denied = false;
        // snapper couldn't say which there are.
        bool unreadable = false;
        QList<Point> points;
        QString menu;
        // What the startup menu calls the folder of them.
        QString menuFolder;
        // inputOS's own way to start one, without the menu.
        bool into = false;
        QString keepTool;
        int bootedFrom = -1;
        int returns = 0;
        // Only looking around in it: a restart comes back to how it was.
        bool inside = false;
        // Kept for good, and only waiting for the restart.
        bool keptNow = false;
        bool homeSeparate = false;
        // snapper's number cleanup: on, and how many it keeps.
        bool cleanup = false;
        int limit = 0;
        int limitImportant = 0;
        // The system lets the person read the list without a password.
        bool listFree = false;
    };

    explicit RestorePoints(QObject *parent = nullptr);

    bool busy() const override;
    QList<Point> points() const { return m_look.points; }
    QVariantList pointList() const;
    QVariantMap chosenMap() const { return m_chosen.toMap(); }
    QString menu() const { return m_look.menu; }
    QString menuFolder() const { return m_look.menuFolder; }
    QString keepTool() const { return m_look.keepTool; }
    int bootedFrom() const { return m_look.bootedFrom; }
    int returns() const { return m_look.returns; }
    bool configured() const { return m_look.configured; }
    bool homeSeparate() const { return m_look.homeSeparate; }
    QString newest() const;
    QString keeping() const;
    int ownCount() const;
    bool starts() const { return m_look.into; }
    QStringList steps() const;
    QString notShown() const { return m_notShown; }
    int olderCount() const { return int(older().size()); }
    int deletingCount() const { return int(m_deleting.size()); }
    int kept() const { return Kept; }
    QString note() const { return m_note; }
    bool keepFailed() const { return m_keepFailed; }

    // The newest restore points Clear older ones always keeps.
    static constexpr int Kept = 3;

    Q_INVOKABLE void check();
    // Lists them through the password prompt, where the person may not.
    Q_INVOKABLE void checkAsAdmin();
    // The whole list, from returns.
    Q_INVOKABLE void showAll();
    Q_INVOKABLE void choose(int number);
    Q_INVOKABLE void back();
    // Deleting, always asked first: Clear older ones from the list, or the
    // chosen one alone; then the confirm step's Delete, or Cancel back.
    Q_INVOKABLE void askClearOlder();
    Q_INVOKABLE void askDelete();
    Q_INVOKABLE void confirmDelete();
    Q_INVOKABLE void cancelDelete();
    // Keeps the restore point the computer runs on, with Limine's tool: one
    // password and no other question.
    Q_INVOKABLE void keepThis();
    // Starts the chosen one, once (inputOS).
    Q_INVOKABLE void startIt();
    // Opens the computer's own tool for it, where Keep this can't be used.
    Q_INVOKABLE void openKeepTool();

    static Look readLook(const QString &output);
    // The ones Clear older ones deletes from what a look found: all but the
    // newest Kept, and never the one the computer was started from.
    static QList<int> olderIn(const Look &look);
    // snapper's JSON list, pairs joined, newest first.
    static QList<Point> readList(const QString &json);
    // What a restore point's description says was about to happen.
    static QString describe(const QString &description, const QString &cleanup, QString *kind = nullptr);
    // Taken by Split Rock, under either of its names.
    static bool isOwn(const QString &description);

    void setLookScript(const QString &script) { m_lookScript = script; }
    void setFreeScript(const QString &script) { m_freeScript = script; }

private:
    void settle();
    void listAsAdmin();
    QList<int> older() const;

    Look m_look;
    Point m_chosen;
    QString m_notShown;
    QString m_note;
    bool m_keepFailed = false;
    QList<int> m_deleting;
    QString m_changeId;
    QString m_lookScript;
    QString m_freeScript;
};

} // namespace splitrock
