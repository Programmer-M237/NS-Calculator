#include "commandline.h"

#include "basecodec.h"

namespace {

bool takeOptionValue(const QStringList &arguments, int *index,
                    const QString &option, QString *value,
                    QStringList *errors)
{
    const QString argument = arguments.at(*index);
    const QString prefix = option + QLatin1Char('=');
    if (argument.startsWith(prefix)) {
        *value = argument.mid(prefix.size());
    } else if (*index + 1 < arguments.size()
               && !arguments.at(*index + 1).startsWith(QStringLiteral("--"))) {
        *value = arguments.at(++(*index));
    } else {
        errors->append(QStringLiteral("Missing value for %1.").arg(option));
        return false;
    }
    return true;
}

} // namespace

CalculatorCommandLine parseCalculatorCommandLine(
    const QStringList &arguments)
{
    CalculatorCommandLine parsed;
    for (int index = 0; index < arguments.size(); ++index) {
        const QString argument = arguments.at(index);
        if (argument == QStringLiteral("--base")
            || argument.startsWith(QStringLiteral("--base="))) {
            QString value;
            if (!takeOptionValue(arguments, &index, QStringLiteral("--base"),
                                 &value, &parsed.errors))
                continue;
            bool ok = false;
            const int base = value.toInt(&ok);
            if (!ok || !BaseCodec::isValidBase(base)) {
                parsed.errors.append(
                    QStringLiteral("Ignoring invalid --base value '%1'.")
                        .arg(value));
                continue;
            }
            parsed.base = base;
        } else if (argument == QStringLiteral("--value")
                   || argument.startsWith(QStringLiteral("--value="))) {
            QString value;
            if (takeOptionValue(arguments, &index, QStringLiteral("--value"),
                                &value, &parsed.errors)) {
                parsed.value = value;
                parsed.hasValue = true;
            }
        } else if (argument == QStringLiteral("--expr")
                   || argument.startsWith(QStringLiteral("--expr="))) {
            QString expression;
            if (takeOptionValue(arguments, &index, QStringLiteral("--expr"),
                                &expression, &parsed.errors)) {
                parsed.expression = expression;
                parsed.hasExpression = true;
            }
        } else {
            parsed.errors.append(
                QStringLiteral("Ignoring unknown argument '%1'.").arg(argument));
        }
    }
    return parsed;
}
