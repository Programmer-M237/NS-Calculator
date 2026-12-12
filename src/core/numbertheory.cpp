#include "numbertheory.h"

#include <algorithm>

namespace NumberTheory {
namespace {

BigUInt mod(const BigUInt &value, const BigUInt &modulus)
{
    return value.divMod(modulus, nullptr);
}

BigUInt modMultiply(const BigUInt &left, const BigUInt &right,
                    const BigUInt &modulus)
{
    return mod(left * right, modulus);
}

BigUInt modAdd(const BigUInt &left, const BigUInt &right,
               const BigUInt &modulus)
{
    BigUInt sum = left;
    sum.add(right);
    return mod(sum, modulus);
}

bool cancelled(const std::atomic_bool *cancel);

bool powModImpl(const BigUInt &base, const BigUInt &exponent,
                const BigUInt &modulus, BigUInt *result,
                const std::atomic_bool *cancel,
                const ProgressCallback &progress)
{
    if (!result || modulus.isZero())
        return false;
    BigUInt power = mod(base, modulus);
    BigUInt value = mod(BigUInt(1), modulus);
    BigUInt remaining = exponent;
    const std::size_t totalBits = exponent.bitLength();
    for (std::size_t bit = 0; bit < totalBits; ++bit) {
        if (cancelled(cancel))
            return false;
        if (remaining.isEven() == false)
            value = modMultiply(value, power, modulus);
        remaining.shiftRight(1);
        if (bit + 1 < totalBits)
            power = modMultiply(power, power, modulus);
        if (progress && ((bit & 31u) == 0 || bit + 1 == totalBits))
            progress(quint64(bit + 1), quint64(totalBits));
    }
    *result = std::move(value);
    return true;
}

BigUInt absDifference(const BigUInt &left, const BigUInt &right)
{
    if (left >= right) {
        BigUInt difference = left;
        difference.subtract(right);
        return difference;
    }
    BigUInt difference = right;
    difference.subtract(left);
    return difference;
}

BigUInt positiveDifference(const BigUInt &larger, const BigUInt &smaller)
{
    BigUInt result = larger;
    result.subtract(smaller);
    return result;
}

bool cancelled(const std::atomic_bool *cancel)
{
    return cancel && cancel->load(std::memory_order_relaxed);
}

BigUInt pollardRho(const BigUInt &n, quint64 *work,
                   const std::atomic_bool *cancel,
                   const ProgressCallback &progress, QString *error)
{
    if (n.modSmall(2) == 0)
        return BigUInt(2);
    for (quint32 constant = 1; constant < 100; ++constant) {
        BigUInt c(constant);
        BigUInt y(2);
        BigUInt r(1);
        BigUInt q(1);
        BigUInt g(1);
        BigUInt x;
        BigUInt ys;
        quint64 steps = 0;
        while (g == BigUInt(1) && steps < 4000000) {
            x = y;
            q = BigUInt(1);
            quint64 rValue = 0;
            if (!r.toU64(&rValue))
                return {};
            for (quint64 i = 0; i < rValue; ++i) {
                y = modAdd(modMultiply(y, y, n), c, n);
                if ((++steps & 1023u) == 0) {
                    if (cancelled(cancel)) {
                        if (error)
                            *error = QStringLiteral("Operation cancelled.");
                        return {};
                    }
                    if (progress)
                        progress(*work + steps, 0);
                }
            }
            quint64 k = 0;
            const quint64 blockSize = 128;
            while (k < rValue && g == BigUInt(1)) {
                ys = y;
                const quint64 limit = qMin(blockSize, rValue - k);
                for (quint64 i = 0; i < limit; ++i) {
                    y = modAdd(modMultiply(y, y, n), c, n);
                    q = modMultiply(q, absDifference(x, y), n);
                    if ((++steps & 1023u) == 0 && cancelled(cancel)) {
                        if (error)
                            *error = QStringLiteral("Operation cancelled.");
                        return {};
                    }
                }
                g = BigUInt::gcd(q, n);
                k += limit;
            }
            r.mulSmall(2);
        }
        if (g == n) {
            do {
                ys = modAdd(modMultiply(ys, ys, n), c, n);
                g = BigUInt::gcd(absDifference(x, ys), n);
                ++steps;
                if (cancelled(cancel)) {
                    if (error)
                        *error = QStringLiteral("Operation cancelled.");
                    return {};
                }
            } while (g == BigUInt(1) && steps < 4000000);
        }
        *work += steps;
        if (progress)
            progress(*work, 0);
        if (g > BigUInt(1) && g < n)
            return g;
        if (cancelled(cancel)) {
            if (error)
                *error = QStringLiteral("Operation cancelled.");
            return {};
        }
    }
    if (error)
        *error = QStringLiteral("Factorization did not converge.");
    return {};
}

} // namespace

bool powMod(const BigUInt &base, const BigUInt &exponent,
            const BigUInt &modulus, BigUInt *result,
            const std::atomic_bool *cancel,
            const ProgressCallback &progress)
{
    return powModImpl(base, exponent, modulus, result, cancel, progress);
}

PrimalityResult isPrime(const BigUInt &value,
                        const std::atomic_bool *cancel)
{
    if (value < BigUInt(2))
        return {};
    static const quint32 smallPrimes[] = {
        2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37
    };
    for (quint32 prime : smallPrimes) {
        if (value == BigUInt(prime))
            return {true, false};
        if (value.modSmall(prime) == 0)
            return {};
    }

    BigUInt d = value;
    d.subtract(BigUInt(1));
    std::size_t powersOfTwo = 0;
    while (d.isEven()) {
        d.shiftRight(1);
        ++powersOfTwo;
    }

    const quint64 witnesses[] = {
        2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41,
        43, 47, 53, 59, 61, 67, 71, 73, 79, 83, 89, 97, 101
    };
    const BigUInt nMinusOne = positiveDifference(value, BigUInt(1));
    for (std::size_t index = 0;
         index < sizeof(witnesses) / sizeof(witnesses[0]); ++index) {
        if (cancelled(cancel))
            return {};
        BigUInt base(witnesses[index]);
        base = mod(base, value);
        if (base.isZero())
            continue;
        BigUInt x;
        if (!powMod(base, d, value, &x, cancel))
            return {};
        if (x == BigUInt(1) || x == nMinusOne)
            continue;
        bool probablyComposite = true;
        for (std::size_t r = 1; r < powersOfTwo; ++r) {
            x = modMultiply(x, x, value);
            if (x == nMinusOne) {
                probablyComposite = false;
                break;
            }
        }
        if (probablyComposite)
            return {};
    }

    const BigUInt deterministicLimit =
        BigUInt::fromDecimal(QStringLiteral("3317044064679887385961981"));
    return {true, value > deterministicLimit};
}

bool factorize(const BigUInt &value, Factors *factors,
               const std::atomic_bool *cancel,
               const ProgressCallback &progress, QString *error)
{
    if (!factors)
    {
        if (error)
            *error = QStringLiteral("Missing factor result storage.");
        return false;
    }
    if (value.isZero())
    {
        if (error)
            *error = QStringLiteral("Zero has no finite factorization.");
        return false;
    }
    std::vector<BigUInt> raw;
    quint64 work = 0;
    BigUInt remaining = value;
    for (quint32 candidate = 2; candidate <= 1000; ++candidate) {
        bool primeCandidate = true;
        for (quint32 divisor = 2;
             divisor * divisor <= candidate; ++divisor) {
            if (candidate % divisor == 0) {
                primeCandidate = false;
                break;
            }
        }
        if (!primeCandidate)
            continue;
        while (remaining.modSmall(candidate) == 0) {
            if (cancelled(cancel)) {
                if (error)
                    *error = QStringLiteral("Operation cancelled.");
                return false;
            }
            raw.emplace_back(candidate);
            remaining.divModSmall(candidate);
        }
        if (remaining == BigUInt(1))
            break;
    }

    std::vector<BigUInt> pending;
    if (remaining != BigUInt(1))
        pending.push_back(std::move(remaining));
    while (!pending.empty()) {
        if (cancelled(cancel)) {
            if (error)
                *error = QStringLiteral("Operation cancelled.");
            return false;
        }
        BigUInt current = std::move(pending.back());
        pending.pop_back();
        const PrimalityResult prime = isPrime(current, cancel);
        if (cancelled(cancel)) {
            if (error)
                *error = QStringLiteral("Operation cancelled.");
            return false;
        }
        if (prime.prime) {
            raw.push_back(std::move(current));
            continue;
        }
        const BigUInt divisor =
            pollardRho(current, &work, cancel, progress, error);
        if (divisor.isZero())
            return false;
        BigUInt quotient;
        const BigUInt remainder = current.divMod(divisor, &quotient);
        if (!remainder.isZero()) {
            if (error)
                *error = QStringLiteral("Pollard rho returned a non-factor.");
            return false;
        }
        pending.push_back(divisor);
        pending.push_back(std::move(quotient));
    }
    std::sort(raw.begin(), raw.end());
    factors->clear();
    for (const BigUInt &factor : raw) {
        if (factors->empty() || factors->back().first != factor)
            factors->emplace_back(factor, 1);
        else
            ++factors->back().second;
    }
    if (error)
        error->clear();
    return true;
}

BigUInt lcm(const BigUInt &left, const BigUInt &right)
{
    if (left.isZero() || right.isZero())
        return {};
    BigUInt quotient;
    left.divMod(BigUInt::gcd(left, right), &quotient);
    quotient.multiply(right);
    return quotient;
}

BigUInt totient(const BigUInt &value, const std::atomic_bool *cancel)
{
    if (value.isZero())
        return {};
    Factors factors;
    if (!factorize(value, &factors, cancel))
        return {};
    BigUInt result = value;
    for (const auto &factor : factors) {
        BigUInt quotient;
        result.divMod(factor.first, &quotient);
        quotient.multiply(positiveDifference(factor.first, BigUInt(1)));
        result = std::move(quotient);
    }
    return result;
}

BigUInt divisorCount(const Factors &factors)
{
    BigUInt result(1);
    for (const auto &factor : factors)
        result.mulSmall(factor.second + 1);
    return result;
}

BigUInt divisorSum(const Factors &factors)
{
    BigUInt result(1);
    for (const auto &factor : factors) {
        BigUInt power(1);
        BigUInt sum(1);
        for (unsigned i = 0; i < factor.second; ++i) {
            power.multiply(factor.first);
            sum.add(power);
        }
        result.multiply(sum);
    }
    return result;
}

bool modInverse(const BigInt &value, const BigInt &modulus, BigInt *inverse)
{
    if (!inverse || modulus.isNegative() || modulus <= BigInt(1))
        return false;
    BigInt oldR = modulus;
    BigInt r = value;
    BigInt quotient;
    BigInt remainder;
    if (!r.divideFloor(modulus, &quotient, &remainder))
        return false;
    r = std::move(remainder);
    BigInt oldT;
    BigInt t(1);
    while (!r.isZero()) {
        if (!oldR.divideFloor(r, &quotient, &remainder))
            return false;
        BigInt nextT = oldT - quotient * t;
        oldT = std::move(t);
        t = std::move(nextT);
        oldR = std::move(r);
        r = std::move(remainder);
    }
    if (oldR != BigInt(1))
        return false;
    BigInt normalized;
    if (!oldT.divideFloor(modulus, &quotient, &normalized))
        return false;
    *inverse = std::move(normalized);
    return true;
}

int jacobi(const BigInt &value, const BigUInt &oddModulus)
{
    if (oddModulus.isZero() || oddModulus.isEven())
        return 0;
    int sign = 1;
    BigUInt n = oddModulus;
    BigInt a = value;
    if (a.isNegative() && n.modSmall(4) == 3)
        sign = -sign;
    BigUInt magnitude = a.magnitude();
    magnitude = mod(magnitude, n);
    while (!magnitude.isZero()) {
        while (magnitude.isEven()) {
            magnitude.shiftRight(1);
            const quint32 residue = n.modSmall(8);
            if (residue == 3 || residue == 5)
                sign = -sign;
        }
        std::swap(magnitude, n);
        if (magnitude.modSmall(4) == 3 && n.modSmall(4) == 3)
            sign = -sign;
        magnitude = mod(magnitude, n);
    }
    return n == BigUInt(1) ? sign : 0;
}

bool multiplicativeOrder(const BigUInt &value, const BigUInt &modulus,
                         BigUInt *order, const std::atomic_bool *cancel)
{
    if (!order || modulus <= BigUInt(1)
        || BigUInt::gcd(value, modulus) != BigUInt(1))
        return false;
    const BigUInt phi = totient(modulus, cancel);
    Factors factors;
    if (phi.isZero() || !factorize(phi, &factors, cancel))
        return false;
    BigUInt current = phi;
    for (const auto &factor : factors) {
        while (true) {
            if (cancelled(cancel))
                return false;
            BigUInt quotient;
            const BigUInt remainder =
                current.divMod(factor.first, &quotient);
            if (!remainder.isZero())
                break;
            bool ok = false;
            const BigUInt result = BigUInt::powMod(
                value, quotient, modulus, &ok);
            if (!ok || result != BigUInt(1))
                break;
            current = std::move(quotient);
        }
    }
    *order = std::move(current);
    return true;
}

} // namespace NumberTheory
