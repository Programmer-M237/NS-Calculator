#include "valuejson.h"

#include <cmath>
#include <limits>

namespace {

QJsonObject rationalToJson(const Rational &rational)
{
    QJsonObject object;
    object.insert(QStringLiteral("numerator"),
                  rational.numerator().toString());
    object.insert(QStringLiteral("denominator"),
                  rational.denominator().toString());
    return object;
}

bool rationalFromJson(const QJsonObject &object, Rational *rational)
{
    bool numeratorOk = false;
    bool denominatorOk = false;
    const BigInt numerator = BigInt::fromDecimal(
        object.value(QStringLiteral("numerator")).toString(), &numeratorOk);
    const BigUInt denominator = BigUInt::fromDecimal(
        object.value(QStringLiteral("denominator")).toString(),
        &denominatorOk);
    return numeratorOk && denominatorOk && !denominator.isZero()
           && Rational::make(numerator, denominator, rational);
}

} // namespace

QJsonObject valueToJson(const Value &value)
{
    QJsonObject object;
    if (value.isExact()) {
        object.insert(QStringLiteral("kind"), QStringLiteral("exact"));
        const QJsonObject rational = rationalToJson(value.exactValue());
        object.insert(QStringLiteral("value"), rational);
        if (value.isPiMultiple()) {
            object.insert(QStringLiteral("piMultiple"), true);
            object.insert(QStringLiteral("coefficient"),
                          rationalToJson(value.piCoefficient()));
        }
    } else if (value.isApproximate()) {
        object.insert(QStringLiteral("kind"), QStringLiteral("approximate"));
        object.insert(QStringLiteral("value"), value.approximateValue());
        if (value.isPiMultiple()) {
            object.insert(QStringLiteral("piMultiple"), true);
            object.insert(QStringLiteral("coefficient"),
                          rationalToJson(value.piCoefficient()));
        }
    } else {
        object.insert(QStringLiteral("kind"), QStringLiteral("error"));
        object.insert(QStringLiteral("value"), value.errorMessage());
    }
    return object;
}

Value valueFromJson(const QJsonObject &object, bool *ok)
{
    const QString kind = object.value(QStringLiteral("kind")).toString();
    if (kind == QStringLiteral("exact")) {
        Rational rational;
        const bool valid = rationalFromJson(
            object.value(QStringLiteral("value")).toObject(), &rational);
        if (ok)
            *ok = valid;
        if (!valid)
            return Value::error(QStringLiteral("Invalid persisted rational."));
        if (object.value(QStringLiteral("piMultiple")).toBool(false)) {
            Rational coefficient;
            if (!rationalFromJson(
                    object.value(QStringLiteral("coefficient")).toObject(),
                    &coefficient)) {
                if (ok)
                    *ok = false;
                return Value::error(
                    QStringLiteral("Invalid persisted angle coefficient."));
            }
            return Value::piMultiple(coefficient);
        }
        return Value(std::move(rational));
    }
    if (kind == QStringLiteral("approximate")) {
        const double number =
            object.value(QStringLiteral("value")).toDouble(
                std::numeric_limits<double>::quiet_NaN());
        if (!std::isfinite(number)) {
            if (ok)
                *ok = false;
            return Value::error(
                QStringLiteral("Invalid persisted approximate value."));
        }
        Value value = Value::approximate(number);
        if (object.value(QStringLiteral("piMultiple")).toBool(false)) {
            Rational coefficient;
            if (!rationalFromJson(
                    object.value(QStringLiteral("coefficient")).toObject(),
                    &coefficient)) {
                if (ok)
                    *ok = false;
                return Value::error(
                    QStringLiteral("Invalid persisted angle coefficient."));
            }
            value = Value::piMultiple(coefficient);
        }
        if (ok)
            *ok = true;
        return value;
    }
    if (kind == QStringLiteral("error")) {
        if (ok)
            *ok = true;
        return Value::error(
            object.value(QStringLiteral("value")).toString());
    }
    if (ok)
        *ok = false;
    return Value::error(QStringLiteral("Unknown persisted value kind."));
}

