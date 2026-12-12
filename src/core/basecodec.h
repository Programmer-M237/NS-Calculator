#pragma once

#include "value.h"

#include <QVector>

#include <atomic>
#include <functional>
#include <optional>

using BaseCodecProgressCallback =
    std::function<void(quint64 completed, quint64 total)>;

enum class DisplayStyle {
    Auto,
    Fixed,
    Repeating,
    Fraction
};

enum class GroupingMode {
    Off,
    Auto,
    Custom
};

struct DisplaySettings {
    DisplayStyle style = DisplayStyle::Auto;
    RoundingMode roundingMode = RoundingMode::HalfUp;
    int fractionalDigits = 12;
    int maxRepeatingSearch = 300;
    int scientificThreshold = 60;
    GroupingMode groupingMode = GroupingMode::Off;
    int customGroupSize = 3;
    bool mixedNumber = false;
};

struct FractionInfo {
    bool valid = false;
    bool terminating = false;
    bool cycleFound = false;
    int preperiod = 0;
    int period = 0;
};

struct FormattedNumber {
    bool valid = false;
    bool negative = false;
    bool approximate = false;
    bool truncated = false;
    QVector<int> integerDigits;
    QVector<int> fractionalDigits;
    int repeatingStart = -1;
    int repeatingLength = 0;
    QVector<int> integerGroupBreaks;
    QVector<int> fractionalGroupBreaks;
    bool fractionMode = false;
    QVector<int> fractionWholeDigits;
    QVector<int> fractionNumeratorDigits;
    QVector<int> fractionDenominatorDigits;
    std::optional<BigInt> scientificExponent;
};

class BaseCodec {
public:
    static constexpr int kMinimumBase = 2;
    static constexpr int kMaximumBase = 1001;

    static bool isValidBase(int base);
    static Value parse(const QVector<int> &integerDigits,
                       const QVector<int> &fractionalDigits,
                       int base, bool negative = false,
                       QString *error = nullptr);
    static FormattedNumber format(const Value &value, int base,
                                  const DisplaySettings &settings = {},
                                  const std::atomic_bool *cancel = nullptr,
                                  const BaseCodecProgressCallback &progress = {});
    static FractionInfo fractionInfo(const Rational &value, int base,
                                     int maxSearch = 300,
                                     const std::atomic_bool *cancel = nullptr,
                                     const BaseCodecProgressCallback &progress = {});
    static int automaticGroupSize(int base);

private:
    static FormattedNumber formatExact(const Rational &value, int base,
                                       const DisplaySettings &settings,
                                       const std::atomic_bool *cancel,
                                       const BaseCodecProgressCallback &progress);
};
