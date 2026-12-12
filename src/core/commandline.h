#pragma once

#include <QStringList>

#include <optional>

struct CalculatorCommandLine {
    std::optional<int> base;
    QString value;
    QString expression;
    bool hasValue = false;
    bool hasExpression = false;
    QStringList errors;
};

CalculatorCommandLine parseCalculatorCommandLine(const QStringList &arguments);
