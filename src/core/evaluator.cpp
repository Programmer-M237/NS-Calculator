#include "evaluator.h"

#include "numbertheory.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <QStringList>
#include <vector>

namespace {

Value exactInteger(const BigInt &integer)
{
    return Value(Rational(integer));
}

Value exactUnsigned(const BigUInt &integer)
{
    return exactInteger(BigInt(false, integer));
}

BigUInt unsignedDifference(const BigUInt &larger, const BigUInt &smaller)
{
    BigUInt result = larger;
    result.subtract(smaller);
    return result;
}

bool exactIntegerValue(const Value &value, BigInt *integer)
{
    if (!value.isExact() || !value.exactValue().isInteger())
        return false;
    if (integer)
        *integer = value.exactValue().numerator();
    return true;
}

bool unsignedArgument(const Value &value, quint64 *output)
{
    BigInt integer;
    return exactIntegerValue(value, &integer) && !integer.isNegative()
           && integer.magnitude().toU64(output);
}

Value exactRational(const BigInt &numerator, const BigUInt &denominator)
{
    Rational result;
    if (!Rational::make(numerator, denominator, &result))
        return Value::error(QStringLiteral("Result is too large."));
    return Value(std::move(result));
}

Value numericError(const QString &message)
{
    return Value::error(message);
}

bool asDouble(const Value &value, double *number)
{
    bool ok = false;
    const double converted = value.toDouble(&ok);
    if (ok && std::isfinite(converted) && number)
        *number = converted;
    return ok && std::isfinite(converted);
}

bool cancelled(const std::atomic_bool *cancel)
{
    return cancel && cancel->load(std::memory_order_relaxed);
}

BigUInt factorial(quint32 n, const std::atomic_bool *cancel,
                  const EvaluationProgressCallback &progress, bool *ok)
{
    BigUInt result(1);
    for (quint32 i = 2; i <= n; ++i) {
        if ((i & 255u) == 0 && cancelled(cancel)) {
            if (ok)
                *ok = false;
            return {};
        }
        result.mulSmall(i);
        if (progress && ((i & 255u) == 0 || i == n))
            progress({i, n});
    }
    if (ok)
        *ok = true;
    return result;
}

bool factorialValue(const Value &value, quint32 limit,
                    const std::atomic_bool *cancel,
                    const EvaluationProgressCallback &progress,
                    Value *result)
{
    BigInt integer;
    if (!exactIntegerValue(value, &integer)) {
        double input = 0;
        if (!asDouble(value, &input))
            return false;
        if (input < 0.0 && std::floor(input) == input)
            return false;
        const double gamma = std::tgamma(input + 1.0);
        if (!std::isfinite(gamma))
            return false;
        *result = Value::approximate(gamma);
        return true;
    }
    if (integer.isNegative())
        return false;
    quint64 n = 0;
    if (!integer.magnitude().toU64(&n) || n > limit)
        return false;
    bool ok = false;
    BigUInt valueResult = factorial(quint32(n), cancel, progress, &ok);
    if (!ok)
        return false;
    *result = exactUnsigned(valueResult);
    return true;
}

bool binomial(quint32 n, quint32 k, const std::atomic_bool *cancel,
              const EvaluationProgressCallback &progress, BigUInt *result)
{
    if (!result || k > n)
        return false;
    k = qMin(k, n - k);
    BigUInt value(1);
    for (quint32 i = 1; i <= k; ++i) {
        if ((i & 255u) == 0 && cancelled(cancel))
            return false;
        value.mulSmall(n - k + i);
        if (value.divModSmall(i) != 0)
            return false;
        if (progress && ((i & 255u) == 0 || i == k))
            progress({i, k});
    }
    *result = std::move(value);
    return true;
}

std::pair<BigUInt, BigUInt> fibonacciPair(quint32 n)
{
    BigUInt a(0);
    BigUInt b(1);
    if (n == 0)
        return {a, b};
    const std::size_t topBit = BigUInt(n).bitLength() - 1;
    for (std::size_t offset = topBit + 1; offset-- > 0;) {
        BigUInt twiceB = b;
        twiceB.mulSmall(2);
        BigUInt c = a * unsignedDifference(twiceB, a);
        BigUInt d = a * a + b * b;
        if (((n >> offset) & 1u) == 0) {
            a = std::move(c);
            b = std::move(d);
        } else {
            a = std::move(d);
            b = a + c;
        }
    }
    return {a, b};
}

Value inverseTrig(const Value &input, const QString &name, AngleUnit unit)
{
    Value degrees;
    if (name == QStringLiteral("asin"))
        degrees = Value::asinDegrees(input);
    else if (name == QStringLiteral("acos"))
        degrees = Value::acosDegrees(input);
    else
        degrees = Value::atanDegrees(input);
    if (!degrees.isExact())
        return unit == AngleUnit::Degrees
            ? degrees
            : Value::approximate(
                  degrees.approximateValue()
                  * (unit == AngleUnit::Radians
                         ? std::acos(-1.0) / 180.0 : 10.0 / 9.0));

    Rational coefficient;
    if (unit == AngleUnit::Radians) {
        if (!Rational::divide(degrees.exactValue(),
                              Rational(BigInt(180)), &coefficient))
            return numericError(QStringLiteral("Angle conversion failed."));
        return Value::piMultiple(coefficient);
    }
    if (unit == AngleUnit::Gradians) {
        if (!Rational::multiply(degrees.exactValue(),
                                Rational(BigInt(10), BigUInt(9)),
                                &coefficient))
            return numericError(QStringLiteral("Angle conversion failed."));
        return Value(std::move(coefficient));
    }
    return degrees;
}

Value angleFunction(const Value &input, const QString &name, AngleUnit unit)
{
    if (unit == AngleUnit::Degrees) {
        if (name == QStringLiteral("sin"))
            return Value::sinDegrees(input);
        if (name == QStringLiteral("cos"))
            return Value::cosDegrees(input);
        return Value::tanDegrees(input);
    }
    if (unit == AngleUnit::Radians) {
        if (name == QStringLiteral("sin"))
            return Value::sinRadians(input);
        if (name == QStringLiteral("cos"))
            return Value::cosRadians(input);
        return Value::tanRadians(input);
    }
    if (name == QStringLiteral("sin"))
        return Value::sinGradians(input);
    if (name == QStringLiteral("cos"))
        return Value::cosGradians(input);
    return Value::tanGradians(input);
}

Value rootValue(const Value &degreeValue, const Value &radicand)
{
    BigInt degree;
    if (!exactIntegerValue(degreeValue, &degree) || degree.isZero())
        return numericError(QStringLiteral("Root degree must be a non-zero integer."));
    Rational exponent;
    if (!Rational::make(BigInt(1), degree.magnitude(), &exponent))
        return numericError(QStringLiteral("Invalid root degree."));
    if (degree.isNegative())
        exponent = Rational(BigInt(-1)) / exponent;
    return Value::pow(radicand, Value(std::move(exponent)));
}

double logGammaApprox(double value)
{
    static const double coefficients[] = {
        676.5203681218851, -1259.1392167224028, 771.32342877765313,
        -176.61502916214059, 12.507343278686905, -0.13857109526572012,
        9.9843695780195716e-6, 1.5056327351493116e-7
    };
    if (value < 0.5) {
        return std::log(std::acos(-1.0))
               - std::log(std::abs(std::sin(std::acos(-1.0) * value)))
               - logGammaApprox(1.0 - value);
    }
    value -= 1.0;
    double x = 0.99999999999980993;
    for (int i = 0; i < 8; ++i)
        x += coefficients[i] / (value + i + 1.0);
    const double t = value + 7.5;
    return 0.9189385332046727 + (value + 0.5) * std::log(t) - t
           + std::log(x);
}

class Evaluation {
public:
    Evaluation(const EvaluationContext &context,
               const std::atomic_bool *cancel,
               EvaluationProgressCallback progress)
        : m_context(context)
        , m_cancel(cancel)
        , m_progress(std::move(progress))
        , m_random(context.settings.randomSeed)
    {
    }

