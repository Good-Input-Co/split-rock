// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "app/Chore.h"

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
    // What Protector watches: downloads, startup, secrets ({on, available,
    // why}); firewall, remoteLogin, tightening ({on, available}); weekly
    // ({time, index, warnings}); checkedToday; checking.
    Q_PROPERTY(QVariantMap protection READ protection NOTIFY changed)
    // Each open alert: id, rule, level, title, body, actions.
    Q_PROPERTY(QVariantList alerts READ alerts NOTIFY changed)
    // Each item set aside: id, kind, name, original, signature, when.
    Q_PROPERTY(QVariantList setAside READ setAside NOTIFY changed)
    // What it is doing now, for the card's line, such as "Putting it back".
    Q_PROPERTY(QString doing READ doing NOTIFY changed)
    // What the last change said when it didn't go through.
    Q_PROPERTY(QString problem READ problem NOTIFY changed)

public:
    // Reads the register's State and Alerts, as JSON; empty when it isn't
    // there. Tests give their own.
    using Reader = std::function<QString(const QString &method)>;

    explicit ProtectorHelper(QObject *parent = nullptr);

    bool busy() const override;
    QVariantMap protection() const { return m_protection; }
    QVariantList alerts() const { return m_alerts; }
    QVariantList setAside() const { return m_setAside; }
    QString doing() const { return m_doing; }
    QString problem() const { return m_problem; }

    // Opens the card and reads where Protector stands.
    Q_INVOKABLE void check();
    // The person's decisions, each through the register.
    Q_INVOKABLE void keep(const QString &alert);
    Q_INVOKABLE void stop(const QString &alert);
    Q_INVOKABLE void putBack(const QString &item);
    Q_INVOKABLE void remove(const QString &item);
    // downloads, startup or secrets; firewall, remoteLogin or tightening.
    Q_INVOKABLE void setSwitch(const QString &name, bool on);
    Q_INVOKABLE void runCheck();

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
    void job(const QString &doing, const QString &name, const QStringList &arguments);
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
};

} // namespace splitrock
