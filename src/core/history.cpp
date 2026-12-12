#include "history.h"

#include "valuejson.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QFile>
#include <QSaveFile>

#include <algorithm>
#include <iterator>

HistoryModel::HistoryModel(int limit)
{
    setLimit(limit);
}

void HistoryModel::setLimit(int limit)
{
    m_limit = qBound(1, limit, 10000);
    while (m_entries.size() > m_limit) {
        auto it = std::find_if(m_entries.rbegin(), m_entries.rend(),
                               [](const HistoryEntry &entry) {
                                   return !entry.pinned;
                               });
        if (it == m_entries.rend())
            break;
        m_entries.erase(std::next(it).base());
    }
}

void HistoryModel::add(const HistoryEntry &entry)
{
    HistoryEntry item = entry;
    if (!item.timestamp.isValid())
        item.timestamp = QDateTime::currentDateTimeUtc();
    item.base = qBound(2, item.base, 1001);
    item.approximate = item.result.isApproximate();
    item.error = item.result.isError();
    m_entries.prepend(std::move(item));
    setLimit(m_limit);
}

bool HistoryModel::remove(const QString &entryId)
{
    bool removed = false;
    for (int i = m_entries.size() - 1; i >= 0; --i) {
        if (m_entries.at(i).expression == entryId) {
            m_entries.removeAt(i);
            removed = true;
        }
    }
    return removed;
}

bool HistoryModel::removeAt(int index)
{
    if (index < 0 || index >= m_entries.size())
        return false;
    m_entries.removeAt(index);
    return true;
}

bool HistoryModel::setPinned(int index, bool pinned)
{
    if (index < 0 || index >= m_entries.size())
        return false;
    m_entries[index].pinned = pinned;
    return true;
}

void HistoryModel::clear()
{
    m_entries.clear();
}

QJsonObject HistoryModel::toJson() const
{
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("limit"), m_limit);
    QJsonArray entries;
    for (const HistoryEntry &entry : m_entries) {
        QJsonObject object;
        object.insert(QStringLiteral("expression"), entry.expression);
        object.insert(QStringLiteral("result"), valueToJson(entry.result));
        if (entry.remainder)
            object.insert(QStringLiteral("remainder"),
                          valueToJson(*entry.remainder));
        object.insert(QStringLiteral("timestamp"),
                      entry.timestamp.toString(Qt::ISODateWithMs));
        object.insert(QStringLiteral("base"), entry.base);
        object.insert(QStringLiteral("angleUnit"), int(entry.angleUnit));
        object.insert(QStringLiteral("approximate"), entry.approximate);
        object.insert(QStringLiteral("error"), entry.error);
        object.insert(QStringLiteral("pinned"), entry.pinned);
        object.insert(QStringLiteral("details"), entry.details);
        entries.append(object);
    }
    root.insert(QStringLiteral("entries"), entries);
    return root;
}

HistoryModel HistoryModel::fromJson(const QJsonObject &object,
                                    int fallbackLimit)
{
    const int limit = qBound(1, object.value(QStringLiteral("limit"))
                                    .toInt(fallbackLimit),
                             10000);
    HistoryModel model(limit);
    const QJsonArray entries =
        object.value(QStringLiteral("entries")).toArray();
    for (const QJsonValue &itemValue : entries) {
        if (!itemValue.isObject())
            continue;
        const QJsonObject item = itemValue.toObject();
        bool valueOk = false;
        HistoryEntry entry;
        entry.expression = item.value(QStringLiteral("expression")).toString();
        entry.result = valueFromJson(
            item.value(QStringLiteral("result")).toObject(), &valueOk);
        if (!valueOk)
            continue;
        if (item.value(QStringLiteral("remainder")).isObject()) {
            bool remainderOk = false;
            Value remainder = valueFromJson(
                item.value(QStringLiteral("remainder")).toObject(),
                &remainderOk);
            if (remainderOk)
                entry.remainder = std::move(remainder);
        }
        entry.timestamp = QDateTime::fromString(
            item.value(QStringLiteral("timestamp")).toString(),
            Qt::ISODateWithMs);
        if (!entry.timestamp.isValid())
            entry.timestamp = QDateTime::currentDateTimeUtc();
        entry.base = qBound(2, item.value(QStringLiteral("base")).toInt(10),
                            1001);
        const int angleUnit =
            item.value(QStringLiteral("angleUnit")).toInt(0);
        if (angleUnit >= 0 && angleUnit <= 2)
            entry.angleUnit = AngleUnit(angleUnit);
        entry.approximate = entry.result.isApproximate();
        entry.error = entry.result.isError();
        entry.pinned = item.value(QStringLiteral("pinned")).toBool(false);
        entry.details = item.value(QStringLiteral("details")).toString();
        model.m_entries.append(std::move(entry));
    }
    model.setLimit(limit);
    return model;
}

bool HistoryModel::saveToFile(const QString &path, QString *error) const
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QByteArray data =
        QJsonDocument(toJson()).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size()) {
        if (error)
            *error = file.errorString();
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    if (error)
        error->clear();
    return true;
}

bool HistoryModel::loadFromFile(const QString &path, HistoryModel *model,
                                int fallbackLimit, QString *error)
{
    if (!model) {
        if (error)
            *error = QStringLiteral("History destination is null.");
        return false;
    }
    QFile file(path);
    if (!file.exists()) {
        *model = HistoryModel(fallbackLimit);
        if (error)
            error->clear();
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        if (error) {
            *error = parseError.error != QJsonParseError::NoError
                ? parseError.errorString()
                : QStringLiteral("History file must contain a JSON object.");
        }
        return false;
    }
    const QJsonObject root = document.object();
    const int version = root.value(QStringLiteral("version")).toInt(-1);
    if (version < 1) {
        if (error)
            *error = QStringLiteral("History file has no supported version.");
        return false;
    }
    *model = fromJson(root, fallbackLimit);
    if (error)
        error->clear();
    return true;
}
