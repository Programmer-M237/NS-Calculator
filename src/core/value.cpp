#include "value.h"

#include <cmath>
#include <limits>

namespace {

Value propagateError(const Value &left, const Value &right)
{
    return left.isError() ? Value::error(left.errorMessage())
                          : Value::error(right.errorMessage());
}

Value exactOrError(bool success, Rational result, const QString &error)
{
    return success ? Value(std::move(result)) : Value::error(error);
}

bool exactInteger(const Value &value, qint64 *integer)
{
    if (!value.isExact() || !value.exactValue().isInteger())
        return false;
    return value.exactValue().numerator().toI64(integer);
}

BigUInt unsignedPower(BigUInt base, quint64 exponent)
{
    BigUInt result(1);
    while (exponent) {
        if (exponent & 1u)
            result.multiply(base);
        exponent >>= 1;
        if (exponent)
            base.multiply(base);
    }
    return result;
}

bool exactTrigDegrees(qint64 degrees, const QString &operation,
                      Rational *result)
{
    qint64 normalized = degrees % 360;
    if (normalized < 0)
        normalized += 360;
    if (operation == QStringLiteral("sin")) {
        switch (normalized) {
        case 0: case 180: return Rational::make(BigInt(), BigUInt(1), result);
        case 30: case 150: return Rational::make(BigInt(1), BigUInt(2), result);
        case 210: case 330: return Rational::make(BigInt(-1), BigUInt(2), result);
        case 90: return Rational::make(BigInt(1), BigUInt(1), result);
        case 270: return Rational::make(BigInt(-1), BigUInt(1), result);
        default: return false;
        }
    }
    if (operation == QStringLiteral("cos")) {
        switch (normalized) {
        case 0: return Rational::make(BigInt(1), BigUInt(1), result);
        case 90: case 270:
            return Rational::make(BigInt(), BigUInt(1), result);
        case 180: return Rational::make(BigInt(-1), BigUInt(1), result);
        case 60: case 300: return Rational::make(BigInt(1), BigUInt(2), result);
        case 120: case 240: return Rational::make(BigInt(-1), BigUInt(2), result);
        default: return false;
        }
    }
    if (operation == QStringLiteral("tan")) {
        if (normalized == 0 || normalized == 180)
            return Rational::make(BigInt(), BigUInt(1), result);
        if (normalized == 45 || normalized == 225)
            return Rational::make(BigInt(1), BigUInt(1), result);
        if (normalized == 135 || normalized == 315)
            return Rational::make(BigInt(-1), BigUInt(1), result);
    }
    return false;
}

Value trigApprox(const Value &value, const QString &operation)
{
    bool ok = false;
    const double degrees = value.toDouble(&ok);
    if (!ok)
        return Value::error(QStringLiteral("Angle is outside the double range."));
    const double radians = degrees * std::acos(-1.0) / 180.0;
    double output = 0.0;
    if (operation == QStringLiteral("sin"))
        output = std::sin(radians);
    else if (operation == QStringLiteral("cos"))
        output = std::cos(radians);
    else
        output = std::tan(radians);
    if (std::abs(output) < 1e-14)
        output = 0.0;
    if (!std::isfinite(output))
        return Value::error(QStringLiteral("Invalid trigonometric result."));
    return Value::approximate(output);
}

Value trigRadians(const Value &value, const QString &operation)
{
    if (value.isPiMultiple()) {
        Rational degrees;
        if (Rational::multiply(value.piCoefficient(),
                               Rational(BigInt(180)), &degrees)) {
            qint64 integerDegrees = 0;
            if (degrees.isInteger()
                && degrees.numerator().toI64(&integerDegrees)) {
                Rational exact;
                if (exactTrigDegrees(integerDegrees, operation, &exact))
                    return Value(std::move(exact));
                if (operation == QStringLiteral("tan")
                    && (integerDegrees % 180 == 90
                        || integerDegrees % 180 == -90))
                    return Value::error(
                        QStringLiteral("Tangent is undefined at this angle."));
            }
        }
        bool ok = false;
        const double coefficient = value.piCoefficient().toDouble(&ok);
        if (!ok)
            return Value::error(QStringLiteral("Angle is outside the double range."));
        const double radians = coefficient * std::acos(-1.0);
        const double output = operation == QStringLiteral("sin")
            ? std::sin(radians)
            : operation == QStringLiteral("cos")
                ? std::cos(radians) : std::tan(radians);
        const double snapped = std::abs(output) < 1e-14 ? 0.0 : output;
        if (!std::isfinite(snapped))
            return Value::error(QStringLiteral("Invalid trigonometric result."));
        return Value::approximate(snapped);
    }
    if (value.isExact() && value.exactValue().isZero()) {
        Rational exact;
        if (exactTrigDegrees(0, operation, &exact))
            return Value(std::move(exact));
    }
    bool ok = false;
    const double radians = value.toDouble(&ok);
    if (!ok)
        return Value::error(QStringLiteral("Angle is outside the double range."));
    const double output = operation == QStringLiteral("sin")
        ? std::sin(radians)
        : operation == QStringLiteral("cos")
            ? std::cos(radians) : std::tan(radians);
    const double snapped = std::abs(output) < 1e-14 ? 0.0 : output;
    if (!std::isfinite(snapped))
        return Value::error(QStringLiteral("Invalid trigonometric result."));
    return Value::approximate(snapped);
}

Value trigGradians(const Value &value, const QString &operation)
{
    if (value.isExact()) {
        Rational degrees;
        Rational::multiply(value.exactValue(),
                           Rational(BigInt(9), BigUInt(10)), &degrees);
        qint64 integerDegrees = 0;
        if (degrees.isInteger()
            && degrees.numerator().toI64(&integerDegrees)) {
            Rational exact;
            if (exactTrigDegrees(integerDegrees, operation, &exact))
                return Value(std::move(exact));
            if (operation == QStringLiteral("tan")
                && (integerDegrees % 180 == 90
                    || integerDegrees % 180 == -90))
                return Value::error(
                    QStringLiteral("Tangent is undefined at this angle."));
        }
    }
    bool ok = false;
    const double gradians = value.toDouble(&ok);
    if (!ok)
        return Value::error(QStringLiteral("Angle is outside the double range."));
    const double radians = gradians * std::acos(-1.0) / 200.0;
    const double output = operation == QStringLiteral("sin")
        ? std::sin(radians)
        : operation == QStringLiteral("cos")
            ? std::cos(radians) : std::tan(radians);
    const double snapped = std::abs(output) < 1e-14 ? 0.0 : output;
    if (!std::isfinite(snapped))
        return Value::error(QStringLiteral("Invalid trigonometric result."));
    return Value::approximate(snapped);
}

} // namespace

