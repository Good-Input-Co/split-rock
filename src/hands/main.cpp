// SPDX-License-Identifier: GPL-2.0-or-later
//
// split-rock-hands: the few jobs the agent in tools/agent-trial may do to this
// account, on the session bus for the broker. An experiment: built only with
// SPLIT_ROCK_HANDS, and never installed.

#include "app/ChangeRunner.h"
#include "hands/Hands.h"
#include "hands/HandsService.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDir>

using namespace splitrock;

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("split-rock-hands"));
    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption skills(QStringLiteral("skills"), QStringLiteral("The folder of settings skills."), QStringLiteral("DIR"));
    parser.addOption(skills);
    parser.process(app);

    ChangeRunner runner;
    hands::Hands hands(&runner, {QDir(parser.value(skills)).absolutePath(), QDir::homePath()});
    hands::HandsService service(&hands);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!service.publish(bus) || !bus.registerService(QLatin1String(hands::HandsService::Service))) {
        qWarning("split-rock-hands: the session bus has no room for it");
        return 1;
    }
    return app.exec();
}
