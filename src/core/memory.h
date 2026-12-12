#pragma once

#include "value.h"

#include <QMap>
#include <QJsonObject>
#include <QVector>

class MemoryStack {
public:
    void store(const Value &value);
    bool recall(Value *value) const;
    bool add(const Value &value);
    bool subtract(const Value &value);
    void clear();
    bool removeAt(int index);
    int size() const { return m_values.size(); }
    const QVector<Value> &values() const { return m_values; }

    QJsonObject toJson() const;
    static MemoryStack fromJson(const QJsonObject &object);

private:
    QVector<Value> m_values;
};

class VariableModel {
public:
    bool set(const QString &name, const Value &value);
    bool remove(const QString &name);
    bool get(const QString &name, Value *value) const;
    QMap<QString, Value> values() const { return m_values; }

    QJsonObject toJson() const;
    static VariableModel fromJson(const QJsonObject &object);

private:
    QMap<QString, Value> m_values;
};