Value::Value(Rational exact)
    : m_data(std::move(exact))
{
    if (!std::get<Rational>(m_data).isValid())
        m_data = QStringLiteral("Invalid exact value.");
}

Value::Value(double approximate)
    : m_data(approximate)
{
}

Value::Value(QString error)
    : m_data(std::move(error))
{
}

Value Value::approximate(double value)
{
    return std::isfinite(value)
        ? Value(value)
        : error(QStringLiteral("Approximate result is not finite."));
}

Value Value::piMultiple(const Rational &coefficient)
{
    bool ok = false;
    const double multiple = coefficient.toDouble(&ok);
    if (!ok)
        return error(QStringLiteral("Angle is outside the double range."));
    Value result = approximate(multiple * std::acos(-1.0));
    if (result.isApproximate())
        result.m_piMultiple = coefficient;
    return result;
}

Value Value::error(const QString &message)
{
    return Value(message.isEmpty() ? QStringLiteral("Calculation error.")
                                   : message);
}

Value::Kind Value::kind() const
{
    if (std::holds_alternative<Rational>(m_data))
        return Kind::Exact;
    if (std::holds_alternative<double>(m_data))
        return Kind::Approximate;
    return Kind::Error;
}

const Rational &Value::exactValue() const
{
    return std::get<Rational>(m_data);
}

double Value::approximateValue() const
{
    return std::get<double>(m_data);
}

QString Value::errorMessage() const
{
    return std::get<QString>(m_data);
}

double Value::toDouble(bool *ok) const
{
    if (isApproximate()) {
        if (ok)
            *ok = true;
        return approximateValue();
    }
    if (isExact())
        return exactValue().toDouble(ok);
    if (ok)
        *ok = false;
    return 0.0;
}

