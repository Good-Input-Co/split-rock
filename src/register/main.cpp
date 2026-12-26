// SPDX-License-Identifier: GPL-2.0-or-later
//
// split-rock-register: the register, Split Rock's system service, and the
// small client the Helpers run to reach it (docs/REGISTER.md).
//
//   split-rock-register serve       the service, as systemd starts it
//   split-rock-register call JOB [ARGUMENT...]
//                                   runs one job through the register and
//                                   prints its output, ending with the job's
//                                   exit code: what a Helper runs in place of
//                                   the password prompt and split-rock-admin,
//                                   for the jobs the register carries
//   split-rock-register carries     the Helper jobs the register carries, one
//                                   a line; nothing when it isn't running
//
// The service's folders come from the environment its unit sets:
// SPLIT_ROCK_STATE (the record and Protector's folder; /var/lib/split-rock by
// default, inputOS's record compartment on inputOS) and SPLIT_ROCK_SETTINGS
// (which Helper jobs it carries; /etc/split-rock/register.conf).

#include "register/Authority.h"
#include "register/HomeCopies.h"
#include "register/Jobs.h"
#include "register/Protector.h"
#include "register/Record.h"
#include "register/Register.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QJsonObject>
#include <QDBusServiceWatcher>
#include <QTextStream>
#include <QTimer>
#include <vector>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <csignal>
#include <cerrno>
#include <QStandardPaths>
#include <QSaveFile>
#include <QFileInfo>

#include <cstdio>

using namespace splitrock::reg;

