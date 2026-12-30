// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>

// What a model answers in one turn (src/agent/Loop.cpp). A test says a fact or
// a thing Core can do by some of its words, and here it becomes the number the
// model was given it by.
inline QJsonObject answers(const QStringList &facts, const char *adds = "nothing", const QString &say = {})
{
    QJsonObject step{{QStringLiteral("wants"), QStringLiteral("to know")}, {QStringLiteral("facts"), QJsonArray::fromStringList(facts)}, {QStringLiteral("fits"), QJsonArray()},
                     {QStringLiteral("does"), QStringLiteral("answer")}, {QStringLiteral("adds"), QLatin1String(adds)}};
    if (!say.isEmpty())
        step.insert(QStringLiteral("say"), say);
    return step;
}

inline QJsonObject chats(const QString &say) { return answers({}, "friendly words", say); }

inline QJsonObject asks(const QString &question, const QStringList &facts = {})
{
    return {{QStringLiteral("wants"), QStringLiteral("something")}, {QStringLiteral("facts"), QJsonArray::fromStringList(facts)}, {QStringLiteral("fits"), QJsonArray()},
            {QStringLiteral("does"), QStringLiteral("ask")}, {QStringLiteral("question"), question}};
}

inline QJsonObject plans(const QStringList &fits)
{
    return {{QStringLiteral("wants"), QStringLiteral("that done")}, {QStringLiteral("facts"), QJsonArray()}, {QStringLiteral("fits"), QJsonArray::fromStringList(fits)},
            {QStringLiteral("does"), QStringLiteral("plan")}};
}

inline QJsonObject move(const char *files, const char *from = "Downloads", const char *to = "Papers")
{
    return {{QStringLiteral("files"), QLatin1String(files)}, {QStringLiteral("from"), QLatin1String(from)}, {QStringLiteral("but not"), QString()}, {QStringLiteral("to"), QLatin1String(to)}};
}

inline QJsonObject moves(const QList<QJsonObject> &all, const QStringList &also = {})
{
    QJsonObject step = plans(QStringList{QStringLiteral("move files")} + also);
    QJsonArray list;
    for (const QJsonObject &each : all)
        list.append(each);
    step.insert(QStringLiteral("moves"), list);
    return step;
}

inline QString inNumbers(QJsonObject step, const QJsonArray &messages)
{
    QStringList lines;
    for (const QJsonValue &message : messages) {
        if (message.toObject().value(QStringLiteral("role")) != QLatin1String("assistant"))
            lines += message.toObject().value(QStringLiteral("content")).toString().split(QLatin1Char('\n'));
    }
    const auto number = [&lines](const QString &words, bool doing) {
        for (auto line = lines.crbegin(); line != lines.crend(); ++line) {
            const QString n = line->section(QStringLiteral(". "), 0, 0);
            bool is = false;
            n.mid(doing ? 1 : 0).toInt(&is);
            if (is && n.startsWith(QLatin1Char('a')) == doing && line->contains(words))
                return n;
        }
        return words;
    };
    QJsonArray facts, fits;
    for (const QJsonValue &one : step.value(QStringLiteral("facts")).toArray())
        facts.append(one.isString() ? number(one.toString(), false).toInt() : one.toInt());
    static const QStringList own{QStringLiteral("move files"), QStringLiteral("new note"), QStringLiteral("get an app")};
    for (const QJsonValue &one : step.value(QStringLiteral("fits")).toArray())
        fits.append(own.contains(one.toString()) ? one.toString() : number(one.toString(), true));
    step.insert(QStringLiteral("facts"), facts);
    step.insert(QStringLiteral("fits"), fits);
    for (const char *key : {"because", "reason"}) {
        if (const QJsonValue one = step.value(QLatin1String(key)); one.isString())
            step.insert(QLatin1String(key), number(one.toString(), false).toInt());
    }
    return QString::fromUtf8(QJsonDocument(step).toJson(QJsonDocument::Compact));
}

// A pretend llama-server that gives a job's turns.
class ScriptedEngine : public QObject
{
public:
    QList<QJsonObject> turns;
    QList<QJsonObject> asked;
    // Never answers, as a model that is still working it out.
    bool hold = false;

    ScriptedEngine()
    {
        m_server.listen(QHostAddress::LocalHost, 0);
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                    m_heard[socket] += socket->readAll();
                    const QByteArray &all = m_heard[socket];
                    const qsizetype end = all.indexOf("\r\n\r\n");
                    const qsizetype at = all.toLower().indexOf("content-length:");
                    const qsizetype length = at < 0 || at > end ? 0 : all.mid(at + 15, all.indexOf("\r\n", at) - at - 15).trimmed().toInt();
                    if (end < 0 || all.size() < end + 4 + length)
                        return;
                    if (length > 0)
                        asked.append(QJsonDocument::fromJson(all.mid(end + 4)).object());
                    if (hold && length > 0) {
                        m_heard.remove(socket);
                        return;
                    }
                    const QString text = turns.isEmpty() || length == 0 ? QStringLiteral("Done.") : inNumbers(turns.takeFirst(), asked.last().value(QStringLiteral("messages")).toArray());
                    const QJsonObject message{{QStringLiteral("role"), QStringLiteral("assistant")}, {QStringLiteral("content"), text}};
                    const QByteArray body = QJsonDocument(QJsonObject{{QStringLiteral("choices"), QJsonArray{QJsonObject{{QStringLiteral("message"), message}}}}}).toJson();
                    m_heard.remove(socket);
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                                  + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                    socket->disconnectFromHost();
                });
            }
        });
    }
    QString url() const { return QStringLiteral("http://127.0.0.1:%1").arg(m_server.serverPort()); }

private:
    QTcpServer m_server;
    QHash<QTcpSocket *, QByteArray> m_heard;
};
