// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

namespace splitrock::agent {

// One job as a window shows it (docs/AGENT.md § The window): the person's
// words, what was looked at, the plan and its answer, how each change went, and
// putting them back. It asks Ask's program over the bus and decides nothing.
//
// Where the model isn't here yet, it says so and waits: the download starts
// only on the person's tap, and the words they typed are kept until it is done.
class Client : public QObject
{
    Q_OBJECT
    // asking (nothing asked yet), needsModel, downloading, starting, looking,
    // plan, making, ended or puttingBack; checking, while Core sees where a
    // job that was cut off had come to; and setDown, for one that waits to be
    // picked up again.
    Q_PROPERTY(QString phase READ phase NOTIFY changed)
    Q_PROPERTY(QString words READ words NOTIFY changed)
    Q_PROPERTY(QStringList looks READ looks NOTIFY changed)
    // The plan before the person, or being made: words, kind, went and says.
    Q_PROPERTY(QVariantList steps READ steps NOTIFY changed)
    // What the model says it found, for above the plan.
    Q_PROPERTY(QString found READ found NOTIFY changed)
    // Whether the plan is what is left of a job that was cut off. steps then
    // begins with those that are settled.
    Q_PROPERTY(bool cutOff READ cutOff NOTIFY changed)
    // Whether the job goes on when the window closes.
    Q_PROPERTY(bool kept READ kept NOTIFY changed)
    // What was said before in this conversation, oldest first: words, says, and
    // steps, each with words, says and went, empty for a plan that was let go.
    Q_PROPERTY(QVariantList earlier READ earlier NOTIFY changed)
    // How it ended (Agent.h).
    Q_PROPERTY(QVariantMap result READ result NOTIFY changed)
    // The model, as Ask describes it: name, size, credit, why, progress,
    // problem.
    Q_PROPERTY(QVariantMap model READ model NOTIFY modelChanged)

public:
    explicit Client(const QDBusConnection &bus, QObject *parent = nullptr);

    QString phase() const { return m_phase; }
    QString words() const { return m_words; }
    QStringList looks() const { return m_looks; }
    QVariantList steps() const { return m_steps; }
    QString found() const { return m_found; }
    bool cutOff() const { return m_cutOff; }
    bool kept() const { return m_kept; }
    QVariantList earlier() const { return m_earlier; }
    QVariantMap result() const { return m_result; }
    QVariantMap model() const { return m_model; }
    bool working() const;

    // Starts on the person's words, as the next in the conversation; with none,
    // it only stands ready. Said while a plan waits, they are the answer to it:
    // that plan goes, and nothing in it is made.
    Q_INVOKABLE void ask(const QString &words);
    // Shows the job the window left, or one that was cut off, if there is one.
    Q_INVOKABLE void open();
    Q_INVOKABLE void yes();
    Q_INVOKABLE void no();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void putBack();
    // Each only after the person's tap.
    Q_INVOKABLE void download();
    Q_INVOKABLE void notNow();
    // The window closed. A job under way goes on without it, or stops where
    // it isn't one that is kept.
    Q_INVOKABLE void end();

Q_SIGNALS:
    void changed();
    void modelChanged();
    // What was made is too long ago to go back from here; What changed has it.
    void openChanges();
    // An earlier job came first, so these words weren't asked: the window
    // keeps them for after it.
    void wordsKept(const QString &words);

private Q_SLOTS:
    void onStarting(uint id);
    void onLooked(uint id, const QString &what);
    void onPlanned(uint id, const QVariantMap &plan);
    void onMaking(uint id, int step);
    void onMade(uint id, int step, const QVariantMap &result);
    void onEnded(uint id, const QVariantMap &result);
    void onPutBackEnded(uint id, const QVariantMap &result);
    void onModel(const QVariantMap &model);

private:
    void setPhase(const QString &phase);
    void begin();
    // The exchange on the page joins the earlier ones.
    void remember();
    bool mine(uint id);
    void clear();
    void adopt(const QVariantMap &job);
    void ended();
    void finish(const QString &outcome, const QString &text);
    void call(const QString &path, const QString &method, const QVariantList &arguments,
              const std::function<void(const QVariant &answer, bool ok)> &done = {});

    QDBusConnection m_bus;
    QDBusServiceWatcher m_watch;
    QString m_phase = QStringLiteral("asking");
    QString m_words;
    uint m_id = 0;
    // Asked for, and its number not yet here.
    bool m_opening = false;
    // Whether there is an earlier job has been asked, and not answered yet;
    // and words asked meanwhile.
    bool m_finding = false;
    QString m_next;
    QVariantList m_earlier;
    QStringList m_looks;
    QString m_plan;
    QVariantList m_steps;
    QString m_found;
    // How many of the steps were settled before this plan.
    int m_before = 0;
    bool m_cutOff = false;
    bool m_kept = false;
    QVariantMap m_result;
    QVariantMap m_model;
};

} // namespace splitrock::agent
