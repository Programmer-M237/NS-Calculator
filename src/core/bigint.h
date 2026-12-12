#pragma once

#include "biguint.h"

#include <QString>

#include <utility>

class BigInt {
public:
    BigInt() = default;
    BigInt(qint64 value);
    BigInt(bool negative, BigUInt magnitude);

    static BigInt fromDecimal(const QString &text, bool *ok = nullptr);

    bool isZero() const { return m_magnitude.isZero(); }
    bool isNegative() const { return m_negative; }
    bool isEven() const { return m_magnitude.isEven(); }
    std::size_t bitLength() const { return m_magnitude.bitLength(); }
    const BigUInt &magnitude() const { return m_magnitude; }
    QString toString() const;
    bool toI64(qint64 *out) const;

    void negate();
    void add(const BigInt &other);
    void subtract(const BigInt &other);
    void multiply(const BigInt &other);
    bool divideTrunc(const BigInt &divisor, BigInt *quotient,
                     BigInt *remainder) const;
    bool divideFloor(const BigInt &divisor, BigInt *quotient,
                     BigInt *remainder) const;
    BigInt abs() const { return BigInt(false, m_magnitude); }

    friend BigInt operator+(BigInt left, const BigInt &right)
    {
        left.add(right);
        return left;
    }
    friend BigInt operator-(BigInt left, const BigInt &right)
    {
        left.subtract(right);
        return left;
    }
    friend BigInt operator*(BigInt left, const BigInt &right)
    {
        left.multiply(right);
        return left;
    }
    friend BigInt operator-(BigInt value)
    {
        value.negate();
        return value;
    }

    friend bool operator==(const BigInt &left, const BigInt &right)
    {
        return left.m_negative == right.m_negative
               && left.m_magnitude == right.m_magnitude;
    }
    friend bool operator!=(const BigInt &left, const BigInt &right)
    {
        return !(left == right);
    }
    friend bool operator<(const BigInt &left, const BigInt &right);
    friend bool operator<=(const BigInt &left, const BigInt &right)
    {
        return !(right < left);
    }
    friend bool operator>(const BigInt &left, const BigInt &right)
    {
        return right < left;
    }
    friend bool operator>=(const BigInt &left, const BigInt &right)
    {
        return !(left < right);
    }

private:
    void normalizeSign();
    bool m_negative = false;
    BigUInt m_magnitude;
};