    EvaluationResult run(const std::shared_ptr<ExpressionNode> &root)
    {
        EvaluationResult result;
        result.value = evaluateNode(root);
        if (result.value.isError()) {
            result.error = result.value.errorMessage();
            result.errorPosition = m_errorPosition >= 0
                ? m_errorPosition : root ? root->position : -1;
            return result;
        }
        result.success = true;
        if (root && root->kind == ExpressionNodeKind::Binary
            && root->text == QStringLiteral("div"))
            result.remainder = m_remainder;
        result.notedZeroToZero = m_zeroToZero;
        result.details = m_details;
        return result;
    }

private:
    Value fail(const QString &message, int position)
    {
        if (m_errorPosition < 0)
            m_errorPosition = position;
        return numericError(message);
    }

    Value located(Value value, int position)
    {
        if (value.isError() && m_errorPosition < 0)
            m_errorPosition = position;
        return value;
    }

    Value evaluateNode(const std::shared_ptr<ExpressionNode> &node)
    {
        if (!node)
            return fail(QStringLiteral("Invalid expression."), -1);
        if (cancelled(m_cancel))
            return fail(QStringLiteral("Operation cancelled."), node->position);
        switch (node->kind) {
        case ExpressionNodeKind::Literal:
            return node->literal;
        case ExpressionNodeKind::Constant:
            return located(constant(node->text, node->position),
                           node->position);
        case ExpressionNodeKind::Variable:
            return located(variable(node->text, node->position),
                           node->position);
        case ExpressionNodeKind::Unary: {
            const Value operand = evaluateNode(node->children.at(0));
            if (operand.isError())
                return operand;
            if (node->text == QStringLiteral("+"))
                return operand;
            if (node->text == QStringLiteral("-"))
                return located(
                    Value::multiply(operand, exactInteger(BigInt(-1))),
                    node->position);
            return located(postfix(node->text, operand, node->position),
                           node->position);
        }
        case ExpressionNodeKind::Binary: {
            const Value left = evaluateNode(node->children.at(0));
            if (left.isError())
                return left;
            const Value right = evaluateNode(node->children.at(1));
            if (right.isError())
                return right;
            return located(binary(node->text, left, right, node->position),
                           node->position);
        }
        case ExpressionNodeKind::Function: {
            QVector<Value> arguments;
            arguments.reserve(node->children.size());
            for (const auto &child : node->children) {
                Value argument = evaluateNode(child);
                if (argument.isError())
                    return argument;
                arguments.append(std::move(argument));
            }
            return located(function(node->text, arguments, node->position),
                           node->position);
        }
        }
        return fail(QStringLiteral("Invalid expression node."), node->position);
    }

    Value constant(const QString &name, int position)
    {
        if (name == QStringLiteral("pi"))
            return Value::piMultiple(Rational(BigInt(1)));
        if (name == QStringLiteral("tau"))
            return Value::piMultiple(Rational(BigInt(2)));
        if (name == QStringLiteral("e"))
            return Value::approximate(std::exp(1.0));
        if (name == QStringLiteral("phi"))
            return Value::approximate((1.0 + std::sqrt(5.0)) / 2.0);
        if (name == QStringLiteral("sqrt2"))
            return Value::approximate(std::sqrt(2.0));
        return fail(QStringLiteral("Unknown constant '%1'.").arg(name),
                    position);
    }

    Value variable(const QString &name, int position)
    {
        if (name == QStringLiteral("ans"))
            return m_context.ans;
        if (name == QStringLiteral("preans"))
            return m_context.preAns;
        if (name == QStringLiteral("m"))
            return m_context.memory;
        const auto it = m_context.variables.constFind(name);
        if (it != m_context.variables.cend())
            return it.value();
        return fail(QStringLiteral("Variable '%1' has no stored value.")
                        .arg(name), position);
    }

    Value binary(const QString &operation, const Value &left,
                 const Value &right, int position)
    {
        if (operation == QStringLiteral("+"))
            return Value::add(left, right);
        if (operation == QStringLiteral("-"))
            return Value::subtract(left, right);
        if (operation == QStringLiteral("*") || operation == QStringLiteral("x")
            || operation == QStringLiteral("×"))
            return Value::multiply(left, right);
        if (operation == QStringLiteral("/"))
            return Value::divide(left, right);
        if (operation == QStringLiteral("^")) {
            BigInt exponent;
            if (exactIntegerValue(right, &exponent)
                && exponent.magnitude() > BigUInt(100000))
                return fail(QStringLiteral("Exponent is too large."), position);
            if (left.isExact() && right.isExact() && right.exactValue().isZero()
                && left.exactValue().isZero())
                m_zeroToZero = true;
            return integerPower(left, right, position);
        }
        if (operation == QStringLiteral("mod")
            || operation == QStringLiteral("rem")
            || operation == QStringLiteral("div")) {
            BigInt a;
            BigInt b;
            if (!exactIntegerValue(left, &a) || !exactIntegerValue(right, &b))
                return fail(QStringLiteral("Division operators require integers."),
                            position);
            if (b.isZero())
                return fail(QStringLiteral("Cannot divide by zero."), position);
            BigInt quotient;
            BigInt remainder;
            const bool floor = operation != QStringLiteral("rem");
            const bool ok = floor
                ? a.divideFloor(b, &quotient, &remainder)
                : a.divideTrunc(b, &quotient, &remainder);
            if (!ok)
                return fail(QStringLiteral("Cannot divide by zero."), position);
            if (operation == QStringLiteral("div")) {
                m_remainder = exactInteger(remainder);
                return exactInteger(quotient);
            }
            return exactInteger(remainder);
        }
        if (operation == QStringLiteral("and")
            || operation == QStringLiteral("or")
            || operation == QStringLiteral("xor")
            || operation == QStringLiteral("shl")
            || operation == QStringLiteral("shr")) {
            BigInt a;
            BigInt b;
            if (!exactIntegerValue(left, &a) || !exactIntegerValue(right, &b)
                || a.isNegative() || b.isNegative())
                return fail(QStringLiteral("Bitwise operations require non-negative integers."),
                            position);
            BigUInt result;
            if (operation == QStringLiteral("and"))
                result = a.magnitude().bitAnd(b.magnitude());
            else if (operation == QStringLiteral("or"))
                result = a.magnitude().bitOr(b.magnitude());
            else if (operation == QStringLiteral("xor"))
                result = a.magnitude().bitXor(b.magnitude());
            else {
                quint64 bits = 0;
                if (!b.magnitude().toU64(&bits) || bits > 10000000)
                    return fail(QStringLiteral("Shift count is too large."),
                                position);
                result = a.magnitude();
                if (operation == QStringLiteral("shl"))
                    result.shiftLeft(std::size_t(bits));
                else
                    result.shiftRight(std::size_t(bits));
            }
            return exactUnsigned(result);
        }
        if (operation == QStringLiteral("=")
            || operation == QStringLiteral("==")
            || operation == QStringLiteral("!=")
            || operation == QStringLiteral("<")
            || operation == QStringLiteral("<=")
            || operation == QStringLiteral(">")
            || operation == QStringLiteral(">=")) {
            double a = 0;
            double b = 0;
            bool comparison = false;
            if (left.isExact() && right.isExact()) {
                const Rational &x = left.exactValue();
                const Rational &y = right.exactValue();
                if (operation == QStringLiteral("=")
                    || operation == QStringLiteral("=="))
                    comparison = x == y;
                else if (operation == QStringLiteral("!="))
                    comparison = x != y;
                else if (operation == QStringLiteral("<"))
                    comparison = x < y;
                else if (operation == QStringLiteral("<="))
                    comparison = x <= y;
                else if (operation == QStringLiteral(">"))
                    comparison = x > y;
                else
                    comparison = x >= y;
            } else {
                if (!asDouble(left, &a) || !asDouble(right, &b))
                    return fail(QStringLiteral("Values cannot be compared."),
                                position);
                if (operation == QStringLiteral("=")
                    || operation == QStringLiteral("=="))
                    comparison = a == b;
                else if (operation == QStringLiteral("!="))
                    comparison = a != b;
                else if (operation == QStringLiteral("<"))
                    comparison = a < b;
                else if (operation == QStringLiteral("<="))
                    comparison = a <= b;
                else if (operation == QStringLiteral(">"))
                    comparison = a > b;
                else
                    comparison = a >= b;
            }
            return exactInteger(BigInt(comparison ? 1 : 0));
        }
        return fail(QStringLiteral("Unknown operator '%1'.").arg(operation),
                    position);
    }

