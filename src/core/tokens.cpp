#include "tokens.h"

#include "basecodec.h"

Token Token::numberLiteral(const Value &value, int position)
{
    Token token;
    token.kind = TokenKind::NumberLiteral;
    token.number.value = value;
    token.position = position;
    return token;
}

Token Token::numberLiteral(const QVector<int> &digits, int radixPosition,
                           int base, bool negative, int position)
{
    Token token;
    token.kind = TokenKind::NumberLiteral;
    token.number.digits = digits;
    token.number.radixPosition = qBound(0, radixPosition, digits.size());
    token.number.inputBase = base;
    token.number.negative = negative;
    if (BaseCodec::isValidBase(base)) {
        const QVector<int> integer = digits.mid(0, token.number.radixPosition);
        const QVector<int> fraction = digits.mid(token.number.radixPosition);
        token.number.value = BaseCodec::parse(
            integer, fraction, base, negative);
    } else {
        token.number.value =
            Value::error(QStringLiteral("Base must be between 2 and 1001."));
    }
    token.position = position;
    return token;
}

Token Token::operation(const QString &name, int position)
{
    Token token;
    token.kind = TokenKind::Operator;
    token.text = name.trimmed().toLower();
    token.position = position;
    return token;
}

Token Token::function(const QString &name, int position)
{
    Token token;
    token.kind = TokenKind::Function;
    token.text = name.trimmed().toLower();
    token.position = position;
    return token;
}

Token Token::constant(const QString &name, int position)
{
    Token token;
    token.kind = TokenKind::Constant;
    token.text = name.trimmed().toLower();
    token.position = position;
    return token;
}

Token Token::variable(const QString &name, int position)
{
    Token token;
    token.kind = TokenKind::Variable;
    token.text = name.trimmed().toLower();
    token.position = position;
    return token;
}

Token Token::leftParen(int position)
{
    Token token;
    token.kind = TokenKind::LeftParen;
    token.text = QStringLiteral("(");
    token.position = position;
    return token;
}

Token Token::rightParen(int position)
{
    Token token;
    token.kind = TokenKind::RightParen;
    token.text = QStringLiteral(")");
    token.position = position;
    return token;
}

Token Token::postfix(const QString &name, int position)
{
    Token token;
    token.kind = TokenKind::Postfix;
    token.text = name.trimmed().toLower();
    token.position = position;
    return token;
}

Token Token::separator(int position)
{
    Token token;
    token.kind = TokenKind::Separator;
    token.text = QStringLiteral(",");
    token.position = position;
    return token;
}
