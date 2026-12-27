// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>

namespace splitrock::ask {

// How a model is run when it isn't to answer in words: llama-server's own
// arguments in place of Ask's, and the memory another model beside it is
// using, which the system counts as free until it is needed.
struct EngineShape {
    QStringList arguments;
    qint64 beside = 0;
};

// llama-server, started inside the fence (Fence.h) on a free local port with a
// key only Ask knows, so no other program on the computer can use the model.
// It is stopped with Ask, or by stop().
class Engine : public QObject
{
    Q_OBJECT

public:
    explicit Engine(QObject *parent = nullptr);
    ~Engine() override;

    // The engine program and the model file, and how many of the model's
    // layers go to the graphics chip: "99" for all, "0" for none.
    void start(const QString &engine, const QString &model, const QString &layers, const EngineShape &shape = {});
    // A llama-server already running instead, for tests and trials.
    void use(const QUrl &server);
    void stop();

    bool isUp() const { return m_up; }
    bool isStarting() const { return m_starting; }
    // The model file it is running or starting.
    QString model() const { return m_model; }
    // How much memory a model needs free to run, in bytes, beside its file's
    // size; and how much the computer has free now (root for tests), or -1
    // when it doesn't say.
    static qint64 needs(qint64 fileBytes) { return fileBytes + fileBytes / 10; }
    static qint64 freeNow(const QString &root = QStringLiteral("/"));
    QUrl url() const { return m_url; }
    QString key() const { return m_key; }
    QString problem() const { return m_problem; }

    // How long the model may take to load, in milliseconds.
    void setLoadLimit(int ms) { m_loadLimit = ms; }

Q_SIGNALS:
    void up();
    void down(const QString &problem);

private:
    void fail(const QString &why);
    void waitForHealth();

    QPointer<QProcess> m_process;
    QByteArray m_output;
    QNetworkAccessManager m_network;
    QElapsedTimer m_clock;
    QTimer m_poll;
    QUrl m_url;
    QString m_model;
    QString m_key;
    QString m_problem;
    bool m_up = false;
    bool m_starting = false;
    int m_loadLimit = 300000;
};

} // namespace splitrock::ask
