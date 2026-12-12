#include "parser.h"

namespace {

struct BindingPower {
    int precedence = -1;
    bool rightAssociative = false;
};

BindingPower operatorBinding(const QString &rawOperator)
{
    const QString op = rawOperator.toLower();
    if (op == QStringLiteral("^"))
        return {60, true};
    if (op == QStringLiteral("*") || op == QStringLiteral("x")
        || op == QStringLiteral("×") || op == QStringLiteral("/")
        || op == QStringLiteral("mod") || op == QStringLiteral("rem")
        || op == QStringLiteral("div"))
        return {40, false};
    if (op == QStringLiteral("+") || op == QStringLiteral("-"))
        return {30, false};
    if (op == QStringLiteral("shl") || op == QStringLiteral("shr"))
        return {18, false};
    if (op == QStringLiteral("and"))
        return {17, false};
    if (op == QStringLiteral("xor"))
        return {16, false};
    if (op == QStringLiteral("or"))
        return {15, false};
    if (op == QStringLiteral("==") || op == QStringLiteral("=")
        || op == QStringLiteral("!=") || op == QStringLiteral("<")
        || op == QStringLiteral("<=") || op == QStringLiteral(">")
        || op == QStringLiteral(">="))
        return {10, false};
    return {};
}

bool startsExpression(const Token &token)
{
    return token.kind == TokenKind::NumberLiteral
           || token.kind == TokenKind::Function
           || token.kind == TokenKind::Constant
           || token.kind == TokenKind::Variable
           || token.kind == TokenKind::LeftParen;
}

class ParserImpl {
public:
    explicit ParserImpl(const TokenList &tokens)
        : m_tokens(tokens)
    {
    }

    ParseResult run()
    {
        ParseResult result;
        if (m_tokens.isEmpty()) {
            setError(QStringLiteral("Expression is empty."), 0);
            return failure();
        }
        result.root = parseExpression(0);
        if (!result.root || !m_error.isEmpty())
            return failure();
        if (m_index < m_tokens.size()) {
            const Token &token = m_tokens.at(m_index);
            setError(token.kind == TokenKind::RightParen
                         ? QStringLiteral("Extra closing parenthesis.")
                         : QStringLiteral("Unexpected token."),
                     tokenPosition(token, m_index));
            return failure();
        }
        result.success = true;
        return result;
    }

private:
    ParseResult failure() const
    {
        ParseResult result;
        result.error = m_error;
        result.errorPosition = m_errorPosition;
        return result;
    }

    int tokenPosition(const Token &token, int index) const
    {
        return token.position >= 0 ? token.position : index;
    }

    void setError(const QString &message, int position)
    {
        if (m_error.isEmpty()) {
            m_error = message;
            m_errorPosition = position;
        }
    }

    std::shared_ptr<ExpressionNode> node(ExpressionNodeKind kind,
                                         const QString &text,
                                         int position)
    {
        auto result = std::make_shared<ExpressionNode>();
        result->kind = kind;
        result->text = text;
        result->position = position;
        return result;
    }

    std::shared_ptr<ExpressionNode> parseExpression(int minimumPrecedence)
    {
        auto left = parsePrefix();
        if (!left)
            return {};

        while (m_index < m_tokens.size()) {
            const Token &token = m_tokens.at(m_index);
            if (token.kind == TokenKind::Postfix) {
                ++m_index;
                auto result = node(ExpressionNodeKind::Unary, token.text,
                                   tokenPosition(token, m_index - 1));
                result->children.append(std::move(left));
                left = std::move(result);
                continue;
            }

            QString operation;
            BindingPower binding;
            bool implicit = false;
            if (token.kind == TokenKind::Operator) {
                operation = token.text.toLower();
                binding = operatorBinding(operation);
            } else if (startsExpression(token)) {
                operation = QStringLiteral("*");
                binding = {40, false};
                implicit = true;
            } else {
                break;
            }

            if (binding.precedence < minimumPrecedence)
                break;
            const int operationPosition = implicit
                ? tokenPosition(token, m_index)
                : tokenPosition(token, m_index);
            if (!implicit)
                ++m_index;

            const int nextMinimum = binding.rightAssociative
                ? binding.precedence : binding.precedence + 1;
            auto right = parseExpression(nextMinimum);
            if (!right) {
                if (m_error.isEmpty()) {
                    setError(QStringLiteral("Expected an operand."),
                             operationPosition);
                }
                return {};
            }
            auto result = node(ExpressionNodeKind::Binary, operation,
                               operationPosition);
            result->children.append(std::move(left));
            result->children.append(std::move(right));
            left = std::move(result);
        }
        return left;
    }

