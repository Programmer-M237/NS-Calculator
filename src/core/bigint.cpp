#include "bigint.h"

#include <limits>

BigInt::BigInt(qint64 value)
    : m_negative(value < 0)
    , m_magnitude(value < 0 ? quint64(-(value + 1)) + 1 : quint64(value))
{
    normalizeSign();
}

BigInt::BigInt(bool negative, BigUInt magnitude)
    : m_negative(negative)
    , m_magnitude(std::move(magnitude))
{
    normalizeSign();
}

BigInt BigInt::fromDecimal(const QString &text, bool *ok)
{
    const QString input = text.trimmed();
    const bool negative = input.startsWith(QLatin1Char('-'));
    const bool positive = input.startsWith(QLatin1Char('+'));
    const QString digits = (negative || positive) ? input.mid(1) : input;
    bool valid = false;
    BigUInt magnitude = BigUInt::fromDecimal(digits, &valid);
    if (ok)
        *ok = valid;
    return valid ? BigInt(negative, std::move(magnitude)) : BigInt();
}

void BigInt::normalizeSign()
{
    if (m_magnitude.isZero())
        m_negative = false;
}

QString BigInt::toString() const
{
    return (m_negative ? QStringLiteral("-") : QString())
           + m_magnitude.toString();
}

bool BigInt::toI64(qint64 *out) const
{
    quint64 magnitude = 0;
    if (!m_magnitude.toU64(&magnitude))
        return false;
    const quint64 negativeLimit =
        quint64(std::numeric_limits<qint64>::max()) + 1;
    if (m_negative) {
        if (magnitude > negativeLimit)
            return false;
        if (out) {
            *out = magnitude == negativeLimit
                ? std::numeric_limits<qint64>::min()
                : -qint64(magnitude);
        }
    } else {
        if (magnitude > quint64(std::numeric_limits<qint64>::max()))
            return false;
        if (out)
            *out = qint64(magnitude);
    }
    return true;
}

void BigInt::negate()
{
    if (!isZero())
        m_negative = !m_negative;
}

void BigInt::add(const BigInt &other)
{
    if (m_negative == other.m_negative) {
        m_magnitude.add(other.m_magnitude);
    } else if (m_magnitude >= other.m_magnitude) {
        m_magnitude.subtract(other.m_magnitude);
    } else {
        BigUInt result = other.m_magnitude;
        result.subtract(m_magnitude);
        m_magnitude = std::move(result);
        m_negative = other.m_negative;
    }
    normalizeSign();
}

void BigInt::subtract(const BigInt &other)
{
    BigInt negated = other;
    negated.negate();
    add(negated);
}

void BigInt::multiply(const BigInt &other)
{
    const bool negative = m_negative != other.m_negative;
    m_magnitude.multiply(other.m_magnitude);
    m_negative = negative;
    normalizeSign();
}

bool BigInt::divideTrunc(const BigInt &divisor, BigInt *quotient,
                         BigInt *remainder) const
{
    if (divisor.isZero())
        return false;
    BigUInt q;
    BigUInt r = m_magnitude.divMod(divisor.m_magnitude, &q);
    if (quotient)
        *quotient = BigInt(m_negative != divisor.m_negative, std::move(q));
    if (remainder)
        *remainder = BigInt(m_negative, std::move(r));
    return true;
}

bool BigInt::divideFloor(const BigInt &divisor, BigInt *quotient,
                         BigInt *remainder) const
{
    BigInt q;
    BigInt r;
    if (!divideTrunc(divisor, &q, &r))
        return false;
    if (!r.isZero() && m_negative != divisor.m_negative) {
        q.subtract(BigInt(1));
        r.add(divisor);
    }
    if (quotient)
        *quotient = std::move(q);
    if (remainder)
        *remainder = std::move(r);
    return true;
}

bool operator<(const BigInt &left, const BigInt &right)
{
    if (left.m_negative != right.m_negative)
        return left.m_negative;
    return left.m_negative ? right.m_magnitude < left.m_magnitude
                           : left.m_magnitude < right.m_magnitude;
}