Value Value::add(const Value &left, const Value &right)
{
    if (left.isError() || right.isError())
        return propagateError(left, right);
    if (left.isExact() && right.isExact()) {
        Rational result;
        QString error;
        const bool ok = Rational::add(left.exactValue(), right.exactValue(),
                                      &result, &error);
        return exactOrError(ok, std::move(result), error);
    }
    if (left.isPiMultiple() && right.isPiMultiple()) {
        Rational coefficient;
        if (Rational::add(left.piCoefficient(), right.piCoefficient(),
                          &coefficient))
            return piMultiple(coefficient);
    } else if (left.isPiMultiple() && right.isExact()
               && right.exactValue().isZero()) {
        return left;
    } else if (right.isPiMultiple() && left.isExact()
               && left.exactValue().isZero()) {
        return right;
    }
    bool leftOk = false;
    bool rightOk = false;
    const double a = left.toDouble(&leftOk);
    const double b = right.toDouble(&rightOk);
    return leftOk && rightOk ? approximate(a + b)
                             : error(QStringLiteral("Value is outside the double range."));
}

Value Value::subtract(const Value &left, const Value &right)
{
    if (left.isError() || right.isError())
        return propagateError(left, right);
    if (left.isExact() && right.isExact()) {
        Rational result;
        QString error;
        const bool ok = Rational::subtract(
            left.exactValue(), right.exactValue(), &result, &error);
        return exactOrError(ok, std::move(result), error);
    }
    if (left.isPiMultiple() && right.isPiMultiple()) {
        Rational coefficient;
        if (Rational::subtract(left.piCoefficient(), right.piCoefficient(),
                               &coefficient))
            return piMultiple(coefficient);
    } else if (left.isPiMultiple() && right.isExact()
               && right.exactValue().isZero()) {
        return left;
    } else if (right.isPiMultiple() && left.isExact()
               && left.exactValue().isZero()) {
        Rational coefficient;
        if (Rational::multiply(right.piCoefficient(),
                               Rational(BigInt(-1)), &coefficient))
            return piMultiple(coefficient);
    }
    bool leftOk = false;
    bool rightOk = false;
    const double a = left.toDouble(&leftOk);
    const double b = right.toDouble(&rightOk);
    return leftOk && rightOk ? approximate(a - b)
                             : error(QStringLiteral("Value is outside the double range."));
}

Value Value::multiply(const Value &left, const Value &right)
{
    if (left.isError() || right.isError())
        return propagateError(left, right);
    if (left.isExact() && right.isExact()) {
        Rational result;
        QString error;
        const bool ok = Rational::multiply(
            left.exactValue(), right.exactValue(), &result, &error);
        return exactOrError(ok, std::move(result), error);
    }
    if (left.isPiMultiple() && right.isExact()) {
        Rational coefficient;
        if (Rational::multiply(left.piCoefficient(), right.exactValue(),
                               &coefficient))
            return piMultiple(coefficient);
    } else if (right.isPiMultiple() && left.isExact()) {
        Rational coefficient;
        if (Rational::multiply(right.piCoefficient(), left.exactValue(),
                               &coefficient))
            return piMultiple(coefficient);
    }
    bool leftOk = false;
    bool rightOk = false;
    const double a = left.toDouble(&leftOk);
    const double b = right.toDouble(&rightOk);
    return leftOk && rightOk ? approximate(a * b)
                             : error(QStringLiteral("Value is outside the double range."));
}

Value Value::divide(const Value &left, const Value &right)
{
    if (left.isError() || right.isError())
        return propagateError(left, right);
    if (left.isExact() && right.isExact()) {
        Rational result;
        QString error;
        const bool ok = Rational::divide(
            left.exactValue(), right.exactValue(), &result, &error);
        return exactOrError(ok, std::move(result), error);
    }
    if (left.isPiMultiple() && right.isExact()) {
        Rational coefficient;
        QString error;
        if (Rational::divide(left.piCoefficient(), right.exactValue(),
                             &coefficient, &error))
            return piMultiple(coefficient);
    }
    bool leftOk = false;
    bool rightOk = false;
    const double a = left.toDouble(&leftOk);
    const double b = right.toDouble(&rightOk);
    if (!leftOk || !rightOk)
        return error(QStringLiteral("Value is outside the double range."));
    if (b == 0.0)
        return error(QStringLiteral("Cannot divide by zero."));
    return approximate(a / b);
}

