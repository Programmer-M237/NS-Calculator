#pragma once

#include "value.h"

#include <QJsonObject>

QJsonObject valueToJson(const Value &value);
Value valueFromJson(const QJsonObject &object, bool *ok = nullptr);

