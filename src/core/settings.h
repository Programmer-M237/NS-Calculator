#pragma once

#include "basecodec.h"

#include <QJsonObject>

#include <cstddef>
#include <cstdint>

enum class AngleUnit {
    Degrees,
    Radians,
    Gradians
};

struct CalculatorSettings {
    int base = 10;
    AngleUnit angleUnit = AngleUnit::Degrees;
    DisplaySettings display;
    int historyLimit = 500;
    bool historyPersistence = true;
    quint32 factorialLimit = 20000;
    quint64 randomSeed = 0;
    std::size_t rationalBitLimit = 200000;
    quint64 approximateFractionMaxDenominator = 1000000;
    bool showIndexLine = true;
    int indexBracketStyle = 0;
    bool caseInsensitiveLetters = true;
    QString theme = QStringLiteral("System");
    int fontSize = 15;
    bool alwaysOnTop = false;
    bool compactMode = false;
    bool rememberBase = true;
    bool rememberWindow = true;

    QJsonObject toJson() const;
    static CalculatorSettings fromJson(const QJsonObject &object);
};

