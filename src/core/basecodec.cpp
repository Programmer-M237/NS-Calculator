#include "basecodec.h"

#include <QHash>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {

Value parseError(const QString &message, QString *error)
{
    if (error)
        *error = message;
    return Value::error(message);
}

QVector<int> nonEmptyDigits(QVector<int> digits)
{
    if (digits.isEmpty())
        digits.append(0);
    return digits;
}

bool makeExactDouble(double value, Rational *result)
{
    if (!result || !std::isfinite(value))
        return false;
    if (value == 0.0) {
        *result = Rational();
        return true;
    }

    int exponent = 0;
    const double mantissa = std::frexp(std::abs(value), &exponent);
    const quint64 significand =
        quint64(std::ldexp(mantissa, std::numeric_limits<double>::digits));
    BigUInt numerator(significand);
    BigUInt denominator(1);
    const int binaryExponent =
        exponent - std::numeric_limits<double>::digits;
    if (binaryExponent >= 0)
        numerator.shiftLeft(std::size_t(binaryExponent));
    else
        denominator.shiftLeft(std::size_t(-binaryExponent));
    return Rational::make(
        BigInt(std::signbit(value), std::move(numerator)),
        std::move(denominator), result);
}

struct CycleDigits {
    QVector<int> digits;
    int start = -1;
    int length = 0;
    bool terminated = false;
};

CycleDigits findCycle(const BigUInt &remainder, const BigUInt &denominator,
                      quint32 base, int maxSearch,
                      const std::atomic_bool *cancel = nullptr,
                      const BaseCodecProgressCallback &progress = {})
{
    CycleDigits result;
    BigUInt current = remainder;
    QHash<QString, int> seen;
    const int limit = qMax(0, maxSearch);
    for (int i = 0; i <= limit && !current.isZero(); ++i) {
        if ((i & 63) == 0 && cancel
            && cancel->load(std::memory_order_relaxed))
            return result;
        if (progress && ((i & 63) == 0 || i == limit))
            progress(quint64(i), quint64(limit));
        const QString key = current.toString();
        const auto previous = seen.constFind(key);
        if (previous != seen.cend()) {
            result.start = previous.value();
            result.length = i - result.start;
            return result;
        }
        if (i == limit)
            break;
        seen.insert(key, i);
        current.mulSmall(base);
        BigUInt digit;
        current = current.divMod(denominator, &digit);
        quint64 digitValue = 0;
        if (!digit.toU64(&digitValue) || digitValue >= base)
            return result;
        result.digits.append(int(digitValue));
    }
    result.terminated = current.isZero();
    return result;
}

void applyRounding(BigUInt *scaledQuotient, const BigUInt &remainder,
                   const BigUInt &denominator, bool negative,
                   RoundingMode mode)
{
    if (!scaledQuotient || remainder.isZero() || mode == RoundingMode::TowardZero)
        return;
    bool roundUp = false;
    if (mode == RoundingMode::Floor) {
        roundUp = negative;
    } else if (mode == RoundingMode::Ceil) {
        roundUp = !negative;
    } else {
        BigUInt twiceRemainder = remainder;
        twiceRemainder.shiftLeft(1);
        const bool aboveHalf = twiceRemainder > denominator;
        const bool exactlyHalf = twiceRemainder == denominator;
        if (mode == RoundingMode::HalfUp)
            roundUp = aboveHalf || exactlyHalf;
        else
            roundUp = aboveHalf || (exactlyHalf && !scaledQuotient->isEven());
    }
    if (roundUp)
        scaledQuotient->addSmall(1);
}

void formatFixedMagnitude(const Rational &value, int base,
                          const DisplaySettings &settings,
                          FormattedNumber *formatted,
                          const std::atomic_bool *cancel,
                          const BaseCodecProgressCallback &progress)
{
    const BigUInt scale = BigUInt::pow(quint32(base),
                                       quint64(settings.fractionalDigits));
    BigUInt scaledNumerator = value.numerator().magnitude();
    scaledNumerator.multiply(scale);
    BigUInt scaledQuotient;
    const BigUInt remainder =
        scaledNumerator.divMod(value.denominator(), &scaledQuotient);
    formatted->truncated = !remainder.isZero();
    applyRounding(&scaledQuotient, remainder, value.denominator(),
                  formatted->negative, settings.roundingMode);

    QVector<int> allDigits = nonEmptyDigits(
        scaledQuotient.toBaseDigits(quint32(base), cancel, progress));
    if (cancel && cancel->load(std::memory_order_relaxed))
        return;
    const int fractionalCount = settings.fractionalDigits;
    while (allDigits.size() <= fractionalCount)
        allDigits.prepend(0);
    const int split = allDigits.size() - fractionalCount;
    formatted->integerDigits = allDigits.mid(0, split);
    formatted->fractionalDigits = allDigits.mid(split);
    if (!formatted->truncated) {
        while (!formatted->fractionalDigits.isEmpty()
               && formatted->fractionalDigits.last() == 0)
            formatted->fractionalDigits.removeLast();
    }
}

