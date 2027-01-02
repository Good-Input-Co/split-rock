// SPDX-License-Identifier: GPL-2.0-or-later
//
// The register and Protector (docs/REGISTER.md): the record; the service on a
// bus of the test's own, run as the real program with a stand-in polkit and a
// stand-in split-rock-admin, driven through its own client as a Helper drives
// it; the Helpers' route to it; and each of Protector's rules against folders,
// a passwd file, a scanner and an audit log of the test's own. Nothing here
// reaches the computer's own settings, accounts or audit system.

#include <QDateTime>
#include "app/Admin.h"
#include "app/Chore.h"
#include "register/Authority.h"
#include "register/HomeCopies.h"
#include "register/Jobs.h"
#include "register/Protector.h"
#include "register/Quarantine.h"
#include "register/Register.h"
#include "register/Record.h"
#include "register/Senses.h"
#include "register/Upkeep.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>
#include <QCryptographicHash>
#include <fcntl.h>
#include <memory>

#include <sys/stat.h>
#include <signal.h>
#include <unistd.h>

using namespace splitrock;
using namespace splitrock::reg;

namespace {

void write(const QString &path, const QByteArray &bytes)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(bytes);
}

void append(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Append));
    file.write(bytes);
}

QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// polkit, answering every question with the test's answer, and keeping the
// actions it was asked about.
class PolkitStandIn : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.PolicyKit1.Authority")
public:
    bool allow = true;
    // A refusal the person closed the window on, rather than a wrong password.
    bool dismissed = false;
    QStringList asked;

public Q_SLOTS:
    Q_SCRIPTABLE splitrock::reg::PolkitResult CheckAuthorization(const splitrock::reg::PolkitSubject &subject,
                                                                const QString &action,
                                                                const QMap<QString, QString> &,
                                                                uint flags, const QString &)
    {
        asked << action + QLatin1Char(' ') + subject.kind + QLatin1Char(' ') + QString::number(flags);
        QMap<QString, QString> details;
        if (!allow && dismissed)
            details.insert(QStringLiteral("polkit.dismissed"), QStringLiteral("true"));
        return PolkitResult{allow, false, details};
    }
};

// A Chore whose administrator jobs the test can read.
class OpenChore : public Chore
{
public:
    using Chore::asAdmin;
};

} // namespace

class TestRegister : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    PolkitStandIn m_polkit;
    QProcess m_service;
    QString m_state;

    QString registerProgram() const { return QStringLiteral(REGISTER_PROGRAM); }

    // Runs the client as a Helper does, and gives its output and exit code.
    int call(const QStringList &arguments, QString *output = nullptr)
    {
        QProcess client;
        client.setProcessChannelMode(QProcess::MergedChannels);
        client.start(registerProgram(), QStringList{QStringLiteral("call")} + arguments);
        // The client waits on the bus, which this test's own loop answers.
        QDeadlineTimer deadline(20000);
        while (client.state() != QProcess::NotRunning && !deadline.hasExpired())
            QTest::qWait(20);
        if (output)
            *output = QString::fromUtf8(client.readAll());
        return client.exitStatus() == QProcess::NormalExit ? client.exitCode() : -1;
    }

