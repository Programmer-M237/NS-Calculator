#pragma once

#include "history.h"
#include "memory.h"

class CalculatorState {
public:
    CalculatorSettings settings;
    const HistoryModel &history() const { return m_history; }
    const MemoryStack &memory() const { return m_memory; }
    const VariableModel &variables() const { return m_variables; }
    const Value &ans() const { return m_ans; }
    const Value &preAns() const { return m_preAns; }

    EvaluationResult evaluate(const TokenList &tokens,
                              const QString &expression);
    void storeMemory(const Value &value);
    bool recallMemory(Value *value) const;
    bool addToMemory(const Value &value);
    bool subtractFromMemory(const Value &value);
    void clearMemory();
    bool storeVariable(const QString &name, const Value &value);
    bool removeVariable(const QString &name);

    QJsonObject toJson() const;
    static CalculatorState fromJson(const QJsonObject &object);

private:
    HistoryModel m_history;
    MemoryStack m_memory;
    VariableModel m_variables;
    Value m_ans;
    Value m_preAns;
};