Value Value::pow(const Value &base, const Value &exponent)
{
    if (base.isError() || exponent.isError())
        return propagateError(base, exponent);
    if (base.isExact() && exponent.isExact()
        && exponent.exactValue().isInteger()) {
        Rational result;
        QString error;
        const bool ok = Rational::pow(
            base.exactValue(), exponent.exactValue().numerator(),
            &result, &error);
        return exactOrError(ok, std::move(result), error);
    }
    if (base.isExact() && exponent.isExact()) {
        const Rational &powerValue = exponent.exactValue();
        quint64 degree = 0;
        if (powerValue.denominator().toU64(&degree) && degree > 1
            && degree <= 100000) {
            const Rational &radicand = base.exactValue();
            if (radicand.numerator().isNegative() && degree % 2 == 0)
                return error(QStringLiteral("Result is not a real number."));
            const BigUInt numeratorRoot = BigUInt::nthRoot(
                radicand.numerator().magnitude(), quint32(degree));
            const BigUInt denominatorRoot = BigUInt::nthRoot(
                radicand.denominator(), quint32(degree));
            if (unsignedPower(numeratorRoot, degree)
                    == radicand.numerator().magnitude()
                && unsignedPower(denominatorRoot, degree)
                    == radicand.denominator()) {
                Rational root;
                if (!Rational::make(
                        BigInt(radicand.numerator().isNegative(),
                               numeratorRoot),
                        denominatorRoot, &root))
                    return error(QStringLiteral("Result is too large."));
                Rational result;
                QString error;
                const bool ok = Rational::pow(
                    root, powerValue.numerator(), &result, &error);
                return exactOrError(ok, std::move(result), error);
            }
        }
    }
    bool baseOk = false;
    bool exponentOk = false;
    const double a = base.toDouble(&baseOk);
    const double b = exponent.toDouble(&exponentOk);
    if (!baseOk || !exponentOk)
        return error(QStringLiteral("Value is outside the double range."));
    if (a == 0.0 && b == 0.0)
        return Value(Rational(BigInt(1)));
    if (a == 0.0 && b < 0.0)
        return error(QStringLiteral("Zero cannot have a negative exponent."));
    if (a < 0.0 && exponent.isExact()
        && !exponent.exactValue().isInteger()) {
        quint64 degree = 0;
        if (!exponent.exactValue().denominator().toU64(&degree)
            || (degree & 1u) == 0)
            return error(QStringLiteral("Result is not a real number."));
        const double magnitude = std::pow(-a, b);
        const bool negative = !exponent.exactValue().numerator().magnitude()
                                   .isEven();
        return approximate(negative ? -magnitude : magnitude);
    }
    if (a < 0.0 && std::floor(b) != b)
        return error(QStringLiteral("Result is not a real number."));
    return approximate(std::pow(a, b));
}

Value Value::sqrt(const Value &value)
{
    if (value.isError())
        return error(value.errorMessage());
    if (value.isExact()) {
        const Rational &rational = value.exactValue();
        if (rational.numerator().isNegative())
            return error(QStringLiteral("Result is not a real number."));
        const BigUInt numeratorRoot =
            BigUInt::isqrt(rational.numerator().magnitude());
        const BigUInt denominatorRoot =
            BigUInt::isqrt(rational.denominator());
        if (numeratorRoot * numeratorRoot == rational.numerator().magnitude()
            && denominatorRoot * denominatorRoot == rational.denominator())
            return Value(Rational(BigInt(false, numeratorRoot),
                                  denominatorRoot));
    }
    bool ok = false;
    const double number = value.toDouble(&ok);
    if (!ok || number < 0.0)
        return error(QStringLiteral("Result is not a real number."));
    return approximate(std::sqrt(number));
}

Value Value::ln(const Value &value)
{
    if (value.isError())
        return error(value.errorMessage());
    if (value.isExact() && value.exactValue() == Rational(BigInt(1)))
        return Value(Rational());
    bool ok = false;
    const double number = value.toDouble(&ok);
    if (!ok || number <= 0.0)
        return error(QStringLiteral("Logarithm requires a positive value."));
    return approximate(std::log(number));
}

Value Value::exp(const Value &value)
{
    if (value.isError())
        return error(value.errorMessage());
    if (value.isExact() && value.exactValue().isZero())
        return Value(Rational(BigInt(1)));
    bool ok = false;
    const double number = value.toDouble(&ok);
    if (!ok)
        return error(QStringLiteral("Value is outside the double range."));
    return approximate(std::exp(number));
}

Value Value::sinDegrees(const Value &value)
{
    if (value.isError())
        return error(value.errorMessage());
    qint64 degrees = 0;
    Rational exact;
    if (exactInteger(value, &degrees)
        && exactTrigDegrees(degrees, QStringLiteral("sin"), &exact))
        return Value(std::move(exact));
    return trigApprox(value, QStringLiteral("sin"));
}

Value Value::sinRadians(const Value &value)
{
    if (value.isError())
        return error(value.errorMessage());
    return trigRadians(value, QStringLiteral("sin"));
}

