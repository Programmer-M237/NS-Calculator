#include "rational.h"

#include <cmath>
#include <limits>
#include <utility>

namespace {

thread_local std::size_t g_maxBitSize = 200000;

bool fail(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return false;
}

bool withinLimit(const BigInt &numerator, const BigUInt &denominator)
{
    return numerator.bitLength() <= Rational::maxBitSize()
           && denominator.bitLength() <= Rational::maxBitSize();
}

BigUInt divideExact(const BigUInt &value, const BigUInt &divisor)
{
    BigUInt quotient;
    value.divMod(divisor, &quotient);
    return quotient;
}

BigInt scaled(const BigInt &value, const BigUInt &factor)
{
    BigInt result = value;
    result.multiply(BigInt(false, factor));
    return result;
}

} // namespace

Rational::Rational(BigInt numerator)
    : m_numerator(std::move(numerator))
{
}

Rational::Rational(BigInt numerator, BigUInt denominator, bool *ok)
    : m_numerator(std::move(numerator))
    , m_denominator(std::move(denominator))
{
    normalize();
    if (ok)
        *ok = m_valid;
}

void Rational::setMaxBitSize(std::size_t bits)
{
    g_maxBitSize = bits;
}

std::size_t Rational::maxBitSize()
{
    return g_maxBitSize;
}

void Rational::normalize()
{
    if (m_denominator.isZero()) {
        m_valid = false;
        m_numerator = BigInt();
        m_denominator = BigUInt(1);
        return;
    }
    if (m_numerator.isZero()) {
        m_denominator = BigUInt(1);
        return;
    }
    const BigUInt common =
        BigUInt::gcd(m_numerator.magnitude(), m_denominator);
    if (common != BigUInt(1)) {
        m_numerator = BigInt(
            m_numerator.isNegative(),
            divideExact(m_numerator.magnitude(), common));
        m_denominator = divideExact(m_denominator, common);
    }
    if (!withinLimit(m_numerator, m_denominator))
        m_valid = false;
}

bool Rational::make(BigInt numerator, BigUInt denominator,
                    Rational *result, QString *error)
{
    if (!result)
        return fail(error, QStringLiteral("Missing rational result storage."));
    if (denominator.isZero())
        return fail(error, QStringLiteral("Denominator cannot be zero."));
    Rational candidate(std::move(numerator), std::move(denominator));
    if (!candidate.isValid())
        return fail(error, QStringLiteral("Result is too large."));
    *result = std::move(candidate);
    if (error)
        error->clear();
    return true;
}

QString Rational::toString() const
{
    if (!m_valid)
        return QStringLiteral("Error");
    if (isInteger())
        return m_numerator.toString();
    return m_numerator.toString() + QLatin1Char('/')
           + m_denominator.toString();
}

double Rational::toDouble(bool *ok) const
{
    bool numeratorOk = false;
    bool denominatorOk = false;
    const double n = m_numerator.toString().toDouble(&numeratorOk);
    const double d = m_denominator.toString().toDouble(&denominatorOk);
    const bool valid = m_valid && numeratorOk && denominatorOk && d != 0.0;
    if (ok)
        *ok = valid;
    return valid ? n / d : 0.0;
}

bool Rational::isTerminatingInBase(quint32 base) const
{
    if (!m_valid || base < 2)
        return false;
    BigUInt remaining = m_denominator;
    const BigUInt baseValue(base);
    while (remaining != BigUInt(1)) {
        const BigUInt common = BigUInt::gcd(remaining, baseValue);
        if (common == BigUInt(1))
            return false;
        remaining = divideExact(remaining, common);
    }
    return true;
}

BigInt Rational::trunc() const
{
    BigUInt quotient;
    m_numerator.magnitude().divMod(m_denominator, &quotient);
    return BigInt(m_numerator.isNegative(), std::move(quotient));
}

BigInt Rational::floor() const
{
    BigInt integer = trunc();
    BigUInt remainder =
        m_numerator.magnitude().divMod(m_denominator, nullptr);
    if (m_numerator.isNegative() && !remainder.isZero())
        integer.subtract(BigInt(1));
    return integer;
}

BigInt Rational::ceil() const
{
    BigInt integer = trunc();
    BigUInt remainder =
        m_numerator.magnitude().divMod(m_denominator, nullptr);
    if (!m_numerator.isNegative() && !remainder.isZero())
        integer.add(BigInt(1));
    return integer;
}

BigInt Rational::round(RoundingMode mode) const
{
    if (mode == RoundingMode::Floor)
        return floor();
    if (mode == RoundingMode::Ceil)
        return ceil();

    BigUInt quotient;
    BigUInt remainder =
        m_numerator.magnitude().divMod(m_denominator, &quotient);
    BigInt rounded(m_numerator.isNegative(), quotient);
    if (mode == RoundingMode::TowardZero || remainder.isZero())
        return rounded;

    remainder.shiftLeft(1);
    const bool aboveHalf = remainder > m_denominator;
    const bool exactlyHalf = remainder == m_denominator;
    const bool awayFromZero = mode == RoundingMode::HalfUp
        ? aboveHalf || exactlyHalf
        : aboveHalf || (exactlyHalf && !quotient.isEven());
    if (awayFromZero)
        rounded.add(m_numerator.isNegative() ? BigInt(-1) : BigInt(1));
    return rounded;
}

