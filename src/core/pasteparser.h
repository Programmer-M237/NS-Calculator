#pragma once

#include "value.h"

struct PasteParseResult {
    bool success = false;
    Value value;
    QString error;
    int errorPosition = -1;
};

class PasteParser {
public:
    static PasteParseResult parse(const QString &text, int currentBase);
};

