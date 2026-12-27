// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QString>

namespace splitrock::agent {

// Tells the person that a job they left has something for them, where no Ask
// Core window is there to. It says nothing of what they asked: a notice can
// show over other people's shoulders, and on a locked screen. A tap opens the
// window, which has the job.
class Notice : public QObject
{
    Q_OBJECT

public:
    // program is split-rock, whose Ask Core opens.
    Notice(const QDBusConnection &bus, const QString &program, QObject *parent = nullptr);

    // what is Job::waiting's.
    void tell(const QString &what);
    // The window is there now, so the notice has nothing left to say.
    void takeBack();
    static QString inWords(const QString &what);

private Q_SLOTS:
    void invoked(uint id, const QString &action);

private:
    QDBusConnection m_bus;
    QString m_program;
    uint m_last = 0;
};

} // namespace splitrock::agent
