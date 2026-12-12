#include "memory.h"

#include "valuejson.h"

#include <QJsonArray>

void MemoryStack::store(const Value &value)
{
    if (!value.isError())
        m_values.prepend(value);
}

bool MemoryStack::recall(Value *value) const
{
    if (m_values.isEmpty())
        return false;
    if (value)
        *value = m_values.first();
    return true;
}

bool MemoryStack::add(const Value &value)
{
    if (m_values.isEmpty())
        return false;
    Value result = Value::add(m_values.first(), value);
    if (result.isError())
        return false;
    m_values[0] = std::move(result);
    return true;
}

bool MemoryStack::subtract(const Value &value)
{
    if (m_values.isEmpty())
        return false;
    Value result = Value::subtract(m_values.first(), value);
    if (result.isError())
        return false;
    m_values[0] = std::move(result);
    return true;
}

void MemoryStack::clear()
{
    m_values.clear();
}

bool MemoryStack::removeAt(int index)
{
    if (index < 0 || index >= m_values.size())
        return false;
    m_values.removeAt(index);
    return true;
}

QJsonObject MemoryStack::toJson() const
{
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    QJsonArray items;
    for (const Value &value : m_values)
        items.append(valueToJson(value));
    root.insert(QStringLiteral("items"), items);
    return root;
}

MemoryStack MemoryStack::fromJson(const QJsonObject &object)
{
    MemoryStack stack;
    const QJsonArray items = object.value(QStringLiteral("items")).toArray();
    for (const QJsonValue &item : items) {
        if (!item.isObject())
            continue;
        bool ok = false;
        Value value = valueFromJson(item.toObject(), &ok);
        if (ok && !value.isError())
            stack.m_values.append(std::move(value));
    }
    return stack;
}

bool VariableModel::set(const QString &name, const Value &value)
{
    const QString key = name.trimmed().toLower();
    if ((key != QStringLiteral("x") && key != QStringLiteral("y")
         && key != QStringLiteral("z"))
        || value.isError())
        return false;
    m_values.insert(key, value);
    return true;
}

bool VariableModel::remove(const QString &name)
{
    const QString key = name.trimmed().toLower();
    return m_values.remove(key) != 0;
}

bool VariableModel::get(const QString &name, Value *value) const
{
    const auto it = m_values.constFind(name.trimmed().toLower());
    if (it == m_values.cend())
        return false;
    if (value)
        *value = it.value();
    return true;
}

QJsonObject VariableModel::toJson() const
{
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    QJsonObject variables;
    for (auto it = m_values.cbegin(); it != m_values.cend(); ++it)
        variables.insert(it.key(), valueToJson(it.value()));
    root.insert(QStringLiteral("variables"), variables);
    return root;
}

VariableModel VariableModel::fromJson(const QJsonObject &object)
{
    VariableModel model;
    const QJsonObject variables =
        object.value(QStringLiteral("variables")).toObject();
    for (auto it = variables.begin(); it != variables.end(); ++it) {
        if (!it.value().isObject())
            continue;
        bool ok = false;
        const Value value = valueFromJson(it.value().toObject(), &ok);
        if (ok)
            model.set(it.key(), value);
    }
    return model;
}

