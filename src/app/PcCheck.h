// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Chore.h"

#include <QJsonObject>
#include <QList>
#include <QUrl>
#include <QVariantList>

#include <functional>

class QNetworkAccessManager;

namespace splitrock {

// Check this PC: what works on this computer, part by part. What the computer
// can tell by itself is read first; what only a person can judge, such as
// whether a tone was heard, is asked one question at a time. The person can
// then send the result to Good Input, after reading exactly what goes, and
// take it back later. Nothing is sent without that tap (docs/PC-CHECK.md).
//
// Its stages: looking, asking, done, preview, sending and sent.
class PcCheck : public Chore
{
    Q_OBJECT
    // This computer's name, as its maker gives it.
    Q_PROPERTY(QString computer READ computer NOTIFY changed)
    // Each: id, title, state (works, fails or skipped) and detail.
    Q_PROPERTY(QVariantList items READ itemList NOTIFY changed)
    Q_PROPERTY(int failing READ failing NOTIFY changed)
    // The question asked now: id, title, detail, and attempt, the button that
    // does what it asks about, or empty.
    Q_PROPERTY(QVariantMap question READ question NOTIFY changed)
    Q_PROPERTY(int questionNumber READ questionNumber NOTIFY changed)
    Q_PROPERTY(int questionCount READ questionCount NOTIFY changed)
    // What it would be listed under, inputOS or Shuffle; empty on a computer
    // with neither, which has nothing to send.
    Q_PROPERTY(QString product READ product NOTIFY changed)
    // Everything that would be sent: rows for a person, each a title and a
    // detail, and the exact text.
    Q_PROPERTY(QVariantList sends READ sends NOTIFY changed)
    Q_PROPERTY(QString exactText READ exactText NOTIFY changed)
    // Why sending or taking back didn't work, or empty.
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    // A report from this computer is with Good Input.
    Q_PROPERTY(bool shared READ shared NOTIFY changed)
    // Send was tapped since the look, whether or not the report was taken.
    Q_PROPERTY(bool tried READ tried NOTIFY changed)
    // A report went and no answer came back, so Good Input may have it.
    Q_PROPERTY(bool unsure READ unsure NOTIFY changed)

public:
    // A part of the computer, and how it stands.
    struct Item {
        QString id;
        QString title;
        QString state; ///< works, fails, skipped, or ask until it is answered.
        QString detail;
    };
    // What the look found: the report's facts, and a row for each part this
    // computer has.
    struct Look {
        QString maker;
        QString model;
        QString kind; ///< laptop, tablet, desktop or computer.
        QJsonObject chips;
        QString product; ///< inputos, shuffle or empty.
        QString version; ///< That product's.
        QString system;
        QString systemVersion;
        QString kernel;
        QString plasma;
        int slept = 0; ///< Times it slept and woke since it started.
        QList<Item> items;
    };

    explicit PcCheck(QObject *parent = nullptr);

    // Two short notes, on the speakers in use.
    static void playNotes();

    bool busy() const override;
    QString computer() const;
    QVariantList itemList() const;
    QList<Item> items() const { return m_look.items; }
    int failing() const;
    QVariantMap question() const;
    int questionNumber() const { return m_asked + 1; }
    int questionCount() const { return int(m_questions.size()); }
    QString product() const;
    QVariantList sends() const;
    QString exactText() const;
    QString problem() const { return m_problem; }
    bool shared() const { return m_shared; }
    bool tried() const { return m_tried; }
    bool unsure() const { return m_unsure; }

    // Opens the card and looks.
    Q_INVOKABLE void check();
    // The person's answer to the question: works, fails or skipped.
    Q_INVOKABLE void answer(const QString &state);
    // Back to the question before, or from the preview to the result.
    Q_INVOKABLE void back();
    // Does what the question asks about: plays the tone, opens the camera or
    // puts the computer to sleep.
    Q_INVOKABLE void attempt();
    // Shows exactly what would be sent.
    Q_INVOKABLE void preview();
    // Sends what the preview shows.
    Q_INVOKABLE void send();
    // Asks Good Input to delete this computer's report.
    Q_INVOKABLE void takeBack();
    Q_INVOKABLE void openList();

    // What a look printed, read.
    static Look readLook(const QString &output);
    static bool lookFinished(const QString &output);
    // The look itself: a script that only reads, run as the person.
    static QString defaultLookScript();
    // The report: only what docs/PC-CHECK.md lists. token stands for this
    // computer and is a random number, made from nothing on it.
    static QJsonObject report(const Look &look, const QString &token);

    void setLookScript(const QString &script) { m_lookScript = script; }
    void setService(const QUrl &service) { m_service = service; }
    // What writes the register's line for a report: sent or taken-back.
    void setNote(std::function<void(const QString &what)> note) { m_note = std::move(note); }
    // What an attempt runs, in place of the real thing.
    void setAttempt(std::function<void(const QString &id)> attempt) { m_attempt = std::move(attempt); }

private:
    void ask();
    QString token(bool make);
    void request(const QByteArray &verb, const QJsonObject &body, std::function<void(bool ok, int status)> done);

    Look m_look;
    QStringList m_questions;
    int m_asked = 0;
    QString m_problem;
    bool m_shared = false;
    bool m_tried = false;
    bool m_unsure = false;
    QString m_lookScript;
    QUrl m_service;
    std::function<void(const QString &id)> m_attempt;
    std::function<void(const QString &what)> m_note;
    QNetworkAccessManager *m_network = nullptr;
};

} // namespace splitrock