    Value postfix(const QString &operation, const Value &value, int position)
    {
        if (operation == QStringLiteral("%")) {
            return Value::divide(value, exactInteger(BigInt(100)));
        }
        if (operation == QStringLiteral("²")
            || operation == QStringLiteral("square"))
            return Value::multiply(value, value);
        if (operation == QStringLiteral("³")
            || operation == QStringLiteral("cube"))
            return Value::multiply(Value::multiply(value, value), value);
        if (operation == QStringLiteral("!")) {
            Value result;
            if (!factorialValue(value, m_context.settings.factorialLimit,
                                m_cancel, m_progress, &result)) {
                if (cancelled(m_cancel))
                    return fail(QStringLiteral("Operation cancelled."),
                                position);
                return fail(QStringLiteral("Factorial requires a non-negative integer within the limit."),
                            position);
            }
            return result;
        }
        if (operation == QStringLiteral("!!")) {
            BigInt n;
            quint64 count = 0;
            if (!exactIntegerValue(value, &n) || n.isNegative()
                || !n.magnitude().toU64(&count)
                || count > m_context.settings.factorialLimit)
                return fail(QStringLiteral("Double factorial requires a non-negative integer within the limit."),
                            position);
            BigUInt result(1);
            for (quint64 i = count; i > 1; i -= 2) {
                if (cancelled(m_cancel))
                    return fail(QStringLiteral("Operation cancelled."),
                                position);
                result.mulSmall(quint32(i));
                if (m_progress && (i & 255u) == 0)
                    m_progress({count - i, count});
            }
            return exactUnsigned(result);
        }
        return fail(QStringLiteral("Unknown postfix operator '%1'.")
                        .arg(operation), position);
    }

    Value integerPower(const Value &base, const Value &exponent, int position)
    {
        BigInt signedExponent;
        if (!base.isExact() || !exactIntegerValue(exponent, &signedExponent))
            return Value::pow(base, exponent);
        const bool negativeExponent = signedExponent.isNegative();
        BigUInt remaining = signedExponent.magnitude();
        Rational result(BigInt(1));
        Rational power = base.exactValue();
        const quint64 totalBits = quint64(remaining.bitLength());
        quint64 completed = 0;
        while (!remaining.isZero()) {
            if (cancelled(m_cancel))
                return fail(QStringLiteral("Operation cancelled."), position);
            if (!remaining.isEven()) {
                Rational multiplied;
                QString error;
                if (!Rational::multiply(result, power, &multiplied, &error))
                    return fail(error, position);
                result = std::move(multiplied);
            }
            remaining.shiftRight(1);
            if (!remaining.isZero()) {
                Rational squared;
                QString error;
                if (!Rational::multiply(power, power, &squared, &error))
                    return fail(error, position);
                power = std::move(squared);
            }
            ++completed;
            if (m_progress)
                m_progress({completed, totalBits});
        }
        if (negativeExponent) {
            Rational reciprocal;
            QString error;
            if (!Rational::divide(Rational(BigInt(1)), result, &reciprocal,
                                  &error))
                return fail(error, position);
            result = std::move(reciprocal);
        }
        return Value(std::move(result));
    }

    bool requireArity(const QString &name, const QVector<Value> &arguments,
                      int minimum, int maximum, int position)
    {
        if (arguments.size() >= minimum && arguments.size() <= maximum)
            return true;
        fail(QStringLiteral("%1 expects %2 argument(s).")
                 .arg(name, minimum == maximum
                                ? QString::number(minimum)
                                : QStringLiteral("%1 to %2")
                                      .arg(minimum).arg(maximum)),
             position);
        return false;
    }

    bool argumentUInt(const QVector<Value> &arguments, int index,
                      quint64 *result, int position)
    {
        if (!unsignedArgument(arguments.at(index), result)) {
            fail(QStringLiteral("Argument %1 must be a non-negative integer.")
                     .arg(index + 1), position);
            return false;
        }
        return true;
    }

    Value function(const QString &name, const QVector<Value> &arguments,
                   int position)
    {
        const int count = arguments.size();
        if (name == QStringLiteral("rand")) {
            if (!requireArity(name, arguments, 0, 0, position))
                return numericError(QStringLiteral("rand expects no arguments."));
            const quint64 bits = m_random() >> 11;
            return Value::approximate(double(bits) / 9007199254740992.0);
        }
        if (name == QStringLiteral("abs") || name == QStringLiteral("negate")
            || name == QStringLiteral("sign")
            || name == QStringLiteral("reciprocal")
            || name == QStringLiteral("square")
            || name == QStringLiteral("cube")
            || name == QStringLiteral("sqrt")
            || name == QStringLiteral("cbrt")
            || name == QStringLiteral("exp")
            || name == QStringLiteral("ln")
            || name == QStringLiteral("log")
            || name == QStringLiteral("log10")
            || name == QStringLiteral("log2")
            || name == QStringLiteral("logcurrent")
            || name == QStringLiteral("log_in_current_base")
            || name == QStringLiteral("bpow")
            || name == QStringLiteral("b^x")
            || name == QStringLiteral("2pow")
            || name == QStringLiteral("2^x")
            || name == QStringLiteral("10pow")
            || name == QStringLiteral("10^x")
            || name == QStringLiteral("sin")
            || name == QStringLiteral("cos")
            || name == QStringLiteral("tan")
            || name == QStringLiteral("asin")
            || name == QStringLiteral("acos")
            || name == QStringLiteral("atan")
            || name == QStringLiteral("sinh")
            || name == QStringLiteral("cosh")
            || name == QStringLiteral("tanh")
            || name == QStringLiteral("asinh")
            || name == QStringLiteral("acosh")
            || name == QStringLiteral("atanh")
            || name == QStringLiteral("floor")
            || name == QStringLiteral("ceil")
            || name == QStringLiteral("round")
            || name == QStringLiteral("trunc")
            || name == QStringLiteral("frac")
            || name == QStringLiteral("int")
            || name == QStringLiteral("gamma")
            || name == QStringLiteral("deg2rad")
            || name == QStringLiteral("rad2deg")
            || name == QStringLiteral("tofraction")) {
            if (!requireArity(name, arguments, 1, 1, position))
                return numericError(QStringLiteral("Wrong function arity."));
            return unaryFunction(name, arguments.at(0), position);
        }
        if (name == QStringLiteral("nroot")         || name == QStringLiteral("logb")
            || name == QStringLiteral("atan2")
            || name == QStringLiteral("randint")
            || name == QStringLiteral("powmod")
            || name == QStringLiteral("modinv")
            || name == QStringLiteral("npr") || name == QStringLiteral("ncr")
            || name == QStringLiteral("stirling2")
            || name == QStringLiteral("countdigit")
            || name == QStringLiteral("countofdigit")
            || name == QStringLiteral("shiftleftdigits")
            || name == QStringLiteral("shiftrightdigits")
            || name == QStringLiteral("not")) {
            if (!requireArity(name, arguments, 2, 3, position))
                return numericError(QStringLiteral("Wrong function arity."));
            if (name == QStringLiteral("powmod") && count != 3)
                return fail(QStringLiteral("powmod expects 3 arguments."),
                            position);
            if ((name == QStringLiteral("nroot")
                 || name == QStringLiteral("logb")
                 || name == QStringLiteral("atan2")
                 || name == QStringLiteral("randint")
                 || name == QStringLiteral("modinv")
                 || name == QStringLiteral("npr")
                 || name == QStringLiteral("ncr")
                 || name == QStringLiteral("stirling2")
                 || name == QStringLiteral("countdigit")
                 || name == QStringLiteral("countofdigit")
                 || name == QStringLiteral("shiftleftdigits")
                 || name == QStringLiteral("shiftrightdigits"))
                && count != 2)
                return fail(QStringLiteral("%1 expects 2 arguments.")
                                .arg(name), position);
            if (name == QStringLiteral("not") && count != 2)
                return fail(QStringLiteral("not(value, width) requires two arguments."),
                            position);
            return binaryFunction(name, arguments, position);
        }
        return variadicFunction(name, arguments, position);
    }