Rational Rational::frac() const
{
    Rational integer(trunc());
    Rational result;
    if (!subtract(*this, integer, &result))
        return Rational(BigInt(), BigUInt(), nullptr);
    return result;
}

bool Rational::add(const Rational &left, const Rational &right,
                   Rational *result, QString *error)
{
    if (!left.m_valid || !right.m_valid)
        return fail(error, QStringLiteral("Cannot use an invalid rational."));
    const BigUInt common =
        BigUInt::gcd(left.m_denominator, right.m_denominator);
    const BigUInt leftScale = divideExact(right.m_denominator, common);
    const BigUInt rightScale = divideExact(left.m_denominator, common);
    BigInt numerator = scaled(left.m_numerator, leftScale);
    numerator.add(scaled(right.m_numerator, rightScale));
    BigUInt denominator = left.m_denominator;
    denominator.multiply(leftScale);
    return make(std::move(numerator), std::move(denominator), result, error);
}

bool Rational::subtract(const Rational &left, const Rational &right,
                        Rational *result, QString *error)
{
    Rational negated = right;
    negated.m_numerator.negate();
    return add(left, negated, result, error);
}

bool Rational::multiply(const Rational &left, const Rational &right,
                        Rational *result, QString *error)
{
    if (!left.m_valid || !right.m_valid)
        return fail(error, QStringLiteral("Cannot use an invalid rational."));
    const BigUInt g1 = BigUInt::gcd(left.m_numerator.magnitude(),
                                    right.m_denominator);
    const BigUInt g2 = BigUInt::gcd(right.m_numerator.magnitude(),
                                    left.m_denominator);
    BigInt numerator(
        left.m_numerator.isNegative() != right.m_numerator.isNegative(),
        divideExact(left.m_numerator.magnitude(), g1));
    numerator.multiply(BigInt(
        false, divideExact(right.m_numerator.magnitude(), g2)));
    BigUInt denominator = divideExact(left.m_denominator, g2);
    denominator.multiply(divideExact(right.m_denominator, g1));
    return make(std::move(numerator), std::move(denominator), result, error);
}

bool Rational::divide(const Rational &left, const Rational &right,
                      Rational *result, QString *error)
{
    if (right.m_numerator.isZero())
        return fail(error, QStringLiteral("Cannot divide by zero."));
    if (!left.m_valid || !right.m_valid)
        return fail(error, QStringLiteral("Cannot use an invalid rational."));
    const BigUInt g1 = BigUInt::gcd(left.m_numerator.magnitude(),
                                    right.m_numerator.magnitude());
    const BigUInt g2 = BigUInt::gcd(right.m_denominator,
                                    left.m_denominator);
    BigInt numerator(
        left.m_numerator.isNegative() != right.m_numerator.isNegative(),
        divideExact(left.m_numerator.magnitude(), g1));
    numerator.multiply(BigInt(false, divideExact(right.m_denominator, g2)));
    BigUInt denominator = divideExact(left.m_denominator, g2);
    denominator.multiply(divideExact(right.m_numerator.magnitude(), g1));
    return make(std::move(numerator), std::move(denominator), result, error);
}

bool Rational::pow(const Rational &value, const BigInt &exponent,
                   Rational *result, QString *error)
{
    qint64 powerValue = 0;
    if (!exponent.toI64(&powerValue) || powerValue > 100000
        || powerValue < -100000)
        return fail(error, QStringLiteral("Integer exponent is too large."));
    if (powerValue < 0 && value.isZero())
        return fail(error, QStringLiteral("Cannot raise zero to a negative power."));
    const bool invert = powerValue < 0;
    quint64 remaining = quint64(invert ? -powerValue : powerValue);
    Rational factor = value;
    Rational accumulator(BigInt(1));
    while (remaining) {
        if (remaining & 1u) {
            Rational product;
            if (!multiply(accumulator, factor, &product, error))
                return false;
            accumulator = std::move(product);
        }
        remaining >>= 1;
        if (remaining) {
            Rational square;
            if (!multiply(factor, factor, &square, error))
                return false;
            factor = std::move(square);
        }
    }
    if (invert)
        return divide(Rational(BigInt(1)), accumulator, result, error);
    *result = std::move(accumulator);
    if (error)
        error->clear();
    return true;
}

Rational operator+(const Rational &left, const Rational &right)
{
    Rational result;
    Rational::add(left, right, &result);
    return result;
}

Rational operator-(const Rational &left, const Rational &right)
{
    Rational result;
    Rational::subtract(left, right, &result);
    return result;
}

Rational operator*(const Rational &left, const Rational &right)
{
    Rational result;
    Rational::multiply(left, right, &result);
    return result;
}

Rational operator/(const Rational &left, const Rational &right)
{
    Rational result;
    Rational::divide(left, right, &result);
    return result;
}

bool operator==(const Rational &left, const Rational &right)
{
    return left.m_valid == right.m_valid
           && left.m_numerator == right.m_numerator
           && left.m_denominator == right.m_denominator;
}

bool operator<(const Rational &left, const Rational &right)
{
    const BigInt leftCross = scaled(left.m_numerator, right.m_denominator);
    const BigInt rightCross = scaled(right.m_numerator, left.m_denominator);
    return leftCross < rightCross;
}
