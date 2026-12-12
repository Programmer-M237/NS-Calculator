#pragma once

#include "tokens.h"

#include <memory>

enum class ExpressionNodeKind {
    Literal,
    Constant,
    Variable,
    Unary,
    Binary,
    Function
};

struct ExpressionNode {
    ExpressionNodeKind kind = ExpressionNodeKind::Literal;
    Value literal;
    QString text;
    QVector<std::shared_ptr<ExpressionNode>> children;
    int position = -1;
};

struct ParseResult {
    bool success = false;
    std::shared_ptr<ExpressionNode> root;
    QString error;
    int errorPosition = -1;
};

class Parser {
public:
    static constexpr int kMaximumNesting = 24;
    static ParseResult parse(const TokenList &tokens);
};

