#pragma once

#include "rational.h"

#include <QString>

#include <optional>
#include <variant>

class Value {
public:
    enum class Kind {
        Exact,
        Approximate,
        Error
    };

    Value() = default;
    explicit Value(Rational exact);

    static Value approximate(double value);
    static Value piMultiple(const Rational &coefficient);
    static Value error(const QString &message);

    Kind kind() const;
    bool isExact() const { return kind() == Kind::Exact; }
    bool isApproximate() const { return kind() == Kind::Approximate; }
    bool isError() const { return kind() == Kind::Error; }
    const Rational &exactValue() const;
    double approximateValue() const;
    bool isPiMultiple() const { return m_piMultiple.has_value(); }
    const Rational &piCoefficient() const { return *m_piMultiple; }
    QString errorMessage() const;
    double toDouble(bool *ok = nullptr) const;

    static Value add(const Value &left, const Value &right);
    static Value subtract(const Value &left, const Value &right);
    static Value multiply(const Value &left, const Value &right);
    static Value divide(const Value &left, const Value &right);
    static Value pow(const Value &base, const Value &exponent);
    static Value sqrt(const Value &value);
    static Value ln(const Value &value);
    static Value exp(const Value &value);
    static Value sinDegrees(const Value &value);
    static Value cosDegrees(const Value &value);
    static Value tanDegrees(const Value &value);
    static Value sinRadians(const Value &value);
    static Value cosRadians(const Value &value);
    static Value tanRadians(const Value &value);
    static Value sinGradians(const Value &value);
    static Value cosGradians(const Value &value);
    static Value tanGradians(const Value &value);
    static Value asinDegrees(const Value &value);
    static Value acosDegrees(const Value &value);
    static Value atanDegrees(const Value &value);

private:
    explicit Value(double approximate);
    explicit Value(QString error);
    std::variant<Rational, double, QString> m_data = Rational();
    std::optional<Rational> m_piMultiple;
};
