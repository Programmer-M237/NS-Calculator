#pragma once

#include "bigint.h"

#include <QString>

#include <cstddef>

enum class RoundingMode {
    HalfUp,
    HalfEven,
    TowardZero,
    Floor,
    Ceil
};

class Rational {
public:
    Rational() = default;
    explicit Rational(BigInt numerator);
    Rational(BigInt numerator, BigUInt denominator, bool *ok = nullptr);

    static void setMaxBitSize(std::size_t bits);
    static std::size_t maxBitSize();
    static bool make(BigInt numerator, BigUInt denominator, Rational *result,
                     QString *error = nullptr);

    bool isValid() const { return m_valid; }
    bool isInteger() const { return m_valid && m_denominator == BigUInt(1); }
    bool isZero() const { return m_numerator.isZero(); }
    const BigInt &numerator() const { return m_numerator; }
    const BigUInt &denominator() const { return m_denominator; }
    QString toString() const;
    double toDouble(bool *ok = nullptr) const;
    bool isTerminatingInBase(quint32 base) const;
    BigInt trunc() const;
    BigInt floor() const;
    BigInt ceil() const;
    BigInt round(RoundingMode mode) const;
    Rational frac() const;

    static bool add(const Rational &left, const Rational &right,
                    Rational *result, QString *error = nullptr);
    static bool subtract(const Rational &left, const Rational &right,
                        Rational *result, QString *error = nullptr);
    static bool multiply(const Rational &left, const Rational &right,
                        Rational *result, QString *error = nullptr);
    static bool divide(const Rational &left, const Rational &right,
                       Rational *result, QString *error = nullptr);
    static bool pow(const Rational &value, const BigInt &exponent,
                    Rational *result, QString *error = nullptr);

    friend Rational operator+(const Rational &left, const Rational &right);
    friend Rational operator-(const Rational &left, const Rational &right);
    friend Rational operator*(const Rational &left, const Rational &right);
    friend Rational operator/(const Rational &left, const Rational &right);
    friend bool operator==(const Rational &left, const Rational &right);
    friend bool operator!=(const Rational &left, const Rational &right)
    {
        return !(left == right);
    }
    friend bool operator<(const Rational &left, const Rational &right);
    friend bool operator<=(const Rational &left, const Rational &right)
    {
        return !(right < left);
    }
    friend bool operator>(const Rational &left, const Rational &right)
    {
        return right < left;
    }
    friend bool operator>=(const Rational &left, const Rational &right)
    {
        return !(left < right);
    }

private:
    void normalize();
    bool m_valid = true;
    BigInt m_numerator;
    BigUInt m_denominator = BigUInt(1);
};