namespace {

QDBusConnection systemBus()
{
    return QDBusConnection::systemBus();
}

int serve()
{
    QDBusConnection bus = systemBus();
    if (!bus.isConnected()) {
        std::fprintf(stderr, "split-rock-register: the system bus can't be reached\n");
        return 1;
    }
    const QString state = qEnvironmentVariable("SPLIT_ROCK_STATE", QStringLiteral("/var/lib/split-rock"));
    Record record(state + QStringLiteral("/record"));
    Authority authority(bus);
    Register::Options options;
    options.admin = {qEnvironmentVariable("SPLIT_ROCK_ADMIN", QStringLiteral(SPLIT_ROCK_ADMIN_HELPER))};
    options.logs = qEnvironmentVariable("SPLIT_ROCK_ADMIN_LOGS");
    options.settings = qEnvironmentVariable("SPLIT_ROCK_SETTINGS", QStringLiteral("/etc/split-rock/register.conf"));
    // Each change runs on its own, in this program's job mode: as a systemd
    // unit of its own where systemd runs the computer, so stopping or
    // restarting the register never stops an update halfway, and with
    // shutdown and sleep held off while it runs.
    options.jobs = qEnvironmentVariable("SPLIT_ROCK_JOBS", QStringLiteral("/run/split-rock/jobs"));
    options.cmdline = qEnvironmentVariable("SPLIT_ROCK_CMDLINE", QStringLiteral("/proc/cmdline"));
    options.wrapper = {QCoreApplication::applicationFilePath(), QStringLiteral("job")};
    const bool systemd = ::geteuid() == 0 && QFileInfo::exists(QStringLiteral("/run/systemd/system"));
    const QString launch = qEnvironmentVariable("SPLIT_ROCK_JOB_LAUNCH", systemd ? QStringLiteral("systemd") : QStringLiteral("direct"));
    const QString systemdRun = QStandardPaths::findExecutable(QStringLiteral("systemd-run"));
    if (launch == QLatin1String("systemd") && !systemdRun.isEmpty())
        // Its arguments go to the job as they are: systemd fills in $NAME
        // unless told not to (systemd 254 and later).
        options.launch = {systemdRun, QStringLiteral("--quiet"), QStringLiteral("--collect"), QStringLiteral("--no-block"),
                          QStringLiteral("--expand-environment=no"),
                          QStringLiteral("--service-type=exec"), QStringLiteral("--property=KillMode=mixed")};
    const QString inhibit = QStandardPaths::findExecutable(QStringLiteral("systemd-inhibit"));
    if (systemd && !inhibit.isEmpty())
        options.inhibit = {inhibit, QStringLiteral("--what=shutdown:sleep"), QStringLiteral("--mode=block"),
                           QStringLiteral("--who=Split Rock")};
    Register reg(&record, &authority, options);

    Protector::Options protecting;
    protecting.folder = state + QStringLiteral("/protector");
    protecting.passwd = qEnvironmentVariable("SPLIT_ROCK_PASSWD", QStringLiteral("/etc/passwd"));
    protecting.systemRoot = qEnvironmentVariable("SPLIT_ROCK_ROOT");
    protecting.auditLog = qEnvironmentVariable("SPLIT_ROCK_AUDIT_LOG", QStringLiteral("/var/log/audit/audit.log"));
    protecting.auditRules = qEnvironmentVariable("SPLIT_ROCK_AUDIT_RULES",
                                                 QStringLiteral(SPLIT_ROCK_DATA "/protector/60-split-rock-protector.rules"));
    protecting.tightening = qEnvironmentVariable("SPLIT_ROCK_TIGHTENING", QStringLiteral(SPLIT_ROCK_DATA "/protector"));
    if (qEnvironmentVariableIsSet("SPLIT_ROCK_SCANNER"))
        protecting.scanner = qEnvironmentVariable("SPLIT_ROCK_SCANNER").split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (qEnvironmentVariableIsSet("SPLIT_ROCK_AUDITCTL"))
        protecting.auditctl = qEnvironmentVariable("SPLIT_ROCK_AUDITCTL").split(QLatin1Char(' '), Qt::SkipEmptyParts);
    protecting.copied = qEnvironmentVariable("SPLIT_ROCK_HOME_COPIED", QStringLiteral("/home"));
    protecting.snapshots = qEnvironmentVariable("SPLIT_ROCK_HOME_COPIES", protecting.copied + QStringLiteral("/.snapshots"));
    protecting.bring = {QCoreApplication::applicationFilePath(), QStringLiteral("bring")};
    Protector protector(&record, protecting);
    reg.setProtector(&protector);
    QObject::connect(&protector, &Protector::alerted, &reg, &Register::sendAlert);
    // A closed alert goes the same way, as {"closed": id}, so Core takes its
    // island down and an open Protector window reads again.
    QObject::connect(&protector, &Protector::closed, &reg, [&reg](const QString &id, int owner) {
        reg.sendAlert(QJsonObject{{QStringLiteral("closed"), id}, {QStringLiteral("for"), owner}});
    });

    if (!reg.publish(bus) || !bus.registerService(QString::fromLatin1(Register::Service))) {
        std::fprintf(stderr, "split-rock-register: the name is taken or not allowed: %s\n",
                     qPrintable(bus.lastError().message()));
        return 1;
    }
    QTimer::singleShot(0, &protector, &Protector::start);
    return QCoreApplication::exec();
}

bool running(QDBusConnection bus)
{
    return bus.isConnected() && bus.interface()->isServiceRegistered(QString::fromLatin1(Register::Service)).value();
}

int carries()
{
    QDBusConnection bus = systemBus();
    if (!running(bus))
        return 0;
    QDBusMessage call = QDBusMessage::createMethodCall(QString::fromLatin1(Register::Service), QString::fromLatin1(Register::Path),
                                                       QString::fromLatin1(Register::Interface), QStringLiteral("Carries"));
    const QDBusReply<QStringList> reply = bus.call(call, QDBus::Block, 3000);
    if (!reply.isValid())
        return 0;
    QTextStream out(stdout);
    for (const QString &job : reply.value())
        out << job << '\n';
    return 0;
}

// Receives the job's lines and its end, and ends the program with its exit
// code.
class Caller : public QObject
{
    Q_OBJECT
public:
    QString ticket;
    QStringList early;
    int exitCode = -1;
    bool ended = false;

public Q_SLOTS:
    void onLine(const QString &forTicket, const QString &text)
    {
        if (ticket.isEmpty()) {
            early << forTicket + QLatin1Char('\n') + text;
            return;
        }
        if (forTicket == ticket)
            print(text);
    }
    void onFinished(const QString &forTicket, int code)
    {
        if (ticket.isEmpty()) {
            early << forTicket + QStringLiteral("\n\x01") + QString::number(code);
            return;
        }
        if (forTicket != ticket)
            return;
        exitCode = code;
        ended = true;
        QCoreApplication::exit(0);
    }

public:
    void print(const QString &text)
    {
        std::fputs(text.toUtf8().constData(), stdout);
        std::fputc('\n', stdout);
        std::fflush(stdout);
    }
    void replay()
    {
        for (const QString &one : std::as_const(early)) {
            const QString forTicket = one.section(QLatin1Char('\n'), 0, 0);
            const QString rest = one.section(QLatin1Char('\n'), 1);
            if (forTicket != ticket)
                continue;
            if (rest.startsWith(QLatin1Char('\x01'))) {
                exitCode = rest.mid(1).toInt();
                ended = true;
            } else {
                print(rest);
            }
        }
        early.clear();
    }
};

// A change still running on its own when the call had to end.
constexpr int StillRunning = 124;

int call(const QStringList &arguments)
{
    if (arguments.isEmpty()) {
        std::fprintf(stderr, "split-rock-register: call takes a job\n");
        return 2;
    }
    QDBusConnection bus = systemBus();
    if (!running(bus)) {
        std::fprintf(stderr, "split-rock-register: the register isn't running\n");
        return 125;
    }
    Caller caller;
    const QString service = QString::fromLatin1(Register::Service);
    const QString path = QString::fromLatin1(Register::Path);
    const QString interface = QString::fromLatin1(Register::Interface);
    bus.connect(service, path, interface, QStringLiteral("Line"), &caller, SLOT(onLine(QString, QString)));
    bus.connect(service, path, interface, QStringLiteral("Finished"), &caller, SLOT(onFinished(QString, int)));
    // A register that stops mid-job never sends the end: the call ends
    // with 125, as when it isn't running, rather than wait for ever.
    // A change, though, runs on by itself, and the register follows it to
    // its end when it comes back: that call ends with 124, still running.
    const Job *named = findJob(arguments.first());
    const bool change = named && !named->readOnly;
    const auto stopped = [change] {
        if (change) {
            std::fprintf(stdout, "Still running: it carries on by itself, and What changed shows when it's done.\n");
            std::fflush(stdout);
            return StillRunning;
        }
        std::fprintf(stderr, "split-rock-register: the register stopped before the job finished\n");
        return 125;
    };
    QDBusServiceWatcher gone(service, bus, QDBusServiceWatcher::WatchForUnregistration);
    QObject::connect(&gone, &QDBusServiceWatcher::serviceUnregistered, &caller, [&caller, stopped] {
        if (caller.ended)
            return;
        caller.exitCode = stopped();
        caller.ended = true;
        QCoreApplication::exit(0);
    });
    QDBusMessage start = QDBusMessage::createMethodCall(service, path, interface, QStringLiteral("Start"));
    start << arguments.first() << QStringList(arguments.mid(1));
    const QDBusReply<QString> reply = bus.call(start, QDBus::Block, 10000);
    if (!reply.isValid()) {
        std::fprintf(stderr, "split-rock-register: refused: %s\n", qPrintable(reply.error().message()));
        return 2;
    }
    caller.ticket = reply.value();
    caller.replay();
    if (!caller.ended && !running(bus))
        return stopped();
    if (!caller.ended)
        QCoreApplication::exec();
    return caller.exitCode;
}

// A change on its own: runs PROGRAM with its output in FOLDER/output, and
// once it ends writes its exit code to FOLDER/exit. It writes "PID STARTTIME"
// to FOLDER/pid first, and leads a process group of its own, so the register
// can tell it still runs and stop all of it.
int job(const QStringList &arguments)
{
    const qsizetype dash = arguments.indexOf(QStringLiteral("--"));
    if (dash != 1 || arguments.size() < 3) {
        std::fprintf(stderr, "split-rock-register: job takes a folder, --, and a program\n");
        return 2;
    }
    const QByteArray folder = QFile::encodeName(arguments.first());
    ::setsid();
    ::signal(SIGHUP, SIG_IGN);
    ::signal(SIGPIPE, SIG_IGN);
    const int out = ::open((folder + "/output").constData(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (out < 0)
        return 2;
    // Its own start time, from /proc, beside its number.
    QFile stat(QStringLiteral("/proc/self/stat"));
    QByteArray started;
    if (stat.open(QIODevice::ReadOnly)) {
        const QByteArray line = stat.readAll();
        const QList<QByteArray> fields = line.mid(line.lastIndexOf(')') + 2).split(' ');
        started = fields.value(19);
    }
    {
        QSaveFile pid(QFile::decodeName(folder + "/pid"));
        if (!pid.open(QIODevice::WriteOnly) || pid.write(QByteArray::number(qint64(::getpid())) + ' ' + started) < 0 || !pid.commit())
            return 2;
    }
    std::vector<QByteArray> words;
    for (const QString &word : arguments.mid(2))
        words.push_back(QFile::encodeName(word));
    std::vector<char *> argv;
    for (QByteArray &word : words)
        argv.push_back(word.data());
    argv.push_back(nullptr);
    const pid_t child = ::fork();
    if (child < 0)
        return 2;
    if (child == 0) {
        ::signal(SIGHUP, SIG_DFL);
        ::signal(SIGPIPE, SIG_DFL);
        const int in = ::open("/dev/null", O_RDONLY);
        ::dup2(in, 0);
        ::dup2(out, 1);
        ::dup2(out, 2);
        ::execv(argv.front(), argv.data());
        ::_exit(127);
    }
    int status = 0;
    while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {
    }
    const int code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    QSaveFile exit(QFile::decodeName(folder + "/exit"));
    if (!exit.open(QIODevice::WriteOnly) || exit.write(QByteArray::number(code)) < 0 || !exit.commit())
        return 2;
    return code;
}

// One file back from an hourly copy, for Protector's home-bring: run as the
// administrator, it reads the copy, then becomes the person to write.
//   bring SNAPSHOTS NUMBER HOME HOMEPATH FILE UID GID
int bring(const QStringList &arguments)
{
    if (arguments.size() != 7) {
        std::fprintf(stderr, "split-rock-register: bring takes seven arguments\n");
        return 2;
    }
    QString wrote;
    QString why;
    const int code = bringBack(arguments.at(0), arguments.at(1).toInt(), arguments.at(2), arguments.at(3), arguments.at(4),
                               arguments.at(5).toUInt(), arguments.at(6).toUInt(), &wrote, &why);
    if (code == 0)
        std::fprintf(stdout, "brought back as %s\n", QFile::encodeName(wrote).constData());
    else
        std::fprintf(stdout, "refused: %s\n", why.toUtf8().constData());
    return code;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("split-rock-register"));
    const QStringList arguments = app.arguments().mid(1);
    const QString what = arguments.value(0);
    if (what == QLatin1String("serve"))
        return serve();
    if (what == QLatin1String("call"))
        return call(arguments.mid(1));
    if (what == QLatin1String("carries"))
        return carries();
    if (what == QLatin1String("job"))
        return job(arguments.mid(1));
    if (what == QLatin1String("bring"))
        return bring(arguments.mid(1));
    std::fprintf(stderr, "usage: split-rock-register serve | call JOB [ARGUMENT...] | carries\n");
    return 2;
}

#include "main.moc"