    std::shared_ptr<ExpressionNode> parsePrefix()
    {
        if (m_index >= m_tokens.size()) {
            setError(QStringLiteral("Expected a value."), m_index);
            return {};
        }
        const Token token = m_tokens.at(m_index++);
        const int position = tokenPosition(token, m_index - 1);
        switch (token.kind) {
        case TokenKind::NumberLiteral: {
            if (token.number.value.isError()) {
                setError(token.number.value.errorMessage(), position);
                return {};
            }
            auto result = node(ExpressionNodeKind::Literal, QString(),
                               position);
            result->literal = token.number.value;
            return result;
        }
        case TokenKind::Constant:
            return node(ExpressionNodeKind::Constant, token.text, position);
        case TokenKind::Variable:
            return node(ExpressionNodeKind::Variable, token.text, position);
        case TokenKind::Function:
            return parseFunction(token, position);
        case TokenKind::LeftParen:
            return parseParenthesized(position);
        case TokenKind::Operator:
            if (token.text == QStringLiteral("+")
                || token.text == QStringLiteral("-")) {
                auto operand = parseExpression(50);
                if (!operand)
                    return {};
                auto result = node(ExpressionNodeKind::Unary,
                                   token.text, position);
                result->children.append(std::move(operand));
                return result;
            }
            setError(QStringLiteral("Unexpected operator."), position);
            return {};
        case TokenKind::RightParen:
            setError(QStringLiteral("Unexpected closing parenthesis."),
                     position);
            return {};
        case TokenKind::Separator:
            setError(QStringLiteral("Unexpected argument separator."),
                     position);
            return {};
        case TokenKind::Postfix:
            setError(QStringLiteral("Postfix operator has no operand."),
                     position);
            return {};
        }
        setError(QStringLiteral("Invalid token."), position);
        return {};
    }

    std::shared_ptr<ExpressionNode> parseParenthesized(int position)
    {
        if (++m_nesting > Parser::kMaximumNesting) {
            setError(QStringLiteral("Maximum parenthesis depth is 24."),
                     position);
            --m_nesting;
            return {};
        }
        auto expression = parseExpression(0);
        if (m_index < m_tokens.size()
            && m_tokens.at(m_index).kind == TokenKind::RightParen) {
            ++m_index;
        } else if (m_index < m_tokens.size()
                   && m_tokens.at(m_index).kind != TokenKind::Separator) {
            const Token &unexpected = m_tokens.at(m_index);
            setError(QStringLiteral("Expected a closing parenthesis."),
                     tokenPosition(unexpected, m_index));
        }
        --m_nesting;
        return expression;
    }

    std::shared_ptr<ExpressionNode> parseFunction(const Token &function,
                                                 int position)
    {
        if (m_index >= m_tokens.size()
            || m_tokens.at(m_index).kind != TokenKind::LeftParen) {
            if (function.text == QStringLiteral("rand"))
                return node(ExpressionNodeKind::Function, function.text,
                            position);
            setError(QStringLiteral("Function call requires parentheses."),
                     position);
            return {};
        }
        ++m_index;
        if (++m_nesting > Parser::kMaximumNesting) {
            setError(QStringLiteral("Maximum function depth is 24."),
                     position);
            --m_nesting;
            return {};
        }
        auto result = node(ExpressionNodeKind::Function, function.text,
                           position);
        if (m_index < m_tokens.size()
            && m_tokens.at(m_index).kind == TokenKind::RightParen) {
            ++m_index;
            --m_nesting;
            return result;
        }

        while (m_index < m_tokens.size()) {
            auto argument = parseExpression(0);
            if (!argument) {
                --m_nesting;
                return {};
            }
            result->children.append(std::move(argument));
            if (m_index < m_tokens.size()
                && m_tokens.at(m_index).kind == TokenKind::Separator) {
                ++m_index;
                if (m_index >= m_tokens.size()) {
                    setError(QStringLiteral("Expected an argument."),
                             m_index);
                    break;
                }
                continue;
            }
            if (m_index < m_tokens.size()
                && m_tokens.at(m_index).kind == TokenKind::RightParen) {
                ++m_index;
                break;
            }
            if (m_index < m_tokens.size()) {
                const Token &unexpected = m_tokens.at(m_index);
                setError(
                    QStringLiteral("Expected an argument separator or ')'."),
                    tokenPosition(unexpected, m_index));
            }
            break;
        }
        --m_nesting;
        return result;
    }

    const TokenList &m_tokens;
    int m_index = 0;
    int m_nesting = 0;
    QString m_error;
    int m_errorPosition = -1;
};

} // namespace

ParseResult Parser::parse(const TokenList &tokens)
{
    return ParserImpl(tokens).run();
}
