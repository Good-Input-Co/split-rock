// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/Trial.h"

#include "agent/Agent.h"
#include "agent/Computer.h"
#include "agent/Job.h"
#include "agent/ThisComputer.h"
#include "desk/Model.h"

#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

#include <cstdio>
#include <iostream>
#include <memory>
#include <string>

namespace splitrock::agent {

namespace {

void say(const QJsonObject &object)
{
    std::fputs(QJsonDocument(object).toJson(QJsonDocument::Compact).constData(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

std::optional<QJsonObject> hear()
{
    std::string line;
    if (!std::getline(std::cin, line))
        return std::nullopt;
    return QJsonDocument::fromJson(QByteArray::fromStdString(line)).object();
}

QJsonObject asked(const char *what, const QString &tool, const QVariantMap &args)
{
    say({{QStringLiteral("want"), QLatin1String(what)}, {QStringLiteral("tool"), tool}, {QStringLiteral("args"), QJsonObject::fromVariantMap(args)}});
    return hear().value_or(QJsonObject());
}

class Pretend : public Sight, public Hands
{
public:
    QStringList tools;
    QStringList has;
    QString say;

    QStringList offers() const override { return tools; }
    QStringList areas() const override { return has; }
    QString areasSay() const override { return say; }
    void look(const QString &tool, const QVariantMap &args, const std::function<void(const QJsonValue &)> &done) override
    {
        done(asked("look", tool, args).value(QStringLiteral("result")));
    }
    void would(const QString &tool, const QVariantMap &args, const std::function<void(const Would &)> &done) override
    {
        const QJsonObject got = asked("would", tool, args);
        // A change's title, turned round by Core's own rule.
        const Eyes::Back back = got.contains(QStringLiteral("title")) ? Eyes::otherWay(got.value(QStringLiteral("title")).toString()) : Eyes::Back{};
        done({got.value(QStringLiteral("refused")).toString(), got.value(QStringLiteral("already")).toString(),
              {tool, args, back.would + got.value(QStringLiteral("words")).toString(),
               {{QStringLiteral("so"), back.so + got.value(QStringLiteral("so")).toString()}, {QStringLiteral("name"), got.value(QStringLiteral("name")).toString()},
                {QStringLiteral("takes"), got.value(QStringLiteral("takes")).toVariant().toStringList()}, {QStringLiteral("choices"), got.value(QStringLiteral("choices")).toVariant()}}}});
    }
    void make(const Step &step, const QString &, const Mark &, const std::function<void(const Made &)> &done) override
    {
        const QJsonObject got = asked("make", step.tool, step.args);
        done({got.value(QStringLiteral("went")).toString(), got.value(QStringLiteral("says")).toString(),
              got.value(QStringLiteral("change")).toString()});
    }
    void putBack(const QString &, const std::function<void(const QString &)> &done) override { done({}); }
};

} // namespace

int trial(const QUrl &server)
{
    Talk talk;
    while (const std::optional<QJsonObject> task = hear()) {
        // The next words in the same conversation, or a fresh one.
        if (!task->value(QStringLiteral("goes on")).toBool())
            talk.clear();
        QString ask = task->value(QStringLiteral("ask")).toString();
        uint number = 1;
        Pretend computer;
        computer.tools = task->value(QStringLiteral("offers")).toVariant().toStringList();
        computer.has = task->value(QStringLiteral("areas")).toVariant().toStringList();
        computer.say = task->value(QStringLiteral("areasSay")).toString();
        LocalMind mind;
        mind.use(std::make_unique<desk::Model>(server, QString()));
        Job job(&mind, &computer, &computer);
        QEventLoop loop;
        QElapsedTimer clock;
        QObject::connect(&job, &Job::planned, &loop, [&](uint id, const QVariantMap &plan) {
            say({{QStringLiteral("want"), QStringLiteral("yes")},
                 {QStringLiteral("found"), plan.value(QStringLiteral("found")).toString()},
                 {QStringLiteral("steps"), QJsonArray::fromVariantList(plan.value(QStringLiteral("steps")).toList())}});
            const QJsonObject heard = hear().value_or(QJsonObject());
            // The person answered it by saying something else.
            if (const QString says = heard.value(QStringLiteral("says")).toString(); !says.isEmpty()) {
                if (job.heard(id, says))
                    return;
                QTimer::singleShot(0, &job, [&, id, says] {
                    if (const std::optional<Talk::Exchange> aside = job.setAside(id))
                        talk.add(*aside);
                    ask = says;
                    job.start(++number, ask, {}, talk);
                });
                return;
            }
            const bool yes = heard.value(QStringLiteral("yes")).toBool();
            const QString token = plan.value(QStringLiteral("token")).toString();
            QTimer::singleShot(0, &job, [&job, id, yes, token] { yes ? job.yes(id, token) : job.no(id, token); });
        });
        QObject::connect(&job, &Job::ended, &loop, [&](uint, const QVariantMap &result) {
            talk.add(job.loop().exchange(ask, result.value(QStringLiteral("text")).toString()));
            say({{QStringLiteral("want"), QStringLiteral("nothing")},
                 {QStringLiteral("outcome"), result.value(QStringLiteral("outcome")).toString()},
                 {QStringLiteral("words"), result.value(QStringLiteral("text")).toString()},
                 {QStringLiteral("turns"), job.loop().turns()},
                 {QStringLiteral("faults"), QJsonArray::fromStringList(job.loop().faults())},
                 {QStringLiteral("messages"), job.loop().messages()},
                 {QStringLiteral("seconds"), clock.elapsed() / 1000.0}});
            loop.quit();
        });
        clock.start();
        QTimer::singleShot(0, &job, [&] { job.start(number, ask, {}, talk); });
        loop.exec();
    }
    return 0;
}

} // namespace splitrock::agent
