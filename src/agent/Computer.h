// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QJsonValue>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <functional>

namespace splitrock::agent {

// One change in a plan. words is what the person sees and says yes to; hold is
// what stood when it was worked out, so that exactly that is made or nothing.
struct Step {
    QString tool;
    QVariantMap args;
    QString words;
    QVariantMap hold;
};

// How one step went.
struct Made {
    // done, failed, skipped, or unsure where it was cut off and nothing here
    // can tell whether it was made.
    QString went;
    // What Core read back, or why not.
    QString says;
    // The change's own record in What changed, where it left one that can be
    // put back.
    QString change;
    // It was made, and what it was for still isn't so, as a repair that didn't
    // help. says has it.
    bool fell = false;
};

// What the model's loop can reach: looks, and asking what a change would do.
// It has no way to make one. The hands are apart (Hands, below), and only the
// job that holds the person's yes has them (Job.h).
class Sight
{
public:
    // What a change would do here. At most one of refused and already is set;
    // with neither, step is the change, worded.
    struct Would {
        QString refused;
        QString already;
        Step step;
    };

    virtual ~Sight() = default;
    // The tools that work on this computer.
    virtual QStringList offers() const = 0;
    // The settings areas here, and what each is for.
    virtual QStringList areas() const { return {}; }
    virtual QString areasSay() const { return {}; }
    virtual void look(const QString &tool, const QVariantMap &args, const std::function<void(const QJsonValue &)> &done) = 0;
    virtual void would(const QString &tool, const QVariantMap &args, const std::function<void(const Would &)> &done) = 0;
};

class Hands
{
public:
    // Called just before a step runs, with what is about to: a change's own
    // record, or the kind of thing it is. It is written down first, so that
    // after a cut the step can be settled. When it gives false, it couldn't
    // be, and the step isn't made.
    using Mark = std::function<bool(const QString &ref)>;

    virtual ~Hands() = default;
    virtual void make(const Step &step, const QString &asked, const Mark &mark, const std::function<void(const Made &)> &done) = 0;
    // What became of a step that was cut off after its mark. It only looks at
    // what is there, and never makes the step again: went is done, partly,
    // where the rest is still to be made, unsure, where nothing here can
    // tell, or empty where it wasn't made.
    virtual void settle(const Step &, const QString &, const std::function<void(const Made &)> &done) { done({QStringLiteral("unsure"), {}, {}}); }
    // Puts back one change made here; why is empty when it was.
    virtual void putBack(const QString &change, const std::function<void(const QString &why)> &done) = 0;
};

} // namespace splitrock::agent