Value Value::cosRadians(const Value &value)
{
    if (value.isError())
        return error(value.errorMessage());
    return trigRadians(value, QStringLiteral("cos"));
}

Value Value::tanRadians(const Value &value)
{
    if (value.isError())
        return error(value.errorMessage());
    return trigRadians(value, QStringLiteral("tan"));
}

Value Value::sinGradians(const Value &value)
{
    if (value.isError())
        return error(value.errorMessage());
    return trigGradians(value, QStringLiteral("sin"));
}

Value Value::cosGradians(const Value &value)
{
    if (value.isError())
        return error(value.errorMessage());
    return trigGradians(value, QStringLiteral("cos"));
}

Value Value::tanGradians(const Value &value)
{
    if (value.isError())
        return error(value.errorMessage());
    return trigGradians(value, QStringLiteral("tan"));
}

Value Value::cosDegrees(const Value &value)
{
    if (value.isError())
        return error(value.errorMessage());
    qint64 degrees = 0;
    Rational exact;
    if (exactInteger(value, &degrees)
        && exactTrigDegrees(degrees, QStringLiteral("cos"), &exact))
        return Value(std::move(exact));
    return trigApprox(value, QStringLiteral("cos"));
}

Value Value::tanDegrees(const Value &value)
{
    if (value.isError())
        return error(value.errorMessage());
    qint64 degrees = 0;
    Rational exact;
    if (exactInteger(value, &degrees)
        && exactTrigDegrees(degrees, QStringLiteral("tan"), &exact))
        return Value(std::move(exact));
    bool ok = false;
    const double angle = value.toDouble(&ok);
    if (ok && std::abs(std::cos(angle * std::acos(-1.0) / 180.0)) < 1e-14)
        return error(QStringLiteral("Tangent is undefined at this angle."));
    return trigApprox(value, QStringLiteral("tan"));
}

Value Value::asinDegrees(const Value &value)
{
    if (value.isError())
        return error(value.errorMessage());
    if (value.isExact()) {
        const Rational &rational = value.exactValue();
        if (rational == Rational(BigInt()))
            return Value(Rational());
        if (rational == Rational(BigInt(1), BigUInt(2)))
            return Value(Rational(BigInt(30)));
        if (rational == Rational(BigInt(-1), BigUInt(2)))
            return Value(Rational(BigInt(-30)));
        if (rational == Rational(BigInt(1)))
            return Value(Rational(BigInt(90)));
        if (rational == Rational(BigInt(-1)))
            return Value(Rational(BigInt(-90)));
    }
    bool ok = false;
    const double input = value.toDouble(&ok);
    if (!ok || input < -1.0 || input > 1.0)
        return error(QStringLiteral("Inverse sine requires a value from -1 to 1."));
    return approximate(std::asin(input) * 180.0 / std::acos(-1.0));
}

Value Value::acosDegrees(const Value &value)
{
    if (value.isError())
        return error(value.errorMessage());
    if (value.isExact()) {
        const Rational &rational = value.exactValue();
        if (rational == Rational(BigInt(1)))
            return Value(Rational());
        if (rational == Rational(BigInt(1), BigUInt(2)))
            return Value(Rational(BigInt(60)));
        if (rational == Rational(BigInt(-1), BigUInt(2)))
            return Value(Rational(BigInt(120)));
        if (rational == Rational(BigInt(-1)))
            return Value(Rational(BigInt(180)));
        if (rational.isZero())
            return Value(Rational(BigInt(90)));
    }
    bool ok = false;
    const double input = value.toDouble(&ok);
    if (!ok || input < -1.0 || input > 1.0)
        return error(QStringLiteral("Inverse cosine requires a value from -1 to 1."));
    return approximate(std::acos(input) * 180.0 / std::acos(-1.0));
}

Value Value::atanDegrees(const Value &value)
{
    if (value.isError())
        return error(value.errorMessage());
    if (value.isExact()) {
        const Rational &rational = value.exactValue();
        if (rational.isZero())
            return Value(Rational());
        if (rational == Rational(BigInt(1)))
            return Value(Rational(BigInt(45)));
        if (rational == Rational(BigInt(-1)))
            return Value(Rational(BigInt(-45)));
    }
    bool ok = false;
    const double input = value.toDouble(&ok);
    if (!ok)
        return error(QStringLiteral("Value is outside the double range."));
    return approximate(std::atan(input) * 180.0 / std::acos(-1.0));
}
