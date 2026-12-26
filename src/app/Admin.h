// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>
#include <QStringList>

namespace splitrock {

// split-rock-admin, the only program Split Rock runs as the administrator: it
// holds each Helper's job, by name, and takes only checked arguments
// (docs/DECISIONS.md, The administrator runs only Split Rock's own named jobs).
// Where it is installed.
QString adminHelper();

// Whether a program may be handed to the system's password prompt: a file
// only the administrator can change, in folders only the administrator can
// change, so nothing running as the person can put other words in it. why
// says why not.
bool adminTrusted(const QString &program, QString *why = nullptr);

// The program the system's password prompt runs: elevate, then the helper
// and the job with its arguments. Empty, with why, when the helper can't be
// trusted. Without elevate, as in tests, the helper runs as the test, with
// its logs in logs.
QStringList adminJob(const QStringList &elevate, const QStringList &helper, const QString &job,
                     const QStringList &arguments, const QString &logs = {}, QString *why = nullptr);

// The register: the system service that runs the same named jobs before
// anyone signs in, asking polkit itself (docs/REGISTER.md). Its program, which
// is also its client.
QString registerProgram();

// The Helper jobs the register carries now, asked of the running register;
// empty where it isn't installed or running, so every job keeps the password
// prompt and split-rock-admin. A job moves to the register only once it
// passed on a real computer (docs/REGISTER.md § Moving the Helpers' jobs).
QStringList registerCarries();
// Whether the register is running, without starting it.
bool registerRunning();
// One of the register's read-only answers, as JSON text, asked over the
// system bus: State, or Entries for the last days. Empty when the register
// isn't running or doesn't answer in time.
QString registerRead(const QString &method, const QVariantList &arguments = {});

// The program that runs one of the administrator's jobs through the
// register: its client, the job and its arguments. Empty, with why, when the
// client can't be trusted, as adminJob is.
QStringList registerJob(const QStringList &client, const QString &job, const QStringList &arguments,
                        QString *why = nullptr);

} // namespace splitrock
