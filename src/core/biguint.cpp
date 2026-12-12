#include "biguint.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {

constexpr quint64 kWordBase = quint64(1) << 32;
constexpr quint64 kWordMask = kWordBase - 1;
constexpr quint32 kDecimalChunkBase = 1000000000u;
constexpr std::size_t kKaratsubaThreshold = 80;
constexpr std::size_t kDivideAndConquerConversionDigits = 2000;

using Coefficients = std::vector<quint64>;

void trimWords(std::vector<quint32> &words)
{
    while (!words.empty() && words.back() == 0)
        words.pop_back();
}

void multiplyWordsBySmall(std::vector<quint32> &words, quint32 value)
{
    quint64 carry = 0;
    for (quint32 &word : words) {
        const quint64 current = quint64(word) * value + carry;
        word = quint32(current);
        carry = current >> 32;
    }
    if (carry)
        words.push_back(quint32(carry));
}

Coefficients addCoefficients(const Coefficients &left,
                             const Coefficients &right)
{
    Coefficients result(std::max(left.size(), right.size()), 0);
    for (std::size_t i = 0; i < result.size(); ++i)
        result[i] = (i < left.size() ? left[i] : 0)
                    + (i < right.size() ? right[i] : 0);
    return result;
}

bool subtractCoefficients(Coefficients &left, const Coefficients &right)
{
    quint64 borrow = 0;
    const std::size_t size = std::max(left.size(), right.size());
    left.resize(size, 0);
    for (std::size_t i = 0; i < size; ++i) {
        const quint64 subtrahend = (i < right.size() ? right[i] : 0) + borrow;
        if (left[i] < subtrahend) {
            left[i] = 0;
            return false;
        }
        left[i] -= subtrahend;
        borrow = 0;
    }
    while (!left.empty() && left.back() == 0)
        left.pop_back();
    return true;
}

Coefficients schoolbookCoefficients(const Coefficients &left,
                                    const Coefficients &right)
{
    if (left.empty() || right.empty())
        return {};
    Coefficients result(left.size() + right.size(), 0);
    for (std::size_t i = 0; i < left.size(); ++i) {
        for (std::size_t j = 0; j < right.size(); ++j)
            result[i + j] += left[i] * right[j];
    }
    while (!result.empty() && result.back() == 0)
        result.pop_back();
    return result;
}

Coefficients karatsubaCoefficients(const Coefficients &left,
                                   const Coefficients &right)
{
    if (left.empty() || right.empty())
        return {};
    if (std::min(left.size(), right.size()) <= kKaratsubaThreshold)
        return schoolbookCoefficients(left, right);

    const std::size_t split = std::max(left.size(), right.size()) / 2;
    const auto middle = [split](const Coefficients &value, bool upper) {
        const std::size_t start = upper ? std::min(split, value.size()) : 0;
        const std::size_t end = upper ? value.size()
                                      : std::min(split, value.size());
        return Coefficients(value.begin() + std::ptrdiff_t(start),
                            value.begin() + std::ptrdiff_t(end));
    };
    const Coefficients leftLow = middle(left, false);
    const Coefficients leftHigh = middle(left, true);
    const Coefficients rightLow = middle(right, false);
    const Coefficients rightHigh = middle(right, true);

    Coefficients low = karatsubaCoefficients(leftLow, rightLow);
    Coefficients high = karatsubaCoefficients(leftHigh, rightHigh);
    Coefficients cross = karatsubaCoefficients(
        addCoefficients(leftLow, leftHigh),
        addCoefficients(rightLow, rightHigh));
    if (!subtractCoefficients(cross, low)
        || !subtractCoefficients(cross, high))
        return schoolbookCoefficients(left, right);

    Coefficients result(left.size() + right.size() + 2, 0);
    for (std::size_t i = 0; i < low.size(); ++i)
        result[i] += low[i];
    for (std::size_t i = 0; i < cross.size(); ++i)
        result[i + split] += cross[i];
    for (std::size_t i = 0; i < high.size(); ++i)
        result[i + 2 * split] += high[i];
    while (!result.empty() && result.back() == 0)
        result.pop_back();
    return result;
}