    Value unaryFunction(const QString &name, const Value &value, int position)
    {
        if (name == QStringLiteral("negate"))
            return Value::multiply(value, exactInteger(BigInt(-1)));
        if (name == QStringLiteral("abs")) {
            if (value.isExact())
                return Value(Rational(value.exactValue().numerator().abs(),
                                      value.exactValue().denominator()));
            double number = 0;
            return asDouble(value, &number)
                ? Value::approximate(std::abs(number))
                : fail(QStringLiteral("Value is outside the double range."),
                       position);
        }
        if (name == QStringLiteral("sign")) {
            if (value.isExact()) {
                const BigInt &n = value.exactValue().numerator();
                return exactInteger(BigInt(n.isZero() ? 0
                                             : n.isNegative() ? -1 : 1));
            }
            double number = 0;
            return asDouble(value, &number)
                ? Value::approximate(number < 0 ? -1 : number > 0 ? 1 : 0)
                : fail(QStringLiteral("Value is outside the double range."),
                       position);
        }
        if (name == QStringLiteral("reciprocal"))
            return Value::divide(exactInteger(BigInt(1)), value);
        if (name == QStringLiteral("square"))
            return Value::multiply(value, value);
        if (name == QStringLiteral("cube"))
            return Value::multiply(Value::multiply(value, value), value);
        if (name == QStringLiteral("sqrt"))
            return Value::sqrt(value);
        if (name == QStringLiteral("cbrt"))
            return rootValue(exactInteger(BigInt(3)), value);
        if (name == QStringLiteral("exp"))
            return Value::exp(value);
        if (name == QStringLiteral("ln"))
            return Value::ln(value);
        if (name == QStringLiteral("log") || name == QStringLiteral("log10")
            || name == QStringLiteral("logcurrent")
            || name == QStringLiteral("log_in_current_base")
            || name == QStringLiteral("log2")) {
            Value base = name == QStringLiteral("log2")
                ? exactInteger(BigInt(2))
                : name == QStringLiteral("logcurrent")
                          || name == QStringLiteral("log_in_current_base")
                    ? exactInteger(BigInt(m_context.settings.base))
                    : exactInteger(BigInt(10));
            return logarithm(base, value, position);
        }
        if (name == QStringLiteral("bpow") || name == QStringLiteral("b^x")
            || name == QStringLiteral("2pow")
            || name == QStringLiteral("2^x")
            || name == QStringLiteral("10pow")
            || name == QStringLiteral("10^x")) {
            const qint64 base = name == QStringLiteral("2pow")
                                      || name == QStringLiteral("2^x")
                ? 2
                : name == QStringLiteral("10pow")
                              || name == QStringLiteral("10^x")
                    ? 10
                : m_context.settings.base;
            return integerPower(exactInteger(BigInt(base)), value, position);
        }
        if (name == QStringLiteral("sin") || name == QStringLiteral("cos")
            || name == QStringLiteral("tan"))
            return angleFunction(value, name, m_context.settings.angleUnit);
        if (name == QStringLiteral("asin") || name == QStringLiteral("acos")
            || name == QStringLiteral("atan"))
            return inverseTrig(value, name, m_context.settings.angleUnit);
        if (name == QStringLiteral("sinh") || name == QStringLiteral("cosh")
            || name == QStringLiteral("tanh") || name == QStringLiteral("asinh")
            || name == QStringLiteral("acosh")
            || name == QStringLiteral("atanh")) {
            if (value.isExact()) {
                if ((name == QStringLiteral("sinh")
                     || name == QStringLiteral("tanh")
                     || name == QStringLiteral("asinh")
                     || name == QStringLiteral("atanh"))
                    && value.exactValue().isZero())
                    return exactInteger(BigInt(0));
                if (name == QStringLiteral("cosh")
                    && value.exactValue().isZero())
                    return exactInteger(BigInt(1));
                if (name == QStringLiteral("acosh")
                    && value.exactValue() == Rational(BigInt(1)))
                    return exactInteger(BigInt(0));
            }
            double number = 0;
            if (!asDouble(value, &number))
                return fail(QStringLiteral("Value is outside the double range."),
                            position);
            double answer = 0;
            if (name == QStringLiteral("sinh"))
                answer = std::sinh(number);
            else if (name == QStringLiteral("cosh"))
                answer = std::cosh(number);
            else if (name == QStringLiteral("tanh"))
                answer = std::tanh(number);
            else if (name == QStringLiteral("asinh"))
                answer = std::asinh(number);
            else if (name == QStringLiteral("acosh")) {
                if (number < 1.0)
                    return fail(QStringLiteral("Result is not a real number."),
                                position);
                answer = std::acosh(number);
            } else {
                if (std::abs(number) >= 1.0)
                    return fail(QStringLiteral("Result is not a real number."),
                                position);
                answer = std::atanh(number);
            }
            if (!std::isfinite(answer))
                return fail(QStringLiteral("Function result is outside the double range."),
                            position);
            return Value::approximate(answer);
        }
        if (name == QStringLiteral("floor") || name == QStringLiteral("ceil")
            || name == QStringLiteral("round") || name == QStringLiteral("trunc")
            || name == QStringLiteral("int") || name == QStringLiteral("frac")) {
            if (value.isExact()) {
                const Rational &r = value.exactValue();
                if (name == QStringLiteral("floor"))
                    return Value(Rational(r.floor()));
                if (name == QStringLiteral("ceil"))
                    return Value(Rational(r.ceil()));
                if (name == QStringLiteral("round"))
                    return Value(Rational(r.round(
                        m_context.settings.display.roundingMode)));
                if (name == QStringLiteral("trunc")
                    || name == QStringLiteral("int"))
                    return Value(Rational(r.trunc()));
                return Value(r.frac());
            }
            double number = 0;
            if (!asDouble(value, &number))
                return fail(QStringLiteral("Value is outside the double range."),
                            position);
            if (name == QStringLiteral("floor"))
                number = std::floor(number);
            else if (name == QStringLiteral("ceil"))
                number = std::ceil(number);
            else if (name == QStringLiteral("round")) {
                switch (m_context.settings.display.roundingMode) {
                case RoundingMode::HalfUp:
                    number = std::round(number);
                    break;
                case RoundingMode::HalfEven:
                    number = std::nearbyint(number);
                    break;
                case RoundingMode::TowardZero:
                    number = std::trunc(number);
                    break;
                case RoundingMode::Floor:
                    number = std::floor(number);
                    break;
                case RoundingMode::Ceil:
                    number = std::ceil(number);
                    break;
                }
            }
            else if (name == QStringLiteral("trunc")
                     || name == QStringLiteral("int"))
                number = std::trunc(number);
            else
                number -= std::trunc(number);
            return Value::approximate(number);
        }
        if (name == QStringLiteral("gamma")) {
            if (value.isExact() && value.exactValue().isInteger()) {
                const BigInt &integer =
                    value.exactValue().numerator();
                if (integer.isNegative() || integer.isZero())
                    return fail(QStringLiteral("Gamma is undefined at this value."),
                                position);
                BigUInt previous = integer.magnitude();
                previous.subtract(BigUInt(1));
                quint64 n = 0;
                if (!previous.toU64(&n)
                    || n > m_context.settings.factorialLimit)
                    return fail(QStringLiteral("Gamma input exceeds the configured factorial limit."),
                                position);
                bool ok = false;
                const BigUInt answer = factorial(
                    quint32(n), m_cancel, m_progress, &ok);
                if (!ok)
                    return fail(cancelled(m_cancel)
                                    ? QStringLiteral("Operation cancelled.")
                                    : QStringLiteral("Gamma calculation failed."),
                                position);
                return exactUnsigned(answer);
            }
            double number = 0;
            if (!asDouble(value, &number))
                return fail(QStringLiteral("Value is outside the double range."),
                            position);
            const double logGamma = logGammaApprox(number);
            const double answer = std::exp(logGamma);
            if (!std::isfinite(answer))
                return fail(QStringLiteral("Gamma result is outside the double range."),
                            position);
            return Value::approximate(answer);
        }
        if (name == QStringLiteral("deg2rad")) {
            if (value.isExact()) {
                Rational coefficient;
                if (Rational::divide(value.exactValue(),
                                     Rational(BigInt(180)), &coefficient))
                    return Value::piMultiple(coefficient);
            }
            double number = 0;
            return asDouble(value, &number)
                ? Value::approximate(number * std::acos(-1.0) / 180.0)
                : fail(QStringLiteral("Value is outside the double range."),
                       position);
        }
        if (name == QStringLiteral("rad2deg")) {
            if (value.isPiMultiple()) {
                Rational degrees;
                if (Rational::multiply(value.piCoefficient(),
                                       Rational(BigInt(180)), &degrees))
                    return Value(std::move(degrees));
            }
            double number = 0;
            return asDouble(value, &number)
                ? Value::approximate(number * 180.0 / std::acos(-1.0))
                : fail(QStringLiteral("Value is outside the double range."),
                       position);
        }
        if (name == QStringLiteral("tofraction")) {
            if (value.isExact())
                return value;
            double number = 0;
            if (!asDouble(value, &number))
                return fail(QStringLiteral("Value is outside the double range."),
                            position);
            const quint64 maximumDenominator = qMax(
                quint64(1),
                m_context.settings.approximateFractionMaxDenominator);
            bool negative = number < 0;
            long double x = std::abs(static_cast<long double>(number));
            quint64 p0 = 0, q0 = 1, p1 = 1, q1 = 0;
            for (int iteration = 0; iteration < 128; ++iteration) {
                const long double integral = std::floor(x);
                if (integral > static_cast<long double>(
                                   std::numeric_limits<quint64>::max()))
                    break;
                const quint64 a = quint64(integral);
                if (a != 0
                    && (p1 > (std::numeric_limits<quint64>::max() - p0) / a
                        || q1 > (std::numeric_limits<quint64>::max() - q0) / a))
                    break;
                const quint64 p2 = a * p1 + p0;
                const quint64 q2 = a * q1 + q0;
                if (q2 > maximumDenominator)
                    break;
                p0 = p1;
                q0 = q1;
                p1 = p2;
                q1 = q2;
                const long double fraction = x - integral;
                if (fraction < 1e-18L)
                    break;
                x = 1.0L / fraction;
            }
            if (q1 == 0)
                return fail(QStringLiteral("Approximate value is too large to convert to a fraction."),
                            position);
            return exactRational(
                BigInt(negative, BigUInt(p1)), BigUInt(q1));
        }
        return fail(QStringLiteral("Unsupported function '%1'.").arg(name),
                    position);
    }

