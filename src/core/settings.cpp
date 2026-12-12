#include "settings.h"

#include <QJsonValue>

#include <cmath>

QJsonObject CalculatorSettings::toJson() const
{
    QJsonObject object;
    object.insert(QStringLiteral("version"), 1);
    object.insert(QStringLiteral("base"), base);
    object.insert(QStringLiteral("angleUnit"), int(angleUnit));
    object.insert(QStringLiteral("style"), int(display.style));
    object.insert(QStringLiteral("roundingMode"), int(display.roundingMode));
    object.insert(QStringLiteral("fractionalDigits"), display.fractionalDigits);
    object.insert(QStringLiteral("maxRepeatingSearch"),
                  display.maxRepeatingSearch);
    object.insert(QStringLiteral("scientificThreshold"),
                  display.scientificThreshold);
    object.insert(QStringLiteral("groupingMode"), int(display.groupingMode));
    object.insert(QStringLiteral("customGroupSize"), display.customGroupSize);
    object.insert(QStringLiteral("mixedNumber"), display.mixedNumber);
    object.insert(QStringLiteral("historyLimit"), historyLimit);
    object.insert(QStringLiteral("historyPersistence"), historyPersistence);
    object.insert(QStringLiteral("factorialLimit"), double(factorialLimit));
    object.insert(QStringLiteral("randomSeed"), QString::number(randomSeed));
    object.insert(QStringLiteral("rationalBitLimit"),
                  double(rationalBitLimit));
    object.insert(QStringLiteral("approximateFractionMaxDenominator"),
                  QString::number(approximateFractionMaxDenominator));
    object.insert(QStringLiteral("showIndexLine"), showIndexLine);
    object.insert(QStringLiteral("indexBracketStyle"), indexBracketStyle);
    object.insert(QStringLiteral("caseInsensitiveLetters"),
                  caseInsensitiveLetters);
    object.insert(QStringLiteral("theme"), theme);
    object.insert(QStringLiteral("fontSize"), fontSize);
    object.insert(QStringLiteral("alwaysOnTop"), alwaysOnTop);
    object.insert(QStringLiteral("compactMode"), compactMode);
    object.insert(QStringLiteral("rememberBase"), rememberBase);
    object.insert(QStringLiteral("rememberWindow"), rememberWindow);
    return object;
}

CalculatorSettings CalculatorSettings::fromJson(const QJsonObject &object)
{
    CalculatorSettings settings;
    const int baseValue = object.value(QStringLiteral("base")).toInt(10);
    if (BaseCodec::isValidBase(baseValue))
        settings.base = baseValue;

    const int angleValue = object.value(QStringLiteral("angleUnit"))
                               .toInt(int(AngleUnit::Degrees));
    if (angleValue >= int(AngleUnit::Degrees)
        && angleValue <= int(AngleUnit::Gradians))
        settings.angleUnit = AngleUnit(angleValue);

    const int styleValue = object.value(QStringLiteral("style"))
                               .toInt(int(DisplayStyle::Auto));
    if (styleValue >= int(DisplayStyle::Auto)
        && styleValue <= int(DisplayStyle::Fraction))
        settings.display.style = DisplayStyle(styleValue);
    const int roundingValue = object.value(QStringLiteral("roundingMode"))
                                  .toInt(int(RoundingMode::HalfUp));
    if (roundingValue >= int(RoundingMode::HalfUp)
        && roundingValue <= int(RoundingMode::Ceil))
        settings.display.roundingMode = RoundingMode(roundingValue);

    settings.display.fractionalDigits = qBound(
        1, object.value(QStringLiteral("fractionalDigits")).toInt(12), 200);
    settings.display.maxRepeatingSearch = qBound(
        0, object.value(QStringLiteral("maxRepeatingSearch")).toInt(300),
        100000);
    settings.display.scientificThreshold = qBound(
        1, object.value(QStringLiteral("scientificThreshold")).toInt(60),
        1000000);
    const int grouping = object.value(QStringLiteral("groupingMode"))
                             .toInt(int(GroupingMode::Off));
    if (grouping >= int(GroupingMode::Off)
        && grouping <= int(GroupingMode::Custom))
        settings.display.groupingMode = GroupingMode(grouping);
    settings.display.customGroupSize = qBound(
        2, object.value(QStringLiteral("customGroupSize")).toInt(3), 8);
    settings.display.mixedNumber =
        object.value(QStringLiteral("mixedNumber")).toBool(false);
    settings.historyLimit = qBound(
        1, object.value(QStringLiteral("historyLimit")).toInt(500), 10000);
    settings.historyPersistence =
        object.value(QStringLiteral("historyPersistence")).toBool(true);
    settings.factorialLimit = quint32(qBound(
        1, object.value(QStringLiteral("factorialLimit")).toInt(20000), 20000));
    bool seedOk = false;
    const quint64 seed = object.value(QStringLiteral("randomSeed"))
                             .toString().toULongLong(&seedOk);
    if (seedOk)
        settings.randomSeed = seed;
    const double bitLimit =
        object.value(QStringLiteral("rationalBitLimit")).toDouble(200000.0);
    if (std::isfinite(bitLimit) && bitLimit >= 1024.0
        && bitLimit <= 10000000.0)
        settings.rationalBitLimit = std::size_t(bitLimit);
    bool denominatorOk = false;
    const quint64 maxDenominator = object.value(
        QStringLiteral("approximateFractionMaxDenominator"))
                                       .toString().toULongLong(&denominatorOk);
    if (denominatorOk && maxDenominator > 0
        && maxDenominator <= 1000000000000ULL)
        settings.approximateFractionMaxDenominator = maxDenominator;
    settings.showIndexLine =
        object.value(QStringLiteral("showIndexLine")).toBool(true);
    settings.indexBracketStyle = qBound(
        0, object.value(QStringLiteral("indexBracketStyle")).toInt(0), 2);
    settings.caseInsensitiveLetters =
        object.value(QStringLiteral("caseInsensitiveLetters")).toBool(true);
    const QString theme = object.value(QStringLiteral("theme"))
                              .toString(QStringLiteral("System"));
    if (theme == QStringLiteral("System") || theme == QStringLiteral("Light")
        || theme == QStringLiteral("Dark")
        || theme == QStringLiteral("High-contrast"))
        settings.theme = theme;
    settings.fontSize =
        qBound(8, object.value(QStringLiteral("fontSize")).toInt(15), 48);
    settings.alwaysOnTop =
        object.value(QStringLiteral("alwaysOnTop")).toBool(false);
    settings.compactMode =
        object.value(QStringLiteral("compactMode")).toBool(false);
    settings.rememberBase =
        object.value(QStringLiteral("rememberBase")).toBool(true);
    settings.rememberWindow =
        object.value(QStringLiteral("rememberWindow")).toBool(true);
    return settings;
}
