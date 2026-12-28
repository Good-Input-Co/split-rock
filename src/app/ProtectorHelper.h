// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Chore.h"

#include <QJsonValue>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

namespace splitrock {

// The Protector Helper, inputOS's Security page (docs/REGISTER.md §
// Protector): what Protector watches and how, what it asks the person to
// decide, what it set aside, and its switches. It reads all of it from the
// register, and every change goes back through the register, which asks the
// system's password prompt first, so nothing running as the person can
// quietly turn Protector off or clear its alarms.
//
// Its stages: looking, done, and missing where the register isn't running.
class ProtectorHelper : public Chore
{
    Q_OBJECT
    // Whether it is set up on this computer; the menu of every Helper lists it
    // only then, as Search does.
    Q_PROPERTY(bool here READ here NOTIFY changed)
    // What Protector watches: downloads, startup, secrets ({on, available,
    // why}); firewall, remoteLogin, tightening ({on, available}); weekly
    // ({time, index, warnings}); checkedToday; checking.
    Q_PROPERTY(QVariantMap protection READ protection NOTIFY changed)
    // Each open alert: id, rule, level, title, body, actions, and for an
    // upkeep warning that one tap can mend, fix ({job, arguments, text}).
    Q_PROPERTY(QVariantList alerts READ alerts NOTIFY changed)
    // Each item set aside: id, kind, name, original, signature, when.
    Q_PROPERTY(QVariantList setAside READ setAside NOTIFY changed)
    // What it is doing now, for the card's line, such as "Putting it back".
    Q_PROPERTY(QString doing READ doing NOTIFY changed)
    // What the last change said when it didn't go through.
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    // Bringing a file back from the hourly copies of the person's home
    // (docs/REGISTER.md § Bringing a file back): whether that view is open,
    // the copies ({number, time}, newest first), the copy and folder being
    // looked in, what is in it ({name, folder, size, time}), and what the
    // last file brought back became.
    Q_PROPERTY(bool filesOpen READ filesOpen NOTIFY changed)
    Q_PROPERTY(QVariantList copies READ copies NOTIFY changed)
    Q_PROPERTY(int copy READ copy NOTIFY changed)
    Q_PROPERTY(QString copyTime READ copyTime NOTIFY changed)
    Q_PROPERTY(QString folder READ folder NOTIFY changed)
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
    Q_PROPERTY(QString brought READ brought NOTIFY changed)

public:
    // Reads the register's State and Alerts, as JSON; empty when it isn't
    // there. Tests give their own.
    using Reader = std::function<QString(const QString &method)>;

    explicit ProtectorHelper(QObject *parent = nullptr);

    bool busy() const override;
    bool here() const { return m_here(); }
    void setHere(std::function<bool()> here) { m_here = std::move(here); }
    QVariantMap protection() const { return m_protection; }
    QVariantList alerts() const { return m_alerts; }
    QVariantList setAside() const { return m_setAside; }
    QString doing() const { return m_doing; }
    QString problem() const { return m_problem; }
    bool filesOpen() const { return m_filesOpen; }
    QVariantList copies() const { return m_copies; }
    int copy() const { return m_copy; }
    QString copyTime() const;
    QString folder() const { return m_folder; }
    QVariantList entries() const { return m_entries; }
    QString brought() const { return m_brought; }

    // Opens the card and reads where Protector stands.
    Q_INVOKABLE void check();
    // The person's decisions, each through the register.
    Q_INVOKABLE void keep(const QString &alert);
    Q_INVOKABLE void stop(const QString &alert);
    // An upkeep warning's own Do it, such as starting a stopped service
    // again: only a job the warning names, and only one Protector offers.
    Q_INVOKABLE void fix(const QString &alert);
    Q_INVOKABLE void putBack(const QString &item);
    Q_INVOKABLE void remove(const QString &item);
    // downloads, startup or secrets; firewall, remoteLogin or tightening.
    Q_INVOKABLE void setSwitch(const QString &name, bool on);
    Q_INVOKABLE void runCheck();
    // The hourly copies: open the list, look in one copy's folder ("" for
    // the home), go up a folder, bring one file back, and close.
    Q_INVOKABLE void openFiles();
    Q_INVOKABLE void lookIn(int copy, const QString &folder);
    Q_INVOKABLE void up();
    Q_INVOKABLE void bringBack(const QString &name);
    Q_INVOKABLE void closeFiles();

    void setReader(Reader reader) { m_reader = std::move(reader); }
    // The register's client, which runs Protector's jobs; tests give a
    // stand-in.
    void setClient(const QStringList &client) { m_client = client; }

    // The register's State and Alerts read into the card's lists.
    void read(const QString &state, const QString &alerts);

private Q_SLOTS:
    // The register raised or closed an alert: an open card reads again, so
    // what it shows is never older than what Protector knows.
    void registerSpoke(const QString &json);

private:
    std::function<bool()> m_here;
    void job(const QString &doing, const QString &name, const QStringList &arguments);
    // A job whose answer is a line of JSON, given to done; empty on failure,
    // with the problem said.
    void look(const QString &doing, const QString &name, const QStringList &arguments,
              std::function<void(const QJsonValue &, const QString &output)> done);
    static QString problemFor(int exitCode, const QString &output, const QString &doing);
    // Asks the register, once, to say each alert raised or closed.
    void listen();
    bool m_listening = false;

    Reader m_reader;
    QStringList m_client;
    QVariantMap m_protection;
    QVariantList m_alerts;
    QVariantList m_setAside;
    QString m_doing;
    QString m_problem;
    bool m_filesOpen = false;
    QVariantList m_copies;
    int m_copy = 0;
    QString m_folder;
    QVariantList m_entries;
    QString m_brought;
};

} // namespace splitrock
