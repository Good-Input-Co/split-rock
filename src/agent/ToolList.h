// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <optional>

namespace splitrock::agent {

// The tools the model on this computer may ask for (docs/AGENT.md), from
// tools.json, which is built into the program: no file on the computer can
// add one, or turn a change into a look.
class ToolList
{
public:
    struct Argument {
        QString name;
        bool required = false;
        QStringList choices;
        int maxLength = 4000;
        QString says;
    };
    struct Tool {
        enum class Kind {
            // Runs at once, and changes nothing.
            Look,
            // Joins the plan; made only after the person's yes.
            Change,
            // Shows the plan, or ends the job.
            Control,
        };
        QString name;
        Kind kind = Kind::Look;
        QString summary;
        QList<Argument> arguments;
    };

    // The built-in list; json, for tests.
    static ToolList builtIn();
    static ToolList parse(const QByteArray &json);

    const QList<Tool> &tools() const { return m_tools; }
    std::optional<Tool> tool(const QString &name) const;
    // Only the looks and changes named, and every control.
    ToolList only(const QStringList &names) const;
    // An argument's choices narrowed to what this computer has, with what
    // each is for.
    void narrow(const QString &argument, const QStringList &choices, const QString &says);

    // As the engine's chat endpoint takes them.
    QJsonArray forTheModel() const;
    // Why a call can't be taken, in plain words, or empty, with the arguments
    // as text in args. What the list doesn't name is refused.
    QString check(const QString &name, const QJsonValue &given, QVariantMap *args) const;

private:
    QList<Tool> m_tools;
};

} // namespace splitrock::agent
