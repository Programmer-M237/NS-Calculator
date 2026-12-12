#include "pasteparser.h"

#include "basecodec.h"
#include "symbols.h"

namespace {

PasteParseResult failure(const QString &message, int position)
{
    PasteParseResult result;
    result.error = message;
    result.errorPosition = position;
    result.value = Value::error(message);
    return result;
}

PasteParseResult success(const Value &value)
{
    PasteParseResult result;
    result.success = true;
    result.value = value;
    return result;
}

PasteParseResult parseFraction(const QString &text, int offset)
{
    const int slash = text.indexOf(QLatin1Char('/'));
    if (slash < 0 || text.indexOf(QLatin1Char('/'), slash + 1) >= 0)
        return failure(QStringLiteral("Expected numerator/denominator."),
                       offset);
    bool numeratorOk = false;
    bool denominatorOk = false;
    const BigInt numerator =
        BigInt::fromDecimal(text.left(slash), &numeratorOk);
    const BigUInt denominator =
        BigUInt::fromDecimal(text.mid(slash + 1), &denominatorOk);
    if (!numeratorOk)
        return failure(QStringLiteral("Invalid decimal numerator."),
                       offset);
    if (!denominatorOk)
        return failure(QStringLiteral("Invalid decimal denominator."),
                       offset + slash + 1);
    if (denominator.isZero())
        return failure(QStringLiteral("Denominator cannot be zero."),
                       offset + slash + 1);
    Rational rational;
    if (!Rational::make(numerator, denominator, &rational))
        return failure(QStringLiteral("Result is too large."), offset);
    return success(Value(std::move(rational)));
}

PasteParseResult parseIndexList(const QString &text, int base)
{
    QStringList pieces;
    QVector<int> positions;
    const QString trimmed = text.trimmed();
    int cursor = text.indexOf(trimmed);
    bool negative = false;
    QString body = trimmed;
    if (body.startsWith(QLatin1Char('-')) || body.startsWith(QLatin1Char('+'))) {
        negative = body.startsWith(QLatin1Char('-'));
        ++cursor;
        body.remove(0, 1);
    }
    int radixPosition = -1;
    if (body.startsWith(QLatin1Char('('))) {
        int i = 0;
        while (i < body.size()) {
            while (i < body.size()
                   && body.at(i).isSpace())
                ++i;
            if (i == body.size())
                break;
            if (body.at(i) == QLatin1Char('.')) {
                if (radixPosition >= 0)
                    return failure(QStringLiteral("Duplicate radix point."),
                                   cursor + i);
                radixPosition = pieces.size();
                ++i;
                continue;
            }
            if (body.at(i) != QLatin1Char('('))
                return failure(QStringLiteral("Expected '(' before digit index."),
                               cursor + i);
            const int start = ++i;
            while (i < body.size() && body.at(i).isDigit())
                ++i;
            if (start == i)
                return failure(QStringLiteral("Digit index is empty."),
                               cursor + start);
            pieces.append(body.mid(start, i - start));
            positions.append(cursor + start);
            if (i >= body.size() || body.at(i) != QLatin1Char(')'))
                return failure(QStringLiteral("Expected ')' after digit index."),
                               cursor + i);
            ++i;
        }
    } else {
        if (body.contains(QLatin1Char(','))) {
            int start = 0;
            const QStringList fields =
                body.split(QLatin1Char(','), Qt::KeepEmptyParts);
            for (const QString &field : fields) {
                const QString piece = field.trimmed();
                const int leadingSpace = field.size() - field.trimmed()
                                                       .size();
                if (piece == QStringLiteral(".")) {
                    if (radixPosition >= 0)
                        return failure(QStringLiteral("Duplicate radix point."),
                                       cursor + start + leadingSpace);
                    radixPosition = pieces.size();
                    start += field.size() + 1;
                    continue;
                }
                if (piece.isEmpty())
                    return failure(QStringLiteral("Empty digit index."),
                                   cursor + start);
                for (int i = 0; i < piece.size(); ++i) {
                    if (!piece.at(i).isDigit())
                        return failure(
                            QStringLiteral("Invalid character in digit index list."),
                            cursor + start + leadingSpace + i);
                }
                pieces.append(piece);
                positions.append(cursor + start + leadingSpace);
                start += field.size() + 1;
            }
        } else {
            int start = 0;
            while (start < body.size()) {
                while (start < body.size()
                       && body.at(start).isSpace())
                    ++start;
                if (start == body.size())
                    break;
                if (body.at(start) == QLatin1Char('.')) {
                    if (radixPosition >= 0)
                        return failure(QStringLiteral("Duplicate radix point."),
                                       cursor + start);
                    radixPosition = pieces.size();
                    ++start;
                    continue;
                }
                const int end = start;
                while (start < body.size()
                       && body.at(start).isDigit())
                    ++start;
                if (start == end)
                    return failure(
                        QStringLiteral("Expected a decimal digit index."),
                        cursor + start);
                pieces.append(body.mid(end, start - end));
                positions.append(cursor + end);
                if (start < body.size()
                    && !body.at(start).isSpace()
                    && body.at(start) != QLatin1Char('.'))
                    return failure(
                        QStringLiteral("Invalid character in digit index list."),
                        cursor + start);
            }
        }
    }

    if (pieces.isEmpty())
        return failure(QStringLiteral("Digit index list is empty."), cursor);
    QVector<int> digits;
    digits.reserve(pieces.size());
    for (int i = 0; i < pieces.size(); ++i) {
        bool ok = false;
        const uint digit = pieces.at(i).toUInt(&ok, 10);
        if (!ok || digit >= uint(base))
            return failure(
                QStringLiteral("Digit index %1 is outside the current base.")
                    .arg(pieces.at(i)),
                positions.at(i));
        digits.append(int(digit));
    }
    if (radixPosition < 0)
        radixPosition = digits.size();
    const QVector<int> integerDigits = digits.mid(0, radixPosition);
    const QVector<int> fractionalDigits = digits.mid(radixPosition);
    const Value parsed = BaseCodec::parse(
        integerDigits, fractionalDigits, base, negative);
    return parsed.isError()
        ? failure(parsed.errorMessage(), cursor)
        : success(parsed);
}

PasteParseResult parseSymbolDigits(const QString &text, int base)
{
    const QVector<uint> points = text.toUcs4();
    int position = 0;
    bool negative = false;
    if (!points.isEmpty() && (points.first() == '+' || points.first() == '-')) {
        negative = points.first() == '-';
        ++position;
    }

    QVector<int> integerDigits;
    QVector<int> fractionalDigits;
    QVector<int> repeatingDigits;
    bool afterRadix = false;
    bool repeating = false;
    bool sawRadix = false;
    bool closedRepeating = false;
    for (; position < points.size(); ++position) {
        const uint point = points.at(position);
        if (point == '.') {
            if (sawRadix || repeating)
                return failure(QStringLiteral("Unexpected radix point."),
                               position);
            sawRadix = true;
            afterRadix = true;
            continue;
        }
        if (point == '(') {
            if (!afterRadix || repeating || closedRepeating)
                return failure(QStringLiteral("Unexpected repeating block."),
                               position);
            repeating = true;
            continue;
        }
        if (point == ')') {
            if (!repeating || repeatingDigits.isEmpty())
                return failure(QStringLiteral("Unexpected closing parenthesis."),
                               position);
            repeating = false;
            closedRepeating = true;
            if (position + 1 != points.size())
                return failure(QStringLiteral("Unexpected text after repeating block."),
                               position + 1);
            continue;
        }

        const char32_t scalar = static_cast<char32_t>(point);
        const QString glyph = QString::fromUcs4(&scalar, 1);
        QString lookup = glyph;
        if (base <= 36 && glyph.size() == 1 && glyph.at(0).isLetter()
            && glyph.at(0).unicode() <= 0x7f)
            lookup = glyph.toUpper();
        const int digit = symbol.indexOf(lookup);
        if (digit < 0 || digit >= base)
            return failure(
                QStringLiteral("Invalid digit '%1' at position %2.")
                    .arg(glyph).arg(position),
                position);
        if (repeating)
            repeatingDigits.append(digit);
        else if (afterRadix)
            fractionalDigits.append(digit);
        else
            integerDigits.append(digit);
    }
    if (repeating)
        return failure(QStringLiteral("Repeating block is not closed."),
                       points.size());
    if (integerDigits.isEmpty() && fractionalDigits.isEmpty()
        && repeatingDigits.isEmpty())
        return failure(QStringLiteral("No digits to paste."), 0);

    if (integerDigits.isEmpty())
        integerDigits.append(0);
    const BigUInt integer = BigUInt::fromBaseDigits(
        integerDigits, quint32(base));
    if (repeatingDigits.isEmpty()) {
        const Value parsed = BaseCodec::parse(
            integerDigits, fractionalDigits, base, negative);
        return parsed.isError()
            ? failure(parsed.errorMessage(), 0) : success(parsed);
    }

    const BigUInt fractionalScale = BigUInt::pow(
        quint32(base), quint64(fractionalDigits.size()));
    BigUInt prefix = integer;
    prefix.multiply(fractionalScale);
    if (!fractionalDigits.isEmpty())
        prefix.add(BigUInt::fromBaseDigits(fractionalDigits,
                                           quint32(base)));
    const BigUInt repeatScale = BigUInt::pow(
        quint32(base), quint64(repeatingDigits.size()));
    BigUInt cycleDenominator = repeatScale;
    cycleDenominator.subtract(BigUInt(1));
    const BigUInt repeatingValue = BigUInt::fromBaseDigits(
        repeatingDigits, quint32(base));
    BigUInt numerator = prefix * cycleDenominator + repeatingValue;
    BigUInt denominator = fractionalScale * cycleDenominator;
    Rational result;
    if (!Rational::make(BigInt(negative, std::move(numerator)),
                        std::move(denominator), &result))
        return failure(QStringLiteral("Result is too large."), 0);
    return success(Value(std::move(result)));
}

} // namespace

