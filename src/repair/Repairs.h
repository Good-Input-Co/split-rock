// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/ChangeRunner.h"
#include "app/Chore.h"

#include <QElapsedTimer>
#include <QJsonArray>

#include <functional>

namespace splitrock {

// Core's repairs of everyday faults (docs/REPAIRS.md): sound, Wi-Fi,
// Bluetooth, printing, screens, the desktop, and one part of the system taken
// back a version. A caller names a repair and nothing else of its own: the only
// words a repair takes are a package and a version, or the name of an entry that
// starts at sign-in, and each must be one the look gave. No command, path or setting comes
// from the caller.
//
// Each repair is looked at first, made once the person has said yes, and
// looked at again, so it ends by saying whether it helped. Asking the person is
// the caller's: nothing here asks, and make() is called only after a yes.
class Repairs : public Chore
{
    Q_OBJECT

public:
    struct Repair {
        // Fixed; never shown.
        QString id;
        // The look that finds what it mends.
        QString area;
        // What the person says yes to.
        QString title;
        // What happens, in a sentence or two, with what stops meanwhile.
        QString does;
        // How it is put back, or why there is nothing to.
        QString back;
        // What it does can't be taken back, and back says so.
        bool oneWay = false;
        // Whether putBack() can undo it, given what it kept.
        bool undoes = false;
        // It changes the system, so the system's own prompt asks for the
        // password.
        bool admin = false;
        // It takes a restore point first, where the computer takes them.
        bool point = false;
        // The names it takes: 0, 1 (a package, or an entry of starts) or 2
        // (a package and its version).
        int names = 0;
        // How long what it mends may take to come back, in seconds.
        int settle = 6;
    };

    // Something the look saw that isn't right.
    struct Problem {
        // Fixed, with the thing's own name after a colon where there can be
        // several, as off:DP-1.
        QString id;
        QString words;
        // What a person can do that no repair here does, or empty.
        QString advice;
    };

    // One thing the look read, for a page that shows what it found.
    struct Seen {
        // Fixed, as volume or adapter; never shown.
        QString id;
        QString title;
        QString detail;
        // good, warn, bad, or none where it is neither.
        QString state;
    };

    // A repair that fits what the look saw, the likeliest first.
    struct Offer {
        QString repair;
        // The names to give make(), as the look has them.
        QStringList names;
    };

    struct Look {
        QString area;
        // The look got to its end. One that didn't tells nothing, good or bad.
        bool whole = false;
        QList<Problem> problems;
        QStringList facts;
        QList<Seen> seen;
        QList<Offer> offers;
        // Screens: the arrangement, as KDE's own tool gives it.
        QJsonArray screens;
        // A package: the version it has.
        QString version;
        bool lidClosed = false;
        // A package's app is open now.
        bool open = false;

        bool offered(const QString &repair, const QStringList &names) const;
        QStringList problemIds() const;
    };

    enum class Verdict {
        // Nothing that was wrong still is.
        Helped,
        // Some of it is put right.
        Partly,
        DidntHelp,
        // Nothing looked wrong before or after: only the person can tell.
        CantTell,
        // It never started, or stopped before it changed anything.
        NotMade,
    };

    struct Outcome {
        QString repair;
        Verdict verdict = Verdict::NotMade;
        // What happened, for the person, in full sentences.
        QString said;
        // The change in What changed's own list, or empty.
        QString change;
        // The restore points taken around it, or -1.
        int pre = -1;
        int post = -1;
        // It stopped because no restore point could be taken: the person may
        // say to go on without one (make()'s withoutPoint).
        bool noPoint = false;
        // Whether putBack() can undo it.
        bool canPutBack = false;
        Look before;
        Look after;
    };

    using Looked = std::function<void(const Look &look)>;
    using Made = std::function<void(const Outcome &outcome)>;

    explicit Repairs(QObject *parent = nullptr);

    static const QList<Repair> &all();
    // By its id, or nullptr.
    static const Repair *find(const QString &id);
    // sound, network, bluetooth, printing, screens, desktop, files, cards,
    // updates, apps and starts (what starts at sign-in); and part, which needs
    // a package's name.
    static QStringList areas();

    bool busy() const override;
    // Whether what runs now only looks, so it can be stopped.
    bool onlyLooking() const override { return m_looking && !m_job && !m_puttingBack; }
    // Stops a look; what waited for it isn't told.
    void stopLooking();

    // Looks at one area, which changes nothing and asks no password. False
    // when there is no such area or something is running.
    bool look(const QString &area, const Looked &done, const QString &package = {});
    // What a yes is asked for: title, what it does, and how it goes back.
    static QString would(const QString &id, const QStringList &names = {});
    // Makes one repair. It looks first, and refuses one that look doesn't
    // offer; then makes it, waits for it to settle, and looks again. False,
    // with why, when it can't start; otherwise done is called once.
    bool make(const QString &id, const QStringList &names, const Made &done, QString *why = nullptr,
              bool withoutPoint = false);
    // Puts a repair back. done is given whether it went, and what to say.
    bool putBack(const Outcome &outcome, const std::function<void(bool ok, const QString &said)> &done);

    // The person's own repairs; tests give the one in the source.
    void setMend(const QStringList &program) { m_mend = program; }
    void setRunner(ChangeRunner *runner) { m_runner = runner; }
    // Tests don't wait for a computer to settle.
    void setSettle(int milliseconds) { m_settle = milliseconds; }

    // What split-rock-mend look printed, read. Only what is known to be wrong
    // is a problem; anything not understood is left out.
    static Look read(const QString &area, const QString &output);
    // What split-rock-admin package-versions printed.
    // What split-rock-admin package-changed printed: the parts that changed
    // lately and can go back to the version before.
    struct Changed {
        QString package;
        QString before;
        QString now;
        // The day of the change, as 2026-12-28.
        QString day;
    };
    static QList<Changed> readChanged(const QString &output);
    // Looks for them, which changes nothing and asks no password. False when
    // something is running.
    bool lookChanged(const std::function<void(const QList<Changed> &changed)> &done);
    static Look readPart(const QString &package, const QString &output);
    // The settings KDE's tool is given to turn on the screens that are off,
    // or, plain, to lay every one out afresh; and those of the arrangement as
    // it is, to go back to. Empty when there is nothing to do.
    static QStringList screensOn(const Look &look, bool plain);
    static QStringList screensAsTheyAre(const Look &look);
    // Whether every one is a setting of a screen and nothing else. They come
    // partly from the desktop's own words and end in a command line.
    static bool onlyScreenSettings(const QStringList &settings);
    // The look with only what a repair of one named thing is judged by.
    static Look only(const Look &look, const QString &repair, const QStringList &names);
    static Verdict verdict(const Look &before, const Look &after);

private:
    struct Job {
        Repair repair;
        QStringList names;
        QString mark;
        Outcome outcome;
        Made done;
        bool withoutPoint = false;
        QElapsedTimer since;
    };
    void lookNow(const QString &area, const QString &package, const Looked &done);
    void start();
    void ran(bool ok, const QString &output, int exitCode);
    void lookAfter();
    void end(Verdict verdict, const QString &said);
    static QString whyNot(const QString &output, int exitCode, const Repair &repair);

    QStringList m_mend;
    ChangeRunner *m_runner = nullptr;
    std::optional<Job> m_job;
    int m_settle = -1;
    bool m_looking = false;
    bool m_puttingBack = false;
};

} // namespace splitrock
