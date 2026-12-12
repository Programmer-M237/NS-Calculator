#pragma once

#include "value.h"

#include <QString>
#include <QVector>

enum class TokenKind {
    NumberLiteral,
    Operator,
    Function,
    Constant,
    Variable,
    LeftParen,
    RightParen,
    Postfix,
    Separator
};

struct NumberLiteral {
    Value value;
    QVector<int> digits;
    int radixPosition = 1;
    int inputBase = 10;
    bool negative = false;
};

struct Token {
    TokenKind kind = TokenKind::Operator;
    QString text;
    NumberLiteral number;
    int position = -1;

    static Token numberLiteral(const Value &value, int position = -1);
    static Token numberLiteral(const QVector<int> &digits, int radixPosition,
                               int base, bool negative = false,
                               int position = -1);
    static Token operation(const QString &name, int position = -1);
    static Token function(const QString &name, int position = -1);
    static Token constant(const QString &name, int position = -1);
    static Token variable(const QString &name, int position = -1);
    static Token leftParen(int position = -1);
    static Token rightParen(int position = -1);
    static Token postfix(const QString &name, int position = -1);
    static Token separator(int position = -1);
};

using TokenList = QVector<Token>;