PasteParseResult PasteParser::parse(const QString &rawText, int currentBase)
{
    if (!BaseCodec::isValidBase(currentBase))
        return failure(QStringLiteral("Base must be between 2 and 1001."),
                       0);
    const QString text = rawText.trimmed();
    if (text.isEmpty())
        return failure(QStringLiteral("Nothing to paste."), 0);
    if (text.startsWith(QStringLiteral("dec:"), Qt::CaseInsensitive)) {
        const QString value = text.mid(4).trimmed();
        if (value.contains(QLatin1Char('/')))
            return parseFraction(value, rawText.indexOf(value));
        if (value.contains(QLatin1Char('.')))
            return parseSymbolDigits(value, 10);
        bool ok = false;
        const BigInt integer = BigInt::fromDecimal(value, &ok);
        if (!ok)
            return failure(QStringLiteral("Invalid decimal integer."),
                           rawText.indexOf(value));
        return success(Value(Rational(integer)));
    }
    if (text.contains(QLatin1Char('/')))
        return parseFraction(text, rawText.indexOf(text));
    if (text.contains(QLatin1Char(','))
        || text.contains(QLatin1Char('('))
        || text.contains(QLatin1Char(' '))
        || text.contains(QLatin1Char('\t'))
        || text.contains(QLatin1Char('\n')))
        return parseIndexList(text, currentBase);
    return parseSymbolDigits(text, currentBase);
}
