// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "ask/Engine.h"

#include <QByteArrayList>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

#include <functional>

class QNetworkReply;

namespace splitrock {
class LocalModel;
}

namespace splitrock::ask {
class Ask;
}

namespace splitrock::reading {

// The model on this computer, lent to an app that looks through mail
// (docs/READING.md). An app hands over a question and one stretch of one
// email, and gets a number, a sentence that stands in it, or what it means as
// numbers. The words the model is given are Core's own and fixed. It has no
// tools here, nothing is remembered from one email to the next, and no answer
// is ever acted on: whatever a stranger wrote, a number is all it can move.
//
// The person's own question to Ask, and a job of Core's, always go first.
class Reading : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.carlsonjm.SplitRock.Reading")

public:
    static constexpr uint Version = 0;
    static constexpr char Path[] = "/Reading";
    // The most of each that is taken; more is refused, never cut quietly.
    static constexpr int MostQuestion = 400;
    static constexpr int MostName = 1000;
    static constexpr int MostStretch = 4000;
    static constexpr int MostTexts = 80;
    static constexpr int MostWaiting = 8;

    // model is Ask's own, meanings the small one that finds by meaning.
    // jobUnderWay says whether Core is busy with what a person asked for.
    Reading(ask::Ask *asking, LocalModel *model, LocalModel *meanings, const std::function<bool()> &jobUnderWay,
            QObject *parent = nullptr);
    ~Reading() override;

    bool publish(QDBusConnection bus);
    // For tests: a server already running in place of the small model's own.
    void useMeanings(const QUrl &server);
    bool busy() const { return m_replying || !m_waiting.isEmpty(); }

    // The stretch as the model is given it: material, in marks it can't
    // close, with nothing in it that the model could take for its own.
    static QString material(const QString &who, const QString &subject, const QString &stretch);
    // How likely "yes" is against "no", from what the model held likely.
    static double likelihood(const QByteArray &reply);
    // The sentence, only where it stands in the stretch word for word.
    static QString standing(const QString &sentence, const QString &stretch);
    // Meanings as small whole numbers, one byte each, comparable as they are.
    static QByteArrayList meaningsIn(const QByteArray &reply, qsizetype wanted);

public Q_SLOTS:
    Q_SCRIPTABLE uint ProtocolVersion() const { return Version; }
    // ready: mail can be found by meaning, with the small model alone; and why
    // not: small, off, noengine, nomodel or getting. weighs: Ask's own model is
    // here too, so Likely and Sentence answer. kind is the small model's id;
    // name, size, state, progress and problem are of its download.
    Q_SCRIPTABLE QVariantMap State();
    // From 0 to 1: does this email answer the question?
    Q_SCRIPTABLE double Likely(const QString &question, const QString &who, const QString &subject, const QString &stretch);
    // The email's own sentence that shows it, or empty.
    Q_SCRIPTABLE QString Sentence(const QString &question, const QString &who, const QString &subject, const QString &stretch);
    // What each text means: a question, or stretches of mail.
    Q_SCRIPTABLE QByteArrayList Meaning(bool question, const QStringList &texts);
    // The small model, and never Ask's own. Only after the person's tap, which
    // is the caller's to ask for.
    Q_SCRIPTABLE void Download();
    Q_SCRIPTABLE void StopDownload();
    Q_SCRIPTABLE void Remove();

Q_SIGNALS:
    Q_SCRIPTABLE void Changed(const QVariantMap &state);
    // Something was asked or fetched, so the program stays a while longer.
    void used();

private:
    enum class What { Likely, Sentence, Meaning };
    struct Request {
        What what = What::Likely;
        QDBusMessage call;
        QJsonObject body;
        QString stretch;
        qsizetype texts = 0;
    };

    void add(Request request);
    void next();
    void send(const Request &request);
    void done(const QByteArray &reply, const QString &problem);
    void refuse(const Request &request, const QString &why);
    void drop(const QString &caller);
    bool weighs() const;
    bool finds() const;

    ask::Ask *m_ask;
    LocalModel *m_model;
    LocalModel *m_meanings;
    std::function<bool()> m_jobUnderWay;
    ask::Engine m_engine;
    QUrl m_server;
    QDBusConnection m_bus{QString()};
    QDBusServiceWatcher m_watch;
    QNetworkAccessManager m_network;
    QList<Request> m_waiting;
    Request m_current;
    bool m_replying = false;
    QPointer<QNetworkReply> m_reply;
    QTimer m_again;
    QTimer m_rest;
};

} // namespace splitrock::reading
