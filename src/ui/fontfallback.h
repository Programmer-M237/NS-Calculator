#pragma once

#include <QStringList>

inline QStringList calculatorFontFallbacks()
{
    return {
        QStringLiteral("Segoe UI"),
        QStringLiteral("Segoe UI Symbol"),
        QStringLiteral("Segoe UI Emoji"),
        QStringLiteral("Yu Gothic UI"),
        QStringLiteral("MS Gothic"),
        QStringLiteral("Microsoft YaHei UI"),
        QStringLiteral("Noto Sans"),
        QStringLiteral("Noto Sans Symbols 2"),
        QStringLiteral("Noto Sans Math"),
        QStringLiteral("DejaVu Sans"),
        QStringLiteral("Arial Unicode MS")
    };
}
