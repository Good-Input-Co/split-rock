// SPDX-License-Identifier: GPL-2.0-or-later
#include "agent/ToolList.h"

#include <QFile>
#include <QJsonDocument>

namespace splitrock::agent {

ToolList ToolList::builtIn()
{
    QFile file(QStringLiteral(":/agent/tools.json"));
    return file.open(QIODevice::ReadOnly) ? parse(file.readAll()) : ToolList();
}

ToolList ToolList::parse(const QByteArray &json)
{
    ToolList list;
    const QJsonObject all = QJsonDocument::fromJson(json).object();
    const auto read = [&list](const QJsonArray &tools, bool control) {
        for (const QJsonValue &value : tools) {
            const QJsonObject object = value.toObject();
            Tool tool;
            tool.name = object.value(QStringLiteral("name")).toString();
            tool.summary = object.value(QStringLiteral("summary")).toString();
            // Anything not marked as a look waits for the yes.
            tool.kind = control ? Tool::Kind::Control
                : object.value(QStringLiteral("risk")).toString() == QLatin1String("read") ? Tool::Kind::Look : Tool::Kind::Change;
            for (const QJsonValue &each : object.value(QStringLiteral("args")).toArray()) {
                const QJsonObject a = each.toObject();
                Argument argument;
                argument.name = a.value(QStringLiteral("name")).toString();
                argument.required = a.value(QStringLiteral("required")).toBool();
                argument.maxLength = a.value(QStringLiteral("maxLength")).toInt(4000);
                argument.says = a.value(QStringLiteral("says")).toString();
                for (const QJsonValue &choice : a.value(QStringLiteral("enum")).toArray())
                    argument.choices.append(choice.toString());
                tool.arguments.append(argument);
            }
            list.m_tools.append(tool);
        }
    };
    read(all.value(QStringLiteral("tools")).toArray(), false);
    read(all.value(QStringLiteral("control")).toArray(), true);
    return list;
}

std::optional<ToolList::Tool> ToolList::tool(const QString &name) const
{
    for (const Tool &tool : m_tools) {
        if (tool.name == name)
            return tool;
    }
    return std::nullopt;
}

ToolList ToolList::only(const QStringList &names) const
{
    ToolList list;
    for (const Tool &tool : m_tools) {
        if (tool.kind == Tool::Kind::Control || names.contains(tool.name))
            list.m_tools.append(tool);
    }
    return list;
}

void ToolList::narrow(const QString &argument, const QStringList &choices, const QString &says)
{
    for (Tool &tool : m_tools) {
        for (Argument &a : tool.arguments) {
            if (a.name == argument && !a.choices.isEmpty()) {
                a.choices = choices;
                a.says = says;
            }
        }
    }
}

QJsonArray ToolList::forTheModel() const
{
    QJsonArray list;
    for (const Tool &tool : m_tools) {
        QJsonObject properties;
        QJsonArray required;
        for (const Argument &a : tool.arguments) {
            QJsonObject shape{{QStringLiteral("type"), QStringLiteral("string")}};
            if (!a.choices.isEmpty())
                shape.insert(QStringLiteral("enum"), QJsonArray::fromStringList(a.choices));
            if (!a.says.isEmpty())
                shape.insert(QStringLiteral("description"), a.says);
            properties.insert(a.name, shape);
            if (a.required)
                required.append(a.name);
        }
        list.append(QJsonObject{
            {QStringLiteral("type"), QStringLiteral("function")},
            {QStringLiteral("function"),
             QJsonObject{{QStringLiteral("name"), tool.name},
                         {QStringLiteral("description"), tool.summary},
                         {QStringLiteral("parameters"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                                    {QStringLiteral("properties"), properties},
                                                                    {QStringLiteral("required"), required}}}}}});
    }
    return list;
}

QString ToolList::check(const QString &name, const QJsonValue &given, QVariantMap *args) const
{
    const std::optional<Tool> found = tool(name);
    if (!found)
        return QStringLiteral("There is no tool called %1.").arg(name.left(80));
    if (!given.isObject())
        return QStringLiteral("The arguments must be an object.");
    const QJsonObject object = given.toObject();
    QStringList known;
    for (const Argument &a : found->arguments)
        known.append(a.name);
    for (const QString &key : object.keys()) {
        if (!known.contains(key))
            return QStringLiteral("%1 has no argument called %2. It takes: %3.")
                .arg(name, key.left(80), known.isEmpty() ? QStringLiteral("nothing") : known.join(QStringLiteral(", ")));
    }
    args->clear();
    for (const Argument &a : found->arguments) {
        const QJsonValue value = object.value(a.name);
        if (value.isUndefined() || value.isNull()) {
            if (a.required)
                return QStringLiteral("%1 needs %2.").arg(name, a.name);
            continue;
        }
        if (!value.isString() && !value.isDouble())
            return QStringLiteral("%1 must be text.").arg(a.name);
        const QString text = value.isString() ? value.toString() : value.toVariant().toString();
        if (!a.choices.isEmpty() && !a.choices.contains(text))
            return QStringLiteral("%1 must be one of: %2.").arg(a.name, a.choices.join(QStringLiteral(", ")));
        if (text.size() > a.maxLength)
            return QStringLiteral("%1 is too long.").arg(a.name);
        args->insert(a.name, text);
    }
    return {};
}

} // namespace splitrock::agent
