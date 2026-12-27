// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QFile>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>

#include <memory>

class QNetworkAccessManager;
class QNetworkReply;

namespace splitrock {

// The model Ask runs on this computer, and its one-time download
// (docs/DECISIONS.md, A model by what the computer can run). Only the first
// model in the list that fits the computer is offered, and it is downloaded
// only once the person has said yes.
class LocalModel : public QObject
{
    Q_OBJECT
    // missing, downloading, verifying, ready or failed.
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    // "about 5 GB", for the person.
    Q_PROPERTY(QString size READ size NOTIFY changed)
    // Why this computer gets this model, in plain words.
    Q_PROPERTY(QString why READ why NOTIFY changed)
    // Whose model it is and its licence, as the licence asks.
    Q_PROPERTY(QString credit READ credit NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)

public:
    struct Choice {
        QString id;
        QString file;
        // The exact size, and the SHA-256 the download must have. A model
        // without one is not downloaded.
        qint64 bytes = 0;
        QString sha256;
        QStringList urls;
        QString name;
        QString credit;
        // What it needs: memory in GiB as the system reports it, and a
        // graphics chip that can use this many MiB; 0 when it runs without one.
        double memoryGiB = 0;
        int graphicsMiB = 0;
        // Offered by an earlier version: never downloaded now, but Ask goes on
        // answering with it until the one this computer gets is here, which
        // then takes its place.
        bool earlier = false;
    };

    // The models on offer, larger first, from models.json.
    static QList<Choice> catalog(const QString &path);
    // The first model this computer meets the needs of; none, with an empty
    // id, for a computer too small for any.
    static Choice choose(const QList<Choice> &catalog, double memoryGiB, int graphicsMiB);
    // The computer's memory, in GiB, from /proc/meminfo (root for tests).
    static double memoryGiB(const QString &root = QStringLiteral("/"));
    // How many MiB the roomiest graphics chip a model can run on has, from
    // llama.cpp's own list of devices, as `llama-server --list-devices` prints
    // it: 0 with none, or only a software one.
    static int graphicsMiB(const QString &devices);
    static QString listDevices(const QString &engine);

    // engine is llama-server, models the folder the model is kept in.
    LocalModel(const QString &engine, const QString &cataloguePath, const QString &models, QObject *parent = nullptr);
    ~LocalModel() override;

    // Reads the computer and picks the model. Runs llama-server once, so it
    // is not done at construction.
    void survey();
    // For tests: the computer as given rather than read.
    void surveyAs(double memoryGiB, int graphicsMiB);

    QString engine() const { return m_engine; }
    Choice choice() const { return m_choice; }
    // The model's file, where it is kept once downloaded.
    QString path() const;
    // How many of the model's layers go to the graphics chip.
    QString layers() const { return m_graphics ? QStringLiteral("99") : QStringLiteral("0"); }
    bool isReady() const { return m_state == QLatin1String("ready"); }
    // Whether this computer is too small for any model on offer.
    bool tooSmall() const { return m_surveyed && m_choice.id.isEmpty(); }
    // The model Ask answers with: the one this computer gets, or one from an
    // earlier version that is still here. Empty with neither.
    QString answersWith() const;

    QString state() const { return m_state; }
    double progress() const { return m_progress; }
    QString size() const;
    QString why() const;
    QString name() const { return m_choice.name; }
    QString credit() const { return m_choice.credit; }
    QString problem() const { return m_problem; }

    Q_INVOKABLE void download();
    Q_INVOKABLE void cancel();
    // Deletes the model, one from an earlier version, and any part of a
    // download, from this computer.
    Q_INVOKABLE void remove();

Q_SIGNALS:
    void changed();
    // The person removed it, not that it was never here.
    void removed();

private:
    void setState(const QString &state, const QString &problem = QString());
    void tryUrl(int index);
    void verify();
    void removeEarlier();

    QString m_engine;
    QString m_cataloguePath;
    QString m_models;
    Choice m_choice;
    // The files of models only an earlier version offered.
    QStringList m_earlier;
    bool m_surveyed = false;
    double m_memory = 0;
    bool m_graphics = false;
    QString m_state = QStringLiteral("missing");
    QString m_problem;
    double m_progress = 0;
    QNetworkAccessManager *m_network = nullptr;
    QPointer<QNetworkReply> m_reply;
    std::unique_ptr<QFile> m_part;
};

} // namespace splitrock
