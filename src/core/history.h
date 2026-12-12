#pragma once

#include "evaluator.h"

#include <QDateTime>
#include <QVector>

struct HistoryEntry {
    QString expression;
    Value result;
    std::optional<Value> remainder;
    QDateTime timestamp = QDateTime::currentDateTimeUtc();
    int base = 10;
    AngleUnit angleUnit = AngleUnit::Degrees;
    bool approximate = false;
    bool error = false;
    bool pinned = false;
    QString details;
};

class HistoryModel {
public:
    explicit HistoryModel(int limit = 500);

    void setLimit(int limit);
    int limit() const { return m_limit; }
    void add(const HistoryEntry &entry);
    bool remove(const QString &entryId);
    bool removeAt(int index);
    bool setPinned(int index, bool pinned);
    void clear();
    const QVector<HistoryEntry> &entries() const { return m_entries; }

    QJsonObject toJson() const;
    static HistoryModel fromJson(const QJsonObject &object,
                                int fallbackLimit = 500);
    bool saveToFile(const QString &path, QString *error = nullptr) const;
    static bool loadFromFile(const QString &path, HistoryModel *model,
                             int fallbackLimit = 500,
                             QString *error = nullptr);

private:
    int m_limit = 500;
    QVector<HistoryEntry> m_entries;
};