void formatExactBody(const Rational &value, int base,
                     const DisplaySettings &settings,
                     FormattedNumber *formatted,
                     const std::atomic_bool *cancel,
                     const BaseCodecProgressCallback &progress)
{
    const BigUInt absoluteNumerator = value.numerator().magnitude();
    BigUInt integer;
    BigUInt remainder =
        absoluteNumerator.divMod(value.denominator(), &integer);
    formatted->integerDigits = nonEmptyDigits(
        integer.toBaseDigits(quint32(base), cancel, progress));
    if (cancel && cancel->load(std::memory_order_relaxed))
        return;

    if (settings.style == DisplayStyle::Fraction) {
        formatted->fractionMode = true;
        formatted->fractionWholeDigits = settings.mixedNumber
            ? formatted->integerDigits : QVector<int>();
        if (settings.mixedNumber) {
            formatted->fractionNumeratorDigits = nonEmptyDigits(
                remainder.toBaseDigits(quint32(base), cancel, progress));
        } else {
            formatted->fractionNumeratorDigits = nonEmptyDigits(
                absoluteNumerator.toBaseDigits(quint32(base), cancel, progress));
        }
        formatted->fractionDenominatorDigits = nonEmptyDigits(
            value.denominator().toBaseDigits(quint32(base), cancel, progress));
        if (cancel && cancel->load(std::memory_order_relaxed))
            return;
        formatted->integerDigits.clear();
        formatted->fractionalDigits.clear();
        return;
    }

    if (settings.style == DisplayStyle::Fixed) {
        formatFixedMagnitude(value, base, settings, formatted,
                             cancel, progress);
        return;
    }

    const CycleDigits cycle = findCycle(
        remainder, value.denominator(), quint32(base),
        settings.maxRepeatingSearch, cancel, progress);
    if (cancel && cancel->load(std::memory_order_relaxed))
        return;
    if (!cycle.terminated && cycle.start < 0) {
        DisplaySettings fixed = settings;
        fixed.style = DisplayStyle::Fixed;
        formatFixedMagnitude(value, base, fixed, formatted,
                             cancel, progress);
        formatted->truncated = true;
        return;
    }
    formatted->fractionalDigits = cycle.digits;
    formatted->repeatingStart = cycle.start;
    formatted->repeatingLength = cycle.length;
}

void setGrouping(FormattedNumber *formatted, int base,
                 const DisplaySettings &settings)
{
    if (!formatted || settings.groupingMode == GroupingMode::Off)
        return;
    const int size = settings.groupingMode == GroupingMode::Auto
        ? BaseCodec::automaticGroupSize(base)
        : qBound(2, settings.customGroupSize, 8);
    for (int position = formatted->integerDigits.size() - size;
         position > 0; position -= size)
        formatted->integerGroupBreaks.prepend(position);
    for (int position = size;
         position < formatted->fractionalDigits.size(); position += size)
        formatted->fractionalGroupBreaks.append(position);
}