std::vector<quint32> karatsubaMultiply(const std::vector<quint32> &left,
                                       const std::vector<quint32> &right)
{
    Coefficients a;
    Coefficients b;
    a.reserve(left.size() * 2);
    b.reserve(right.size() * 2);
    for (quint32 word : left) {
        a.push_back(word & 0xFFFFu);
        a.push_back(word >> 16);
    }
    for (quint32 word : right) {
        b.push_back(word & 0xFFFFu);
        b.push_back(word >> 16);
    }
    while (!a.empty() && a.back() == 0)
        a.pop_back();
    while (!b.empty() && b.back() == 0)
        b.pop_back();

    Coefficients product = karatsubaCoefficients(a, b);
    quint64 carry = 0;
    std::vector<quint32> halfWords;
    halfWords.reserve(product.size() + 2);
    for (quint64 coefficient : product) {
        const quint64 current = coefficient + carry;
        halfWords.push_back(quint32(current & 0xFFFFu));
        carry = current >> 16;
    }
    while (carry) {
        halfWords.push_back(quint32(carry & 0xFFFFu));
        carry >>= 16;
    }

    std::vector<quint32> result((halfWords.size() + 1) / 2, 0);
    for (std::size_t i = 0; i < halfWords.size(); ++i)
        result[i / 2] |= halfWords[i] << ((i & 1u) * 16);
    trimWords(result);
    return result;
}

QVector<int> convertToBaseDigits(
    const BigUInt &value, quint32 base, const std::atomic_bool *cancel,
    const BigUIntConversionProgress &progress, quint64 *completed)
{
    if (cancel && cancel->load(std::memory_order_relaxed))
        return {};
    if (value.isZero())
        return {0};
    const double estimatedDigits =
        std::floor(double(value.bitLength() - 1) / std::log2(double(base))) + 1;
    if (estimatedDigits > double(kDivideAndConquerConversionDigits)) {
        const quint64 splitDigits = quint64(estimatedDigits) / 2;
        const BigUInt splitPower = BigUInt::pow(
            base, splitDigits);
        if (cancel && cancel->load(std::memory_order_relaxed))
            return {};
        BigUInt high;
        const BigUInt low = value.divMod(splitPower, &high);
        if (cancel && cancel->load(std::memory_order_relaxed))
            return {};
        if (!high.isZero()) {
            QVector<int> highDigits = convertToBaseDigits(
                high, base, cancel, progress, completed);
            if (cancel && cancel->load(std::memory_order_relaxed))
                return {};
            QVector<int> lowDigits = convertToBaseDigits(
                low, base, cancel, progress, completed);
            if (cancel && cancel->load(std::memory_order_relaxed))
                return {};
            if (quint64(lowDigits.size()) < splitDigits) {
                QVector<int> padding(
                    int(splitDigits - quint64(lowDigits.size())), 0);
                padding += lowDigits;
                lowDigits = std::move(padding);
            }
            highDigits += lowDigits;
            return highDigits;
        }
    }

    quint32 chunkBase = 1;
    int chunkDigits = 0;
    while (quint64(chunkBase) * base <= std::numeric_limits<quint32>::max()) {
        chunkBase *= base;
        ++chunkDigits;
    }
    if (chunkDigits == 0) {
        chunkBase = base;
        chunkDigits = 1;
    }

    BigUInt remaining = value;
    std::vector<quint32> chunks;
    quint64 reported = 0;
    do {
        chunks.push_back(remaining.divModSmall(chunkBase));
        if ((chunks.size() & 63u) == 0) {
            if (cancel && cancel->load(std::memory_order_relaxed))
                return {};
            if (progress) {
                const quint64 converted = qMin(
                    quint64(estimatedDigits),
                    quint64(chunks.size()) * quint64(chunkDigits));
                *completed += converted - reported;
                reported = converted;
                progress(*completed,
                         *completed + quint64(estimatedDigits) - reported);
            }
        }
    } while (!remaining.isZero());
    if (cancel && cancel->load(std::memory_order_relaxed))
        return {};

    QVector<int> result;
    const auto appendChunk = [&result, base, chunkDigits](quint32 chunk,
                                                          bool mostSignificant) {
        QVector<int> digits(chunkDigits, 0);
        for (int i = chunkDigits - 1; i >= 0; --i) {
            digits[i] = int(chunk % base);
            chunk /= base;
        }
        int first = 0;
        if (mostSignificant) {
            while (first + 1 < digits.size() && digits[first] == 0)
                ++first;
        }
        for (int i = first; i < digits.size(); ++i)
            result.append(digits[i]);
    };
    appendChunk(chunks.back(), true);
    for (auto it = chunks.rbegin() + 1; it != chunks.rend(); ++it)
        appendChunk(*it, false);
    const quint64 converted = quint64(result.size());
    *completed += converted > reported ? converted - reported : 0;
    if (progress)
        progress(*completed, *completed);
    return result;
}

} // namespace

