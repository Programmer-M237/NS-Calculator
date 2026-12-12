#include "calculatorstate.h"

#include "valuejson.h"

QJsonObject CalculatorState::toJson() const
{
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("settings"), settings.toJson());
    root.insert(QStringLiteral("history"), m_history.toJson());
    root.insert(QStringLiteral("memory"), m_memory.toJson());
    root.insert(QStringLiteral("variables"), m_variables.toJson());
    root.insert(QStringLiteral("ans"), valueToJson(m_ans));
    root.insert(QStringLiteral("preAns"), valueToJson(m_preAns));
    return root;
}

CalculatorState CalculatorState::fromJson(const QJsonObject &object)
{
    CalculatorState state;
    state.settings =
        CalculatorSettings::fromJson(object.value(QStringLiteral("settings"))
                                         .toObject());
    state.m_history = HistoryModel::fromJson(
        object.value(QStringLiteral("history")).toObject(),
        state.settings.historyLimit);
    state.m_memory = MemoryStack::fromJson(
        object.value(QStringLiteral("memory")).toObject());
    state.m_variables = VariableModel::fromJson(
        object.value(QStringLiteral("variables")).toObject());
    bool ansOk = false;
    const Value ans =
        valueFromJson(object.value(QStringLiteral("ans")).toObject(), &ansOk);
    if (ansOk && !ans.isError())
        state.m_ans = ans;
    bool preAnsOk = false;
    const Value preAns = valueFromJson(
        object.value(QStringLiteral("preAns")).toObject(), &preAnsOk);
    if (preAnsOk && !preAns.isError())
        state.m_preAns = preAns;
    return state;
}

EvaluationResult CalculatorState::evaluate(const TokenList &tokens,
                                           const QString &expression)
{
    EvaluationContext context;
    context.settings = settings;
    context.variables = m_variables.values();
    context.ans = m_ans;
    context.preAns = m_preAns;
    Value memoryValue;
    if (m_memory.recall(&memoryValue))
        context.memory = memoryValue;

    EvaluationResult result = Evaluator::evaluate(tokens, context);
    HistoryEntry entry;
    entry.expression = expression;
    entry.result = result.value;
    entry.remainder = result.remainder;
    entry.base = settings.base;
    entry.angleUnit = settings.angleUnit;
    entry.approximate = result.value.isApproximate();
    entry.error = !result.success;
    entry.details = result.details.isEmpty() ? result.error : result.details;
    m_history.add(entry);
    m_history.setLimit(settings.historyLimit);
    if (result.success) {
        m_preAns = m_ans;
        m_ans = result.value;
    }
    return result;
}

void CalculatorState::storeMemory(const Value &value)
{
    if (!value.isError())
        m_memory.store(value);
}

bool CalculatorState::recallMemory(Value *value) const
{
    return m_memory.recall(value);
}

bool CalculatorState::addToMemory(const Value &value)
{
    return m_memory.add(value);
}

bool CalculatorState::subtractFromMemory(const Value &value)
{
    return m_memory.subtract(value);
}

void CalculatorState::clearMemory()
{
    m_memory.clear();
}

bool CalculatorState::storeVariable(const QString &name, const Value &value)
{
    return m_variables.set(name, value);
}

bool CalculatorState::removeVariable(const QString &name)
{
    return m_variables.remove(name);
}