    Value logarithm(const Value &base, const Value &value, int position)
    {
        if (base.isExact()
            && base.exactValue() == Rational(BigInt(1)))
            return fail(QStringLiteral("Logarithm base must be positive and not 1."),
                        position);
        if (base.isExact() && base.exactValue().isZero())
            return fail(QStringLiteral("Logarithm base must be positive and not 1."),
                        position);
        if (value.isExact()
            && value.exactValue() == Rational(BigInt(1)))
            return exactInteger(BigInt(0));
        double b = 0;
        double x = 0;
        if (!asDouble(base, &b) || !asDouble(value, &x) || b <= 0.0
            || b == 1.0 || x <= 0.0)
            return fail(QStringLiteral("Invalid logarithm base or argument."),
                        position);
        return Value::approximate(std::log(x) / std::log(b));
    }

    Value binaryFunction(const QString &name, const QVector<Value> &arguments,
                         int position)
    {
        const Value &a = arguments.at(0);
        const Value &b = arguments.at(1);
        if (name == QStringLiteral("nroot"))
            return rootValue(a, b);
        if (name == QStringLiteral("logb"))
            return logarithm(a, b, position);
        if (name == QStringLiteral("atan2")) {
            double y = 0, x = 0;
            if (!asDouble(a, &y) || !asDouble(b, &x))
                return fail(QStringLiteral("Value is outside the double range."),
                            position);
            const double radians = std::atan2(y, x);
            if (m_context.settings.angleUnit == AngleUnit::Radians)
                return Value::approximate(radians);
            if (m_context.settings.angleUnit == AngleUnit::Degrees)
                return Value::approximate(radians * 180.0 / std::acos(-1.0));
            return Value::approximate(radians * 200.0 / std::acos(-1.0));
        }
        if (name == QStringLiteral("min") || name == QStringLiteral("max")) {
            double x = 0, y = 0;
            if (!asDouble(a, &x) || !asDouble(b, &y))
                return fail(QStringLiteral("Values cannot be compared."),
                            position);
            if (name == QStringLiteral("min"))
                return x <= y ? a : b;
            return x >= y ? a : b;
        }
        if (name == QStringLiteral("randint")) {
            BigInt low, high;
            if (!exactIntegerValue(a, &low) || !exactIntegerValue(b, &high)
                || high < low)
                return fail(QStringLiteral("randInt requires integer bounds with a <= b."),
                            position);
            BigInt span = high - low;
            BigUInt range = span.magnitude();
            range.addSmall(1);
            const std::size_t bits = range.bitLength();
            BigUInt randomValue;
            do {
                randomValue = BigUInt();
                std::size_t words = (bits + 31) / 32;
                while (words-- > 0) {
                    randomValue.shiftLeft(32);
                    randomValue.addSmall(quint32(m_random()));
                }
                if (bits % 32 != 0)
                    randomValue.shiftRight(32 - bits % 32);
            } while (randomValue >= range && !cancelled(m_cancel));
            if (cancelled(m_cancel))
                return fail(QStringLiteral("Operation cancelled."), position);
            return exactInteger(low + BigInt(false, std::move(randomValue)));
        }
        if (name == QStringLiteral("powmod")) {
            BigInt base, exponent, modulus;
            if (!exactIntegerValue(a, &base)
                || !exactIntegerValue(b, &exponent) || exponent.isNegative()
                || !exactIntegerValue(arguments.at(2), &modulus)
                || modulus.isNegative() || modulus.isZero())
                return fail(QStringLiteral("powmod requires an integer base, non-negative integer exponent, and positive modulus."),
                            position);
            BigUInt normalizedBase = base.magnitude().divMod(
                modulus.magnitude(), nullptr);
            if (base.isNegative() && !normalizedBase.isZero()) {
                BigUInt complement = modulus.magnitude();
                complement.subtract(normalizedBase);
                normalizedBase = std::move(complement);
            }
            BigUInt result;
            const bool ok = NumberTheory::powMod(
                normalizedBase, exponent.magnitude(), modulus.magnitude(),
                &result, m_cancel,
                [this](quint64 done, quint64 total) {
                    if (m_progress)
                        m_progress({done, total});
                });
            return ok ? exactUnsigned(result)
                      : fail(cancelled(m_cancel)
                                 ? QStringLiteral("Operation cancelled.")
                                 : QStringLiteral("Modular exponentiation failed."),
                             position);
        }
        if (name == QStringLiteral("modinv")) {
            BigInt value, modulus;
            if (!exactIntegerValue(a, &value)
                || !exactIntegerValue(b, &modulus))
                return fail(QStringLiteral("modinv requires integers."),
                            position);
            BigInt inverse;
            if (!NumberTheory::modInverse(value, modulus, &inverse))
                return fail(QStringLiteral("Modular inverse does not exist."),
                            position);
            return exactInteger(inverse);
        }
        if (name == QStringLiteral("npr") || name == QStringLiteral("ncr")) {
            quint64 n = 0, k = 0;
            if (!argumentUInt(arguments, 0, &n, position)
                || !argumentUInt(arguments, 1, &k, position)
                || n > m_context.settings.factorialLimit || k > n)
                return fail(QStringLiteral("Invalid combinatorics arguments."),
                            position);
            if (name == QStringLiteral("npr")) {
                BigUInt result(1);
                for (quint64 i = 0; i < k; ++i) {
                    if (cancelled(m_cancel))
                        return fail(QStringLiteral("Operation cancelled."),
                                    position);
                    result.mulSmall(quint32(n - i));
                    if (m_progress && (i & 255u) == 0)
                        m_progress({i, k});
                }
                return exactUnsigned(result);
            }
            BigUInt result;
            if (!binomial(quint32(n), quint32(k), m_cancel, m_progress,
                          &result))
                return fail(cancelled(m_cancel)
                                ? QStringLiteral("Operation cancelled.")
                                : QStringLiteral("Combination failed."),
                            position);
            return exactUnsigned(result);
        }
        if (name == QStringLiteral("stirling2")) {
            quint64 n = 0, k = 0;
            if (!argumentUInt(arguments, 0, &n, position)
                || !argumentUInt(arguments, 1, &k, position)
                || n > m_context.settings.factorialLimit || k > n)
                return fail(QStringLiteral("Invalid Stirling number arguments."),
                            position);
            std::vector<BigUInt> row(std::size_t(k + 1));
            row[0] = BigUInt(1);
            for (quint64 i = 1; i <= n; ++i) {
                const quint64 upper = qMin(i, k);
                for (quint64 j = upper; j > 0; --j) {
                    row[std::size_t(j)].multiply(BigUInt(j));
                    row[std::size_t(j)].add(row[std::size_t(j - 1)]);
                }
                row[0] = {};
                if (cancelled(m_cancel))
                    return fail(QStringLiteral("Operation cancelled."),
                                position);
                if (m_progress && (i & 255u) == 0)
                    m_progress({i, n});
            }
            return exactUnsigned(row[std::size_t(k)]);
        }
        if (name == QStringLiteral("countdigit")
            || name == QStringLiteral("countofdigit")) {
            BigInt value;
            quint64 digit = 0;
            if (!exactIntegerValue(a, &value)
                || !argumentUInt(arguments, 1, &digit, position)
                || digit >= quint64(m_context.settings.base))
                return fail(QStringLiteral("Invalid digit-count arguments."),
                            position);
            const QVector<int> digits =
                value.magnitude().toBaseDigits(quint32(m_context.settings.base));
            quint64 countOfDigit = 0;
            for (int current : digits)
                countOfDigit += quint64(current == int(digit));
            return exactInteger(BigInt(qint64(countOfDigit)));
        }
        if (name == QStringLiteral("shiftleftdigits")
            || name == QStringLiteral("shiftrightdigits")) {
            BigInt integer;
            quint64 places = 0;
            if (!exactIntegerValue(a, &integer)
                || !unsignedArgument(b, &places) || places > 1000000)
                return fail(QStringLiteral("Digit shift requires an integer and a non-negative shift count."),
                            position);
            const BigUInt factor =
                decimalPower(quint32(m_context.settings.base), places,
                             position);
            if (factor.isZero() && places != 0)
                return numericError(QStringLiteral("Operation cancelled."));
            if (name == QStringLiteral("shiftleftdigits")) {
                Rational result;
                if (!Rational::multiply(a.exactValue(),
                                        Rational(BigInt(false, factor)),
                                        &result))
                    return fail(QStringLiteral("Result is too large."),
                                position);
                return Value(std::move(result));
            }
            Rational result;
            if (!Rational::divide(a.exactValue(),
                                  Rational(BigInt(false, factor)), &result))
                return fail(QStringLiteral("Result is too large."), position);
            return Value(std::move(result));
        }
        if (name == QStringLiteral("not")) {
            BigInt value;
            quint64 width = 0;
            if (!exactIntegerValue(a, &value) || value.isNegative()
                || !argumentUInt(arguments, 1, &width, position)
                || width == 0 || width > 10000000
                || value.magnitude().bitLength() > width)
                return fail(QStringLiteral("not requires a non-negative integer fitting the selected bit width."),
                            position);
            BigUInt mask(1);
            mask.shiftLeft(std::size_t(width));
            mask.subtract(BigUInt(1));
            return exactUnsigned(mask.bitXor(value.magnitude()));
        }
        return fail(QStringLiteral("Unsupported function '%1'.").arg(name),
                    position);
    }