BigUInt::BigUInt(quint64 value)
{
    while (value) {
        m_limbs.push_back(quint32(value));
        value >>= 32;
    }
}

BigUInt BigUInt::fromU64(quint64 value)
{
    return BigUInt(value);
}

void BigUInt::trim()
{
    trimWords(m_limbs);
}

BigUInt BigUInt::pow(quint32 base, quint64 exponent)
{
    BigUInt result(1);
    BigUInt factor(base);
    while (exponent) {
        if (exponent & 1u)
            result.multiply(factor);
        exponent >>= 1;
        if (exponent)
            factor.multiply(factor);
    }
    return result;
}

BigUInt BigUInt::fromDecimal(const QString &text, bool *ok)
{
    const QString input = text.trimmed();
    bool valid = !input.isEmpty();
    BigUInt result;
    for (QChar character : input) {
        if (character < QLatin1Char('0') || character > QLatin1Char('9')) {
            valid = false;
            break;
        }
        result.mulSmall(10);
        result.addSmall(quint32(character.unicode() - ushort('0')));
    }
    if (ok)
        *ok = valid;
    return valid ? result : BigUInt();
}

BigUInt BigUInt::fromBaseDigits(const QVector<int> &digits, quint32 base,
                                bool *ok)
{
    bool valid = base >= 2 && !digits.isEmpty();
    BigUInt result;
    for (int digit : digits) {
        if (digit < 0 || quint32(digit) >= base) {
            valid = false;
            break;
        }
        result.mulSmall(base);
        result.addSmall(quint32(digit));
    }
    if (ok)
        *ok = valid;
    return valid ? result : BigUInt();
}

QString BigUInt::toString() const
{
    if (isZero())
        return QStringLiteral("0");
    BigUInt copy = *this;
    std::vector<quint32> chunks;
    while (!copy.isZero())
        chunks.push_back(copy.divModSmall(kDecimalChunkBase));
    QString result = QString::number(chunks.back());
    for (auto it = chunks.rbegin() + 1; it != chunks.rend(); ++it)
        result += QString::number(*it).rightJustified(9, QLatin1Char('0'));
    return result;
}

bool BigUInt::toU64(quint64 *out) const
{
    if (m_limbs.size() > 2)
        return false;
    const quint64 value = m_limbs.empty()
        ? 0
        : quint64(m_limbs[0]) | (m_limbs.size() > 1
                                     ? (quint64(m_limbs[1]) << 32)
                                     : 0);
    if (out)
        *out = value;
    return true;
}

std::size_t BigUInt::bitLength() const
{
    if (m_limbs.empty())
        return 0;
    quint32 top = m_limbs.back();
    std::size_t bits = (m_limbs.size() - 1) * 32;
    while (top) {
        ++bits;
        top >>= 1;
    }
    return bits;
}

void BigUInt::mulSmall(quint32 multiplier)
{
    if (!multiplier || isZero()) {
        m_limbs.clear();
        return;
    }
    multiplyWordsBySmall(m_limbs, multiplier);
}

