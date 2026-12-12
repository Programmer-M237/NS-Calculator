#pragma once

#include <QString>
#include <QtGlobal>
#include <QVector>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

using BigUIntConversionProgress =
    std::function<void(quint64 completed, quint64 total)>;

class BigUInt {
public:
    BigUInt() = default;
    BigUInt(quint64 value);

    static BigUInt fromU64(quint64 value);
    static BigUInt fromDecimal(const QString &text, bool *ok = nullptr);
    static BigUInt fromBaseDigits(const QVector<int> &digits, quint32 base,
                                  bool *ok = nullptr);
    static BigUInt pow(quint32 base, quint64 exponent);
    static BigUInt gcd(BigUInt left, BigUInt right);
    static BigUInt isqrt(const BigUInt &value);
    static BigUInt nthRoot(const BigUInt &value, quint32 degree);
    static BigUInt powMod(BigUInt base, BigUInt exponent,
                          const BigUInt &modulus, bool *ok = nullptr);

    bool isZero() const { return m_limbs.empty(); }
    bool isEven() const { return m_limbs.empty() || (m_limbs.front() & 1u) == 0; }
    std::size_t bitLength() const;
    QString toString() const;
    bool toU64(quint64 *out) const;
    QVector<int> toBaseDigits(
        quint32 base, const std::atomic_bool *cancel = nullptr,
        const BigUIntConversionProgress &progress = {}) const;

    void mulSmall(quint32 multiplier);
    void addSmall(quint32 value);
    void add(const BigUInt &other);
    void multiply(const BigUInt &other);
    bool subtract(const BigUInt &other);
    quint32 divModSmall(quint32 divisor);
    quint32 modSmall(quint32 divisor) const;
    BigUInt divMod(const BigUInt &divisor, BigUInt *quotient) const;
    void shiftLeft(std::size_t bits);
    void shiftRight(std::size_t bits);
    BigUInt bitAnd(const BigUInt &other) const;
    BigUInt bitOr(const BigUInt &other) const;
    BigUInt bitXor(const BigUInt &other) const;
    bool testBit(std::size_t bit) const;

    friend BigUInt operator+(BigUInt left, const BigUInt &right)
    {
        left.add(right);
        return left;
    }
    friend BigUInt operator*(BigUInt left, const BigUInt &right)
    {
        left.multiply(right);
        return left;
    }
    friend BigUInt operator<<(BigUInt value, std::size_t bits)
    {
        value.shiftLeft(bits);
        return value;
    }
    friend BigUInt operator>>(BigUInt value, std::size_t bits)
    {
        value.shiftRight(bits);
        return value;
    }

    friend bool operator==(const BigUInt &left, const BigUInt &right)
    {
        return left.m_limbs == right.m_limbs;
    }
    friend bool operator!=(const BigUInt &left, const BigUInt &right)
    {
        return !(left == right);
    }
    friend bool operator<(const BigUInt &left, const BigUInt &right);
    friend bool operator<=(const BigUInt &left, const BigUInt &right)
    {
        return !(right < left);
    }
    friend bool operator>(const BigUInt &left, const BigUInt &right)
    {
        return right < left;
    }
    friend bool operator>=(const BigUInt &left, const BigUInt &right)
    {
        return !(left < right);
    }

private:
    void trim();
    std::vector<quint32> m_limbs;
};