FormattedNumber formatScientific(const Rational &value, int base,
                                 const DisplaySettings &settings,
                                 bool approximate,
                                 const std::atomic_bool *cancel,
                                 const BaseCodecProgressCallback &progress)
{
    FormattedNumber ordinary;
    ordinary.approximate = approximate;
    ordinary.negative = value.numerator().isNegative();
    const BigUInt absoluteNumerator = value.numerator().magnitude();
    BigUInt integer;
    BigUInt remainder = absoluteNumerator.divMod(
        value.denominator(), &integer);

    qint64 exponent = 0;
    if (!integer.isZero()) {
        const QVector<int> integerDigits =
            integer.toBaseDigits(quint32(base), cancel, progress);
        if (cancel && cancel->load(std::memory_order_relaxed))
            return ordinary;
        exponent = qint64(integerDigits.size()) - 1;
    } else if (!absoluteNumerator.isZero()) {
        BigUInt current = remainder;
        bool found = false;
        for (qint64 position = 1; position <= 100000; ++position) {
            if ((position & 63) == 0 && cancel
                && cancel->load(std::memory_order_relaxed))
                return ordinary;
            if (progress && (position & 63) == 0)
                progress(quint64(position), 100000);
            current.mulSmall(quint32(base));
            BigUInt digit;
            current = current.divMod(value.denominator(), &digit);
            if (!digit.isZero()) {
                exponent = -position;
                found = true;
                break;
            }
        }
        if (!found)
            return ordinary;
    }

    BigInt signedExponent(exponent);
    Rational mantissa;
    if (exponent >= 0) {
        BigUInt denominator = value.denominator();
        denominator.multiply(BigUInt::pow(quint32(base), quint64(exponent)));
        if (!Rational::make(BigInt(false, absoluteNumerator),
                            std::move(denominator), &mantissa))
            return ordinary;
    } else {
        BigUInt numerator = absoluteNumerator;
        numerator.multiply(BigUInt::pow(quint32(base), quint64(-exponent)));
        if (!Rational::make(BigInt(false, std::move(numerator)),
                            value.denominator(), &mantissa))
            return ordinary;
    }

    DisplaySettings mantissaSettings = settings;
    mantissaSettings.scientificThreshold = 0;
    FormattedNumber result;
    result.valid = true;
    result.approximate = approximate;
    result.negative = ordinary.negative;
    formatExactBody(mantissa, base, mantissaSettings, &result,
                    cancel, progress);
    result.scientificExponent = std::move(signedExponent);
    return result;
}

} // namespace

bool BaseCodec::isValidBase(int base)
{
    return base >= kMinimumBase && base <= kMaximumBase;
}

Value BaseCodec::parse(const QVector<int> &integerDigits,
                       const QVector<int> &fractionalDigits, int base,
                       bool negative, QString *error)
{
    if (!isValidBase(base))
        return parseError(QStringLiteral("Base must be between 2 and 1001."),
                          error);
    bool ok = false;
    BigUInt integer = BigUInt::fromBaseDigits(
        nonEmptyDigits(integerDigits), quint32(base), &ok);
    if (!ok)
        return parseError(QStringLiteral("Digit is not valid in this base."),
                          error);
    BigUInt fraction;
    if (!fractionalDigits.isEmpty()) {
        fraction = BigUInt::fromBaseDigits(
            fractionalDigits, quint32(base), &ok);
        if (!ok)
            return parseError(
                QStringLiteral("Digit is not valid in this base."), error);
    }
    BigUInt denominator = BigUInt::pow(
        quint32(base), quint64(fractionalDigits.size()));
    integer.multiply(denominator);
    integer.add(fraction);
    Rational result;
    if (!Rational::make(BigInt(negative, std::move(integer)),
                        std::move(denominator), &result, error))
        return Value::error(error ? *error
                                  : QStringLiteral("Invalid number."));
    if (error)
        error->clear();
    return Value(std::move(result));
}

