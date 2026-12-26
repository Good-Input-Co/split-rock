// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDBusArgument>
#include <QDBusConnection>
#include <QMap>
#include <QObject>
#include <QString>
#include <QVariantMap>

#include <functional>

namespace splitrock::reg {

// polkit's subject, (sa{sv}): who is asking, here always a caller on the
// system bus by its unique name.
struct PolkitSubject {
    QString kind;
    QVariantMap details;
};

// polkit's answer, (bba{ss}).
struct PolkitResult {
    bool authorized = false;
    bool challenge = false;
    QMap<QString, QString> details;
};

QDBusArgument &operator<<(QDBusArgument &argument, const PolkitSubject &subject);
const QDBusArgument &operator>>(const QDBusArgument &argument, PolkitSubject &subject);
QDBusArgument &operator<<(QDBusArgument &argument, const PolkitResult &result);
const QDBusArgument &operator>>(const QDBusArgument &argument, PolkitResult &result);
void registerPolkitTypes();

// Asks the system's own authority, polkit, whether the caller on the bus may
// run a job, by the job's own polkit action. polkit shows its password prompt
// in the caller's session where the action asks for one, so the register
// never sees or holds a password (docs/REGISTER.md § Who may ask).
class Authority : public QObject
{
    Q_OBJECT

public:
    // Dismissed: the person closed the password window. Refused: it was
    // answered, and polkit said no (a wrong password, or not allowed).
    enum class Answer { Allowed, Refused, Dismissed, Unavailable };

    // bus: where polkit is, the system bus outside tests.
    explicit Authority(QDBusConnection bus, QObject *parent = nullptr);

    // Calls answered once polkit has decided, which waits on the person's
    // password where the action asks for it.
    // what: the change in a few words, which the prompt shows.
    virtual void check(const QString &action, const QString &caller, std::function<void(Answer)> answered,
                       const QString &what = QString());

private:
    QDBusConnection m_bus;
};

} // namespace splitrock::reg

Q_DECLARE_METATYPE(splitrock::reg::PolkitSubject)
Q_DECLARE_METATYPE(splitrock::reg::PolkitResult)