private Q_SLOTS:
    void aLockedAccountIsToldUntilWhen()
    {
        // 0.2.test5 U1: three wrong tries lock the account for ten minutes.
        const QDateTime base = QDateTime::fromString(QStringLiteral("2026-12-26 21:00:00"), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        const qint64 t = base.toSecsSinceEpoch();
        const QString three = QStringLiteral("alex:\nWhen                Type  Source                                           Valid\n"
                                             "2026-12-26 21:00:00 RHOST                                                   V\n"
                                             "2026-12-26 21:00:20 RHOST                                                   V\n"
                                             "2026-12-26 21:00:40 RHOST                                                   V\n");
        QCOMPARE(splitrock::reg::Register::lockedUntil(three, QString(), t + 60), t + 40 + 600);
        QCOMPARE(splitrock::reg::Register::lockedUntil(three, QString(), t + 700), qint64(0));        // the wait is over
        QCOMPARE(splitrock::reg::Register::lockedUntil(three, QStringLiteral("# deny = 3\ndeny = 10\n"), t + 60), qint64(0));
        QCOMPARE(splitrock::reg::Register::lockedUntil(three, QStringLiteral("unlock_time = 0\n"), t + 60), qint64(-1));
        QCOMPARE(splitrock::reg::Register::lockedUntil(three, QStringLiteral("fail_interval = 30\n"), t + 60), qint64(0));
        QString notCounted = three;
        notCounted.replace(QStringLiteral("V\n"), QStringLiteral("I\n"));
        QCOMPARE(splitrock::reg::Register::lockedUntil(notCounted, QString(), t + 60), qint64(0));
        QVERIFY(Chore::whyFailed(QStringLiteral("Not allowed: this account is locked until %1.").arg(QDateTime::currentSecsSinceEpoch() + 300), 126, QString())
                    .startsWith(QStringLiteral("Too many wrong passwords: this account is locked until ")));
        QVERIFY(Chore::whyFailed(QStringLiteral("Not allowed: this account is locked until an administrator unlocks it."), 126, QString())
                    .contains(QStringLiteral("an administrator")));
    }

    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        // The bus this test runs on stands for the system bus.
        qputenv("DBUS_SYSTEM_BUS_ADDRESS", qgetenv("DBUS_SESSION_BUS_ADDRESS"));
        registerPolkitTypes();
        QDBusConnection bus = QDBusConnection::systemBus();
        QVERIFY(bus.isConnected());
        QVERIFY(bus.registerObject(QStringLiteral("/org/freedesktop/PolicyKit1/Authority"), &m_polkit,
                                   QDBusConnection::ExportScriptableSlots));
        QVERIFY(bus.registerService(QStringLiteral("org.freedesktop.PolicyKit1")));

        // split-rock-admin's stand-in: says what it was asked, as root's jobs
        // print, and takes a second for "slow".
        m_state = m_dir.filePath(QStringLiteral("state"));
        const QString admin = m_dir.filePath(QStringLiteral("admin.sh"));
        write(admin, "#!/bin/sh\n"
                     "echo \"ran $*\" >> \"" + m_dir.filePath(QStringLiteral("ran")).toUtf8() + "\"\n"
                     "case $1 in\n"
                     "update) echo split-rock-pre=5; echo upgrading thing...; echo split-rock-post=6; exit 0 ;;\n"
                     "install) [ \"$4\" = slow ] && sleep 2; echo installing $4; exit 0 ;;\n"
                     "remove) echo 'error: target not found'; exit 1 ;;\n"
                     "restore-list) [ \"$1$2\" = restore-listslow ] && sleep 2; echo '@@ list'; exit 0 ;;\n"
                     "*) exit 2 ;;\n"
                     "esac\n");
        QFile::setPermissions(admin, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        write(m_dir.filePath(QStringLiteral("register.conf")), "[Register]\nJobs=update, install\n");
        write(m_dir.filePath(QStringLiteral("passwd")), "root:x:0:0::/root:/bin/sh\n");

        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("SPLIT_ROCK_STATE"), m_state);
        environment.insert(QStringLiteral("SPLIT_ROCK_ADMIN"), admin);
        environment.insert(QStringLiteral("SPLIT_ROCK_SETTINGS"), m_dir.filePath(QStringLiteral("register.conf")));
        environment.insert(QStringLiteral("SPLIT_ROCK_PASSWD"), m_dir.filePath(QStringLiteral("passwd")));
        environment.insert(QStringLiteral("SPLIT_ROCK_ROOT"), m_dir.filePath(QStringLiteral("root")));
        environment.insert(QStringLiteral("SPLIT_ROCK_SCANNER"), QStringLiteral("/bin/false"));
        environment.insert(QStringLiteral("SPLIT_ROCK_AUDITCTL"), QStringLiteral("/bin/false"));
        environment.insert(QStringLiteral("SPLIT_ROCK_AUDIT_RULES"), QString());
        environment.insert(QStringLiteral("SPLIT_ROCK_JOBS"), m_dir.filePath(QStringLiteral("jobs")));
        environment.insert(QStringLiteral("SPLIT_ROCK_JOB_LAUNCH"), QStringLiteral("direct"));
        write(m_dir.filePath(QStringLiteral("cmdline")), "root=UUID=0 rw\n");
        environment.insert(QStringLiteral("SPLIT_ROCK_CMDLINE"), m_dir.filePath(QStringLiteral("cmdline")));
        m_service.setProcessEnvironment(environment);
        m_service.setProcessChannelMode(QProcess::ForwardedChannels);
        m_service.start(registerProgram(), {QStringLiteral("serve")});
        QTRY_VERIFY_WITH_TIMEOUT(bus.interface()->isServiceRegistered(QStringLiteral("io.github.carlsonjm.splitrock.Register")).value(), 10000);
    }

    void cleanupTestCase()
    {
        m_service.kill();
        m_service.waitForFinished(2000);
    }

    // --- The record ----------------------------------------------------

    void theRecordFoldsEachJobsSteps()
    {
        QTemporaryDir dir;
        Record record(dir.path());
        const QString id = record.newId();
        QVERIFY(record.write({{QStringLiteral("id"), id}, {QStringLiteral("step"), QStringLiteral("asked")},
                              {QStringLiteral("title"), QStringLiteral("Update")}, {QStringLiteral("for"), -1}}));
        QVERIFY(record.write({{QStringLiteral("id"), id}, {QStringLiteral("step"), QStringLiteral("done")}}));
        const QString mine = record.newId();
        QVERIFY(record.write({{QStringLiteral("id"), mine}, {QStringLiteral("step"), QStringLiteral("alert")},
                              {QStringLiteral("for"), 1001}}));
        const QJsonArray all = record.entries();
        QCOMPARE(all.size(), 2);
        // Newest first, each with its steps in order.
        QCOMPARE(all.at(1).toObject().value(QStringLiteral("step")).toString(), QStringLiteral("done"));
        QCOMPARE(all.at(1).toObject().value(QStringLiteral("title")).toString(), QStringLiteral("Update"));
        QCOMPARE(all.at(1).toObject().value(QStringLiteral("steps")).toArray().size(), 2);
        // Another person's own entry isn't shown to someone else.
        QCOMPARE(Record::forUser(all, 1000).size(), 1);
        QCOMPARE(Record::forUser(all, 1001).size(), 2);
        // A line is only ever added.
        QCOMPARE(read(record.file()).count('\n'), 3);
    }

    void jobsAreNamedAndTitled()
    {
        QVERIFY(!findJob(QStringLiteral("sh")));
        QVERIFY(findJob(QStringLiteral("restore-list"))->readOnly);
        QCOMPARE(findJob(QStringLiteral("update"))->action, QStringLiteral("io.github.carlsonjm.splitrock.admin.update"));
        QCOMPARE(titleFor(*findJob(QStringLiteral("install")), {QStringLiteral("Split Rock"), QStringLiteral("1"), QStringLiteral("gimp")}),
                 QStringLiteral("Install gimp"));
        // Only a package's name, in the ask split-rock-admin takes, reaches
        // the password prompt.
        const Job &install = *findJob(QStringLiteral("install"));
        QCOMPARE(titleFor(install, {QStringLiteral("evil"), QStringLiteral("Split Rock"), QStringLiteral("1"), QStringLiteral("firefox")}),
                 install.title);
        QCOMPARE(titleFor(install, {QStringLiteral("Split Rock"), QStringLiteral("1"), QStringLiteral("Your bank needs you")}),
                 install.title);
        QVERIFY(findJob(QStringLiteral("protector-keep"))->own);
        QVERIFY(!findJob(QStringLiteral("remote-login"))->own);
    }

    void eachChangingJobsPromptNamesWhatItChanges()
    {
        const auto title = [](const char *job, const QStringList &arguments) {
            return titleFor(*findJob(QString::fromLatin1(job)), arguments);
        };
        const QString sr = QStringLiteral("Split Rock");
        QCOMPARE(title("update", {sr, QStringLiteral("1")}), QStringLiteral("Update this computer, with a restore point first"));
        QCOMPARE(title("update", {sr, QStringLiteral("0")}), QStringLiteral("Update this computer"));
        QCOMPARE(titleFor(*findJob(QStringLiteral("update")), {sr, QStringLiteral("1")}, false), QStringLiteral("Update this computer"));
        QCOMPARE(title("update-rest", {sr, QStringLiteral("0"), QStringLiteral("linux"), QStringLiteral("mesa")}),
                 QStringLiteral("Update this computer, leaving linux and mesa as they are"));
        QCOMPARE(title("update-rest", {sr, QStringLiteral("0"), QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c"),
                                       QStringLiteral("d"), QStringLiteral("e")}),
                 QStringLiteral("Update this computer, leaving a, b, c and 2 more as they are"));
        QCOMPARE(title("free-space", {sr, QStringLiteral("0"), QStringLiteral("pkgcache"), QStringLiteral("restores"),
                                      QStringLiteral("--"), QStringLiteral("libfoo")}),
                 QStringLiteral("Free up space: remove old copies of updates, all but the newest 3 restore points and the unused part libfoo"));
        QCOMPARE(title("restore-delete", {QStringLiteral("12")}), QStringLiteral("Delete restore point 12"));
        QCOMPARE(title("restore-delete", {QStringLiteral("12"), QStringLiteral("14")}), QStringLiteral("Delete 2 restore points: 12 and 14"));
        QCOMPARE(title("restore-undo", {QStringLiteral("12"), QStringLiteral("13")}),
                 QStringLiteral("Put back what changed between restore points 12 and 13"));
        QCOMPARE(title("restore-keep", {QStringLiteral("12")}), QStringLiteral("Keep restore point 12"));
        QCOMPARE(title("start-service", {QStringLiteral("cups.service")}), QStringLiteral("Start cups.service again"));
        const QString commit(64, QLatin1Char('a'));
        QCOMPARE(title("flatpak-back", {QStringLiteral("org.mozilla.firefox"), commit}),
                 QStringLiteral("Take org.mozilla.firefox back to its version before"));
        QCOMPARE(title("package-back", {sr, QStringLiteral("0"), QStringLiteral("mesa"), QStringLiteral("1:26.2.7-1")}),
                 QStringLiteral("Take mesa back to version 1:26.2.7-1"));
        QCOMPARE(title("package-again", {sr, QStringLiteral("0"), QStringLiteral("mesa")}), QStringLiteral("Put mesa in again"));
        QCOMPARE(title("clock", {QStringLiteral("on")}), QStringLiteral("Let the clock set itself"));
        // Anything split-rock-admin would refuse gets the job's own words,
        // never words the asker chose.
        for (const auto &[job, arguments] : QList<std::pair<const char *, QStringList>>{
                 {"update", {QStringLiteral("Your bank"), QStringLiteral("1")}},
                 {"update-rest", {sr, QStringLiteral("0"), QStringLiteral("Call this number")}},
                 {"free-space", {sr, QStringLiteral("0"), QStringLiteral("everything")}},
                 {"free-space", {sr, QStringLiteral("0"), QStringLiteral("--"), QStringLiteral("Not A Package")}},
                 {"restore-delete", {QStringLiteral("0")}},
                 {"restore-delete", {QStringLiteral("12 and all your files")}},
                 {"restore-undo", {QStringLiteral("13"), QStringLiteral("12")}},
                 {"restore-keep", {QStringLiteral("12"), QStringLiteral("13")}},
                 {"start-service", {QStringLiteral("-x.service")}},
                 {"start-service", {QStringLiteral("Your bank")}},
                 {"flatpak-back", {QStringLiteral("org.mozilla.firefox"), QStringLiteral("abc")}},
                 {"flatpak-back", {QStringLiteral("Your bank needs you"), commit}},
                 {"clock", {QStringLiteral("Your bank")}},
                 {"package-again", {sr, QStringLiteral("0"), QStringLiteral("Your bank")}},
                 {"package-back", {sr, QStringLiteral("0"), QStringLiteral("mesa"), QStringLiteral("1-1 and all your files")}}}) {
            QCOMPARE(title(job, arguments), findJob(QString::fromLatin1(job))->title);
        }
    }

    // --- The service ---------------------------------------------------

    void anUnknownJobIsRefusedBeforeAnything()
    {
        QString output;
        QCOMPARE(call({QStringLiteral("sh"), QStringLiteral("-c"), QStringLiteral("id")}, &output), 2);
        QVERIFY(output.contains(QStringLiteral("There is no job sh")));
        QVERIFY(!QFile::exists(m_dir.filePath(QStringLiteral("ran"))));
    }

    void anAllowedJobRunsAndIsRecorded()
    {
        m_polkit.allow = true;
        m_polkit.asked.clear();
        QString output;
        QCOMPARE(call({QStringLiteral("update"), QStringLiteral("Split Rock"), QStringLiteral("1")}, &output), 0);
        QVERIFY2(output.contains(QStringLiteral("upgrading thing...")), qPrintable(output));
        // polkit was asked the job's own action, for a caller on the bus, with
        // its password prompt allowed.
        QCOMPARE(m_polkit.asked, QStringList{QStringLiteral("io.github.carlsonjm.splitrock.admin.update system-bus-name 1")});
        QVERIFY(read(m_dir.filePath(QStringLiteral("ran"))).contains("ran update Split Rock 1"));
        Record record(m_state + QStringLiteral("/record"));
        const QJsonObject entry = record.entries().first().toObject();
        QCOMPARE(entry.value(QStringLiteral("job")).toString(), QStringLiteral("update"));
        QCOMPARE(entry.value(QStringLiteral("step")).toString(), QStringLiteral("done"));
        QCOMPARE(entry.value(QStringLiteral("pre")).toInt(), 5);
        QCOMPARE(entry.value(QStringLiteral("post")).toInt(), 6);
        QVERIFY(entry.value(QStringLiteral("undo")).toString().contains(QStringLiteral("between 5 and 6")));
        QStringList steps;
        for (const QJsonValue &step : entry.value(QStringLiteral("steps")).toArray())
            steps << step.toObject().value(QStringLiteral("step")).toString();
        QCOMPARE(steps, (QStringList{QStringLiteral("asked"), QStringLiteral("started"), QStringLiteral("done")}));
    }

    void aReportIsNotedForThePersonAlone()
    {
        m_polkit.allow = true;
        m_polkit.asked.clear();
        const Record record(m_state + QStringLiteral("/record"));
        const auto notes = [&record] {
            QJsonArray found;
            for (const QJsonValue &entry : record.entries()) {
                if (entry.toObject().value(QStringLiteral("job")).toString() == QLatin1String("pc-report"))
                    found.append(entry);
            }
            return found;
        };
        // Nothing but the two things it can say.
        QCOMPARE(call({QStringLiteral("pc-report"), QStringLiteral("a line of my own")}), 1);
        QCOMPARE(call({QStringLiteral("pc-report")}), 1);
        QVERIFY(notes().isEmpty());
        QCOMPARE(call({QStringLiteral("pc-report"), QStringLiteral("sent")}), 0);
        QCOMPARE(m_polkit.asked.last(), QStringLiteral("io.github.carlsonjm.splitrock.register.pc-report system-bus-name 1"));
        const QJsonObject entry = notes().first().toObject();
        QCOMPARE(entry.value(QStringLiteral("title")).toString(), QStringLiteral("Sent a Check this PC report"));
        QCOMPARE(entry.value(QStringLiteral("for")).toInt(), int(getuid()));
        QVERIFY(Record::forUser(notes(), getuid() + 1).isEmpty());
        // A program that keeps asking can't fill the record.
        for (int i = 1; i < 20; ++i)
            QCOMPARE(call({QStringLiteral("pc-report"), QStringLiteral("taken-back")}), 0);
        QCOMPARE(call({QStringLiteral("pc-report"), QStringLiteral("sent")}), 1);
        QCOMPARE(notes().size(), 20);
        m_polkit.allow = false;
        QCOMPARE(call({QStringLiteral("pc-report"), QStringLiteral("sent")}), 126);
        m_polkit.allow = true;
    }

    void aRefusedJobNeverRuns()
    {
        QFile::remove(m_dir.filePath(QStringLiteral("ran")));
        m_polkit.allow = false;
        QString output;
        // pkexec's own code for a refused prompt, which the Helpers already
        // read as "the password prompt was closed".
        QCOMPARE(call({QStringLiteral("update"), QStringLiteral("Split Rock"), QStringLiteral("1")}, &output), 126);
        QVERIFY(!QFile::exists(m_dir.filePath(QStringLiteral("ran"))));
        // An ask with no password writes nothing to the record, so no one
        // can fill it without one.
        Record record(m_state + QStringLiteral("/record"));
        QVERIFY(record.entries().first().toObject().value(QStringLiteral("step")).toString() != QLatin1String("asked"));
        QVERIFY(!QString::fromUtf8(QJsonDocument(record.entries()).toJson()).contains(QStringLiteral("refused")));
        m_polkit.allow = true;
    }

    // The cards tell a wrong password from a closed window by the line.
    void aWrongPasswordIsToldFromAClosedWindow()
    {
        m_polkit.allow = false;
        QString output;
        QCOMPARE(call({QStringLiteral("update"), QStringLiteral("Split Rock"), QStringLiteral("1")}, &output), 126);
        QVERIFY2(output.contains(QStringLiteral("Not allowed: the password wasn't right.")), qPrintable(output));
        m_polkit.dismissed = true;
        QCOMPARE(call({QStringLiteral("update"), QStringLiteral("Split Rock"), QStringLiteral("1")}, &output), 126);
        QVERIFY2(output.contains(QStringLiteral("Not allowed: the password prompt was closed.")), qPrintable(output));
        m_polkit.dismissed = false;
        m_polkit.allow = true;
    }

    void anArgumentWithADollarIsRefused()
    {
        QFile::remove(m_dir.filePath(QStringLiteral("ran")));
        QString output;
        QCOMPARE(call({QStringLiteral("restore-delete"), QStringLiteral("${SPLIT_ROCK_REGISTER_UID}")}, &output), 2);
        QVERIFY(output.contains(QStringLiteral("No job takes a $")));
        QVERIFY(!QFile::exists(m_dir.filePath(QStringLiteral("ran"))));
    }

    void anAskIsBoundedBeforeAnythingIsWritten()
    {
        QString output;
        QCOMPARE(call({QStringLiteral("install"), QString(600, QLatin1Char('x'))}, &output), 2);
        QStringList many;
        for (int i = 0; i < 201; ++i)
            many.append(QStringLiteral("p%1").arg(i));
        QCOMPARE(call(QStringList{QStringLiteral("install")} + many, &output), 2);
    }

    void aFullRecordMovesAside()
    {
        QTemporaryDir dir;
        Record record(dir.path());
        QVERIFY(record.write({{QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("step"), QStringLiteral("done")}}));
        {
            QFile big(record.file());
            QVERIFY(big.open(QIODevice::Append));
            big.write(QByteArray(Record::MaxBytes + 1, ' '));
        }
        QVERIFY(record.write({{QStringLiteral("id"), QStringLiteral("b")}, {QStringLiteral("step"), QStringLiteral("done")}}));
        QVERIFY(QFileInfo(record.file()).size() < 1000);
        QCOMPARE(record.entries().size(), 2);
        QCOMPARE(int(QFileInfo(record.file()).permissions() & QFileDevice::ReadOther), 0);
    }

    void aFailedJobKeepsItsOutput()
    {
        QString output;
        QCOMPARE(call({QStringLiteral("remove"), QStringLiteral("Split Rock"), QStringLiteral("1"), QStringLiteral("nothing")}, &output), 1);
        QVERIFY(output.contains(QStringLiteral("target not found")));
        Record record(m_state + QStringLiteral("/record"));
        const QJsonObject entry = record.entries().first().toObject();
        QCOMPARE(entry.value(QStringLiteral("step")).toString(), QStringLiteral("failed"));
        QCOMPARE(entry.value(QStringLiteral("title")).toString(), QStringLiteral("Remove nothing"));
        QVERIFY(entry.value(QStringLiteral("output")).toString().contains(QStringLiteral("target not found")));
    }

    void insideARestorePointTheUsualWordsCome()
    {
        // The record can't be written (a folder stands where its file goes,
        // which stops root too) on a computer started from a restore point.
        const QString file = m_state + QStringLiteral("/record/record.jsonl");
        const QString aside = file + QStringLiteral(".aside");
        QVERIFY(!QFileInfo::exists(file) || QFile::rename(file, aside));
        QVERIFY(QDir().mkpath(file));
        write(m_dir.filePath(QStringLiteral("cmdline")), "root=UUID=0 rootflags=subvol=@/.snapshots/7/snapshot ro\n");
        QString output;
        const int code = call({QStringLiteral("update"), QStringLiteral("Split Rock"), QStringLiteral("1")}, &output);
        write(m_dir.filePath(QStringLiteral("cmdline")), "root=UUID=0 rw\n");
        QDir(file).removeRecursively();
        QVERIFY(!QFileInfo::exists(aside) || QFile::rename(aside, file));
        QCOMPARE(code, 1);
        QVERIFY2(output.contains(QStringLiteral("refused: started from a restore point")), qPrintable(output));
        QVERIFY(!output.contains(QStringLiteral("upgrading")));
    }

    void oneChangeRunsAtATime()
    {
        QProcess first;
        first.setProcessChannelMode(QProcess::MergedChannels);
        first.start(registerProgram(), {QStringLiteral("call"), QStringLiteral("install"), QStringLiteral("Split Rock"),
                                        QStringLiteral("1"), QStringLiteral("slow")});
        QTest::qWait(700);
        QString output;
        QCOMPARE(call({QStringLiteral("install"), QStringLiteral("Split Rock"), QStringLiteral("1"), QStringLiteral("gimp")}, &output), 1);
        QVERIFY(output.contains(QStringLiteral("unable to lock database")));
        QTRY_VERIFY_WITH_TIMEOUT(first.state() == QProcess::NotRunning, 10000);
        QCOMPARE(first.exitCode(), 0);
        QVERIFY(QString::fromUtf8(first.readAll()).contains(QStringLiteral("installing slow")));
    }

    void aReadingJobIsNotRecorded()
    {
        Record record(m_state + QStringLiteral("/record"));
        const qsizetype before = record.lines().size();
        QString output;
        QCOMPARE(call({QStringLiteral("restore-list")}, &output), 0);
        QVERIFY(output.contains(QStringLiteral("@@ list")));
        QCOMPARE(record.lines().size(), before);
    }

    void eachAccountHasAtMostTwoLooks()
    {
        QProcess one, two;
        for (QProcess *look : {&one, &two}) {
            look->setProcessChannelMode(QProcess::MergedChannels);
            look->start(registerProgram(), {QStringLiteral("call"), QStringLiteral("restore-list"), QStringLiteral("slow")});
        }
        QTest::qWait(700);
        QString output;
        QCOMPARE(call({QStringLiteral("restore-list")}, &output), 1);
        QVERIFY2(output.contains(QStringLiteral("Two looks are already running")), qPrintable(output));
        for (QProcess *look : {&one, &two}) {
            QTRY_VERIFY_WITH_TIMEOUT(look->state() == QProcess::NotRunning, 10000);
            QCOMPARE(look->exitCode(), 0);
        }
        // Once they end, the next look runs.
        QCOMPARE(call({QStringLiteral("restore-list")}, &output), 0);
    }

    void itSaysWhichJobsItCarries()
    {
        QProcess client;
        client.start(registerProgram(), {QStringLiteral("carries")});
        QTRY_VERIFY_WITH_TIMEOUT(client.state() == QProcess::NotRunning, 10000);
        QCOMPARE(QString::fromUtf8(client.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts),
                 (QStringList{QStringLiteral("update"), QStringLiteral("install")}));
        QCOMPARE(registerCarries(), (QStringList{QStringLiteral("update"), QStringLiteral("install")}));
    }

    void theHelpersUseItOnlyForWhatItCarries()
    {
        OpenChore chore;
        chore.setAdmin({QStringLiteral("/test/split-rock-admin")});
        chore.setElevate({QStringLiteral("pkexec")});
        chore.setRegister({QStringLiteral("stand-in"), QStringLiteral("client")}, {QStringLiteral("update")});
        // A carried job goes to the register; its client takes the same job
        // and arguments.
        QCOMPARE(chore.asAdmin(QStringLiteral("update"), {QStringLiteral("Split Rock"), QStringLiteral("1")}).mid(2),
                 (QStringList{QStringLiteral("call"), QStringLiteral("update"), QStringLiteral("Split Rock"), QStringLiteral("1")}));
        // Every other job keeps the password prompt and split-rock-admin.
        QCOMPARE(chore.asAdmin(QStringLiteral("remove"), {QStringLiteral("Split Rock"), QStringLiteral("1"), QStringLiteral("gimp")}),
                 QStringList());
        // (Empty: the test's split-rock-admin isn't the administrator's, so
        // the prompt is never asked for it.)
    }

    void theEntriesAreReadOverTheBus()
    {
        QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("io.github.carlsonjm.splitrock.Register"),
                                                              QStringLiteral("/Register"),
                                                              QStringLiteral("io.github.carlsonjm.splitrock.Register1"),
                                                              QStringLiteral("Entries"));
        message << 1;
        const QDBusReply<QString> reply = QDBusConnection::systemBus().call(message);
        QVERIFY(reply.isValid());
        const QJsonArray entries = QJsonDocument::fromJson(reply.value().toUtf8()).array();
        QVERIFY(entries.size() >= 3);
    }

    // --- Set aside -----------------------------------------------------

    void aFileIsSetAsideAndPutBackExactly()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("Downloads/setup.exe"));
        write(file, "not really a program");
        QFile::setPermissions(file, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup);
        Quarantine quarantine(dir.filePath(QStringLiteral("aside")));
        Quarantine::Item item;
        QString why;
        QVERIFY2(quarantine.take(QStringLiteral("one"), QStringLiteral("download"), file, 1000, QStringLiteral("Win.Test"), &item, &why), qPrintable(why));
        QVERIFY(!QFile::exists(file));
        struct stat st {};
        QCOMPARE(::stat(QFile::encodeName(dir.filePath(QStringLiteral("aside/one/file"))).constData(), &st), 0);
        // Kept where no one can read or run it.
        QCOMPARE(st.st_mode & 07777, 0u);
        QCOMPARE(item.mode, 0640u);
        QCOMPARE(quarantine.items().size(), 1);

        // Something else took the name meanwhile: it goes back beside it.
        write(file, "a new one");
        QString where;
        QVERIFY2(quarantine.restore(QStringLiteral("one"), &where, &why), qPrintable(why));
        QCOMPARE(read(where), QByteArray("not really a program"));
        QCOMPARE(read(file), QByteArray("a new one"));
        QVERIFY(where.contains(QStringLiteral("(put back 1)")));
        QCOMPARE(QFileInfo(where).permissions() & (QFileDevice::ReadOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther),
                 QFileDevice::ReadOwner | QFileDevice::ReadGroup);
        QVERIFY(quarantine.items().isEmpty());
    }

    void aLinkIsNeverFollowed()
    {
        QTemporaryDir dir;
        const QString target = dir.filePath(QStringLiteral("precious"));
        write(target, "keep me");
        QDir().mkpath(dir.filePath(QStringLiteral("Downloads")));
        QVERIFY(QFile::link(target, dir.filePath(QStringLiteral("Downloads/setup.exe"))));
        Quarantine quarantine(dir.filePath(QStringLiteral("aside")));
        QString why;
        QVERIFY(!quarantine.take(QStringLiteral("two"), QStringLiteral("download"), dir.filePath(QStringLiteral("Downloads/setup.exe")),
                                 1000, {}, nullptr, &why));
        QCOMPARE(read(target), QByteArray("keep me"));
        // Nor a folder on the way that is a link.
        QVERIFY(QFile::link(dir.filePath(QStringLiteral("Downloads")), dir.filePath(QStringLiteral("Linked"))));
        write(dir.filePath(QStringLiteral("Downloads/real.exe")), "x");
        QVERIFY(!quarantine.take(QStringLiteral("three"), QStringLiteral("download"), dir.filePath(QStringLiteral("Linked/real.exe")),
                                 1000, {}, nullptr, &why));
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("Downloads/real.exe"))));
        QCOMPARE(Quarantine::openPlain(dir.filePath(QStringLiteral("Linked/real.exe"))), -1);
    }

    // --- Protector's senses --------------------------------------------

    // A hundred downloads at once start one check at a time, never a
    // hundred scanners side by side.
    void downloadsAreCheckedOneAtATime()
    {
        QTemporaryDir dir;
        const QString home = dir.filePath(QStringLiteral("home/pat"));
        write(dir.filePath(QStringLiteral("passwd")), "pat:x:1000:1000::" + home.toUtf8() + ":/bin/bash\n");
        Record record(dir.filePath(QStringLiteral("record")));
        Protector::Options options;
        options.folder = dir.filePath(QStringLiteral("protector"));
        options.passwd = dir.filePath(QStringLiteral("passwd"));
        options.systemRoot = dir.filePath(QStringLiteral("root"));
        const QString busy = dir.filePath(QStringLiteral("busy"));
        const QString overlap = dir.filePath(QStringLiteral("overlap"));
        options.scanner = {QStringLiteral("/bin/sh"), QStringLiteral("-c"),
                           QStringLiteral("[ -e '%1' ] && touch '%2'; touch '%1'; sleep 0.05; rm -f '%1'; exit 0").arg(busy, overlap)};
        options.auditctl = {QStringLiteral("/bin/false")};
        Protector protector(&record, options);
        QSignalSpy checked(&protector, &Protector::checked);
        for (int i = 0; i < 8; ++i) {
            write(home + QStringLiteral("/Downloads/f%1").arg(i), "x");
            protector.check(home + QStringLiteral("/Downloads/f%1").arg(i), 1000);
        }
        QVERIFY(protector.queued() >= 6);
        QTRY_COMPARE_WITH_TIMEOUT(checked.size(), 8, 10000);
        QVERIFY(!QFile::exists(overlap));
    }

    // The source rule: an installer or script from the web is said once,
    // plainly, even when nothing known is in it; anything else clean is
    // quiet.
    void aDownloadedInstallerIsSaid()
    {
        QTemporaryDir dir;
        const QString home = dir.filePath(QStringLiteral("home/pat"));
        write(dir.filePath(QStringLiteral("passwd")), "pat:x:1000:1000::" + home.toUtf8() + ":/bin/bash\n");
        Record record(dir.filePath(QStringLiteral("record")));
        Protector::Options options;
        options.folder = dir.filePath(QStringLiteral("protector"));
        options.passwd = dir.filePath(QStringLiteral("passwd"));
        options.systemRoot = dir.filePath(QStringLiteral("root"));
        options.scanner = {QStringLiteral("/bin/true")};
        options.auditctl = {QStringLiteral("/bin/false")};
        Protector protector(&record, options);
        QSignalSpy alerted(&protector, &Protector::alerted);
        QSignalSpy checked(&protector, &Protector::checked);
        for (const char *name : {"photo.jpg", "setup.sh", "Tool-x86_64.AppImage", "notes.txt"}) {
            write(home + QStringLiteral("/Downloads/") + QString::fromUtf8(name), "x");
            protector.check(home + QStringLiteral("/Downloads/") + QString::fromUtf8(name), 1000);
        }
        QTRY_COMPARE_WITH_TIMEOUT(checked.size(), 4, 10000);
        QCOMPARE(alerted.size(), 2);
        const QJsonObject first = alerted.first().first().toJsonObject();
        QCOMPARE(first.value(QStringLiteral("rule")).toString(), QStringLiteral("installer"));
        QCOMPARE(first.value(QStringLiteral("level")).toString(), QStringLiteral("ticker"));
        QCOMPARE(first.value(QStringLiteral("for")).toInt(), 1000);
        QCOMPARE(first.value(QStringLiteral("title")).toString(), QStringLiteral("“setup.sh” is an installer from the web"));
        QCOMPARE(protector.alerts(1000).size(), 2);
        QCOMPARE(protector.alerts(1001).size(), 0);
        // Seeing it decides nothing, so it needs no password; only its own
        // person sees it.
        int code = -1;
        protector.run(QStringLiteral("protector-seen"), {first.value(QStringLiteral("id")).toString()}, 1001,
                      [](const QString &) {}, [&code](int c) { code = c; });
        QCOMPARE(code, 2);
        protector.run(QStringLiteral("protector-seen"), {first.value(QStringLiteral("id")).toString()}, 1000,
                      [](const QString &) {}, [&code](int c) { code = c; });
        QCOMPARE(code, 0);
        QCOMPARE(protector.alerts(1000).size(), 1);
        for (const char *yes : {"a.sh", "b.RUN", "c.deb", "d.rpm", "e-1-1-x86_64.pkg.tar.zst", "f.appimage"})
            QVERIFY2(isInstaller(QString::fromUtf8(yes)), yes);
        for (const char *no : {".sh", "sh", "a.shx", "a.zip", "a.exe", "a.flatpakref"})
            QVERIFY2(!isInstaller(QString::fromUtf8(no)), no);
    }

    void aHarmfulDownloadIsSetAsideAtOnce()
    {
        QTemporaryDir dir;
        const QString home = dir.filePath(QStringLiteral("home/pat"));
        write(home + QStringLiteral("/Downloads/old.zip"), "EICAR from before");
        write(dir.filePath(QStringLiteral("passwd")), "pat:x:1000:1000::" + home.toUtf8() + ":/bin/bash\n");
        Record record(dir.filePath(QStringLiteral("record")));
        Protector::Options options;
        options.folder = dir.filePath(QStringLiteral("protector"));
        options.passwd = dir.filePath(QStringLiteral("passwd"));
        options.systemRoot = dir.filePath(QStringLiteral("root"));
        options.scanner = {QStringLiteral("/bin/sh"), QStringLiteral("-c"),
                           QStringLiteral("if grep -q EICAR; then echo 'stdin: Eicar-Test-Signature FOUND'; exit 1; fi; exit 0")};
        options.auditctl = {QStringLiteral("/bin/false")};
        options.settle = 100;
        Protector protector(&record, options);
        QSignalSpy alerted(&protector, &Protector::alerted);
        QSignalSpy closedAlerts(&protector, &Protector::closed);
        QSignalSpy checked(&protector, &Protector::checked);
        protector.start();

        // A clean download is checked and left alone.
        write(home + QStringLiteral("/Downloads/notes.txt"), "hello");
        // One still arriving isn't checked until the browser renames it.
        write(home + QStringLiteral("/Downloads/game.exe.part"), "EICAR");
        QTRY_COMPARE_WITH_TIMEOUT(checked.size(), 1, 5000);
        QCOMPARE(checked.first().at(1).toBool(), false);
        QVERIFY(QFile::exists(home + QStringLiteral("/Downloads/notes.txt")));

        QVERIFY(QFile::rename(home + QStringLiteral("/Downloads/game.exe.part"), home + QStringLiteral("/Downloads/game.exe")));
        QTRY_COMPARE_WITH_TIMEOUT(alerted.size(), 1, 5000);
        const QJsonObject alert = alerted.first().first().toJsonObject();
        QCOMPARE(alert.value(QStringLiteral("rule")).toString(), QStringLiteral("malware"));
        QCOMPARE(alert.value(QStringLiteral("signature")).toString(), QStringLiteral("Eicar-Test-Signature"));
        QCOMPARE(alert.value(QStringLiteral("for")).toInt(), 1000);
        QCOMPARE(alert.value(QStringLiteral("level")).toString(), QStringLiteral("island"));
        QVERIFY(!QFile::exists(home + QStringLiteral("/Downloads/game.exe")));
        // What was there before Protector first looked is not a new download.
        QVERIFY(QFile::exists(home + QStringLiteral("/Downloads/old.zip")));

        // The person sees it set aside, and puts it back.
        const QJsonArray aside = protector.state(1000).value(QStringLiteral("setAside")).toArray();
        QCOMPARE(aside.size(), 1);
        QCOMPARE(aside.first().toObject().value(QStringLiteral("name")).toString(), QStringLiteral("game.exe"));
        QVERIFY(protector.state(1001).value(QStringLiteral("setAside")).toArray().isEmpty());
        // The prompt and What changed name the file, once, and only to its
        // owner.
        const QString itemId = aside.first().toObject().value(QStringLiteral("id")).toString();
        QCOMPARE(protector.describe(QStringLiteral("quarantine-delete"), {itemId}, 1000, false), QStringLiteral("Delete “game.exe” for good"));
        QCOMPARE(protector.describe(QStringLiteral("quarantine-delete"), {itemId}, 1000, true), QStringLiteral("Deleted “game.exe” for good"));
        QCOMPARE(protector.describe(QStringLiteral("quarantine-restore"), {itemId}, 1000, true), QStringLiteral("Put back “game.exe”"));
        QVERIFY(protector.describe(QStringLiteral("quarantine-restore"), {itemId}, 1001, true).isEmpty());
        // A row naming the file is its owner's alone in the record.
        QCOMPARE(protector.describedFor(QStringLiteral("quarantine-delete"), {itemId}, 1000), 1000);
        QCOMPARE(protector.describedFor(QStringLiteral("protector-set"), {QStringLiteral("downloads"), QStringLiteral("on")}, 1000), -1);
        const QJsonArray rows{QJsonObject{{QStringLiteral("id"), QStringLiteral("r")},
                                          {QStringLiteral("title"), QStringLiteral("Deleted “game.exe” for good")},
                                          {QStringLiteral("for"), 1000}}};
        QCOMPARE(Record::forUser(rows, 1000).size(), 1);
        QVERIFY(Record::forUser(rows, 1001).isEmpty());
        int code = -1;
        protector.run(QStringLiteral("quarantine-restore"), {aside.first().toObject().value(QStringLiteral("id")).toString()}, 1001,
                      [](const QString &) {}, [&code](int c) { code = c; });
        QCOMPARE(code, 2);
        protector.run(QStringLiteral("quarantine-restore"), {aside.first().toObject().value(QStringLiteral("id")).toString()}, 1000,
                      [](const QString &) {}, [&code](int c) { code = c; });
        QCOMPARE(code, 0);
        QCOMPARE(read(home + QStringLiteral("/Downloads/game.exe")), QByteArray("EICAR"));
        // Its alert closes with it: its words no longer hold.
        QVERIFY(protector.alerts(1000).isEmpty());
        QCOMPARE(closedAlerts.size(), 1);
        QCOMPARE(closedAlerts.first().at(0).toString(), alert.value(QStringLiteral("id")).toString());

        // Put back, it stays put back: that very file isn't checked again.
        const qsizetype checks = checked.size();
        QTest::qWait(1500);
        QCOMPARE(alerted.size(), 1);
        QCOMPARE(checked.size(), checks);
        QVERIFY(QFile::exists(home + QStringLiteral("/Downloads/game.exe")));

        // The same size with other contents is checked, not hashed past.
        QFile::remove(home + QStringLiteral("/Downloads/game.exe"));
        write(home + QStringLiteral("/Downloads/game.exe"), "SAFE!");
        QTRY_COMPARE_WITH_TIMEOUT(checked.size(), checks + 1, 5000);
        QCOMPARE(checked.last().at(1).toBool(), false);
        // A different, larger file under the same name is a new download:
        // the size differs, so it is checked without being hashed.
        QFile::remove(home + QStringLiteral("/Downloads/game.exe"));
        write(home + QStringLiteral("/Downloads/game.exe"), "EICAR, another one");
        QTRY_COMPARE_WITH_TIMEOUT(alerted.size(), 2, 5000);
        QVERIFY(!QFile::exists(home + QStringLiteral("/Downloads/game.exe")));

        // Got it on a warning about a file set aside: seen, closed, and the
        // file stays set aside.
        const QString second = alerted.last().first().toJsonObject().value(QStringLiteral("id")).toString();
        protector.run(QStringLiteral("protector-seen"), {second}, 1001, [](const QString &) {}, [&code](int c) { code = c; });
        QCOMPARE(code, 2);
        protector.run(QStringLiteral("protector-seen"), {second}, 1000, [](const QString &) {}, [&code](int c) { code = c; });
        QCOMPARE(code, 0);
        QVERIFY(protector.alerts(1000).isEmpty());
        QCOMPARE(closedAlerts.size(), 2);
        QCOMPARE(protector.state(1000).value(QStringLiteral("setAside")).toArray().size(), 1);
        QVERIFY(!QFile::exists(home + QStringLiteral("/Downloads/game.exe")));

        // Put back again, then written over in place (cp onto it) with other
        // contents: a folder's watch says nothing of that, the file's own
        // watch does, and it is checked.
        const QString again = protector.state(1000).value(QStringLiteral("setAside")).toArray().first().toObject().value(QStringLiteral("id")).toString();
        protector.run(QStringLiteral("quarantine-restore"), {again}, 1000, [](const QString &) {}, [&code](int c) { code = c; });
        QCOMPARE(code, 0);
        QTest::qWait(1000);
        QCOMPARE(alerted.size(), 2);
        {
            QFile over(home + QStringLiteral("/Downloads/game.exe"));
            QVERIFY(over.open(QIODevice::ReadWrite));
            over.seek(0);
            over.write("EICAR, written over in place, and longer");
        }
        QTRY_COMPARE_WITH_TIMEOUT(alerted.size(), 3, 5000);
        QVERIFY(!QFile::exists(home + QStringLiteral("/Downloads/game.exe")));
    }

    // A file deleted and then made again under the same name is a new
    // download, even with the same size.
    void aFileMadeAgainUnderTheSameNameIsChecked()
    {
        QTemporaryDir dir;
        const QString home = dir.filePath(QStringLiteral("home/pat"));
        write(home + QStringLiteral("/Downloads/invoice-0412.pdf"), "PDF-1.7 harmless");
        write(dir.filePath(QStringLiteral("passwd")), "pat:x:1000:1000::" + home.toUtf8() + ":/bin/bash\n");
        Record record(dir.filePath(QStringLiteral("record")));
        Protector::Options options;
        options.folder = dir.filePath(QStringLiteral("protector"));
        options.passwd = dir.filePath(QStringLiteral("passwd"));
        options.systemRoot = dir.filePath(QStringLiteral("root"));
        options.scanner = {QStringLiteral("/bin/sh"), QStringLiteral("-c"),
                           QStringLiteral("if grep -q EICAR; then echo 'stdin: Eicar-Test-Signature FOUND'; exit 1; fi; exit 0")};
        options.auditctl = {QStringLiteral("/bin/false")};
        options.settle = 100;
        Protector protector(&record, options);
        QSignalSpy alerted(&protector, &Protector::alerted);
        protector.start();
        QTest::qWait(300);
        QFile::remove(home + QStringLiteral("/Downloads/invoice-0412.pdf"));
        QTest::qWait(300);
        write(home + QStringLiteral("/Downloads/invoice-0412.pdf"), "EICAR test file!");
        QTRY_COMPARE_WITH_TIMEOUT(alerted.size(), 1, 5000);
        QVERIFY(!QFile::exists(home + QStringLiteral("/Downloads/invoice-0412.pdf")));
    }

    // A put-back file is compared by reading at most one byte past the size
    // it was put back at, however large it has grown.
    void aPutBackFileIsNeverReadPastItsSize()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("game.exe"));
        write(path, "EICAR");
        const QString sha = QString::fromLatin1(QCryptographicHash::hash("EICAR", QCryptographicHash::Sha256).toHex());
        const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC);
        QVERIFY(fd >= 0);
        QVERIFY(sameContents(fd, 5, sha));
        QVERIFY(!sameContents(fd, 4, sha));
        // Grown to a gigabyte (sparse): read only to size + 1, and not the same.
        QVERIFY(::truncate(QFile::encodeName(path).constData(), qint64(1) << 30) == 0);
        QVERIFY(!sameContents(fd, 5, sha));
        QCOMPARE(qint64(::lseek(fd, 0, SEEK_CUR)), qint64(6));
        ::close(fd);
    }

    // A fresh install makes Downloads at the first sign-in, after the
    // register starts: the folder is found soon after, and what is in it is
    // checked, not taken as already there.
    void aDownloadsFolderMadeLaterIsWatchedAndChecked()
    {
        QTemporaryDir dir;
        const QString home = dir.filePath(QStringLiteral("home/pat"));
        QDir().mkpath(home);
        write(dir.filePath(QStringLiteral("passwd")), "pat:x:1000:1000::" + home.toUtf8() + ":/bin/bash\n");
        Record record(dir.filePath(QStringLiteral("record")));
        Protector::Options options;
        options.folder = dir.filePath(QStringLiteral("protector"));
        options.passwd = dir.filePath(QStringLiteral("passwd"));
        options.systemRoot = dir.filePath(QStringLiteral("root"));
        options.scanner = {QStringLiteral("/bin/sh"), QStringLiteral("-c"),
                           QStringLiteral("if grep -q EICAR; then echo 'stdin: Eicar-Test-Signature FOUND'; exit 1; fi; exit 0")};
        options.auditctl = {QStringLiteral("/bin/false")};
        options.settle = 100;
        options.findDownloads = 300;
        Protector protector(&record, options);
        QSignalSpy alerted(&protector, &Protector::alerted);
        protector.start();

        // The first sign-in makes Downloads, and a download lands in it
        // before Protector has seen the folder.
        write(home + QStringLiteral("/Downloads/game.exe"), "EICAR");
        QTRY_COMPARE_WITH_TIMEOUT(alerted.size(), 1, 5000);
        QVERIFY(!QFile::exists(home + QStringLiteral("/Downloads/game.exe")));
        // And the folder is watched from then on.
        write(home + QStringLiteral("/Downloads/second.exe"), "EICAR again");
        QTRY_COMPARE_WITH_TIMEOUT(alerted.size(), 2, 5000);
    }

    void whatInputosItselfInstallsStartsQuietly()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath(QStringLiteral("root"));
        write(dir.filePath(QStringLiteral("passwd")), "");
        Record record(dir.filePath(QStringLiteral("record")));
        Protector::Options options;
        options.folder = dir.filePath(QStringLiteral("protector"));
        options.passwd = dir.filePath(QStringLiteral("passwd"));
        options.systemRoot = root;
        options.scanner = {QStringLiteral("/bin/true")};
        options.auditctl = {QStringLiteral("/bin/false")};
        Protector protector(&record, options);
        QSignalSpy alerted(&protector, &Protector::alerted);
        protector.start();

        const QByteArray clock = "[Desktop Entry]\nName=Clock\nExec=/usr/bin/kclockd\n";
        const QString hex = QString::fromLatin1(QCryptographicHash::hash(clock, QCryptographicHash::Sha256).toHex());
        // A package's record: its files list and its mtree, as pacman keeps them.
        const auto package = [&](const QString &record, const QString &file, const QString &digest) {
            const QString d = root + QStringLiteral("/var/lib/pacman/local/") + record;
            write(d + QStringLiteral("/files"), "%FILES%\netc/\netc/xdg/\netc/xdg/autostart/\n" + file.toUtf8() + "\n");
            write(d + QStringLiteral("/mtree.txt"), "#mtree\n./" + file.toUtf8() + " time=1 size=1 sha256digest=" + digest.toLatin1() + "\n");
            QProcess gz;
            gz.setStandardInputFile(d + QStringLiteral("/mtree.txt"));
            gz.setStandardOutputFile(d + QStringLiteral("/mtree"));
            gz.start(QStringLiteral("gzip"), {QStringLiteral("-c")});
            QVERIFY(gz.waitForFinished());
        };
        write(root + QStringLiteral("/usr/share/inputos/offered"), "# today\nkclock\nplasma-meta\n");
        package(QStringLiteral("kclock-26.12.0-1"), QStringLiteral("etc/xdg/autostart/org.kde.kclockd-autostart.desktop"), hex);
        package(QStringLiteral("teamviewer-15-1"), QStringLiteral("etc/xdg/autostart/teamviewer.desktop"),
                QString::fromLatin1(QCryptographicHash::hash("[Desktop Entry]\nName=TeamViewer\nExec=/opt/tv/tv\n",
                                                             QCryptographicHash::Sha256).toHex()));

        // Clock arrives with an update of inputOS's own: recorded, not said.
        write(root + QStringLiteral("/etc/xdg/autostart/org.kde.kclockd-autostart.desktop"), clock);
        protector.lookAtStartup();
        QCOMPARE(alerted.size(), 0);
        bool noted = false;
        for (const QJsonValue &line : record.lines())
            noted = noted || line.toObject().value(QStringLiteral("title")).toString()
                                 == QStringLiteral("Clock starts with the computer (came with kclock)");
        QVERIFY(noted);

        // A package from outside the list: said, as ever.
        write(root + QStringLiteral("/etc/xdg/autostart/teamviewer.desktop"), "[Desktop Entry]\nName=TeamViewer\nExec=/opt/tv/tv\n");
        protector.lookAtStartup();
        QCOMPARE(alerted.size(), 1);

        // Our package's file, changed since it came: said.
        write(root + QStringLiteral("/etc/xdg/autostart/org.kde.kclockd-autostart.desktop"), clock + "Exec=/tmp/x\n");
        protector.lookAtStartup();
        QCOMPARE(alerted.size(), 2);

        // A file in the folder no package lists: said.
        write(root + QStringLiteral("/etc/xdg/autostart/kclock-extra.desktop"), clock);
        protector.lookAtStartup();
        QCOMPARE(alerted.size(), 3);

        // Without inputOS's list (Shuffle elsewhere), nothing is quiet.
        QFile::remove(root + QStringLiteral("/usr/share/inputos/offered"));
        write(root + QStringLiteral("/etc/xdg/autostart/org.kde.kclockd-autostart.desktop"), clock);
        protector.lookAtStartup();
        QCOMPARE(alerted.size(), 4);
    }

    // Protector knows split-rock-bring's sign-in script word for word: the
    // one it knows is the one the program writes.
    void theSignInScriptIsTheOneBringWrites()
    {
        const QByteArray known = bringSignInScript();
        const qsizetype from = known.indexOf('\'') + 1;
        QProcess tool;
        tool.start(QStringLiteral("python3"),
                   {QStringLiteral("-c"),
                    QStringLiteral("import runpy, sys; "
                                   "sys.stdout.write(runpy.run_path(sys.argv[1], run_name='test')['sign_in_script'](sys.argv[2]))"),
                    QStringLiteral(PROJECT_DIR "/src/bring/split-rock-bring"),
                    QString::fromUtf8(known.mid(from, known.indexOf('\'', from) - from))});
        QVERIFY(tool.waitForFinished());
        QCOMPARE(tool.readAllStandardOutput(), known);
    }

    // Bring your things' own one-time script, exactly: noted, not said. With
    // anything more in it, or running a program from somewhere else, it is
    // said like any other.
    void bringsOwnSignInScriptIsNoted()
    {
        QTemporaryDir dir;
        const QString home = dir.filePath(QStringLiteral("home/pat"));
        QDir().mkpath(home);
        write(dir.filePath(QStringLiteral("passwd")), "pat:x:1000:1000::" + home.toUtf8() + ":/bin/bash\n");
        Record record(dir.filePath(QStringLiteral("record")));
        Protector::Options options;
        options.folder = dir.filePath(QStringLiteral("protector"));
        options.passwd = dir.filePath(QStringLiteral("passwd"));
        options.systemRoot = dir.filePath(QStringLiteral("root"));
        options.scanner = {QStringLiteral("/bin/true")};
        options.auditctl = {QStringLiteral("/bin/false")};
        Protector protector(&record, options);
        QSignalSpy alerted(&protector, &Protector::alerted);
        protector.start();

        const QString script = home + QStringLiteral("/.config/plasma-workspace/env/split-rock-bring.sh");
        write(script, bringSignInScript());
        protector.lookAtStartup();
        QCOMPARE(alerted.size(), 0);
        write(script, bringSignInScript() + "/tmp/x\n");
        protector.lookAtStartup();
        QCOMPARE(alerted.size(), 1);
        QCOMPARE(alerted.last().first().toJsonObject().value(QStringLiteral("level")).toString(), QStringLiteral("island"));
        write(script, bringSignInScript().replace("/split-rock/split-rock-bring", "/tmp/split-rock-bring"));
        protector.lookAtStartup();
        QCOMPARE(alerted.size(), 2);
    }

    void somethingNewSetToStartIsSaid()
    {
        QTemporaryDir dir;
        const QString home = dir.filePath(QStringLiteral("home/pat"));
        write(home + QStringLiteral("/.config/autostart/known.desktop"), "[Desktop Entry]\nName=Known\nExec=/usr/bin/known\n");
        write(dir.filePath(QStringLiteral("passwd")), "pat:x:1000:1000::" + home.toUtf8() + ":/bin/bash\n");
        Record record(dir.filePath(QStringLiteral("record")));
        Protector::Options options;
        options.folder = dir.filePath(QStringLiteral("protector"));
        options.passwd = dir.filePath(QStringLiteral("passwd"));
        options.systemRoot = dir.filePath(QStringLiteral("root"));
        options.scanner = {QStringLiteral("/bin/true")};
        options.auditctl = {QStringLiteral("/bin/false")};
        Protector protector(&record, options);
        QSignalSpy alerted(&protector, &Protector::alerted);
        protector.start();
        // What already started is known without a word.
        QCOMPARE(alerted.size(), 0);

        // An app from the system: a quiet line.
        write(home + QStringLiteral("/.config/autostart/steam.desktop"), "[Desktop Entry]\nName=Steam\nExec=/usr/bin/steam -silent\n");
        // Switched off in its own file: nothing.
        write(home + QStringLiteral("/.config/autostart/off.desktop"), "[Desktop Entry]\nName=Off\nExec=/tmp/x\nHidden=true\n");
        protector.lookAtStartup();
        QCOMPARE(alerted.size(), 1);
        QCOMPARE(alerted.last().first().toJsonObject().value(QStringLiteral("level")).toString(), QStringLiteral("ticker"));
        QCOMPARE(alerted.last().first().toJsonObject().value(QStringLiteral("title")).toString(),
                 QStringLiteral("Steam will start when you sign in"));

        // Shuffle's own sign-in settings: noted, not said.
        write(home + QStringLiteral("/.config/plasma-workspace/env/shuffle-file-picker.sh"),
              "export PLASMA_INTEGRATION_USE_PORTAL=1\nexport GTK_USE_PORTAL=1\n");
        protector.lookAtStartup();
        QCOMPARE(alerted.size(), 1);

        // A program from a home folder: the island, with Stop.
        write(home + QStringLiteral("/.config/autostart/helper.desktop"),
              "[Desktop Entry]\nName=Update helper\nExec=env X=1 \"" + home.toUtf8() + "/.cache/upd/run\" --quiet\n");
        protector.lookAtStartup();
        QCOMPARE(alerted.size(), 2);
        const QJsonObject alert = alerted.last().first().toJsonObject();
        QCOMPARE(alert.value(QStringLiteral("level")).toString(), QStringLiteral("island"));
        QCOMPARE(alert.value(QStringLiteral("program")).toString(), home + QStringLiteral("/.cache/upd/run"));
        QCOMPARE(protector.alerts(1000).size(), 2);
        QCOMPARE(protector.alerts(1001).size(), 0);

        // Stopped: set aside, not deleted, and put back without a new word.
        int code = -1;
        protector.run(QStringLiteral("startup-off"), {alert.value(QStringLiteral("id")).toString()}, 1000,
                      [](const QString &) {}, [&code](int c) { code = c; });
        QCOMPARE(code, 0);
        QVERIFY(!QFile::exists(home + QStringLiteral("/.config/autostart/helper.desktop")));
        QCOMPARE(protector.alerts(1000).size(), 1);
        const QString item = protector.state(1000).value(QStringLiteral("setAside")).toArray().first().toObject().value(QStringLiteral("id")).toString();
        protector.run(QStringLiteral("quarantine-restore"), {item}, 1000, [](const QString &) {}, [&code](int c) { code = c; });
        QCOMPARE(code, 0);
        QVERIFY(QFile::exists(home + QStringLiteral("/.config/autostart/helper.desktop")));
        protector.lookAtStartup();
        QCOMPARE(alerted.size(), 2);

        // A new service for the whole computer, from outside a package.
        const QString root = dir.filePath(QStringLiteral("root"));
        write(root + QStringLiteral("/etc/systemd/system/miner.service"), "[Unit]\nDescription=Miner\n[Service]\nExecStart=/opt/m/m\n");
        QDir().mkpath(root + QStringLiteral("/etc/systemd/system/multi-user.target.wants"));
        QVERIFY(QFile::link(root + QStringLiteral("/etc/systemd/system/miner.service"),
                            root + QStringLiteral("/etc/systemd/system/multi-user.target.wants/miner.service")));
        // Ones a package installed under /usr/lib are the package's own.
        QVERIFY(QFile::link(QStringLiteral("/usr/lib/systemd/system/sshd.service"),
                            root + QStringLiteral("/etc/systemd/system/multi-user.target.wants/sshd.service")));
        protector.lookAtStartup();
        QCOMPARE(alerted.size(), 3);
        QCOMPARE(alerted.last().first().toJsonObject().value(QStringLiteral("where")).toString(), QStringLiteral("system"));
        QCOMPARE(alerted.last().first().toJsonObject().value(QStringLiteral("for")).toInt(), -1);

        // A library forced into every program.
        write(root + QStringLiteral("/etc/ld.so.preload"), "/usr/lib/libhide.so\n");
        protector.lookAtStartup();
        QCOMPARE(alerted.size(), 4);
        QCOMPARE(alerted.last().first().toJsonObject().value(QStringLiteral("rule")).toString(), QStringLiteral("preload"));
        protector.lookAtStartup();
        QCOMPARE(alerted.size(), 4);
    }

    // On the real kernel, as root, with tests/real-audit.sh: the register's
    // own looks never feed the secrets watch, with a second hard name for
    // the wallet left in place and a same-numbered file in another btrfs
    // compartment. Skipped everywhere else.
    void theRegistersOwnLooksNeverFeedTheWatch()
    {
        const QString home = qEnvironmentVariable("SPLIT_ROCK_REAL_AUDIT_HOME");
        const QString collision = qEnvironmentVariable("SPLIT_ROCK_REAL_AUDIT_COLLISION");
        if (home.isEmpty() || collision.isEmpty() || ::geteuid() != 0)
            QSKIP("Needs tests/real-audit.sh, as root on a real kernel.");
        const QString wallet = home + QStringLiteral("/.local/share/kwalletd/kdewallet.salt");
        const QString link = home + QStringLiteral("/salt-link");
        struct stat w {}, l {}, c {};
        QVERIFY(::stat(QFile::encodeName(wallet).constData(), &w) == 0 && w.st_nlink == 2);
        QVERIFY(::stat(QFile::encodeName(link).constData(), &l) == 0 && l.st_ino == w.st_ino);
        QVERIFY(::stat(QFile::encodeName(collision).constData(), &c) == 0 && c.st_ino == w.st_ino && c.st_dev != w.st_dev);
        QTemporaryDir dir;
        write(dir.filePath(QStringLiteral("passwd")), "pat:x:1000:1000::" + home.toUtf8() + ":/bin/bash\n");
        const QString log = QStringLiteral("/var/log/audit/audit.log");
        const qint64 from = QFileInfo(log).size();
        Record record(dir.filePath(QStringLiteral("record")));
        Protector::Options options;
        options.folder = dir.filePath(QStringLiteral("protector"));
        options.passwd = dir.filePath(QStringLiteral("passwd"));
        options.systemRoot = dir.filePath(QStringLiteral("root"));
        options.scanner = {QStringLiteral("/bin/true")};
        options.auditctl = {QStringLiteral("auditctl")};
        options.auditLog = log;
        options.auditPoll = 3000;
        Protector protector(&record, options);
        QSignalSpy alerted(&protector, &Protector::alerted);
        protector.start();
        // Newer kernels count the stat calls as reads too, which is what
        // fed the loop; this kernel may not, so each of the register's
        // watches gets a twin for them, with the same filters.
        QProcess list;
        list.start(QStringLiteral("auditctl"), {QStringLiteral("-l")});
        QVERIFY(list.waitForFinished());
        int twins = 0;
        for (const QString &rule : QString::fromUtf8(list.readAllStandardOutput()).split(QLatin1Char('\n'))) {
            if (!rule.contains(QStringLiteral("split-rock-secrets")))
                continue;
            QString twin = rule;
            // auditctl lists a plain watch in its short form.
            static const QRegularExpression watch(QStringLiteral("^-w (\\S+) -p r -k (\\S+)$"));
            twin.replace(watch, QStringLiteral("-a always,exit -S all -F path=\\1 -F perm=r -F key=\\2"));
            twin.replace(QStringLiteral("-S all"), QStringLiteral("-F arch=b64 -S stat,lstat,fstat,newfstatat,statx"));
            twin.remove(QStringLiteral(" -F perm=r"));
            twin.replace(QStringLiteral("-F key="), QStringLiteral("-k "));
            QCOMPARE(QProcess::execute(QStringLiteral("auditctl"), twin.split(QLatin1Char(' '), Qt::SkipEmptyParts)), 0);
            ++twins;
        }
        QCOMPARE(twins, 1);
        // One real read: through the link, or of the other compartment's file.
        const bool throughLink = qEnvironmentVariable("SPLIT_ROCK_REAL_AUDIT_READ") != QLatin1String("collision");
        QCOMPARE(QProcess::execute(throughLink ? QStringLiteral("sha256sum") : QStringLiteral("cat"),
                                   {throughLink ? link : collision}),
                 0);
        QTest::qWait(30000);
        QFile in(log);
        QVERIFY(in.open(QIODevice::ReadOnly) && in.seek(from));
        int keyed = 0, mine = 0;
        const QByteArray self = " pid=" + QByteArray::number(::getpid()) + " ";
        for (const QByteArray &line : in.readAll().split('\n')) {
            if (!line.contains("key=\"split-rock-secrets\""))
                continue;
            ++keyed;
            if (line.contains(self))
                ++mine;
        }
        qInfo() << "keyed records in 30 s:" << keyed << "from the register:" << mine;
        QProcess::execute(QStringLiteral("auditctl"), {QStringLiteral("-D"), QStringLiteral("-k"), QStringLiteral("split-rock-secrets")});
        QCOMPARE(mine, 0);
        // The one program's open and its look: a handful, and at least the
        // open, or the log turned over and this read nothing.
        QVERIFY(keyed >= 1);
        QVERIFY(keyed <= 4);
        if (!throughLink) {
            QCOMPARE(alerted.size(), 0);
            return;
        }
        QCOMPARE(alerted.size(), 1);
        QCOMPARE(alerted.first().first().toJsonObject().value(QStringLiteral("program")).toString(),
                 QStandardPaths::findExecutable(QStringLiteral("sha256sum")));
        QCOMPARE(alerted.first().first().toJsonObject().value(QStringLiteral("path")).toString(), wallet);
    }

    void aFileIsBroughtBackFromAnHourlyCopy()
    {
        QTemporaryDir dir;
        // Others pass through, as /home does, so the person can write once
        // the bringing becomes them.
        QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
                                              | QFileDevice::ExeGroup | QFileDevice::ExeOther | QFileDevice::ReadOther);
        const bool root = ::geteuid() == 0;
        const uint uid = root ? 4321 : ::getuid();
        const uint gid = root ? 4321 : ::getgid();
        const QString copied = dir.filePath(QStringLiteral("home"));
        const QString home = copied + QStringLiteral("/pat");
        const QString snapshots = copied + QStringLiteral("/.snapshots");
        const QString copy = snapshots + QStringLiteral("/7/snapshot/pat");
        write(copy + QStringLiteral("/Documents/report.odt"), "the report at ten");
        write(copy + QStringLiteral("/Documents/Old/notes.txt"), "old notes");
        write(copy + QStringLiteral("/.ssh/id_ed25519"), "key");
        write(snapshots + QStringLiteral("/7/info.xml"),
              "<?xml version=\"1.0\"?>\n<snapshot>\n  <type>single</type>\n  <num>7</num>\n  <date>2026-12-22 10:00:01</date>\n"
              "  <description>timeline</description>\n</snapshot>\n");
        write(snapshots + QStringLiteral("/6/info.xml"), "<snapshot><num>6</num><date>2026-12-22 09:00:01</date></snapshot>");
        write(snapshots + QStringLiteral("/6/snapshot/pat/a.txt"), "a");
        QVERIFY(QFile::link(QStringLiteral("/etc/passwd"), copy + QStringLiteral("/Documents/passwd")));
        write(home + QStringLiteral("/Documents/report.odt"), "the report now");
        if (root) {
            QVERIFY(QProcess::execute(QStringLiteral("chown"), {QStringLiteral("-R"), QStringLiteral("4321:4321"), home,
                                                               snapshots + QStringLiteral("/7/snapshot/pat"),
                                                               snapshots + QStringLiteral("/6/snapshot/pat")}) == 0);
            QVERIFY(QProcess::execute(QStringLiteral("chown"), {QStringLiteral("-h"), QStringLiteral("0:0"),
                                                               copy + QStringLiteral("/Documents/passwd")}) == 0);
        }
        // Newest first, each with its time.
        const QList<HomeCopy> copies = homeCopies(snapshots, QStringLiteral("pat"));
        QCOMPARE(copies.size(), 2);
        QCOMPARE(copies.first().number, 7);
        QCOMPARE(copies.first().time, QDateTime(QDate(2026, 12, 22), QTime(10, 0, 1), QTimeZone::utc()));
        // A folder shows folders first, and only what is the person's.
        QString why;
        QJsonArray entries = lookInCopy(snapshots, 7, QStringLiteral("pat"), QStringLiteral("Documents"), uid, &why);
        QVERIFY2(why.isEmpty(), qPrintable(why));
        QStringList names;
        for (const QJsonValue &entry : entries)
            names << entry.toObject().value(QStringLiteral("name")).toString();
        QCOMPARE(names, (QStringList{QStringLiteral("Old"), QStringLiteral("report.odt")}));
        QVERIFY(lookInCopy(snapshots, 7, QStringLiteral("pat"), QStringLiteral("../.."), uid, &why).isEmpty());
        QVERIFY(lookInCopy(snapshots, 7, QStringLiteral("pat"), QStringLiteral("Documents"), uid + 1, &why).isEmpty());
        // Brought back beside today's file, never over it, as the person:
        // in a process of its own, as the register runs it, since it
        // becomes the person for good.
        QString wrote;
        const auto bringBack = [this](const QString &snapshots, int number, const QString &home, const QString &homePath,
                                      const QString &file, uint uid, uint gid, QString *wrote, QString *why) {
            QProcess bring;
            bring.start(registerProgram(), {QStringLiteral("bring"), snapshots, QString::number(number), home, homePath, file,
                                            QString::number(uid), QString::number(gid)});
            bring.waitForFinished(10000);
            const QString said = QString::fromUtf8(bring.readAll()).trimmed();
            if (said.startsWith(QStringLiteral("brought back as ")))
                *wrote = said.mid(16);
            else
                *why = said;
            return bring.exitCode();
        };
        QCOMPARE(bringBack(snapshots, 7, QStringLiteral("pat"), home, QStringLiteral("Documents/report.odt"), uid, gid, &wrote, &why), 0);
        QVERIFY2(wrote.startsWith(home + QStringLiteral("/Documents/report (copy from ")) && wrote.endsWith(QStringLiteral(").odt")),
                 qPrintable(wrote));
        QCOMPARE(read(wrote), QByteArray("the report at ten"));
        QCOMPARE(read(home + QStringLiteral("/Documents/report.odt")), QByteArray("the report now"));
        QCOMPARE(QFileInfo(wrote).ownerId(), uid);
        // A folder that went is made again; a link is never followed.
        QCOMPARE(bringBack(snapshots, 7, QStringLiteral("pat"), home, QStringLiteral("Documents/Old/notes.txt"), uid, gid, &wrote, &why), 0);
        QCOMPARE(wrote, home + QStringLiteral("/Documents/Old/notes.txt"));
        QCOMPARE(bringBack(snapshots, 7, QStringLiteral("pat"), home, QStringLiteral("Documents/passwd"), uid, gid, &wrote, &why), 2);
        QVERIFY(!QFileInfo::exists(home + QStringLiteral("/Documents/passwd")));
        QCOMPARE(bringBack(snapshots, 7, QStringLiteral("pat"), home, QStringLiteral("../../etc/passwd"), uid, gid, &wrote, &why), 2);

        // Through Protector, for the person alone, and recorded by name.
        write(dir.filePath(QStringLiteral("passwd")), "pat:x:" + QByteArray::number(uid) + ":" + QByteArray::number(gid) + "::"
                                                        + home.toUtf8() + ":/bin/bash\n");
        Record record(dir.filePath(QStringLiteral("record")));
        Protector::Options options;
        options.folder = dir.filePath(QStringLiteral("protector"));
        options.passwd = dir.filePath(QStringLiteral("passwd"));
        options.systemRoot = dir.filePath(QStringLiteral("root"));
        options.scanner = {QStringLiteral("/bin/true")};
        options.auditctl = {QStringLiteral("/bin/false")};
        options.snapshots = snapshots;
        options.copied = copied;
        options.bring = {registerProgram(), QStringLiteral("bring")};
        Protector protector(&record, options);
        const auto run = [&protector](const QString &job, const QStringList &arguments, uint caller, QString *said) {
            int code = -100;
            protector.run(job, arguments, caller, [said](const QString &text) { *said += text + QLatin1Char('\n'); },
                          [&code](int exit) { code = exit; });
            QDeadlineTimer deadline(10000);
            while (code == -100 && !deadline.hasExpired())
                QTest::qWait(20);
            return code;
        };
        QString said;
        QCOMPARE(run(QStringLiteral("home-copies"), {}, uid, &said), 0);
        QVERIFY2(said.contains(QStringLiteral("\"number\":7")), qPrintable(said));
        said.clear();
        QCOMPARE(run(QStringLiteral("home-copies"), {}, uid + 1, &said), 2);
        said.clear();
        QCOMPARE(run(QStringLiteral("home-bring"), {QStringLiteral("6"), QStringLiteral("a.txt")}, uid, &said), 0);
        QVERIFY2(said.contains(QStringLiteral("brought back as ") + home + QStringLiteral("/a.txt")), qPrintable(said));
        QCOMPARE(read(home + QStringLiteral("/a.txt")), QByteArray("a"));
        // Saved passwords and keys aren't, by folder or by name.
        said.clear();
        QCOMPARE(run(QStringLiteral("home-bring"), {QStringLiteral("7"), QStringLiteral(".ssh/id_ed25519")}, uid, &said), 2);
        QVERIFY(said.contains(QStringLiteral("passwords and keys")));
        // Nor those of a profile gone from the home today: by their shapes.
        write(copy + QStringLiteral("/.mozilla/firefox/old.default/logins.json"), "{}");
        if (root)
            QVERIFY(QProcess::execute(QStringLiteral("chown"), {QStringLiteral("-R"), QStringLiteral("4321:4321"),
                                                               copy + QStringLiteral("/.mozilla")}) == 0);
        QVERIFY(!QFileInfo::exists(home + QStringLiteral("/.mozilla")));
        said.clear();
        QCOMPARE(run(QStringLiteral("home-bring"), {QStringLiteral("7"), QStringLiteral(".mozilla/firefox/old.default/logins.json")},
                     uid, &said), 2);
        QVERIFY(said.contains(QStringLiteral("passwords and keys")));
        QVERIFY(!QFileInfo::exists(home + QStringLiteral("/.mozilla")));
        for (const char *secret : {".mozilla/firefox/x/key4.db", ".mozilla/firefox/x/cookies.sqlite-wal",
                                   ".var/app/org.mozilla.firefox/.mozilla/firefox/x/logins.json", ".thunderbird/y/logins.json",
                                   ".config/google-chrome/Default/Login Data", ".config/chromium/Profile 2/Network/Cookies",
                                   ".config/BraveSoftware/Brave-Browser/Default/Login Data-journal",
                                   ".var/app/com.google.Chrome/config/google-chrome/Default/Login Data",
                                   ".local/share/output-browser-gecko/p/logins.json", ".gnupg/pubring.kbx",
                                   ".local/share/kwalletd/kdewallet.kwl"})
            QVERIFY2(isSecretPath(QString::fromUtf8(secret)), secret);
        for (const char *plain : {"Documents/logins.json", "Documents/Login Data", ".config/kdeglobals", "Music/Cookies",
                                  ".mozilla/firefox/x/prefs.js", "ssh/id_ed25519"})
            QVERIFY2(!isSecretPath(QString::fromUtf8(plain)), plain);
        QCOMPARE(protector.describe(QStringLiteral("home-bring"), {QStringLiteral("7"), QStringLiteral("Documents/report.odt")}, uid, true),
                 QStringLiteral("Brought back “report.odt” from an hourly copy"));
        QCOMPARE(protector.describedFor(QStringLiteral("home-bring"), {QStringLiteral("7"), QStringLiteral("Documents/report.odt")}, uid),
                 int(uid));

        // It changes only the person's files, so it never holds the
        // system's one change at a time; and since anything of theirs can
        // stop it or keep it waiting, it is ended after its limit, and each
        // person brings back one file at a time.
        QVERIFY(findJob(QStringLiteral("home-bring"))->apart);
        QVERIFY(!findJob(QStringLiteral("update"))->apart);
        QVERIFY(!findJob(QStringLiteral("quarantine-restore"))->apart);
        Protector::Options stuck = options;
        stuck.folder = dir.filePath(QStringLiteral("protector-stuck"));
        stuck.bring = {QStringLiteral("/bin/sh"), QStringLiteral("-c"), QStringLiteral("sleep 30"), QStringLiteral("bring")};
        stuck.bringLimitMs = 400;
        Protector held(&record, stuck);
        int first = -100;
        QString heldSaid;
        held.run(QStringLiteral("home-bring"), {QStringLiteral("6"), QStringLiteral("a.txt")}, uid,
                 [&heldSaid](const QString &text) { heldSaid += text + QLatin1Char('\n'); }, [&first](int exit) { first = exit; });
        int second = -100;
        QString secondSaid;
        held.run(QStringLiteral("home-bring"), {QStringLiteral("6"), QStringLiteral("a.txt")}, uid,
                 [&secondSaid](const QString &text) { secondSaid += text + QLatin1Char('\n'); }, [&second](int exit) { second = exit; });
        QCOMPARE(second, 2);
        QVERIFY2(secondSaid.contains(QStringLiteral("already being brought back")), qPrintable(secondSaid));
        QElapsedTimer took;
        took.start();
        QTRY_VERIFY_WITH_TIMEOUT(first != -100, 5000);
        QVERIFY(took.elapsed() < 5000);
        QVERIFY(first != 0);
        QVERIFY2(heldSaid.contains(QStringLiteral("took too long")), qPrintable(heldSaid));
    }

    void aProgramReadingSavedPasswordsIsSaid()
    {
        QTemporaryDir dir;
        const QString home = dir.filePath(QStringLiteral("home/pat"));
        const QString logins = home + QStringLiteral("/.mozilla/firefox/ab12.default/logins.json");
        write(logins, "{}");
        write(home + QStringLiteral("/.ssh/id_ed25519"), "key");
        write(home + QStringLiteral("/.ssh/id_ed25519.pub"), "pub");
        write(dir.filePath(QStringLiteral("passwd")), "pat:x:1000:1000::" + home.toUtf8() + ":/bin/bash\n");
        write(dir.filePath(QStringLiteral("audit.log")), "type=DAEMON_START msg=audit(1.0:1): op=start\n");
        const QString auditctl = dir.filePath(QStringLiteral("auditctl"));
        write(auditctl, "#!/bin/sh\necho \"$*\" >> \"" + dir.filePath(QStringLiteral("rules")).toUtf8() + "\"\n");
        QFile::setPermissions(auditctl, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        Record record(dir.filePath(QStringLiteral("record")));
        Protector::Options options;
        options.folder = dir.filePath(QStringLiteral("protector"));
        options.passwd = dir.filePath(QStringLiteral("passwd"));
        options.systemRoot = dir.filePath(QStringLiteral("root"));
        options.scanner = {QStringLiteral("/bin/true")};
        options.auditctl = {auditctl};
        options.auditLog = dir.filePath(QStringLiteral("audit.log"));
        options.auditPoll = 60000;
        Protector protector(&record, options);
        QSignalSpy alerted(&protector, &Protector::alerted);
        protector.start();
        // Each secret file is watched for reading; a public key isn't.
        const QByteArray rules = read(dir.filePath(QStringLiteral("rules")));
        // An earlier run's watches go first, and the register's own looks
        // are left out by its process number.
        QVERIFY(rules.contains("-D -k split-rock-secrets\n"));
        QVERIFY(rules.indexOf("-D -k split-rock-secrets") < rules.indexOf("-a always,exit"));
        const QByteArray self = QByteArray::number(::getpid());
        QVERIFY(rules.contains("-a always,exit -F path=" + logins.toUtf8() + " -F perm=r -F pid!=" + self
                               + " -k split-rock-secrets"));
        QVERIFY(rules.contains("/.ssh/id_ed25519 -F perm=r"));
        QVERIFY(!rules.contains("id_ed25519.pub"));

        const auto event = [&](int serial, const QString &exe, const QString &name, const QString &cwd = QStringLiteral("/"),
                               const QByteArray &inode = "1") {
            const QByteArray s = QByteArray::number(serial);
            return "type=SYSCALL msg=audit(1734540000.100:" + s + "): arch=c000003e syscall=257 success=yes uid=1000 comm=\"x\" exe=\""
                + exe.toUtf8() + "\" key=\"split-rock-secrets\"\n" + "type=CWD msg=audit(1734540000.100:" + s + "): cwd=\"" + cwd.toUtf8()
                + "\"\n" + "type=PATH msg=audit(1734540000.100:" + s + "): item=0 name=\"" + name.toUtf8() + "\" inode=" + inode + "\n";
        };
        // Firefox reading its own: nothing.
        append(options.auditLog, event(10, QStringLiteral("/usr/lib/firefox/firefox"), logins));
        protector.readAudit();
        QCOMPARE(alerted.size(), 0);
        // Python reading them, by a name relative to where it stood: said.
        append(options.auditLog, event(11, QStringLiteral("/usr/bin/python3.12"), QStringLiteral("logins.json"),
                                       QFileInfo(logins).path()));
        protector.readAudit();
        QCOMPARE(alerted.size(), 1);
        QJsonObject alert = alerted.last().first().toJsonObject();
        QCOMPARE(alert.value(QStringLiteral("rule")).toString(), QStringLiteral("secrets"));
        QCOMPARE(alert.value(QStringLiteral("family")).toString(), QStringLiteral("browser"));
        QCOMPARE(alert.value(QStringLiteral("for")).toInt(), 1000);
        QCOMPARE(alert.value(QStringLiteral("title")).toString(), QStringLiteral("python3.12 read a browser's saved passwords and sign-ins"));
        // Said once a day for the same program and kind of file.
        append(options.auditLog, event(12, QStringLiteral("/usr/bin/python3.12"), logins));
        protector.readAudit();
        QCOMPARE(alerted.size(), 1);
        // A copy named like a browser, from a home folder, is not the browser.
        append(options.auditLog, event(13, home + QStringLiteral("/.cache/firefox"), logins));
        protector.readAudit();
        QCOMPARE(alerted.size(), 2);
        // A keyed event's other names aren't reads of a watched file: the
        // log in /var/log, or a name relative to a folder Flatpak had open.
        append(options.auditLog, event(16, QStringLiteral("/usr/bin/systemd-tmpfiles"), QStringLiteral("/var/log/lastlog")));
        append(options.auditLog, event(17, QStringLiteral("/usr/bin/DiscoverNotifier"), QStringLiteral("objects"), home));
        protector.readAudit();
        QCOMPARE(alerted.size(), 2);
        // On btrfs another compartment's file can carry a watched file's inode
        // number, and the kernel tags it: neither its own absolute name nor
        // an unrelated relative one is a read of the watched file.
        struct stat st {};
        QCOMPARE(::stat(QFile::encodeName(logins).constData(), &st), 0);
        const QByteArray same = QByteArray::number(qulonglong(st.st_ino));
        append(options.auditLog, event(19, QStringLiteral("/usr/bin/systemd-tmpfiles"), QStringLiteral("/var/log/lastlog"),
                                       QStringLiteral("/"), same));
        append(options.auditLog, event(20, QStringLiteral("/usr/bin/flatpak"), QStringLiteral("objects"), home, same));
        protector.readAudit();
        QCOMPARE(alerted.size(), 2);
        // But a watched file opened by its own name relative to an open
        // folder is still known by its inode.
        append(options.auditLog, event(18, QStringLiteral("/usr/bin/perl"), QStringLiteral("logins.json"), QStringLiteral("/"),
                                       QByteArray::number(qulonglong(st.st_ino))));
        protector.readAudit();
        QCOMPARE(alerted.size(), 3);
        QCOMPARE(alerted.last().first().toJsonObject().value(QStringLiteral("path")).toString(), logins);
        // Every other name for the watched file counts as it: an odd
        // spelling, a link to it, and a link to a folder above it.
        const QString odd = QFileInfo(logins).path() + QStringLiteral("/./") + QFileInfo(logins).fileName();
        const QString linked = dir.filePath(QStringLiteral("to-logins"));
        const QString parent = dir.filePath(QStringLiteral("to-mozilla"));
        QVERIFY(QFile::link(logins, linked));
        QVERIFY(QFile::link(home + QStringLiteral("/.mozilla"), parent));
        append(options.auditLog, event(21, QStringLiteral("/usr/bin/awk"), odd));
        append(options.auditLog, event(22, QStringLiteral("/usr/bin/sed"), linked));
        append(options.auditLog, event(23, QStringLiteral("/usr/bin/tr"), parent + QStringLiteral("/firefox/ab12.default/logins.json")));
        protector.readAudit();
        QCOMPARE(alerted.size(), 6);
        // And a second hard name for it, under another name entirely.
        const QString hard = home + QStringLiteral("/salt-link");
        QCOMPARE(::link(QFile::encodeName(logins).constData(), QFile::encodeName(hard).constData()), 0);
        append(options.auditLog, event(28, QStringLiteral("/usr/bin/wc"), hard));
        protector.readAudit();
        QCOMPARE(alerted.size(), 7);
        QCOMPARE(alerted.last().first().toJsonObject().value(QStringLiteral("path")).toString(), logins);
        QFile::remove(hard);
        QCOMPARE(alerted.last().first().toJsonObject().value(QStringLiteral("path")).toString(), logins);
        // The register's own look at a name never counts, even by a
        // program that has never been said.
        append(options.auditLog,
               "type=SYSCALL msg=audit(1734540000.100:29): arch=c000003e syscall=257 success=yes pid=" + self
                   + " uid=0 exe=\"/usr/bin/sha256sum\" key=\"split-rock-secrets\"\ntype=PATH msg=audit(1734540000.100:29): "
                     "item=0 name=\"" + logins.toUtf8() + "\" inode=1\n");
        protector.readAudit();
        QCOMPARE(alerted.size(), 7);
        // Looking at its labels or link isn't reading it: `ls -l` and `stat`
        // ask for labels, by number in a plain log and by name in an
        // enriched one. A fresh program, so only the call decides.
        append(options.auditLog,
               "type=SYSCALL msg=audit(1734540000.100:24): arch=c000003e syscall=192 success=yes uid=1000 exe=\"/usr/bin/ls\" "
               "key=\"split-rock-secrets\"\ntype=PATH msg=audit(1734540000.100:24): item=0 name=\""
                   + logins.toUtf8() + "\" inode=1\n"
               "type=SYSCALL msg=audit(1734540000.100:25): arch=c000003e syscall=332 success=yes uid=1000 exe=\"/usr/bin/stat\" "
               "key=\"split-rock-secrets\"\x1d" "ARCH=x86_64 SYSCALL=statx\ntype=PATH msg=audit(1734540000.100:25): item=0 name=\""
                   + logins.toUtf8() + "\" inode=1\n"
               "type=SYSCALL msg=audit(1734540000.100:26): arch=c00000b7 syscall=78 success=yes uid=1000 exe=\"/usr/bin/readlink\" "
               "key=\"split-rock-secrets\"\ntype=PATH msg=audit(1734540000.100:26): item=0 name=\""
                   + logins.toUtf8() + "\" inode=1\n");
        protector.readAudit();
        QCOMPARE(alerted.size(), 7);
        // Opening it is, whatever the program.
        append(options.auditLog,
               "type=SYSCALL msg=audit(1734540000.100:27): arch=c000003e syscall=257 success=yes uid=1000 exe=\"/usr/bin/ls\" "
               "key=\"split-rock-secrets\"\x1d" "ARCH=x86_64 SYSCALL=openat\ntype=PATH msg=audit(1734540000.100:27): item=0 name=\""
                   + logins.toUtf8() + "\" inode=1\n");
        protector.readAudit();
        QCOMPARE(alerted.size(), 8);
        // Keep closes it, but an interpreter runs whatever it is handed, so
        // it is never allowed: nothing is written down for it.
        int code = -1;
        protector.run(QStringLiteral("protector-keep"), {alert.value(QStringLiteral("id")).toString()}, 1000,
                      [](const QString &) {}, [&code](int c) { code = c; });
        QCOMPARE(code, 0);
        QVERIFY(!read(options.folder + QStringLiteral("/settings.json")).contains("python3.12"));
        // The SSH tools reading a key: nothing; anything else: said.
        append(options.auditLog, event(14, QStringLiteral("/usr/bin/ssh"), home + QStringLiteral("/.ssh/id_ed25519")));
        append(options.auditLog, event(15, QStringLiteral("/usr/bin/curl"), home + QStringLiteral("/.ssh/id_ed25519")));
        protector.readAudit();
        QCOMPARE(alerted.size(), 9);
        QCOMPARE(alerted.last().first().toJsonObject().value(QStringLiteral("family")).toString(), QStringLiteral("keys"));
    }

    void aNewAccountIsSaid()
    {
        QTemporaryDir dir;
        write(dir.filePath(QStringLiteral("passwd")), "root:x:0:0::/root:/bin/sh\npat:x:1000:1000::/home/test:/bin/bash\n");
        Record record(dir.filePath(QStringLiteral("record")));
        Protector::Options options;
        options.folder = dir.filePath(QStringLiteral("protector"));
        options.passwd = dir.filePath(QStringLiteral("passwd"));
        options.systemRoot = dir.filePath(QStringLiteral("root"));
        options.scanner = {QStringLiteral("/bin/true")};
        options.auditctl = {QStringLiteral("/bin/false")};
        Protector protector(&record, options);
        QSignalSpy alerted(&protector, &Protector::alerted);
        protector.start();
        QCOMPARE(alerted.size(), 0);
        append(dir.filePath(QStringLiteral("passwd")), "colord:x:970:970::/var/lib/colord:/usr/bin/nologin\n");
        protector.lookAtAccounts();
        // A system account a package adds is no news.
        QCOMPARE(alerted.size(), 0);
        append(dir.filePath(QStringLiteral("passwd")), "sam:x:1001:1001::/home/test/sam:/bin/bash\ntoor:x:0:0::/root:/bin/sh\n");
        protector.lookAtAccounts();
        QCOMPARE(alerted.size(), 2);
        QStringList levels;
        for (const auto &one : alerted)
            levels << one.first().toJsonObject().value(QStringLiteral("level")).toString();
        levels.sort();
        QCOMPARE(levels, (QStringList{QStringLiteral("island"), QStringLiteral("ticker")}));
        // Turning a sense off goes through Protector's own job, and is kept.
        int code = -1;
        protector.run(QStringLiteral("protector-set"), {QStringLiteral("secrets"), QStringLiteral("off")}, 1000,
                      [](const QString &) {}, [&code](int c) { code = c; });
        QCOMPARE(code, 0);
        QCOMPARE(protector.state(1000).value(QStringLiteral("secrets")).toObject().value(QStringLiteral("on")).toBool(), false);
        protector.run(QStringLiteral("protector-set"), {QStringLiteral("everything"), QStringLiteral("off")}, 1000,
                      [](const QString &) {}, [&code](int c) { code = c; });
        QCOMPARE(code, 2);
    }

    void upkeepIsSaidOnceAndComesDownWhenMended()
    {
        QTemporaryDir dir;
        write(dir.filePath(QStringLiteral("passwd")), "pat:x:1000:1000::/home/test:/bin/bash\n");
        write(dir.filePath(QStringLiteral("root/etc/snapper/configs/home")), "SUBVOLUME=\"/home\"\n");
        write(dir.filePath(QStringLiteral("snapshots/40/info.xml")),
              "<snapshot><num>40</num><date>2026-12-20 08:00:01</date></snapshot>");
        Record record(dir.filePath(QStringLiteral("record")));
        // What the system says now, changed by the test as it goes.
        QString failed = QStringLiteral("cups.service loaded failed failed CUPS Scheduler\n"
                                        "snapper-timeline.service loaded failed failed Timeline of Snapper Snapshots\n"
                                        "bad name.service loaded failed failed x\n");
        QString stats = QStringLiteral("[/dev/nvme0n1p2].write_io_errs    0\n[/dev/nvme0n1p2].read_io_errs     3\n"
                                       "[/dev/nvme0n1p2].corruption_errs  1\n[/dev/nvme0n1p2].generation_errs  0\n");
        Protector::Options options;
        options.folder = dir.filePath(QStringLiteral("protector"));
        options.passwd = dir.filePath(QStringLiteral("passwd"));
        options.systemRoot = dir.filePath(QStringLiteral("root"));
        options.snapshots = dir.filePath(QStringLiteral("snapshots"));
        options.scanner = {QStringLiteral("/bin/true")};
        options.auditctl = {QStringLiteral("/bin/false")};
        options.pacmanLock = dir.filePath(QStringLiteral("db.lck"));
        options.proc = dir.filePath(QStringLiteral("proc"));
        options.copiesLateSecs = 0;
        // The test's own files stand for the administrator's.
        options.procOwner = ::geteuid() == 0 ? 0 : ::geteuid();
        options.upkeepFirst = 3600 * 1000;
        options.quick = [&failed, &stats](const QStringList &command, QString *output) {
            if (command.value(0) == QLatin1String("systemctl") && output)
                *output = failed;
            else if (command.value(0) == QLatin1String("btrfs") && output)
                *output = stats;
            return 0;
        };
        // The lock is old and nothing holds it.
        write(options.pacmanLock, "");
        QFile lock(options.pacmanLock);
        QVERIFY(lock.open(QIODevice::ReadWrite));
        QVERIFY(lock.setFileTime(QDateTime::currentDateTimeUtc().addSecs(-3600), QFileDevice::FileModificationTime));
        lock.close();
        write(options.proc + QStringLiteral("/77/comm"), "kwin_wayland\n");
        // A person's program named pacman hides nothing.
        if (::geteuid() == 0) {
            write(options.proc + QStringLiteral("/76/comm"), "pacman\n");
            QVERIFY(QProcess::execute(QStringLiteral("chown"), {QStringLiteral("-R"), QStringLiteral("4321:4321"),
                                                               options.proc + QStringLiteral("/76")}) == 0);
        }

        auto protector = std::make_unique<Protector>(&record, options);
        QSignalSpy alerted(protector.get(), &Protector::alerted);
        QSignalSpy closed(protector.get(), &Protector::closed);
        protector->start();
        protector->lookAtUpkeep();
        QHash<QString, QJsonObject> byKey;
        for (const auto &one : alerted) {
            const QJsonObject alert = one.first().toJsonObject();
            QCOMPARE(alert.value(QStringLiteral("rule")).toString(), QStringLiteral("upkeep"));
            QCOMPARE(alert.value(QStringLiteral("for")).toInt(), -1);
            byKey.insert(alert.value(QStringLiteral("key")).toString(), alert);
        }
        QCOMPARE(byKey.keys().size(), 4);
        // Started from a restore point, the lock that came with it is no
        // update cut off; one made since is.
        const auto saysCutOff = [&](const QByteArray &line, qint64 ago, const QString &root = QString()) {
            write(options.proc + QStringLiteral("/cmdline"), line);
            write(options.proc + QStringLiteral("/stat"),
                  "cpu 1 2\nbtime " + QByteArray::number(QDateTime::currentSecsSinceEpoch() - ago) + "\nprocesses 9\n");
            Protector::Options other = options;
            other.folder = dir.filePath(QStringLiteral("protector-") + QString::number(ago) + QString::number(line.size()) + root);
            other.quick = [&root](const QStringList &command, QString *output) {
                if (command.mid(0, 2) == QStringList{QStringLiteral("btrfs"), QStringLiteral("property")} && output)
                    *output = root;
                return root.isEmpty() ? 1 : 0;
            };
            Protector inside(&record, other);
            QSignalSpy said(&inside, &Protector::alerted);
            inside.start();
            inside.lookAtUpkeep();
            return std::any_of(said.cbegin(), said.cend(), [](const auto &one) {
                return one.first().toJsonObject().value(QStringLiteral("title")).toString() == QStringLiteral("An update was cut off");
            });
        };
        QVERIFY(!saysCutOff("rw rootflags=noatime,subvol=/@snapshots/7/snapshot\n", 1800));
        QVERIFY(!saysCutOff("rw rootflags=noatime,subvol=/@snapshots/7/snapshot\n", 1800, QStringLiteral("ro=true\n")));
        // One kept for good can be written to, and its lock is said.
        QVERIFY(saysCutOff("rw rootflags=noatime,subvol=/@snapshots/7/snapshot\n", 1800, QStringLiteral("ro=false\n")));
        QVERIFY(saysCutOff("rw rootflags=noatime,subvol=/@snapshots/7/snapshot\n", 7200));
        QVERIFY(saysCutOff("rw rootflags=subvol=/@\n", 1800));
        // A stopped service, with its Do it.
        const QJsonObject cups = byKey.value(QStringLiteral("service:cups.service"));
        QCOMPARE(cups.value(QStringLiteral("title")).toString(), QStringLiteral("“CUPS Scheduler” stopped working"));
        QCOMPARE(cups.value(QStringLiteral("level")).toString(), QStringLiteral("ticker"));
        QCOMPARE(cups.value(QStringLiteral("fix")).toObject().value(QStringLiteral("job")).toString(), QStringLiteral("start-service"));
        QCOMPARE(cups.value(QStringLiteral("fix")).toObject().value(QStringLiteral("arguments")).toArray(),
                 QJsonArray{QStringLiteral("cups.service")});
        // The copies' own service is said as the copies stopping, with the
        // same Do it; a name no job takes is never offered.
        QVERIFY(!byKey.contains(QStringLiteral("service:snapper-timeline.service")));
        const QJsonObject copies = byKey.value(QStringLiteral("copies"));
        QCOMPARE(copies.value(QStringLiteral("level")).toString(), QStringLiteral("island"));
        QVERIFY2(copies.value(QStringLiteral("body")).toString().contains(QStringLiteral("20 Dec")),
                 qPrintable(copies.value(QStringLiteral("body")).toString()));
        QCOMPARE(copies.value(QStringLiteral("fix")).toObject().value(QStringLiteral("arguments")).toArray(),
                 QJsonArray{QStringLiteral("snapper-timeline.service")});
        const QJsonObject drive = byKey.value(QStringLiteral("drive:/dev/nvme0n1p2"));
        QVERIFY(drive.value(QStringLiteral("body")).toString().contains(QStringLiteral("4 read or write errors")));
        QVERIFY(!drive.contains(QStringLiteral("fix")));
        QVERIFY(byKey.contains(QStringLiteral("update-cut")));

        // A change stopped with no restore point: not while someone may be
        // at its card, then said, with the repair; down once one is taken.
        // A drive with no room to remember it has it in memory.
        qsizetype taken = 0;
        for (const QString &where : {QStringLiteral("root/var/lib/split-rock"), QStringLiteral("root/run/split-rock-points")}) {
            const QString noPoint = dir.filePath(where + QStringLiteral("/no-restore-point"));
            write(noPoint, "broken\n");
            alerted.clear();
            protector->lookAtUpkeep();
            QCOMPARE(alerted.size(), 0);
            QFile marker(noPoint);
            QVERIFY(marker.open(QIODevice::ReadWrite));
            QVERIFY(marker.setFileTime(QDateTime::currentDateTimeUtc().addSecs(-900), QFileDevice::FileModificationTime));
            marker.close();
            protector->lookAtUpkeep();
            QCOMPARE(alerted.size(), 1);
            const QJsonObject stopped = alerted.first().first().toJsonObject();
            QCOMPARE(stopped.value(QStringLiteral("title")).toString(), QStringLiteral("Restore points have stopped"));
            QCOMPARE(stopped.value(QStringLiteral("fix")).toObject().value(QStringLiteral("job")).toString(), QStringLiteral("restore-repair"));
            QVERIFY(QFile::remove(noPoint));
            protector->lookAtUpkeep();
            QCOMPARE(closed.size(), ++taken);
        }

        // Looking again says nothing new.
        alerted.clear();
        protector->lookAtUpkeep();
        QCOMPARE(alerted.size(), 0);
        // Got it: not said again while it lasts; the drive, until it counts
        // more errors.
        int code = -1;
        protector->run(QStringLiteral("protector-keep"), {cups.value(QStringLiteral("id")).toString()}, 1000,
                       [](const QString &) {}, [&code](int c) { code = c; });
        QCOMPARE(code, 0);
        protector->run(QStringLiteral("protector-keep"), {drive.value(QStringLiteral("id")).toString()}, 1000,
                       [](const QString &) {}, [&code](int c) { code = c; });
        QCOMPARE(code, 0);
        protector->lookAtUpkeep();
        QCOMPARE(alerted.size(), 0);
        // Mended: its warning comes down by itself. (The new copy is dated
        // ahead, as the test allows copies no time at all to be late, so a
        // slow machine's next second doesn't make it late.) A package manager
        // running holds the lock, so that one is no news either.
        failed = QStringLiteral("cups.service loaded failed failed CUPS Scheduler\n");
        write(dir.filePath(QStringLiteral("snapshots/41/info.xml")),
              "<snapshot><num>41</num><date>" + QDateTime::currentDateTimeUtc().addSecs(3600).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")).toUtf8()
                  + "</date></snapshot>");
        write(options.proc + QStringLiteral("/78/comm"), "pacman\n");
        closed.clear();
        protector->lookAtUpkeep();
        QCOMPARE(alerted.size(), 0);
        QCOMPARE(closed.size(), 2);
        QCOMPARE(protector->alerts(1000).size(), 0);
        // What it knows lasts a restart: kept stays kept, a drive's errors
        // already said stay said, and only more of them are news.
        protector.reset();
        protector = std::make_unique<Protector>(&record, options);
        QSignalSpy again(protector.get(), &Protector::alerted);
        protector->start();
        protector->lookAtUpkeep();
        QCOMPARE(again.size(), 0);
        stats.replace(QStringLiteral("write_io_errs    0"), QStringLiteral("write_io_errs    2"));
        protector->lookAtUpkeep();
        QCOMPARE(again.size(), 1);
        QVERIFY(again.first().first().toJsonObject().value(QStringLiteral("body")).toString().contains(QStringLiteral("6 read or write")));
        // Cleared and back: said again.
        failed.clear();
        protector->lookAtUpkeep();
        failed = QStringLiteral("cups.service loaded failed failed CUPS Scheduler\n");
        protector->lookAtUpkeep();
        QCOMPARE(again.size(), 2);
    }

    void upkeepReadsWhatTheSystemSays()
    {
        const QList<FailedService> failed = failedServices(QStringLiteral(
            "\u25CF cups.service loaded failed failed CUPS Scheduler\n"
            "systemd-fsck@dev-disk-by\\x2duuid-1.service loaded failed failed File System Check\n"
            "-x.service loaded failed failed planted\n"
            "ok.service loaded active running fine\n"
            "split-rock-job-12.service loaded failed failed Split Rock change\n"
            "cups.service loaded failed failed CUPS Scheduler\n"));
        QCOMPARE(failed.size(), 2);
        QCOMPARE(failed.at(0).unit, QStringLiteral("cups.service"));
        QCOMPARE(failed.at(1).unit, QStringLiteral("systemd-fsck@dev-disk-by\\x2duuid-1.service"));
        QCOMPARE(failed.at(1).description, QStringLiteral("File System Check"));
        const QMap<QString, qint64> errors = driveErrors(QStringLiteral(
            "[/dev/sda2].write_io_errs 1\n[/dev/sda2].flush_io_errs 2\n[/dev/sdb1].read_io_errs 0\n[/dev/sda2 x].read_io_errs 9\n"));
        QCOMPARE(errors.value(QStringLiteral("/dev/sda2")), 3);
        QCOMPARE(errors.value(QStringLiteral("/dev/sdb1")), 0);
        QCOMPARE(errors.size(), 2);
    }

    // --- Reading the files ---------------------------------------------

    void theAuditLogIsRead()
    {
        const QByteArray log = "type=SYSCALL msg=audit(1.1:7): exe=\"/usr/bin/cat\" uid=1000 key=\"split-rock-secrets\"\n"
                               "type=PATH msg=audit(1.1:7): item=0 name=2F686F6D652F746573742F4C6F67696E2044617461 inode=2\n"
                               "type=SYSCALL msg=audit(1.1:8): exe=\"/usr/bin/cat\" key=\"other\"\n"
                               "type=PATH msg=audit(1.1:8): item=0 name=\"/etc/x\"\n";
        const QList<AuditRead> reads = parseAudit(log, QStringLiteral("split-rock-secrets"));
        QCOMPARE(reads.size(), 1);
        // A name with a space is written in hex.
        QCOMPARE(reads.first().path, QStringLiteral("/home/test/Login Data"));
        QCOMPARE(reads.first().exe, QStringLiteral("/usr/bin/cat"));
        QCOMPARE(reads.first().uid, 1000u);
    }

    void theWeeklyCheckIsRead()
    {
        QTemporaryDir dir;
        write(dir.filePath(QStringLiteral("report.dat")), "hardening_index=67\nwarning[]=AUTH-9286|No password expiry|-|-|\n"
                                                          "suggestion[]=BOOT-5122|Set a boot loader password|-|-|\n");
        const CheckReport report = readCheckReport(dir.filePath(QStringLiteral("report.dat")));
        QVERIFY(report.read);
        QCOMPARE(report.index, 67);
        QCOMPARE(report.warnings, QStringList{QStringLiteral("No password expiry")});
        QCOMPARE(report.suggestions.size(), 1);
    }

    // Shuffle's own sign-in scripts only set variables; anything that could
    // run code is said.
    void signInScriptsThatOnlySetVariablesAreQuiet()
    {
        const QByteArray quickStyle =
            "# Shuffle: KDE's controls, with Cut, Copy and Paste on a touch screen\n"
            "# only after a press and hold. Written by Shuffle's appearance; Turn off\n"
            "# removes it.\n"
            "if [ -z \"${QT_QUICK_CONTROLS_STYLE:-}\" ]; then\n"
            "    for folder in /usr/lib/qt6/qml/co/goodinput/shuffle/quick /usr/lib64/qt6/qml/co/goodinput/shuffle/quick "
            "/usr/local/lib/qt6/qml/co/goodinput/shuffle/quick; do\n"
            "        if [ -f \"$folder/qmldir\" ]; then\n"
            "            export QT_QUICK_CONTROLS_STYLE=co.goodinput.shuffle.quick\n"
            "            break\n"
            "        fi\n"
            "    done\n"
            "fi\n";
        const QByteArray filePicker = "# Written by Shuffle's install-file-picker.sh: KDE and GTK applications ask the\n"
                                      "# desktop portal for their Open and Save, which Files answers.\n"
                                      "export PLASMA_INTEGRATION_USE_PORTAL=1\nexport GTK_USE_PORTAL=1\n";
        QVERIFY(onlySetsVariables(quickStyle));
        QVERIFY(onlySetsVariables(filePicker));
        QVERIFY(onlySetsVariables("export QT_QPA_PLATFORM=\"wayland\"\n"));
        for (const QByteArray &bad : {QByteArray("export LD_PRELOAD=libhide.so\n"), QByteArray("export X=$(curl x)\n"),
                                      QByteArray("export X=`id`\n"), QByteArray("curl x | sh\n"),
                                      QByteArray("export QT_QUICK_CONTROLS_STYLE=/home/test/evil\n"),
                                      QByteArray("export QML2_IMPORT_PATH=x\n"), QByteArray("export https_proxy=x\n"),
                                      QByteArray("if [ -z \"${LD_PRELOAD:=libhide.so}\" ]; then\nfi\n"),
                                      QByteArray("for folder in /tmp; do\nexport X=$folder\ndone\n"),
                                      QByteArray("export X=1; sh /tmp/x\n"), QByteArray(". /tmp/x\n"),
                                      // From the security review: each ran code in dash and bash.
                                      QByteArray("export GTK_USE_PORTAL=\"1\n#\"; sh .evil\n"),
                                      QByteArray("GTK_USE_PORTAL=1 sh .evil\n"), QByteArray("updater\n"),
                                      QByteArray("\f# ; sh .evil\n"), QByteArray("\r# ; sh .evil\n"),
                                      QByteArray("\v# ; sh .evil\n"),
                                      QByteArray("for QT_QUICK_CONTROLS_STYLE in /home/test/evil; do\nexport QT_QUICK_CONTROLS_STYLE\ndone\n"),
                                      QByteArray("export GIO_EXTRA_MODULES=.gio\n"), QByteArray("export JAVA_TOOL_OPTIONS=x\n"),
                                      QByteArray("export OPENSSL_CONF=x\n"), QByteArray("export ZDOTDIR=x\n"),
                                      QByteArray("export LESSOPEN=x\n"), QByteArray("export GIT_ASKPASS=x\n"),
                                      QByteArray("export GTK_USE_PORTAL\n"), QByteArray("if [ -z x ]; then\nsh .evil\nfi\n"),
                                      QByteArray("for http_proxy in a; do\ndone\n"), QByteArray("fi\n"),
                                      QByteArray("export QT_QPA_PLATFORM=vnc\n"), QByteArray("export QT_QPA_PLATFORM=offscreen\n"),
                                      QByteArray("export QT_QPA_PLATFORM=minimal\n"), QByteArray("export GTK_USE_PORTAL=2\n"),
                                      QByteArray("export QT_QUICK_CONTROLS_STYLE=Evil\n")})
            QVERIFY2(!onlySetsVariables(bad), bad.constData());
        // The sign-in screen's helper opens the wallet; only where the
        // system keeps it.
        QVERIFY(allowedReader(QStringLiteral("keyring"), QStringLiteral("/usr/lib/plasmalogin-helper"), {}));
        QVERIFY(!allowedReader(QStringLiteral("keyring"), QStringLiteral("/opt/x/plasmalogin-helper"), {}));
        QVERIFY(!allowedReader(QStringLiteral("browser"), QStringLiteral("/usr/lib/plasmalogin-helper"), {}));
    }

    void programsAreJudgedByWhereTheyLive()
    {
        QCOMPARE(programOf(QStringLiteral("env A=1 \"/opt/My App/run\" --x")), QStringLiteral("/opt/My App/run"));
        QCOMPARE(programOf(QStringLiteral("-/usr/bin/thing")), QStringLiteral("/usr/bin/thing"));
        // A bare name counts only when the system has it.
        QVERIFY(installedProgram(QStringLiteral("ls")));
        QVERIFY(!installedProgram(QStringLiteral("no-such-program-here")));
        // A shell or an interpreter says nothing about what it will run.
        QVERIFY(!installedProgram(QStringLiteral("sh")));
        QVERIFY(!installedProgram(QStringLiteral("/usr/bin/python3")));
        QVERIFY(installedProgram(QStringLiteral("/usr/bin/flatpak")));
        QVERIFY(!installedProgram(QStringLiteral("/home/test/.local/bin/x")));
        QVERIFY(!installedProgram(QStringLiteral("/tmp/x")));
        QVERIFY(allowedReader(QStringLiteral("browser"), QStringLiteral("/usr/lib/firefox/firefox"), {}));
        QVERIFY(allowedReader(QStringLiteral("browser"), QStringLiteral("/app/lib/firefox/firefox"), {}));
        QVERIFY(!allowedReader(QStringLiteral("browser"), QStringLiteral("/usr/bin/ssh"), {}));
        QVERIFY(allowedReader(QStringLiteral("keys"), QStringLiteral("/usr/bin/ssh"), {}));
        QVERIFY(allowedReader(QStringLiteral("keys"), QStringLiteral("/usr/bin/dolphin"), {}));
        QVERIFY(!allowedReader(QStringLiteral("keyring"), QStringLiteral("/usr/bin/python3"), {}));
        // A program in a home is never allowed by its path alone, even kept.
        const QString homeEngine = QStringLiteral("/people/a/.local/share/output-browser-gecko/firefox/output-browser-gecko");
        QVERIFY(!allowedReader(QStringLiteral("browser"), homeEngine, {homeEngine}));
    }

    // Output Browser's engine reading its own profile is not a theft; any
    // other program, or its engine reading another browser's, still is.
    void outputReadingItsOwnProfileIsQuiet()
    {
        // Somewhere no one else can write the folders on the way: the home,
        // or root's, as a build box may lend a home that is another
        // account's folder.
        std::unique_ptr<QTemporaryDir> held;
        for (const QString &place : {QDir::homePath(), QStringLiteral("/root"), QDir::tempPath()}) {
            auto tried = std::make_unique<QTemporaryDir>(place + QStringLiteral("/.split-rock-test-XXXXXX"));
            if (!tried->isValid())
                continue;
            QFile::setPermissions(tried->path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
            const QString probe = tried->path() + QStringLiteral("/probe");
            QFile file(probe);
            if (file.open(QIODevice::WriteOnly)) {
                file.close();
                QFile::setPermissions(probe, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
                if (onlyItsOwnerWrites(QFileInfo(probe).canonicalFilePath(), ::getuid())) {
                    held = std::move(tried);
                    break;
                }
            }
        }
        if (!held)
            QSKIP("No folder here that only its owner can write, all the way up.");
        QTemporaryDir &dir = *held;
        const QString base = QFileInfo(dir.path()).canonicalFilePath();
        const QString kit = base + QStringLiteral("/.local/share/output-browser-gecko");
        const QString other = base + QStringLiteral("/.local/share/output-browser-zz");
        for (const QString &d : {kit + QStringLiteral("/firefox"), kit + QStringLiteral("/profile"),
                                 other + QStringLiteral("/firefox"), other + QStringLiteral("/profile"),
                                 base + QStringLiteral("/.mozilla/firefox/p")})
            QVERIFY(QDir().mkpath(d));
        const QString engine = kit + QStringLiteral("/firefox/output-browser-gecko");
        const QString own = kit + QStringLiteral("/profile/cookies.sqlite");
        const QString mozilla = base + QStringLiteral("/.mozilla/firefox/p/cookies.sqlite");
        const QString otherEngine = other + QStringLiteral("/firefox/output-browser-gecko");
        for (const QString &f : {engine, own, mozilla, otherEngine, other + QStringLiteral("/profile/cookies.sqlite")}) {
            QFile file(f);
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        const auto ownerOnly = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;
        QFile::setPermissions(engine, ownerOnly);
        QFile::setPermissions(otherEngine, ownerOnly);
        for (const QString &d : {base, base + QStringLiteral("/.local"), base + QStringLiteral("/.local/share"), kit,
                                 kit + QStringLiteral("/firefox")})
            QFile::setPermissions(d, ownerOnly);
        const auto inodeOf = [](const QString &f) {
            struct stat st {};
            return ::stat(QFile::encodeName(f).constData(), &st) == 0 ? QString::number(quint64(st.st_ino)) : QString();
        };
        QVERIFY(onlyItsOwnerWrites(engine, ::getuid()));
        QVERIFY(!onlyItsOwnerWrites(engine, ::getuid() + 1));
        QVERIFY(ownKitRead(engine, own, inodeOf(own)));
        // Output's installer gives its engine a second name beside it.
        QCOMPARE(::link(QFile::encodeName(engine).constData(), QFile::encodeName(kit + QStringLiteral("/firefox/output-browser")).constData()), 0);
        QVERIFY(onlyItsOwnerWrites(engine, ::getuid()));
        QVERIFY(ownKitRead(engine, own, inodeOf(own)));
        QVERIFY(!ownKitRead(engine, mozilla, inodeOf(mozilla)));
        // The file there now must be the one the kernel saw opened.
        QVERIFY(!ownKitRead(engine, own, QString()));
        QVERIFY(!ownKitRead(engine, own, inodeOf(mozilla)));
        QVERIFY(!ownKitRead(kit + QStringLiteral("/firefox/firefox"), own, inodeOf(own)));
        QVERIFY(!ownKitRead(kit + QStringLiteral("/profile/../firefox/output-browser-gecko"), own, inodeOf(own)));
        // Any other folder that starts like Output's is anyone's.
        QVERIFY(!ownKitRead(otherEngine, other + QStringLiteral("/profile/cookies.sqlite"), inodeOf(other + QStringLiteral("/profile/cookies.sqlite"))));
        // Another browser's file, reached through a link, a second name or a
        // linked folder inside Output's folder, is still that browser's.
        QVERIFY(QFile::link(mozilla, kit + QStringLiteral("/profile/linked.sqlite")));
        QVERIFY(!ownKitRead(engine, kit + QStringLiteral("/profile/linked.sqlite"), inodeOf(kit + QStringLiteral("/profile/linked.sqlite"))));
        // Opened through the link, then the link swapped for a plain file
        // before Protector looks: the kernel saw the other browser's file.
        const QString seen = inodeOf(kit + QStringLiteral("/profile/linked.sqlite"));
        QVERIFY(QFile::remove(kit + QStringLiteral("/profile/linked.sqlite")));
        {
            QFile swapped(kit + QStringLiteral("/profile/linked.sqlite"));
            QVERIFY(swapped.open(QIODevice::WriteOnly));
        }
        QVERIFY(!ownKitRead(engine, kit + QStringLiteral("/profile/linked.sqlite"), seen));
        QCOMPARE(::link(QFile::encodeName(mozilla).constData(), QFile::encodeName(kit + QStringLiteral("/profile/hard.sqlite")).constData()), 0);
        QVERIFY(!ownKitRead(engine, kit + QStringLiteral("/profile/hard.sqlite"), inodeOf(kit + QStringLiteral("/profile/hard.sqlite"))));
        QVERIFY(QFile::link(base + QStringLiteral("/.mozilla/firefox/p"), kit + QStringLiteral("/p")));
        QVERIFY(!ownKitRead(engine, kit + QStringLiteral("/p/cookies.sqlite"), inodeOf(kit + QStringLiteral("/p/cookies.sqlite"))));
        // An engine others may write, or in a folder others may write, could
        // be anyone's program.
        QFile::setPermissions(engine, ownerOnly | QFileDevice::WriteOther);
        QVERIFY(!ownKitRead(engine, own, inodeOf(own)));
        QFile::setPermissions(engine, ownerOnly);
        QFile::setPermissions(kit + QStringLiteral("/firefox"), ownerOnly | QFileDevice::WriteGroup);
        QVERIFY(!ownKitRead(engine, own, inodeOf(own)));
        QFile::setPermissions(kit + QStringLiteral("/firefox"), ownerOnly);
        // A link in the engine's place is not the engine.
        QVERIFY(QFile::remove(engine));
        QVERIFY(QFile::link(otherEngine, engine));
        QVERIFY(!ownKitRead(engine, own, inodeOf(own)));
    }

    // System tightening ships inactive. inputOS turns it on the first time;
    // any choice the person made, on or off, stays; elsewhere it waits.
    void tighteningFollowsTheSystem()
    {
        for (const QString &system : {QStringLiteral("inputos"), QStringLiteral("arch")}) {
            QTemporaryDir dir;
            const QString root = dir.filePath(QStringLiteral("root"));
            write(root + QStringLiteral("/etc/os-release"), QStringLiteral("NAME=x\nID=%1\n").arg(system).toUtf8());
            write(dir.filePath(QStringLiteral("data/sysctl.conf")), "kernel.kptr_restrict = 2\n");
            write(dir.filePath(QStringLiteral("data/modprobe.conf")), "install dccp /bin/false\n");
            write(dir.filePath(QStringLiteral("passwd")), "root:x:0:0::/root:/bin/sh\n");
            Record record(dir.filePath(QStringLiteral("record")));
            Protector::Options options;
            options.folder = dir.filePath(QStringLiteral("protector"));
            options.passwd = dir.filePath(QStringLiteral("passwd"));
            options.systemRoot = root;
            options.tightening = dir.filePath(QStringLiteral("data"));
            QStringList ran;
            options.quick = [&ran](const QStringList &command, QString *) { ran.append(command.join(QLatin1Char(' '))); return 0; };
            {
                Protector protector(&record, options);
                protector.start();
                const QFileInfo link(root + QStringLiteral("/etc/sysctl.d/60-split-rock-protector.conf"));
                if (system == QLatin1String("inputos")) {
                    QCOMPARE(link.symLinkTarget(), dir.filePath(QStringLiteral("data/sysctl.conf")));
                    QVERIFY(QFileInfo(root + QStringLiteral("/etc/modprobe.d/60-split-rock-protector.conf")).isSymLink());
                    QVERIFY(ran.contains(QStringLiteral("sysctl --system")));
                    QVERIFY(protector.state(0).value(QStringLiteral("tightening")).toObject().value(QStringLiteral("on")).toBool());
                    QCOMPARE(record.entries({}).first().toObject().value(QStringLiteral("job")).toString(), QStringLiteral("tightening"));
                } else {
                    QVERIFY(!link.isSymLink());
                    QVERIFY(!protector.state(0).value(QStringLiteral("tightening")).toObject().value(QStringLiteral("on")).toBool());
                    QVERIFY(protector.state(0).value(QStringLiteral("tightening")).toObject().value(QStringLiteral("available")).toBool());
                }
            }
            if (system != QLatin1String("inputos"))
                continue;
            // Switched off, it stays off however often the register starts.
            for (const QString &kind : {QStringLiteral("sysctl"), QStringLiteral("modprobe")}) {
                const QString link = root + QStringLiteral("/etc/%1.d/60-split-rock-protector.conf").arg(kind);
                QVERIFY(QFile::remove(link));
                QVERIFY(QFile::link(QStringLiteral("/dev/null"), link));
            }
            Protector again(&record, options);
            again.start();
            QCOMPARE(QFileInfo(root + QStringLiteral("/etc/sysctl.d/60-split-rock-protector.conf")).symLinkTarget(),
                     QStringLiteral("/dev/null"));
            QVERIFY(!again.state(0).value(QStringLiteral("tightening")).toObject().value(QStringLiteral("on")).toBool());
        }
    }

    // --- split-rock-admin's new jobs refuse what they don't take ---------

    // Last: it stops the register.
    void aJobEndsWhenTheRegisterStops()
    {
        QProcess client;
        client.setProcessChannelMode(QProcess::MergedChannels);
        client.start(registerProgram(), {QStringLiteral("call"), QStringLiteral("restore-list"), QStringLiteral("slow")});
        QTest::qWait(700);
        m_service.kill();
        QVERIFY(m_service.waitForFinished(2000));
        QTRY_VERIFY_WITH_TIMEOUT(client.state() == QProcess::NotRunning, 5000);
        QCOMPARE(client.exitCode(), 125);
        QVERIFY(QString::fromUtf8(client.readAll()).contains(QStringLiteral("stopped before the job finished")));
    }

    // After the one above: it starts the register again, stops it mid-change
    // and starts it once more.
    void aChangeOutlivesTheRegister()
    {
        const auto startRegister = [this] {
            m_service.start(registerProgram(), {QStringLiteral("serve")});
            QTRY_VERIFY_WITH_TIMEOUT(QDBusConnection::systemBus().interface()->isServiceRegistered(
                                         QStringLiteral("io.github.carlsonjm.splitrock.Register")).value(), 10000);
        };
        const auto stopRegister = [this] {
            m_service.kill();
            QVERIFY(m_service.waitForFinished(2000));
            QTRY_VERIFY_WITH_TIMEOUT(!QDBusConnection::systemBus().interface()->isServiceRegistered(
                                         QStringLiteral("io.github.carlsonjm.splitrock.Register")).value(), 5000);
        };
        const auto latest = [this] {
            Record record(m_state + QStringLiteral("/record"));
            return record.entries().first().toObject();
        };
        m_polkit.allow = true;
        for (const bool whileAway : {false, true}) {
            startRegister();
            QProcess client;
            client.setProcessChannelMode(QProcess::MergedChannels);
            client.start(registerProgram(), {QStringLiteral("call"), QStringLiteral("install"), QStringLiteral("Split Rock"),
                                             QStringLiteral("1"), QStringLiteral("slow")});
            QTRY_COMPARE_WITH_TIMEOUT(latest().value(QStringLiteral("step")).toString(), QStringLiteral("started"), 5000);
            QTest::qWait(300);
            stopRegister();
            // The Helper is told it carries on, not that it failed.
            QTRY_VERIFY_WITH_TIMEOUT(client.state() == QProcess::NotRunning, 5000);
            QCOMPARE(client.exitCode(), 124);
            QVERIFY(QString::fromUtf8(client.readAll()).contains(QStringLiteral("Still running")));
            // Back while it still runs, it follows it to its end; back after,
            // it finds the end it left.
            if (whileAway)
                QTest::qWait(2500);
            startRegister();
            QTRY_COMPARE_WITH_TIMEOUT(latest().value(QStringLiteral("step")).toString(), QStringLiteral("done"), 10000);
            const QJsonObject entry = latest();
            QCOMPARE(entry.value(QStringLiteral("job")).toString(), QStringLiteral("install"));
            QStringList steps;
            for (const QJsonValue &step : entry.value(QStringLiteral("steps")).toArray())
                steps << step.toObject().value(QStringLiteral("step")).toString();
            QCOMPARE(steps, (QStringList{QStringLiteral("asked"), QStringLiteral("started"), QStringLiteral("done")}));
            // Its folder goes once it is recorded.
            QTRY_VERIFY_WITH_TIMEOUT(QDir(m_dir.filePath(QStringLiteral("jobs"))).isEmpty(), 3000);
            stopRegister();
        }
        // One that died without an end, as at a power cut, is closed as
        // interrupted when the register comes back.
        startRegister();
        QProcess client;
        client.start(registerProgram(), {QStringLiteral("call"), QStringLiteral("install"), QStringLiteral("Split Rock"),
                                         QStringLiteral("1"), QStringLiteral("slow")});
        QTRY_COMPARE_WITH_TIMEOUT(latest().value(QStringLiteral("step")).toString(), QStringLiteral("started"), 5000);
        QTest::qWait(300);
        stopRegister();
        const QString folder = m_dir.filePath(QStringLiteral("jobs/")) + latest().value(QStringLiteral("id")).toString();
        const qint64 pid = QString::fromLatin1(read(folder + QStringLiteral("/pid"))).section(QLatin1Char(' '), 0, 0).toLongLong();
        QVERIFY(pid > 1);
        ::kill(-pid_t(pid), SIGKILL);
        QTest::qWait(300);
        startRegister();
        QTRY_COMPARE_WITH_TIMEOUT(latest().value(QStringLiteral("step")).toString(), QStringLiteral("interrupted"), 5000);
        QVERIFY(!QFileInfo::exists(folder));
        client.waitForFinished(5000);
        stopRegister();
    }

    void protectorsSwitchesTakeOnlyOnOrOff()
    {
        for (const QString &job : {QStringLiteral("remote-login"), QStringLiteral("tightening"), QStringLiteral("firewall")}) {
            QProcess admin;
            admin.setProcessChannelMode(QProcess::MergedChannels);
            admin.start(QStringLiteral(PROJECT_DIR "/src/admin/split-rock-admin"), {job, QStringLiteral("maybe")});
            QVERIFY(admin.waitForFinished(5000));
            QCOMPARE(admin.exitCode(), 2);
            QVERIFY(QString::fromUtf8(admin.readAll()).contains(QStringLiteral("refused")));
        }
    }
};

QTEST_GUILESS_MAIN(TestRegister)
#include "test_register.moc"
