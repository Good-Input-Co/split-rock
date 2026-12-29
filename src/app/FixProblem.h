// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "repair/Repairs.h"

#include <QMap>
#include <QStringList>
#include <QVariantList>

namespace splitrock {

// The Fix a problem Helper: the person picks what has gone wrong, a look says
// what is, and one repair at a time is offered, made on a tap, and judged by a
// second look (src/repair/Repairs.h, docs/REPAIRS.md). A repair that didn't
// help says so and names the next one; when none is left, the page says where
// else to go.
//
// Its stages: home; parts, the apps that changed lately, once reading has
// found them; looking, then found; next, another repair picked but not made;
// running, then done; undoing, then undone; and spent, with nothing left to
// try.
class FixProblem : public Chore
{
    Q_OBJECT
    // The kinds of fault: id, title and detail.
    Q_PROPERTY(QVariantList areas READ areaList NOTIFY changed)
    // The one looked at, or empty.
    Q_PROPERTY(QString area READ area NOTIFY changed)
    // The apps that changed lately: package, title, detail and icon.
    Q_PROPERTY(QVariantList parts READ partList NOTIFY changed)
    Q_PROPERTY(QString heading READ heading NOTIFY changed)
    Q_PROPERTY(QString sub READ sub NOTIFY changed)
    // What the last look read: id, title, detail and state.
    Q_PROPERTY(QVariantList seen READ seenList NOTIFY changed)
    // The repair in hand: key, title, does, back, oneWay (it can't be put
    // back), password and point (a restore point first). Empty when none fits.
    Q_PROPERTY(QVariantMap repair READ repairMap NOTIFY changed)
    // The others that fit and haven't been tried, each as repair.
    Q_PROPERTY(QVariantList others READ otherList NOTIFY changed)
    // How the repair went: helped, partly, no, ask (only the person can tell)
    // or stopped (nothing was changed).
    Q_PROPERTY(QString verdict READ verdict NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    // Nothing was changed as no restore point could be taken; the person may
    // go on without one.
    Q_PROPERTY(bool noPoint READ noPoint NOTIFY changed)
    // The change is in What changed's list.
    Q_PROPERTY(bool recorded READ recorded NOTIFY changed)
    // Whether everything looked right.
    Q_PROPERTY(bool fine READ fine NOTIFY changed)
    // Whether there is a Search here to say it to in the person's own words.
    Q_PROPERTY(bool search READ search NOTIFY changed)
    // What the person may try themselves after: the title, what it does and
    // its button, or empty.
    Q_PROPERTY(QVariantMap attempt READ attemptMap NOTIFY changed)

public:
    explicit FixProblem(QObject *parent = nullptr);

    Repairs *repairs() const { return m_repairs; }

    bool busy() const override;
    bool onlyLooking() const override;
    void close() override;

    QVariantList areaList() const;
    QString area() const { return m_area; }
    QVariantList partList() const;
    QString heading() const;
    QString sub() const;
    QVariantList seenList() const;
    QVariantMap repairMap() const;
    QVariantList otherList() const;
    QString verdict() const;
    bool canUndo() const { return stage() == QLatin1String("done") && m_outcome.canPutBack; }
    bool noPoint() const { return stage() == QLatin1String("done") && m_outcome.noPoint; }
    bool recorded() const;
    bool fine() const { return m_look.whole && m_look.problems.isEmpty(); }
    QVariantMap attemptMap() const;
    bool search() const { return m_search; }

    // Opens at every kind of fault, or at the one the words are about.
    void check(const QString &words = {});
    // Looks at one kind of fault; "part" first lists what changed lately.
    Q_INVOKABLE void pick(const QString &area);
    // One of the apps that changed lately, by its package.
    Q_INVOKABLE void pickPart(const QString &package);
    // Another repair, to read before it is made.
    Q_INVOKABLE void choose(const QString &key);
    // Makes the repair in hand, after the person's tap; without: with no
    // restore point, once told that none could be taken.
    Q_INVOKABLE void make(bool without = false);
    Q_INVOKABLE void undo();
    // Every kind of fault again, or the page before this one.
    Q_INVOKABLE void home();
    Q_INVOKABLE void back();
    // Opens Search, ready to type.
    Q_INVOKABLE void say();
    // Nothing left to try: where else to go.
    Q_INVOKABLE void giveUp();
    Q_INVOKABLE void tryIt();

    // The kinds of fault some words are about, the likeliest first.
    static QStringList areasFor(const QString &words);
    // What a kind of fault is called.
    static QString areaName(const QString &area);

    // Tests say whether Shuffle, whose cards are one kind, is here, and what
    // is run to try it.
    void setShuffleHere(bool here) { m_shuffle = here; }
    void setAttempt(std::function<void(const QString &area, const QString &package)> attempt) { m_attempt = std::move(attempt); }
    void setSearch(bool here) { m_search = here; }
    void setNamesScript(const QString &script) { m_namesScript = script; }

private:
    void lookAt(const QString &area, const QString &package);
    void readParts(std::function<void()> then);
    // A name people know, for a package, where there is one.
    QString nameOf(const QString &package) const;
    static QString key(const Repairs::Offer &offer);
    QVariantMap describe(const Repairs::Offer &offer) const;
    QList<Repairs::Offer> left() const;

    Repairs *m_repairs;
    bool m_shuffle;
    bool m_search;
    std::function<void(const QString &area, const QString &package)> m_attempt;
    QString m_namesScript;

    QString m_area;
    QString m_package;
    QList<Repairs::Changed> m_changed;
    QMap<QString, QString> m_names;
    QMap<QString, QString> m_icons;
    Repairs::Look m_look;
    Repairs::Outcome m_outcome;
    std::optional<Repairs::Offer> m_offer;
    // The keys of the ones made already, so none is offered twice.
    QStringList m_tried;
    QString m_said;
    // Counts looks, so one that was left behind changes nothing.
    int m_turn = 0;
};

} // namespace splitrock