    Value variadicFunction(const QString &name, const QVector<Value> &args,
                           int position)
    {
        if (name == QStringLiteral("isprime")
            || name == QStringLiteral("nextprime")
            || name == QStringLiteral("prevprime")
            || name == QStringLiteral("factorize")
            || name == QStringLiteral("totient")
            || name == QStringLiteral("divisorcount")
            || name == QStringLiteral("divisorsum")
            || name == QStringLiteral("isqrt")
            || name == QStringLiteral("digitsum")
            || name == QStringLiteral("digitcount")
            || name == QStringLiteral("digitalroot")
            || name == QStringLiteral("reversedigits")
            || name == QStringLiteral("ispalindrome")
            || name == QStringLiteral("leadingzeros")
            || name == QStringLiteral("trailingzeros")
            || name == QStringLiteral("period")
            || name == QStringLiteral("preperiod")
            || name == QStringLiteral("isterminating")
            || name == QStringLiteral("sortascending")
            || name == QStringLiteral("sortdescending")
            || name == QStringLiteral("popcount")
            || name == QStringLiteral("bitlength")
            || name == QStringLiteral("jacobi")
            || name == QStringLiteral("multiplicativeorder")
            || name == QStringLiteral("order")) {
            const int arity = name == QStringLiteral("jacobi")
                    || name == QStringLiteral("multiplicativeorder")
                    || name == QStringLiteral("order")
                ? 2 : 1;
            if (!requireArity(name, args, arity, arity, position))
                return numericError(QStringLiteral("Wrong function arity."));
            if (arity == 2) {
                if (name == QStringLiteral("jacobi"))
                    return jacobiFunction(args, position);
                return orderFunction(args, position);
            }
            return unaryNumberFunction(name, args.first(), position);
        }
        if (name == QStringLiteral("min") || name == QStringLiteral("max")) {
            if (!requireArity(name, args, 1, 100000, position))
                return numericError(QStringLiteral("Wrong function arity."));
            Value best = args.first();
            for (int i = 1; i < args.size(); ++i) {
                if (best.isExact() && args.at(i).isExact()) {
                    const bool takeCurrent =
                        name == QStringLiteral("min")
                            ? args.at(i).exactValue() < best.exactValue()
                            : args.at(i).exactValue() > best.exactValue();
                    if (takeCurrent)
                        best = args.at(i);
                    continue;
                }
                double current = 0, selected = 0;
                if (!asDouble(args.at(i), &current)
                    || !asDouble(best, &selected))
                    return fail(QStringLiteral("Values cannot be compared."),
                                position);
                if ((name == QStringLiteral("min") && current < selected)
                    || (name == QStringLiteral("max") && current > selected))
                    best = args.at(i);
            }
            return best;
        }
        if (name == QStringLiteral("gcd") || name == QStringLiteral("lcm")) {
            if (!requireArity(name, args, 2, 100000, position))
                return numericError(QStringLiteral("Wrong function arity."));
            BigUInt result;
            for (const Value &argument : args) {
                BigInt integer;
                if (!exactIntegerValue(argument, &integer))
                    return fail(QStringLiteral("%1 requires integer arguments.")
                                    .arg(name), position);
                const BigUInt magnitude = integer.magnitude();
                if (result.isZero())
                    result = magnitude;
                else if (name == QStringLiteral("gcd"))
                    result = BigUInt::gcd(result, magnitude);
                else
                    result = NumberTheory::lcm(result, magnitude);
            }
            return exactUnsigned(result);
        }
        if (name == QStringLiteral("multinomial")) {
            if (!requireArity(name, args, 2, 20000, position))
                return numericError(QStringLiteral("Wrong function arity."));
            quint64 n = 0;
            if (!argumentUInt(args, 0, &n, position)
                || n > m_context.settings.factorialLimit)
                return fail(QStringLiteral("Multinomial total exceeds the limit."),
                            position);
            quint64 totalParts = 0;
            BigUInt result(1);
            quint64 remaining = n;
            for (int i = 1; i < args.size(); ++i) {
                quint64 part = 0;
                if (!argumentUInt(args, i, &part, position)
                    || part > remaining)
                    return fail(QStringLiteral("Multinomial parts must sum to n."),
                                position);
                BigUInt combination;
                if (!binomial(quint32(remaining), quint32(part), m_cancel,
                              m_progress, &combination))
                    return fail(QStringLiteral("Multinomial calculation failed."),
                                position);
                result.multiply(combination);
                remaining -= part;
                totalParts += part;
            }
            if (totalParts != n)
                return fail(QStringLiteral("Multinomial parts must sum to n."),
                            position);
            return exactUnsigned(result);
        }
        if (name == QStringLiteral("derangements")
            || name == QStringLiteral("subfactorial")
            || name == QStringLiteral("catalan")
            || name == QStringLiteral("fibonacci")
            || name == QStringLiteral("fib")
            || name == QStringLiteral("lucas")
            || name == QStringLiteral("bell")) {
            if (!requireArity(name, args, 1, 1, position))
                return numericError(QStringLiteral("Wrong function arity."));
            quint64 n = 0;
            if (!argumentUInt(args, 0, &n, position)
                || n > m_context.settings.factorialLimit)
                return fail(QStringLiteral("Combinatorics input exceeds the configured limit."),
                            position);
            if (name == QStringLiteral("fibonacci")
                || name == QStringLiteral("fib")
                || name == QStringLiteral("lucas")) {
                if (n > std::numeric_limits<quint32>::max() - 1)
                    return fail(QStringLiteral("Index is too large."),
                                position);
                const auto pair = fibonacciPair(quint32(n));
                if (name != QStringLiteral("lucas"))
                    return exactUnsigned(pair.first);
                BigUInt twiceNext = pair.second;
                twiceNext.mulSmall(2);
                twiceNext.subtract(pair.first);
                return exactUnsigned(twiceNext);
            }
            if (name == QStringLiteral("catalan")) {
                BigUInt choose;
                if (!binomial(quint32(2 * n), quint32(n), m_cancel,
                              m_progress, &choose))
                    return fail(QStringLiteral("Catalan number calculation failed."),
                                position);
                const quint32 remainder =
                    choose.divModSmall(quint32(n + 1));
                if (remainder != 0)
                    return fail(QStringLiteral("Catalan number calculation failed."),
                                position);
                return exactUnsigned(choose);
            }
            if (name == QStringLiteral("derangements")
                || name == QStringLiteral("subfactorial")) {
                if (n == 0)
                    return exactInteger(BigInt(1));
                if (n == 1)
                    return exactInteger(BigInt(0));
                BigUInt previousPrevious(1);
                BigUInt previous(0);
                for (quint64 i = 2; i <= n; ++i) {
                    if (cancelled(m_cancel))
                        return fail(QStringLiteral("Operation cancelled."),
                                    position);
                    BigUInt current = previous + previousPrevious;
                    current.mulSmall(quint32(i - 1));
                    previousPrevious = std::move(previous);
                    previous = std::move(current);
                    if (m_progress && (i & 255u) == 0)
                        m_progress({i, n});
                }
                return exactUnsigned(previous);
            }
            std::vector<BigUInt> row(std::size_t(n + 1));
            row[0] = BigUInt(1);
            for (quint64 i = 1; i <= n; ++i) {
                for (quint64 j = i; j > 0; --j) {
                    row[std::size_t(j)].mulSmall(quint32(j));
                    row[std::size_t(j)].add(row[std::size_t(j - 1)]);
                }
                row[0] = {};
                if (cancelled(m_cancel))
                    return fail(QStringLiteral("Operation cancelled."),
                                position);
                if (m_progress && (i & 63u) == 0)
                    m_progress({i, n});
            }
            BigUInt bell(0);
            for (const BigUInt &stirling : row)
                bell.add(stirling);
            return exactUnsigned(bell);
        }
        if (args.isEmpty())
            return fail(QStringLiteral("Function requires arguments."),
                        position);
        if (name == QStringLiteral("atan2") && args.size() == 2) {
            QVector<Value> copy = args;
            return binaryFunction(name, copy, position);
        }
        if (name == QStringLiteral("factorial")) {
            if (!requireArity(name, args, 1, 1, position))
                return numericError(QStringLiteral("Wrong function arity."));
            return postfix(QStringLiteral("!"), args.first(), position);
        }
        if (args.size() == 1)
            return unaryFunction(name, args.first(), position);
        return fail(QStringLiteral("Unknown function '%1'.").arg(name),
                    position);
    }