void BigUInt::addSmall(quint32 value)
{
    quint64 carry = value;
    for (std::size_t i = 0; carry; ++i) {
        if (i == m_limbs.size())
            m_limbs.push_back(0);
        const quint64 sum = quint64(m_limbs[i]) + carry;
        m_limbs[i] = quint32(sum);
        carry = sum >> 32;
    }
}

void BigUInt::add(const BigUInt &other)
{
    const std::size_t count = std::max(m_limbs.size(), other.m_limbs.size());
    m_limbs.resize(count, 0);
    quint64 carry = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const quint64 right = i < other.m_limbs.size() ? other.m_limbs[i] : 0;
        const quint64 sum = quint64(m_limbs[i]) + right + carry;
        m_limbs[i] = quint32(sum);
        carry = sum >> 32;
    }
    if (carry)
        m_limbs.push_back(quint32(carry));
}

void BigUInt::multiply(const BigUInt &other)
{
    if (isZero() || other.isZero()) {
        m_limbs.clear();
        return;
    }
    if (std::min(m_limbs.size(), other.m_limbs.size())
        > kKaratsubaThreshold / 2) {
        m_limbs = karatsubaMultiply(m_limbs, other.m_limbs);
        return;
    }

    std::vector<quint32> product(m_limbs.size() + other.m_limbs.size(), 0);
    for (std::size_t i = 0; i < m_limbs.size(); ++i) {
        quint64 carry = 0;
        for (std::size_t j = 0; j < other.m_limbs.size(); ++j) {
            const quint64 current = quint64(m_limbs[i]) * other.m_limbs[j]
                                    + product[i + j] + carry;
            product[i + j] = quint32(current);
            carry = current >> 32;
        }
        std::size_t position = i + other.m_limbs.size();
        while (carry) {
            const quint64 current = quint64(product[position]) + carry;
            product[position] = quint32(current);
            carry = current >> 32;
            ++position;
        }
    }
    m_limbs = std::move(product);
    trim();
}

bool BigUInt::subtract(const BigUInt &other)
{
    if (*this < other)
        return false;
    quint64 borrow = 0;
    for (std::size_t i = 0; i < m_limbs.size(); ++i) {
        const quint64 right = (i < other.m_limbs.size()
                                   ? quint64(other.m_limbs[i])
                                   : 0)
                              + borrow;
        const quint64 left = m_limbs[i];
        m_limbs[i] = quint32(left - right);
        borrow = left < right ? 1 : 0;
    }
    trim();
    return true;
}

quint32 BigUInt::divModSmall(quint32 divisor)
{
    Q_ASSERT(divisor != 0);
    quint64 remainder = 0;
    for (std::size_t i = m_limbs.size(); i-- > 0;) {
        const quint64 current = (remainder << 32) | m_limbs[i];
        m_limbs[i] = quint32(current / divisor);
        remainder = current % divisor;
    }
    trim();
    return quint32(remainder);
}

quint32 BigUInt::modSmall(quint32 divisor) const
{
    BigUInt copy = *this;
    return copy.divModSmall(divisor);
}

