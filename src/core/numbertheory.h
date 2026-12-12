#pragma once

#include "bigint.h"

#include <QString>

#include <atomic>
#include <functional>
#include <utility>
#include <vector>

namespace NumberTheory {

using Factors = std::vector<std::pair<BigUInt, unsigned>>;
using ProgressCallback = std::function<void(quint64, quint64)>;

struct PrimalityResult {
    bool prime = false;
    bool probable = false;
};

PrimalityResult isPrime(const BigUInt &value,
                        const std::atomic_bool *cancel = nullptr);
bool powMod(const BigUInt &base, const BigUInt &exponent,
            const BigUInt &modulus, BigUInt *result,
            const std::atomic_bool *cancel = nullptr,
            const ProgressCallback &progress = {});
bool factorize(const BigUInt &value, Factors *factors,
               const std::atomic_bool *cancel = nullptr,
               const ProgressCallback &progress = {},
               QString *error = nullptr);
BigUInt lcm(const BigUInt &left, const BigUInt &right);
BigUInt totient(const BigUInt &value,
                const std::atomic_bool *cancel = nullptr);
BigUInt divisorCount(const Factors &factors);
BigUInt divisorSum(const Factors &factors);
bool modInverse(const BigInt &value, const BigInt &modulus,
                BigInt *inverse);
int jacobi(const BigInt &value, const BigUInt &oddModulus);
bool multiplicativeOrder(const BigUInt &value, const BigUInt &modulus,
                         BigUInt *order,
                         const std::atomic_bool *cancel = nullptr);

} // namespace NumberTheory