    Value unaryNumberFunction(const QString &name, const Value &value,
                              int position)
    {
        BigInt integer;
        if (name == QStringLiteral("period")
            || name == QStringLiteral("preperiod")
            || name == QStringLiteral("isterminating")) {
            if (!value.isExact())
                return fail(QStringLiteral("%1 requires an exact rational.")
                                .arg(name), position);
            const FractionInfo info = BaseCodec::fractionInfo(
                value.exactValue(), m_context.settings.base,
                m_context.settings.display.maxRepeatingSearch, m_cancel,
                [this](quint64 done, quint64 total) {
                    if (m_progress)
                        m_progress({done, total});
                });
            if (cancelled(m_cancel))
                return fail(QStringLiteral("Operation cancelled."),
                            position);
            if (name == QStringLiteral("isterminating"))
                return exactInteger(BigInt(info.terminating ? 1 : 0));
            if (!info.cycleFound && !info.terminating)
                return fail(QStringLiteral("Repeating period exceeds the configured search limit."),
                            position);
            return exactInteger(BigInt(name == QStringLiteral("period")
                                           ? info.period : info.preperiod));
        }
        if (!exactIntegerValue(value, &integer))
            return fail(QStringLiteral("%1 requires an integer.")
                            .arg(name), position);

        if (name == QStringLiteral("isprime")) {
            if (integer.isNegative())
                return exactInteger(BigInt(0));
            const NumberTheory::PrimalityResult prime =
                NumberTheory::isPrime(integer.magnitude(), m_cancel);
            if (cancelled(m_cancel))
                return fail(QStringLiteral("Operation cancelled."), position);
            if (prime.probable)
                m_details = QStringLiteral("probable prime");
            else if (prime.prime)
                m_details = QStringLiteral("prime");
            else
                m_details = QStringLiteral("composite");
            return exactInteger(BigInt(prime.prime ? 1 : 0));
        }
        if (name == QStringLiteral("nextprime")
            || name == QStringLiteral("prevprime")) {
            if (integer.isNegative())
                return fail(QStringLiteral("Prime search requires a non-negative integer."),
                            position);
            BigUInt candidate = integer.magnitude();
            if (name == QStringLiteral("nextprime")) {
                candidate.addSmall(1);
                if (candidate > BigUInt(2) && candidate.isEven())
                    candidate.addSmall(1);
                for (;;) {
                    if (cancelled(m_cancel))
                        return fail(QStringLiteral("Operation cancelled."),
                                    position);
                    if (NumberTheory::isPrime(candidate, m_cancel).prime)
                        return exactUnsigned(candidate);
                    candidate.addSmall(candidate == BigUInt(2) ? 1 : 2);
                }
            }
            if (candidate <= BigUInt(2))
                return fail(QStringLiteral("There is no smaller prime."),
                            position);
            candidate.subtract(BigUInt(1));
            if (candidate > BigUInt(2) && candidate.isEven())
                candidate.subtract(BigUInt(1));
            while (candidate >= BigUInt(2)) {
                if (cancelled(m_cancel))
                    return fail(QStringLiteral("Operation cancelled."),
                                position);
                if (NumberTheory::isPrime(candidate, m_cancel).prime)
                    return exactUnsigned(candidate);
                candidate.subtract(candidate == BigUInt(3)
                                       ? BigUInt(1) : BigUInt(2));
            }
            return fail(QStringLiteral("There is no smaller prime."),
                        position);
        }
        if (name == QStringLiteral("factorize")) {
            if (integer.isNegative() || integer.isZero())
                return fail(QStringLiteral("Factorization requires a positive integer."),
                            position);
            NumberTheory::Factors factors;
            QString error;
            const bool ok = NumberTheory::factorize(
                integer.magnitude(), &factors, m_cancel,
                [this](quint64 done, quint64 total) {
                    if (m_progress)
                        m_progress({done, total});
                }, &error);
            if (!ok)
                return fail(error.isEmpty()
                                ? QStringLiteral("Factorization failed.")
                                : error, position);
            QStringList parts;
            for (const auto &factor : factors)
                parts.append(factor.first.toString()
                             + (factor.second > 1
                                    ? QStringLiteral("^%1")
                                          .arg(factor.second)
                                    : QString()));
            m_details = parts.isEmpty() ? QStringLiteral("1")
                                        : parts.join(QStringLiteral(" x "));
            return exactInteger(integer);
        }
        if (name == QStringLiteral("totient")) {
            if (integer.isNegative())
                return fail(QStringLiteral("totient requires a non-negative integer."),
                            position);
            const BigUInt result =
                NumberTheory::totient(integer.magnitude(), m_cancel);
            if (cancelled(m_cancel))
                return fail(QStringLiteral("Operation cancelled."), position);
            return exactUnsigned(result);
        }
        if (name == QStringLiteral("divisorcount")
            || name == QStringLiteral("divisorsum")) {
            if (integer.isNegative() || integer.isZero())
                return fail(QStringLiteral("%1 requires a positive integer.")
                                .arg(name), position);
            NumberTheory::Factors factors;
            QString error;
            if (!NumberTheory::factorize(integer.magnitude(), &factors,
                                         m_cancel, {}, &error))
                return fail(error, position);
            return exactUnsigned(name == QStringLiteral("divisorcount")
                                     ? NumberTheory::divisorCount(factors)
                                     : NumberTheory::divisorSum(factors));
        }
        if (name == QStringLiteral("isqrt")) {
            if (integer.isNegative())
                return fail(QStringLiteral("Square root requires a non-negative integer."),
                            position);
            return exactUnsigned(BigUInt::isqrt(integer.magnitude()));
        }

        const bool negative = integer.isNegative();
        if (negative)
            integer = integer.abs();
        const quint32 base = quint32(m_context.settings.base);
        QVector<int> digits =
            integer.magnitude().toBaseDigits(base);
        if (digits.isEmpty())
            digits.append(0);
        if (name == QStringLiteral("digitcount"))
            return exactInteger(BigInt(digits.size()));
        if (name == QStringLiteral("digitsum")) {
            qint64 sum = 0;
            for (int digit : digits)
                sum += digit;
            return exactInteger(BigInt(sum));
        }
        if (name == QStringLiteral("digitalroot")) {
            qint64 sum = 0;
            for (int digit : digits)
                sum += digit;
            if (sum == 0)
                return exactInteger(BigInt(0));
            return exactInteger(BigInt((sum - 1) % (base - 1) + 1));
        }
        if (name == QStringLiteral("reversedigits")) {
            std::reverse(digits.begin(), digits.end());
            return exactInteger(BigInt(negative,
                                       BigUInt::fromBaseDigits(digits, base)));
        }
        if (name == QStringLiteral("ispalindrome")) {
            bool palindrome = true;
            for (qsizetype i = 0, j = digits.size() - 1; i < j; ++i, --j) {
                if (digits.at(i) != digits.at(j)) {
                    palindrome = false;
                    break;
                }
            }
            return exactInteger(BigInt(palindrome ? 1 : 0));
        }
        if (name == QStringLiteral("leadingzeros"))
            return exactInteger(BigInt(0));
        if (name == QStringLiteral("trailingzeros")) {
            if (integer.isZero())
                return exactInteger(BigInt(1));
            quint64 zeros = 0;
            BigUInt current = integer.magnitude();
            while (current.modSmall(base) == 0) {
                current.divModSmall(base);
                ++zeros;
            }
            return exactInteger(BigInt(qint64(zeros)));
        }
        if (name == QStringLiteral("sortascending")
            || name == QStringLiteral("sortdescending")) {
            std::sort(digits.begin(), digits.end());
            if (name == QStringLiteral("sortdescending"))
                std::reverse(digits.begin(), digits.end());
            return exactInteger(BigInt(negative,
                                       BigUInt::fromBaseDigits(digits, base)));
        }
        if (name == QStringLiteral("popcount")) {
            quint64 bits = 0;
            for (std::size_t i = 0; i < integer.magnitude().bitLength(); ++i)
                bits += quint64(integer.magnitude().testBit(i));
            return exactInteger(BigInt(qint64(bits)));
        }
        if (name == QStringLiteral("bitlength"))
            return exactInteger(BigInt(qint64(integer.magnitude().bitLength())));
        return fail(QStringLiteral("Unsupported function '%1'.").arg(name),
                    position);
    }