BigUInt BigUInt::divMod(const BigUInt &divisor, BigUInt *quotient) const
{
    Q_ASSERT(!divisor.isZero());
    if (*this < divisor) {
        if (quotient)
            *quotient = BigUInt();
        return *this;
    }
    if (divisor.m_limbs.size() == 1) {
        BigUInt q = *this;
        const quint32 remainder = q.divModSmall(divisor.m_limbs.front());
        if (quotient)
            *quotient = std::move(q);
        return BigUInt(remainder);
    }

    const quint32 normalization =
        quint32(kWordBase / (quint64(divisor.m_limbs.back()) + 1));
    std::vector<quint32> v = divisor.m_limbs;
    std::vector<quint32> u = m_limbs;
    multiplyWordsBySmall(v, normalization);
    multiplyWordsBySmall(u, normalization);
    u.push_back(0);

    const std::size_t n = v.size();
    const std::size_t m = u.size() - n - 1;
    std::vector<quint32> q(m + 1, 0);

    for (std::size_t j = m + 1; j-- > 0;) {
        const quint64 numerator =
            (quint64(u[j + n]) << 32) | u[j + n - 1];
        quint64 qhat = numerator / v[n - 1];
        quint64 rhat = numerator % v[n - 1];
        if (qhat >= kWordBase) {
            qhat = kWordBase - 1;
            rhat = numerator - qhat * v[n - 1];
        }
        while (rhat < kWordBase
               && qhat * v[n - 2] > (rhat << 32) + u[j + n - 2]) {
            --qhat;
            rhat += v[n - 1];
        }

        quint64 borrow = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const quint64 product = qhat * v[i] + borrow;
            const quint32 low = quint32(product);
            borrow = product >> 32;
            const quint32 old = u[j + i];
            u[j + i] = quint32(old - low);
            if (old < low)
                ++borrow;
        }
        const bool underflow = quint64(u[j + n]) < borrow;
        u[j + n] = quint32(quint64(u[j + n]) - borrow);
        if (underflow) {
            --qhat;
            quint64 carry = 0;
            for (std::size_t i = 0; i < n; ++i) {
                const quint64 sum = quint64(u[j + i]) + v[i] + carry;
                u[j + i] = quint32(sum);
                carry = sum >> 32;
            }
            u[j + n] = quint32(quint64(u[j + n]) + carry);
        }
        q[j] = quint32(qhat);
    }

    BigUInt qValue;
    qValue.m_limbs = std::move(q);
    qValue.trim();
    BigUInt rValue;
    rValue.m_limbs.assign(u.begin(), u.begin() + std::ptrdiff_t(n));
    rValue.divModSmall(normalization);
    if (quotient)
        *quotient = std::move(qValue);
    return rValue;
}

void BigUInt::shiftLeft(std::size_t bits)
{
    if (isZero() || bits == 0)
        return;
    const std::size_t wordShift = bits / 32;
    const unsigned bitShift = unsigned(bits % 32);
    if (wordShift)
        m_limbs.insert(m_limbs.begin(), wordShift, 0);
    if (bitShift) {
        quint64 carry = 0;
        for (quint32 &word : m_limbs) {
            const quint64 current = (quint64(word) << bitShift) | carry;
            word = quint32(current);
            carry = current >> 32;
        }
        if (carry)
            m_limbs.push_back(quint32(carry));
    }
}

void BigUInt::shiftRight(std::size_t bits)
{
    const std::size_t wordShift = bits / 32;
    const unsigned bitShift = unsigned(bits % 32);
    if (wordShift >= m_limbs.size()) {
        m_limbs.clear();
        return;
    }
    if (wordShift)
        m_limbs.erase(m_limbs.begin(),
                      m_limbs.begin() + std::ptrdiff_t(wordShift));
    if (bitShift) {
        quint32 carry = 0;
        for (std::size_t i = m_limbs.size(); i-- > 0;) {
            const quint32 current = m_limbs[i];
            m_limbs[i] = (current >> bitShift)
                          | (carry << (32 - bitShift));
            carry = current & ((quint32(1) << bitShift) - 1);
        }
    }
    trim();
}

BigUInt BigUInt::bitAnd(const BigUInt &other) const
{
    BigUInt result;
    const std::size_t count = std::min(m_limbs.size(), other.m_limbs.size());
    result.m_limbs.resize(count);
    for (std::size_t i = 0; i < count; ++i)
        result.m_limbs[i] = m_limbs[i] & other.m_limbs[i];
    result.trim();
    return result;
}

BigUInt BigUInt::bitOr(const BigUInt &other) const
{
    BigUInt result;
    const std::size_t count = std::max(m_limbs.size(), other.m_limbs.size());
    result.m_limbs.resize(count, 0);
    for (std::size_t i = 0; i < count; ++i)
        result.m_limbs[i] = (i < m_limbs.size() ? m_limbs[i] : 0)
                            | (i < other.m_limbs.size() ? other.m_limbs[i] : 0);
    result.trim();
    return result;
}

