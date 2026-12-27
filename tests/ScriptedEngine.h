// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>

using Call = std::pair<QString, QJsonObject>;
using Calls = QList<Call>;

inline QJsonObject said(const QString &words)
{
    return {{QStringLiteral("role"), QStringLiteral("assistant")}, {QStringLiteral("content"), words}};
}

inline QJsonObject called(const Calls &calls)
{
    static int number = 0;
    QJsonArray list;
    for (const Call &call : calls)
        list.append(QJsonObject{{QStringLiteral("id"), QStringLiteral("c%1").arg(++number)},
                                {QStringLiteral("type"), QStringLiteral("function")},
                                {QStringLiteral("function"), QJsonObject{{QStringLiteral("name"), call.first},
                                                                        {QStringLiteral("arguments"), QString::fromUtf8(QJsonDocument(call.second).toJson())}}}});
    return {{QStringLiteral("role"), QStringLiteral("assistant")}, {QStringLiteral("content"), QString()}, {QStringLiteral("tool_calls"), list}};
}

inline QJsonObject showPlan()
{
    return called({{QStringLiteral("show_plan"), {{QStringLiteral("title"), QStringLiteral("Something harmless")}}}});
}

inline QJsonObject finish(const char *outcome, const QString &words)
{
    return called({{QStringLiteral("finish"), {{QStringLiteral("outcome"), QLatin1String(outcome)}, {QStringLiteral("words"), words}}}});
}

inline Call move(const char *match, const char *from = "Downloads", const char *to = "Papers")
{
    return {QStringLiteral("files_move"), {{QStringLiteral("from"), QLatin1String(from)}, {QStringLiteral("match"), QLatin1String(match)}, {QStringLiteral("to"), QLatin1String(to)}}};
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
                    const QJsonObject message = turns.isEmpty() || length == 0 ? said(QStringLiteral("Done.")) : turns.takeFirst();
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