FormattedNumber BaseCodec::format(const Value &value, int base,
                                  const DisplaySettings &settings,
                                  const std::atomic_bool *cancel,
                                  const BaseCodecProgressCallback &progress)
{
    FormattedNumber result;
    if (!isValidBase(base) || value.isError()
        || (cancel && cancel->load(std::memory_order_relaxed)))
        return result;
    const int fractionalDigits = qBound(0, settings.fractionalDigits, 200);
    DisplaySettings boundedSettings = settings;
    boundedSettings.fractionalDigits = fractionalDigits;
    boundedSettings.maxRepeatingSearch = qMax(0, settings.maxRepeatingSearch);
    boundedSettings.scientificThreshold = qMax(0, settings.scientificThreshold);

    Rational exact;
    bool approximate = value.isApproximate();
    if (approximate) {
        if (!makeExactDouble(value.approximateValue(), &exact))
            return result;
        const int reliableDigits = qMax(
            1, int(std::floor(15.9 / std::log10(double(base)))));
        const QVector<int> integerDigits =
            exact.numerator().magnitude().divMod(
                exact.denominator(), nullptr).toBaseDigits(
                    quint32(base), cancel, progress);
        if (cancel && cancel->load(std::memory_order_relaxed))
            return {};
        int significantIntegerDigits = integerDigits.size();
        if (integerDigits.size() == 1 && integerDigits.first() == 0)
            significantIntegerDigits = 0;
        int permittedFraction = reliableDigits - significantIntegerDigits;
        if (significantIntegerDigits == 0 && !exact.isZero()) {
            BigUInt remainder = exact.numerator().magnitude().divMod(
                exact.denominator(), nullptr);
            int leadingFractionalZeros = 0;
            while (!remainder.isZero()) {
                if ((leadingFractionalZeros & 63) == 0 && cancel
                    && cancel->load(std::memory_order_relaxed))
                    return {};
                if (progress && (leadingFractionalZeros & 63) == 0)
                    progress(quint64(leadingFractionalZeros), 100000);
                remainder.mulSmall(quint32(base));
                BigUInt digit;
                remainder = remainder.divMod(exact.denominator(), &digit);
                if (!digit.isZero())
                    break;
                ++leadingFractionalZeros;
                if (leadingFractionalZeros > 100000)
                    break;
            }
            permittedFraction = leadingFractionalZeros + reliableDigits;
        }
        boundedSettings.fractionalDigits = qBound(
            0, qMin(fractionalDigits, permittedFraction), 200);
        boundedSettings.style = DisplayStyle::Fixed;
    } else {
        exact = value.exactValue();
    }

    result = formatExact(exact, base, boundedSettings, cancel, progress);
    result.approximate = approximate;
    if (!result.valid || (cancel && cancel->load(std::memory_order_relaxed)))
        return result;

    bool useScientific = !result.fractionMode
        && boundedSettings.scientificThreshold > 0
        && result.integerDigits.size() + result.fractionalDigits.size()
            > boundedSettings.scientificThreshold;
    if (!useScientific && !result.fractionMode
        && boundedSettings.scientificThreshold > 0 && !exact.isZero()) {
        BigUInt integer;
        BigUInt remainder = exact.numerator().magnitude().divMod(
            exact.denominator(), &integer);
        if (integer.isZero()) {
            bool foundSignificantDigit = false;
            for (int position = 1;
                 position <= boundedSettings.scientificThreshold;
                 ++position) {
                if ((position & 63) == 0 && cancel
                    && cancel->load(std::memory_order_relaxed))
                    return {};
                remainder.mulSmall(quint32(base));
                BigUInt digit;
                remainder = remainder.divMod(exact.denominator(), &digit);
                if (!digit.isZero()) {
                    useScientific =
                        position >= boundedSettings.scientificThreshold;
                    foundSignificantDigit = true;
                    break;
                }
            }
            if (!foundSignificantDigit)
                useScientific = true;
        }
    }
    if (useScientific) {
        FormattedNumber scientific = formatScientific(
            exact, base, boundedSettings, approximate, cancel, progress);
        if (cancel && cancel->load(std::memory_order_relaxed))
            return {};
        if (scientific.valid)
            result = std::move(scientific);
    }
    setGrouping(&result, base, boundedSettings);
    return result;
}

FormattedNumber BaseCodec::formatExact(const Rational &value, int base,
                                       const DisplaySettings &settings,
                                       const std::atomic_bool *cancel,
                                       const BaseCodecProgressCallback &progress)
{
    FormattedNumber result;
    if (!value.isValid() || !isValidBase(base)
        || (cancel && cancel->load(std::memory_order_relaxed)))
        return result;
    result.valid = true;
    result.negative = value.numerator().isNegative();
    formatExactBody(value, base, settings, &result, cancel, progress);
    if (cancel && cancel->load(std::memory_order_relaxed))
        return {};
    return result;
}

FractionInfo BaseCodec::fractionInfo(const Rational &value, int base,
                                     int maxSearch,
                                     const std::atomic_bool *cancel,
                                     const BaseCodecProgressCallback &progress)
{
    FractionInfo info;
    if (!value.isValid() || !isValidBase(base)
        || (cancel && cancel->load(std::memory_order_relaxed)))
        return info;
    info.valid = true;
    info.terminating = value.isTerminatingInBase(quint32(base));
    BigUInt remainder = value.numerator().magnitude().divMod(
        value.denominator(), nullptr);
    if (remainder.isZero()) {
        info.terminating = true;
        info.cycleFound = true;
        return info;
    }
    const CycleDigits cycle = findCycle(
        remainder, value.denominator(), quint32(base), maxSearch,
        cancel, progress);
    if (cancel && cancel->load(std::memory_order_relaxed))
        return {};
    if (cycle.terminated) {
        info.terminating = true;
        info.cycleFound = true;
        info.preperiod = cycle.digits.size();
    } else if (cycle.start >= 0) {
        info.cycleFound = true;
        info.terminating = false;
        info.preperiod = cycle.start;
        info.period = cycle.length;
    }
    return info;
}

int BaseCodec::automaticGroupSize(int base)
{
    if (base == 2 || base == 16)
        return 4;
    if (base == 8 || base == 10 || base == 12)
        return 3;
    if (base == 60)
        return 2;
    return 3;
}
