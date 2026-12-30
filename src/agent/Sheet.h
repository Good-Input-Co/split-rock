// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QJsonValue>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace splitrock::agent {

// What Core knows, each a plain sentence the person can be told as it stands,
// and what it can do here, each ready to go in a plan (docs/AGENT.md, Who says
// what). Counts, sums and days are worked out here, never by a model.
class Sheet
{
public:
    struct Fact {
        // What it is about. The same key with other words is the same thing,
        // changed since.
        QString key;
        QString head;
        QString text;
    };
    struct Doing {
        QString key;
        QString text;
        // When a person would want it, for the model alone.
        QString use;
        QString tool;
        QVariantMap args;
    };
    // Something made in this conversation, with the person's yes, and the
    // change it can be put back by.
    struct Done {
        QString words;
        QString change;
        // The yes it was made on: those of one yes are one thing to a person.
        qsizetype yes = 0;
    };
    struct From {
        // Each look's answer, by its tool and what it was at: "files_list Downloads".
        QMap<QString, QJsonValue> looks;
        // The person's words so far, and those with what they read in answer.
        QStringList said;
        QString heard;
        QList<Done> done;
        // Changes put back in this conversation.
        QStringList putBack;
    };

    Sheet() = default;
    explicit Sheet(const From &from);

    QList<Fact> facts;
    QList<Doing> doings;

    const Fact *fact(const QString &key) const;
    const Doing *doing(const QString &key) const;

    // An app that opens at sign-in, by its own name.
    QString atSignIn(const QString &startup) const { return m_called.value(startup, startup); }

    // What Core can't do, which are facts too.
    static const QString NoDeleting, NoCopying, NotFromHere, NoReasons, NoOpening, NoKnowing;
    static bool isLimit(const QString &key) { return key.startsWith(QLatin1String("not ")); }
    // Something that changed, or is off: what could be the reason for
    // something else.
    static bool mayBeWhy(const Fact &fact);
    // The parts of the computer these words are about: "sound", "network".
    static QStringList partsIn(const QString &words);
    // The other looks they call for: "space_look", "updates_look", "health_check".
    static QStringList looksFor(const QString &words);
    // A change in the history as a sentence without its time, and how a person
    // feels it: "the Windows key and E stopped opening Files".
    static QString happened(const QString &title);
    static QString feltAs(const QString &title);

private:
    void now(const From &from);
    void settings(const From &from);
    void lately(const From &from);
    void files(const From &from);
    void notes(const From &from);
    void apps(const From &from);
    void add(const QString &key, const QString &text);
    void can(const QString &key, const QString &text, const QString &use, const QString &tool, const QVariantMap &args);
    QString m_head;
    QHash<QString, QString> m_called;
};

// The sentences and doings a model has been given in a conversation, by the
// numbers it knows them by. One keeps its number for as long as it is so, and
// what changed gets a number of its own, so the model reads only what is new.
class Numbered
{
public:
    struct Line {
        QString key;
        QString text;
        QString use;
        bool stands = true;
    };
    // What the model hasn't read yet, for the top of its next message.
    QString news(const Sheet &sheet);
    QList<Line> facts;
    QList<Line> doings;
    QList<int> standing() const;
    QStringList possible() const;
    // The facts picked for what it would say, held to the ones that say it: one
    // that holds nothing of it is out, and one that holds most of it is in. "All" where
    // the facts are the whole answer.
    QStringList drawnOn(const QString &draft, const QStringList &picked, bool all) const;
    // The numbers of what shares telling words with these, the closest first.
    QStringList near(const QString &words, const QString &heard, const QStringList &parts) const;
};

} // namespace splitrock::agent
