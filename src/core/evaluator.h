#pragma once

#include "parser.h"
#include "settings.h"

#include <QMap>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

struct EvaluationContext {
    CalculatorSettings settings;
    QMap<QString, Value> variables;
    Value ans;
    Value preAns;
    Value memory;
};

struct EvaluationProgress {
    quint64 completed = 0;
    quint64 total = 0;
};

struct EvaluationResult {
    bool success = false;
    Value value;
    QString error;
    int errorPosition = -1;
    std::optional<Value> remainder;
    QString details;
    bool notedZeroToZero = false;
};

using EvaluationProgressCallback =
    std::function<void(const EvaluationProgress &)>;
using EvaluationCompletionCallback =
    std::function<void(const EvaluationResult &)>;

class Evaluator {
public:
    static EvaluationResult evaluate(
        const TokenList &tokens, const EvaluationContext &context = {},
        const std::atomic_bool *cancel = nullptr,
        const EvaluationProgressCallback &progress = {});
};

class EvaluationTask {
public:
    EvaluationTask() = default;
    EvaluationTask(const EvaluationTask &) = delete;
    EvaluationTask &operator=(const EvaluationTask &) = delete;
    ~EvaluationTask();

    void start(TokenList tokens, EvaluationContext context,
               EvaluationCompletionCallback completion,
               EvaluationProgressCallback progress = {});
    void cancel();
    void wait();
    bool isRunning() const;
    std::optional<EvaluationResult> result() const;

private:
    std::shared_ptr<std::atomic_bool> m_cancel;
    mutable std::mutex m_mutex;
    std::optional<EvaluationResult> m_result;
    std::thread m_thread;
    bool m_running = false;
};