    Value jacobiFunction(const QVector<Value> &args, int position)
    {
        BigInt value;
        BigInt modulus;
        if (!exactIntegerValue(args.at(0), &value)
            || !exactIntegerValue(args.at(1), &modulus)
            || modulus.isNegative())
            return fail(QStringLiteral("jacobi requires an integer and a positive odd modulus."),
                        position);
        const int result = NumberTheory::jacobi(value, modulus.magnitude());
        if (modulus.isZero() || modulus.isEven())
            return fail(QStringLiteral("jacobi modulus must be positive and odd."),
                        position);
        return exactInteger(BigInt(result));
    }

    Value orderFunction(const QVector<Value> &args, int position)
    {
        BigInt value;
        BigInt modulus;
        if (!exactIntegerValue(args.at(0), &value)
            || !exactIntegerValue(args.at(1), &modulus)
            || value.isNegative() || modulus.isNegative())
            return fail(QStringLiteral("multiplicative order requires non-negative integers."),
                        position);
        BigUInt order;
        if (!NumberTheory::multiplicativeOrder(value.magnitude(),
                                               modulus.magnitude(), &order,
                                               m_cancel))
            return fail(QStringLiteral("Multiplicative order is undefined or could not be calculated."),
                        position);
        return exactUnsigned(order);
    }

    BigUInt decimalPower(quint32 base, quint64 exponent, int position)
    {
        BigUInt result(1);
        for (quint64 i = 0; i < exponent; ++i) {
            if ((i & 255u) == 0) {
                if (cancelled(m_cancel)) {
                    m_errorPosition = position;
                    return {};
                }
                if (m_progress)
                    m_progress({i, exponent});
            }
            result.mulSmall(base);
        }
        return result;
    }

    const EvaluationContext &m_context;
    const std::atomic_bool *m_cancel = nullptr;
    EvaluationProgressCallback m_progress;
    std::mt19937_64 m_random;
    int m_errorPosition = -1;
    std::optional<Value> m_remainder;
    QString m_details;
    bool m_zeroToZero = false;
};

} // namespace

EvaluationResult Evaluator::evaluate(
    const TokenList &tokens, const EvaluationContext &context,
    const std::atomic_bool *cancel,
    const EvaluationProgressCallback &progress)
{
    const std::size_t previousBitLimit = Rational::maxBitSize();
    const std::size_t bitLimit = std::clamp(
        context.settings.rationalBitLimit, std::size_t(1024),
        std::size_t(10000000));
    Rational::setMaxBitSize(bitLimit);
    struct BitLimitGuard {
        std::size_t previous;
        ~BitLimitGuard() { Rational::setMaxBitSize(previous); }
    } restoreBitLimit{previousBitLimit};

    const ParseResult parsed = Parser::parse(tokens);
    if (!parsed.success) {
        EvaluationResult result;
        result.error = parsed.error;
        result.errorPosition = parsed.errorPosition;
        result.value = Value::error(parsed.error);
        return result;
    }
    return Evaluation(context, cancel, progress).run(parsed.root);
}

EvaluationTask::~EvaluationTask()
{
    cancel();
    wait();
}

void EvaluationTask::start(TokenList tokens, EvaluationContext context,
                           EvaluationCompletionCallback completion,
                           EvaluationProgressCallback progress)
{
    cancel();
    wait();
    std::shared_ptr<std::atomic_bool> cancelFlag;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_result.reset();
        m_cancel = std::make_shared<std::atomic_bool>(false);
        cancelFlag = m_cancel;
        m_running = true;
    }
    m_thread = std::thread(
        [this, tokens = std::move(tokens), context = std::move(context),
         completion = std::move(completion), progress = std::move(progress),
         cancelFlag]() mutable {
            EvaluationResult evaluated = Evaluator::evaluate(
                tokens, context, cancelFlag.get(), progress);
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_result = evaluated;
                m_running = false;
            }
            if (completion)
                completion(evaluated);
        });
}

void EvaluationTask::cancel()
{
    std::shared_ptr<std::atomic_bool> cancelFlag;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        cancelFlag = m_cancel;
    }
    if (cancelFlag)
        cancelFlag->store(true, std::memory_order_relaxed);
}

void EvaluationTask::wait()
{
    if (!m_thread.joinable())
        return;
    if (m_thread.get_id() == std::this_thread::get_id())
        m_thread.detach();
    else
        m_thread.join();
}

bool EvaluationTask::isRunning() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_running;
}

std::optional<EvaluationResult> EvaluationTask::result() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_result;
}