BigUInt BigUInt::bitXor(const BigUInt &other) const
{
    BigUInt result;
    const std::size_t count = std::max(m_limbs.size(), other.m_limbs.size());
    result.m_limbs.resize(count, 0);
    for (std::size_t i = 0; i < count; ++i)
        result.m_limbs[i] = (i < m_limbs.size() ? m_limbs[i] : 0)
                            ^ (i < other.m_limbs.size() ? other.m_limbs[i] : 0);
    result.trim();
    return result;
}

bool BigUInt::testBit(std::size_t bit) const
{
    const std::size_t word = bit / 32;
    return word < m_limbs.size()
           && ((m_limbs[word] >> (bit % 32)) & 1u) != 0;
}

QVector<int> BigUInt::toBaseDigits(
    quint32 base, const std::atomic_bool *cancel,
    const BigUIntConversionProgress &progress) const
{
    if (base < 2)
        return {};
    quint64 completed = 0;
    return convertToBaseDigits(*this, base, cancel, progress, &completed);
}

BigUInt BigUInt::gcd(BigUInt left, BigUInt right)
{
    while (!right.isZero()) {
        BigUInt remainder = left.divMod(right, nullptr);
        left = std::move(right);
        right = std::move(remainder);
    }
    return left;
}

BigUInt BigUInt::isqrt(const BigUInt &value)
{
    return nthRoot(value, 2);
}

BigUInt BigUInt::nthRoot(const BigUInt &value, quint32 degree)
{
    if (degree == 0)
        return {};
    if (degree == 1 || value <= BigUInt(1))
        return value;
    if (std::size_t(degree) >= value.bitLength())
        return BigUInt(1);
    const auto power = [](BigUInt base, quint32 exponent) {
        BigUInt result(1);
        while (exponent) {
            if (exponent & 1u)
                result.multiply(base);
            exponent >>= 1;
            if (exponent)
                base.multiply(base);
        }
        return result;
    };

    BigUInt estimate(1);
    estimate.shiftLeft((value.bitLength() + degree - 1) / degree);
    while (true) {
        BigUInt divisor = power(estimate, degree - 1);
        BigUInt quotient;
        value.divMod(divisor, &quotient);
        BigUInt term;
        term = estimate;
        term.mulSmall(degree - 1);
        term.add(quotient);
        term.divModSmall(degree);
        if (term >= estimate)
            break;
        estimate = std::move(term);
    }
    while (power(estimate, degree) > value)
        estimate.subtract(BigUInt(1));
    BigUInt next = estimate;
    next.addSmall(1);
    while (power(next, degree) <= value) {
        estimate = std::move(next);
        next = estimate;
        next.addSmall(1);
    }
    return estimate;
}

BigUInt BigUInt::powMod(BigUInt base, BigUInt exponent,
                        const BigUInt &modulus, bool *ok)
{
    const bool valid = !modulus.isZero();
    if (ok)
        *ok = valid;
    if (!valid)
        return {};
    base = base.divMod(modulus, nullptr);
    BigUInt result = BigUInt(1).divMod(modulus, nullptr);
    for (std::size_t bit = 0; bit < exponent.bitLength(); ++bit) {
        if (exponent.testBit(bit))
            result = (result * base).divMod(modulus, nullptr);
        if (bit + 1 < exponent.bitLength())
            base = (base * base).divMod(modulus, nullptr);
    }
    return result;
}

bool operator<(const BigUInt &left, const BigUInt &right)
{
    if (left.m_limbs.size() != right.m_limbs.size())
        return left.m_limbs.size() < right.m_limbs.size();
    for (std::size_t i = left.m_limbs.size(); i-- > 0;) {
        if (left.m_limbs[i] != right.m_limbs[i])
            return left.m_limbs[i] < right.m_limbs[i];
    }
    return false;
}
