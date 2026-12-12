#pragma once

#include <QString>
#include <QStringList>

#include <optional>

extern const QStringList symbol;

std::optional<QString> get_symbol(int index);
QString glyphForDisplay(int index);
bool isCombiningCategory(int index);
bool isFormatCategory(int index);
bool isCombiningOrFormat(int index);
