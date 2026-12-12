#include "mainwindow.h"

#include "expressionchipedit.h"
#include "fontfallback.h"
#include "uistyle.h"
#include "core/basecodec.h"
#include "core/commandline.h"
#include "core/pasteparser.h"
#include "core/parser.h"
#include "core/symbols.h"
#include "core/valuejson.h"

#include <QAction>
#include <QActionGroup>
#include <QAbstractButton>
#include <QButtonGroup>
#include <QCoreApplication>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QAbstractListModel>
#include <QAbstractItemView>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QFormLayout>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QHash>
#include <QGridLayout>
#include <QIntValidator>
#include <QCheckBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListView>
#include <QMouseEvent>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPalette>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPlainTextDocumentLayout>
#include <QProgressBar>
#include <QRawFont>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QScrollArea>
#include <QSettings>
#include <QSaveFile>
#include <QKeySequence>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStandardPaths>
#include <QSpinBox>
#include <QStackedWidget>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QWheelEvent>
#include <QResizeEvent>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QStatusBar>
#include <QStyledItemDelegate>
#include <QStyle>

#include <algorithm>
#include <functional>
#include <utility>

#include <QtConcurrent/QtConcurrentRun>
#include <cmath>
#include <optional>
#include <QSet>

#include <QPropertyAnimation>
#include <QEasingCurve>

namespace {

constexpr int kProtectedDigitProperty =
    ExpressionChipEditProperties::ProtectedDigit;
constexpr int kInsertedTokenProperty =
    ExpressionChipEditProperties::InsertedToken;

void ensureAccessibleNames(QWidget *root)
{
    if (root->accessibleName().isEmpty())
        root->setAccessibleName(root->windowTitle().isEmpty()
                                    ? QString::fromLatin1(
                                          root->metaObject()->className())
                                    : root->windowTitle());
    for (QWidget *widget : root->findChildren<QWidget *>()) {
        if (!widget->accessibleName().isEmpty())
            continue;
        QString name;
        if (auto *button = qobject_cast<QAbstractButton *>(widget))
            name = button->text().remove(QLatin1Char('&')).simplified();
        else if (auto *combo = qobject_cast<QComboBox *>(widget))
            name = combo->currentText();
        else if (auto *lineEdit = qobject_cast<QLineEdit *>(widget))
            name = lineEdit->placeholderText();
        else if (auto *spin = qobject_cast<QAbstractSpinBox *>(widget))
            name = spin->accessibleDescription().isEmpty()
                ? QStringLiteral("Numeric input")
                : spin->accessibleDescription();
        else if (auto *label = qobject_cast<QLabel *>(widget))
            name = label->text().simplified();
        if (name.isEmpty())
            name = widget->objectName();
        if (name.isEmpty())
            name = QString::fromLatin1(widget->metaObject()->className());
        widget->setAccessibleName(name);
    }
}

}

bool fontSupports(uint codePoint)
{
    static const QVector<QRawFont> fonts = [] {
        QVector<QRawFont> loaded;
        const QStringList families = calculatorFontFallbacks();
        loaded.reserve(families.size());
        for (const QString &family : families) {
            QFont font(family);
            font.setPointSize(12);
            const QRawFont raw = QRawFont::fromFont(font);
            if (raw.isValid())
                loaded.append(raw);
        }
        return loaded;
    }();

    for (const QRawFont &font : fonts) {
        if (font.supportsCharacter(codePoint))
            return true;
    }
    return false;
}

QString codePointText(const QString &text)
{
    const QVector<uint> points = text.toUcs4();
    if (points.isEmpty())
        return QStringLiteral("U+????");
    return QStringLiteral("U+%1").arg(points.first(), 4, 16, QLatin1Char('0'))
        .toUpper();
}

bool isFunctionName(const QString &name)
{
    static const QStringList names = {
        QStringLiteral("10pow"), QStringLiteral("2pow"),
        QStringLiteral("abs"), QStringLiteral("acos"),
        QStringLiteral("acosh"), QStringLiteral("asin"),
        QStringLiteral("asinh"), QStringLiteral("atan"),
        QStringLiteral("atan2"), QStringLiteral("atanh"),
        QStringLiteral("bell"),         QStringLiteral("bpow"),
        QStringLiteral("catalan"), QStringLiteral("cbrt"),
        QStringLiteral("ceil"), QStringLiteral("countdigit"),
        QStringLiteral("countofdigit"), QStringLiteral("cos"),
        QStringLiteral("cosh"), QStringLiteral("cube"),
        QStringLiteral("derangements"), QStringLiteral("digitcount"),
        QStringLiteral("digitsum"), QStringLiteral("digitalroot"),
        QStringLiteral("divisorcount"), QStringLiteral("divisorsum"),
        QStringLiteral("exp"), QStringLiteral("factorial"),
        QStringLiteral("factorize"), QStringLiteral("fib"),
        QStringLiteral("fibonacci"), QStringLiteral("floor"),
        QStringLiteral("frac"), QStringLiteral("gamma"),
        QStringLiteral("gcd"), QStringLiteral("int"),
        QStringLiteral("isprime"), QStringLiteral("isqrt"),
        QStringLiteral("ispalindrome"), QStringLiteral("isterminating"),
        QStringLiteral("jacobi"), QStringLiteral("lcm"),
        QStringLiteral("leadingzeros"), QStringLiteral("ln"),
        QStringLiteral("log"), QStringLiteral("log10"),
        QStringLiteral("log2"), QStringLiteral("logb"),
        QStringLiteral("logcurrent"),
        QStringLiteral("log_in_current_base"),
        QStringLiteral("lucas"), QStringLiteral("max"),
        QStringLiteral("min"), QStringLiteral("modinv"),
        QStringLiteral("multiplicativeorder"),
        QStringLiteral("multinomial"), QStringLiteral("ncr"),
        QStringLiteral("negate"), QStringLiteral("nextprime"),
        QStringLiteral("npr"), QStringLiteral("nroot"),
        QStringLiteral("not"), QStringLiteral("order"),
        QStringLiteral("period"), QStringLiteral("popcount"),
        QStringLiteral("powmod"), QStringLiteral("preperiod"),
        QStringLiteral("prevprime"), QStringLiteral("rand"),
        QStringLiteral("randint"), QStringLiteral("reciprocal"),
        QStringLiteral("reversedigits"), QStringLiteral("rad2deg"),
        QStringLiteral("round"), QStringLiteral("shiftleftdigits"),
        QStringLiteral("shiftrightdigits"), QStringLiteral("sign"),
        QStringLiteral("sin"), QStringLiteral("sinh"),
        QStringLiteral("sortascending"), QStringLiteral("sortdescending"),
        QStringLiteral("sqrt"), QStringLiteral("sqrt2"),
        QStringLiteral("square"), QStringLiteral("stirling2"),
        QStringLiteral("tan"), QStringLiteral("tanh"),
        QStringLiteral("tofraction"), QStringLiteral("totient"),
        QStringLiteral("trailingzeros"), QStringLiteral("trunc"),
        QStringLiteral("deg2rad"), QStringLiteral("subfactorial")
    };
    return names.contains(name.toLower());
}

QString baseName(int base)
{
    switch (base) {
    case 2: return QStringLiteral("binary");
    case 3: return QStringLiteral("ternary");
    case 8: return QStringLiteral("octal");
    case 10: return QStringLiteral("decimal");
    case 12: return QStringLiteral("duodecimal");
    case 16: return QStringLiteral("hexadecimal");
    case 20: return QStringLiteral("vigesimal");
    case 60: return QStringLiteral("sexagesimal");
    case 62: return QStringLiteral("base 62");
    default: return QStringLiteral("base %1").arg(base);
    }
}

class ExpressionHighlighter final : public QSyntaxHighlighter {
public:
    explicit ExpressionHighlighter(QTextDocument *document)
        : QSyntaxHighlighter(document)
    {
        m_number.setFontWeight(QFont::DemiBold);
        m_number.setFontLetterSpacing(100);
        m_numberAlt = m_number;
        m_word.setFontWeight(QFont::DemiBold);
        m_operator.setFontWeight(QFont::DemiBold);
        setTheme(QStringLiteral("System"));
    }

    void setTheme(const QString &theme)
    {
        const bool dark = theme == QStringLiteral("Dark");
        const bool highContrast = theme == QStringLiteral("High-contrast");
        const QColor numberBackground = highContrast
            ? QColor(Qt::black)
            : dark ? QColor(QStringLiteral("#243449"))
                   : QColor(QStringLiteral("#E8F0FE"));
        const QColor numberForeground = highContrast
            ? QColor(Qt::cyan)
            : dark ? QColor(QStringLiteral("#D8E8FF"))
                   : QColor(QStringLiteral("#17365D"));
        const QColor wordBackground = highContrast
            ? QColor(Qt::black)
            : dark ? QColor(QStringLiteral("#263A2D"))
                   : QColor(QStringLiteral("#E9F5EC"));
        const QColor wordForeground = highContrast
            ? QColor(Qt::yellow)
            : dark ? QColor(QStringLiteral("#B8E5C1"))
                   : QColor(QStringLiteral("#24543A"));
        const QColor operatorBackground = highContrast
            ? QColor(Qt::black)
            : dark ? QColor(QStringLiteral("#30343A"))
                   : QColor(QStringLiteral("#F1F5F9"));
        const QColor operatorForeground = highContrast
            ? QColor(Qt::white)
            : dark ? QColor(QStringLiteral("#F1F3F4"))
                   : QColor(QStringLiteral("#334155"));
        m_number.setBackground(numberBackground);
        m_number.setForeground(numberForeground);
        m_numberAlt = m_number;
        m_numberAlt.setBackground(
            highContrast ? QColor(Qt::black)
                         : dark ? QColor(QStringLiteral("#30445F"))
                                : QColor(QStringLiteral("#DCE8FA")));
        m_word.setBackground(wordBackground);
        m_word.setForeground(wordForeground);
        m_operator.setBackground(operatorBackground);
        m_operator.setForeground(operatorForeground);
        rehighlight();
    }

protected:
    void highlightBlock(const QString &text) override
    {
        int position = 0;
        while (position < text.size()) {
            if (text.at(position).isSpace()) {
                ++position;
                continue;
            }
            const int start = position;
            const QString character = text.mid(position, 1);
            if (QStringLiteral("+-*/^%=(),").contains(character)) {
                setFormat(position++, 1, m_operator);
                continue;
            }
            while (position < text.size()
                   && !text.at(position).isSpace()
                   && !QStringLiteral("+-*/^%=(),").contains(text.at(position))
                   && text.at(position) != QLatin1Char('.'))
                ++position;
            if (position == start) {
                setFormat(position++, 1, m_operator);
                continue;
            }
            const QString token = text.mid(start, position - start);
            bool numeric = true;
            for (const QChar characterInToken : token) {
                if (!getDigitIndex(characterInToken)) {
                    numeric = false;
                    break;
                }
            }
            if (numeric) {
                for (int digit = start; digit < position; ++digit)
                    setFormat(digit, 1, (digit - start) % 2 == 0
                                             ? m_number : m_numberAlt);
            } else {
                setFormat(start, position - start, m_word);
            }
        }
    }

private:
    static std::optional<int> getDigitIndex(QChar character)
    {
        QString value(character);
        int index = symbol.indexOf(value);
        if (index < 0 && character.isLower())
            index = symbol.indexOf(value.toUpper());
        if (index < 0)
            return std::nullopt;
        return index;
    }

    QTextCharFormat m_number;
    QTextCharFormat m_numberAlt;
    QTextCharFormat m_word;
    QTextCharFormat m_operator;
};

class SymbolsGridModel final : public QAbstractListModel {
public:
    explicit SymbolsGridModel(QObject *parent = nullptr)
        : QAbstractListModel(parent)
    {
    }

    int rowCount(const QModelIndex &parent = {}) const override
    {
        return parent.isValid() ? 0 : m_base;
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= m_base)
            return {};
        if (role == Qt::DisplayRole)
            return symbol.at(index.row());
        if (role == Qt::UserRole)
            return index.row();
        if (role == Qt::ToolTipRole)
            return QStringLiteral("Digit index %1 — %2")
                .arg(index.row()).arg(codePointText(symbol.at(index.row())));
        if (role == Qt::AccessibleTextRole)
            return QStringLiteral("digit index %1").arg(index.row());
        return {};
    }

    void setBase(int base)
    {
        if (base == m_base)
            return;
        beginResetModel();
        m_base = base;
        endResetModel();
    }

private:
    int m_base = 10;
};

class SymbolTileDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &,
                   const QModelIndex &) const override
    {
        return QSize(82, 72);
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        painter->save();
        const QColor background = option.state & QStyle::State_Selected
            ? option.palette.highlight().color()
            : option.palette.base().color();
        painter->fillRect(option.rect.adjusted(3, 3, -3, -3), background);
        const QString glyph = index.data(Qt::DisplayRole).toString();
        const int digit = index.data(Qt::UserRole).toInt();
        const QRect tile = option.rect.adjusted(4, 2, -4, -2);
        painter->save();
        painter->setClipRect(tile);
        if (!fontSupports(symbol.at(digit).toUcs4().value(0))) {
            painter->setPen(option.palette.text().color());
            painter->drawRect(QRect(tile.center().x() - 21,
                                    tile.center().y() - 15, 42, 30));
            QFont tiny = option.font;
            tiny.setPointSize(7);
            painter->setFont(tiny);
            painter->drawText(QRect(tile.center().x() - 21,
                                    tile.center().y() - 15, 42, 30),
                              Qt::AlignCenter,
                              codePointText(symbol.at(digit)).mid(2));
        } else {
            QFont glyphFont = option.font;
            glyphFont.setFamilies(calculatorFontFallbacks());
            glyphFont.setPointSize(20);
            painter->setFont(glyphFont);
            painter->setPen(option.palette.text().color());
            painter->drawText(QRect(tile.left(), tile.top(), tile.width(), 42),
                              Qt::AlignCenter, glyph);
        }
        painter->restore();
        QFont indexFont = option.font;
        indexFont.setPointSize(9);
        painter->setFont(indexFont);
        painter->setPen(option.palette.color(QPalette::Mid));
        painter->drawText(QRect(tile.left(), tile.top() + 42, tile.width(), 20),
                          Qt::AlignCenter, QString::number(digit));
        painter->restore();
    }
};

class DigitDisplayWidget final : public QWidget {
public:
    explicit DigitDisplayWidget(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        m_number.valid = true;
        m_number.integerDigits.append(0);
        setMinimumHeight(98);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        setMouseTracking(true);
    }

    void setValue(const FormattedNumber &number)
    {
        m_number = number;
        m_error.clear();
        resize(sizeHint());
        updateGeometry();
        update();
    }

    void setBase(int base)
    {
        m_base = base;
        resize(sizeHint());
        updateGeometry();
        update();
    }

    void setIndexLine(bool visible, int bracketStyle)
    {
        m_showIndexLine = visible;
        m_indexBracketStyle = qBound(0, bracketStyle, 2);
        update();
    }

    void setError(const QString &error)
    {
        m_error = error;
        resize(sizeHint());
        updateGeometry();
        update();
    }

    QSize sizeHint() const override
    {
        if (!m_error.isEmpty())
            return QSize(480, 98);
        if (m_number.fractionMode) {
            const int fractionDigits = qMax(
                m_number.fractionNumeratorDigits.size(),
                m_number.fractionDenominatorDigits.size());
            const int digits = m_number.fractionWholeDigits.size()
                               + fractionDigits;
            return QSize(qBound(60, 60 + digits * 58, 8000000), 140);
        }
        const int digits = qMax(1, m_number.integerDigits.size()
                                      + m_number.fractionalDigits.size());
        const int exponentDigits = m_number.scientificExponent
            ? int(m_number.scientificExponent->magnitude()
                      .toBaseDigits(quint32(m_base)).size())
            : 0;
        const int scientificWidth = m_number.scientificExponent
            ? QFontMetrics(font()).horizontalAdvance(
                  QStringLiteral("×%1^").arg(m_base)) + 12
            : 0;
        const int width = 60 + digits * 58 + scientificWidth
                          + exponentDigits * 58
                          + (m_number.approximate ? 28 : 0);
        return QSize(qBound(60, width, 8000000), 98);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QPalette currentPalette = palette();
        const QColor cellBackground = currentPalette.color(QPalette::AlternateBase);
        const QColor textColor = currentPalette.color(QPalette::Text);
        const QColor borderColor = currentPalette.color(QPalette::Mid);
        const QColor mutedColor = currentPalette.color(QPalette::PlaceholderText);
        painter.fillRect(rect(), currentPalette.color(QPalette::Base));
        if (!m_error.isEmpty()) {
            painter.setPen(currentPalette.color(QPalette::BrightText));
            QFont errorFont = font();
            errorFont.setPointSize(20);
            errorFont.setBold(true);
            painter.setFont(errorFont);
            painter.drawText(rect().adjusted(20, 0, -20, 0),
                             Qt::AlignVCenter | Qt::AlignLeft, m_error);
            return;
        }

        // Right-align the digits inside the (wider) display widget.
        painter.translate(qMax(0, width() - sizeHint().width()), 0);

        if (m_number.fractionMode) {
            constexpr int cellWidth = 58;
            constexpr int cellHeight = 34;
            constexpr int left = 46;
            QFont glyphFont = font();
            glyphFont.setFamilies(calculatorFontFallbacks());
            glyphFont.setPointSize(16);
            QFont indexFont = font();
            indexFont.setPointSize(8);
            const int wholeWidth =
                m_number.fractionWholeDigits.size() * cellWidth;
            const int fractionLeft =
                left + wholeWidth + (wholeWidth > 0 ? 14 : 0);
            const int fractionWidth = qMax(
                m_number.fractionNumeratorDigits.size(),
                m_number.fractionDenominatorDigits.size()) * cellWidth;
            const int centerY = 72;
            if (m_number.negative) {
                painter.setPen(QPen(textColor, 2.4,
                                    Qt::SolidLine, Qt::RoundCap));
                painter.drawLine(18, centerY, 34, centerY);
            }
            auto drawRow = [&](const QVector<int> &digits, int rowLeft,
                               int rowTop) {
                for (int position = 0; position < digits.size(); ++position) {
                    const int digit = digits.at(position);
                    const QRect cell(rowLeft + position * cellWidth, rowTop,
                                     cellWidth - 3, cellHeight);
                    painter.setPen(QPen(borderColor, 1));
                    painter.setBrush(cellBackground);
                    painter.drawRoundedRect(cell, 4, 4);
                    const QString glyph = glyphForDisplay(digit);
                    if (fontSupports(symbol.at(digit).toUcs4().value(0))) {
                        painter.setFont(glyphFont);
                        painter.setPen(textColor);
                        painter.drawText(cell, Qt::AlignCenter, glyph);
                    } else {
                        painter.setPen(mutedColor);
                        painter.setBrush(Qt::NoBrush);
                        painter.drawRect(QRect(cell.center().x() - 15,
                                               cell.center().y() - 12, 30, 24));
                        painter.setFont(indexFont);
                        painter.drawText(QRect(cell.center().x() - 15,
                                               cell.center().y() - 12, 30, 24),
                                         Qt::AlignCenter,
                                         codePointText(symbol.at(digit)).mid(2));
                    }
                    if (m_showIndexLine) {
                        const QString indexText = m_indexBracketStyle == 0
                            ? QStringLiteral("(%1)").arg(digit)
                            : m_indexBracketStyle == 1
                                ? QStringLiteral("[%1]").arg(digit)
                                : QString::number(digit);
                        painter.setFont(indexFont);
                        painter.setPen(mutedColor);
                        painter.drawText(
                            QRect(cell.left(), rowTop + cellHeight + 1,
                                  cell.width(), 16),
                            Qt::AlignCenter, indexText);
                    }
                }
            };
            drawRow(m_number.fractionWholeDigits, left, 50);
            drawRow(m_number.fractionNumeratorDigits, fractionLeft, 5);
            drawRow(m_number.fractionDenominatorDigits, fractionLeft, 78);
            painter.setPen(QPen(textColor, 1.6));
            painter.drawLine(fractionLeft,
                             70,
                             fractionLeft + qMax(12, fractionWidth - 5),
                             70);
            if (m_number.approximate) {
                painter.setPen(mutedColor);
                QFont approxFont = font();
                approxFont.setPointSize(17);
                approxFont.setBold(true);
                painter.setFont(approxFont);
                painter.drawText(fractionLeft + fractionWidth + 3, centerY,
                                 QStringLiteral("≈"));
            }
            return;
        }

        constexpr int cellWidth = 58;
        constexpr int cellTop = 5;
        constexpr int cellHeight = 54;
        constexpr int left = 46;
        const int count = qMax(1, m_number.integerDigits.size()
                                   + m_number.fractionalDigits.size());
        const int pointPosition = m_number.integerDigits.size();
        const bool compact = count > 18;
        QFont glyphFont = font();
        glyphFont.setFamilies(calculatorFontFallbacks());
        glyphFont.setPointSize(compact ? qMax(8, 21 - count / 35) : 21);
        QFont indexFont = font();
        indexFont.setPointSize(9);

        if (m_number.negative) {
            painter.setPen(QPen(textColor, 2.4,
                                Qt::SolidLine, Qt::RoundCap));
            const int centerY = cellTop + cellHeight / 2;
            painter.drawLine(18, centerY, 34, centerY);
        }

        for (int position = 0; position < count; ++position) {
            const int x = left + position * cellWidth;
            const QRect cell(x, cellTop, cellWidth - 3, cellHeight);
            painter.setPen(QPen(borderColor, 1));
            painter.setBrush(cellBackground);
            painter.drawRoundedRect(cell, 5, 5);
            const int digit = position < m_number.integerDigits.size()
                ? m_number.integerDigits.at(position)
                : m_number.fractionalDigits.at(
                    position - m_number.integerDigits.size());
            painter.save();
            painter.setClipRect(cell.adjusted(1, 1, -1, -1));
            const QString glyph = glyphForDisplay(digit);
            const uint point = symbol.at(digit).toUcs4().value(0);
            if (!fontSupports(point)) {
                painter.setPen(mutedColor);
                painter.setBrush(Qt::NoBrush);
                painter.drawRect(QRect(cell.center().x() - 20,
                                       cell.center().y() - 15, 40, 30));
                QFont missingFont = indexFont;
                missingFont.setPointSize(7);
                painter.setFont(missingFont);
                painter.drawText(QRect(cell.center().x() - 20,
                                       cell.center().y() - 15, 40, 30),
                                 Qt::AlignCenter,
                                 codePointText(symbol.at(digit)).mid(2));
            } else {
                painter.setFont(glyphFont);
                painter.setPen(textColor);
                painter.drawText(cell.adjusted(2, 0, -2, -1),
                                 Qt::AlignCenter, glyph);
            }
            painter.restore();
            if (m_showIndexLine) {
                painter.setFont(indexFont);
                painter.setPen(mutedColor);
                const QString indexText = m_indexBracketStyle == 0
                    ? QStringLiteral("(%1)").arg(digit)
                    : m_indexBracketStyle == 1
                        ? QStringLiteral("[%1]").arg(digit)
                        : QString::number(digit);
                painter.drawText(QRect(cell.left(), cellTop + cellHeight + 2,
                                       cell.width(), 18),
                                 Qt::AlignCenter, indexText);
            }
        }

        if (pointPosition < count) {
            const int x = left + pointPosition * cellWidth - 8;
            painter.setPen(Qt::NoPen);
            painter.setBrush(textColor);
            painter.drawEllipse(QPointF(x, cellTop + cellHeight - 1),
                                2.8, 2.8);
        }

        if (m_number.repeatingStart >= 0
            && m_number.repeatingLength > 0) {
            const int start = pointPosition + m_number.repeatingStart;
            const int end = qMin(count, start + m_number.repeatingLength);
            if (start >= pointPosition && end > start) {
                painter.setPen(QPen(textColor, 1.6));
                painter.drawLine(left + start * cellWidth + 4, cellTop + 1,
                                 left + end * cellWidth - 8, cellTop + 1);
            }
        }
        int suffixX = left + count * cellWidth + 2;
        if (m_number.scientificExponent) {
            QFont markerFont = font();
            markerFont.setPointSize(12);
            painter.setFont(markerFont);
            painter.setPen(textColor);
            const QString marker = QStringLiteral("×%1^").arg(m_base);
            const int markerWidth =
                QFontMetrics(markerFont).horizontalAdvance(marker) + 12;
            painter.drawText(QRect(suffixX, cellTop + 12, markerWidth, 30),
                             Qt::AlignCenter, marker);
            suffixX += markerWidth;

            const BigInt exponent = *m_number.scientificExponent;
            if (exponent.isNegative()) {
                const int centerY = cellTop + cellHeight / 2;
                painter.setPen(QPen(textColor, 2.0,
                                    Qt::SolidLine, Qt::RoundCap));
                painter.drawLine(suffixX + 4, centerY,
                                 suffixX + 18, centerY);
                suffixX += 22;
            }
            const QVector<int> exponentDigits =
                exponent.magnitude().toBaseDigits(quint32(m_base));
            for (int position = 0; position < exponentDigits.size(); ++position) {
                const int digit = exponentDigits.at(position);
                const QRect cell(suffixX + position * cellWidth, cellTop,
                                 cellWidth - 3, cellHeight);
                painter.setPen(QPen(borderColor, 1));
                painter.setBrush(cellBackground);
                painter.drawRoundedRect(cell, 5, 5);
                painter.save();
                painter.setClipRect(cell.adjusted(1, 1, -1, -1));
                const QString glyph = glyphForDisplay(digit);
                if (fontSupports(symbol.at(digit).toUcs4().value(0))) {
                    painter.setFont(glyphFont);
                    painter.setPen(textColor);
                    painter.drawText(cell.adjusted(2, 0, -2, -1),
                                     Qt::AlignCenter, glyph);
                } else {
                    painter.setPen(mutedColor);
                    painter.drawRect(QRect(cell.center().x() - 20,
                                           cell.center().y() - 15, 40, 30));
                    QFont missingFont = indexFont;
                    missingFont.setPointSize(7);
                    painter.setFont(missingFont);
                    painter.drawText(QRect(cell.center().x() - 20,
                                           cell.center().y() - 15, 40, 30),
                                     Qt::AlignCenter,
                                     codePointText(symbol.at(digit)).mid(2));
                }
                painter.restore();
                if (m_showIndexLine) {
                    painter.setFont(indexFont);
                    painter.setPen(mutedColor);
                    const QString indexText = m_indexBracketStyle == 0
                        ? QStringLiteral("(%1)").arg(digit)
                        : m_indexBracketStyle == 1
                            ? QStringLiteral("[%1]").arg(digit)
                            : QString::number(digit);
                    painter.drawText(
                        QRect(cell.left(), cellTop + cellHeight + 2,
                              cell.width(), 18),
                        Qt::AlignCenter, indexText);
                }
            }
            suffixX += exponentDigits.size() * cellWidth;
        }
        if (m_number.approximate) {
            painter.setPen(mutedColor);
            QFont approxFont = font();
            approxFont.setPointSize(17);
            approxFont.setBold(true);
            painter.setFont(approxFont);
            painter.drawText(suffixX + 2, cellTop + 33,
                             QStringLiteral("≈"));
        }
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        const QPoint mousePos = event->pos()
            - QPoint(qMax(0, width() - sizeHint().width()), 0);
        constexpr int left = 46;
        constexpr int cellWidth = 58;
        if (m_number.fractionMode) {
            const int wholeWidth =
                m_number.fractionWholeDigits.size() * cellWidth;
            const int fractionLeft =
                left + wholeWidth + (wholeWidth > 0 ? 14 : 0);
            const QVector<int> *digits = nullptr;
            int rowLeft = 0;
            if (mousePos.y() >= 50 && mousePos.y() < 84
                && mousePos.x() >= left
                && mousePos.x() < left + wholeWidth) {
                digits = &m_number.fractionWholeDigits;
                rowLeft = left;
            } else if (mousePos.y() >= 5 && mousePos.y() < 39
                       && mousePos.x() >= fractionLeft) {
                digits = &m_number.fractionNumeratorDigits;
                rowLeft = fractionLeft;
            } else if (mousePos.y() >= 78 && mousePos.y() < 112
                       && mousePos.x() >= fractionLeft) {
                digits = &m_number.fractionDenominatorDigits;
                rowLeft = fractionLeft;
            }
            if (digits) {
                const int position =
                    (mousePos.x() - rowLeft) / cellWidth;
                if (position >= 0 && position < digits->size()) {
                    const int digit = digits->at(position);
                    const QString glyph = symbol.at(digit).toHtmlEscaped();
                    QToolTip::showText(
                        event->globalPosition().toPoint(),
                        QStringLiteral("<div>Index %1 &nbsp; %2</div>"
                                       "<div style='font-size:30pt'>%3</div>")
                            .arg(digit).arg(codePointText(symbol.at(digit)))
                            .arg(glyph),
                        this);
                    return;
                }
            }
            QToolTip::hideText();
            return;
        }
        const int position = (mousePos.x() - left) / cellWidth;
        const int count = m_number.integerDigits.size()
                          + m_number.fractionalDigits.size();
        if (mousePos.x() >= left && position >= 0 && position < count) {
            const int digit = position < m_number.integerDigits.size()
                ? m_number.integerDigits.at(position)
                : m_number.fractionalDigits.at(
                    position - m_number.integerDigits.size());
            const QString glyph = symbol.at(digit).toHtmlEscaped();
            QToolTip::showText(
                event->globalPosition().toPoint(),
                QStringLiteral("<div>Index %1 &nbsp; %2</div>"
                               "<div style='font-size:30pt'>%3</div>")
                    .arg(digit).arg(codePointText(symbol.at(digit))).arg(glyph),
                this);
            return;
        }
        QToolTip::hideText();
    }

private:
    FormattedNumber m_number;
    QString m_error;
    int m_base = 10;
    bool m_showIndexLine = true;
    int m_indexBracketStyle = 0;
};

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    qApp->installEventFilter(this);
    setWindowTitle(QStringLiteral("NS Calculator"));
    resize(960, 720);
    setMinimumSize(420, 600);

    m_systemPalette = QApplication::palette();
    QSettings settings;
    const QJsonDocument preferences = QJsonDocument::fromJson(
        settings.value(QStringLiteral("calculator/preferences"))
            .toByteArray());
    if (preferences.isObject())
        m_calculatorSettings =
            CalculatorSettings::fromJson(preferences.object());
    const int storedBase =
        settings.value(QStringLiteral("calculator/base"),
                       m_calculatorSettings.base).toInt();
    m_base = m_calculatorSettings.rememberBase
        && BaseCodec::isValidBase(storedBase) ? storedBase : 10;
    m_calculatorSettings.base = m_base;
    m_converterFrom = qBound(
        BaseCodec::kMinimumBase,
        settings.value(QStringLiteral("calculator/converterFrom"), 10).toInt(),
        BaseCodec::kMaximumBase);
    m_converterTo = qBound(
        BaseCodec::kMinimumBase,
        settings.value(QStringLiteral("calculator/converterTo"), 16).toInt(),
        BaseCodec::kMaximumBase);
    m_mode = static_cast<Mode>(qBound(
        0, settings.value(QStringLiteral("calculator/mode"), 0).toInt(), 3));
    m_zoomStep = qBound(
        -6, settings.value(QStringLiteral("calculator/zoomStep"), 0).toInt(),
        12);
    m_expressionBase = m_mode == Mode::BaseConverter
        ? m_converterFrom : m_base;
    m_fractionalDigits = qBound(
        1, settings.value(QStringLiteral("calculator/fractionalDigits"),
                           m_calculatorSettings.display.fractionalDigits)
               .toInt(), 200);
    m_calculatorSettings.display.fractionalDigits = m_fractionalDigits;
    m_angleUnit = m_calculatorSettings.angleUnit;

    const QVariantList storedMultiBases =
        settings.value(QStringLiteral("calculator/multiBases")).toList();
    for (const QVariant &value : storedMultiBases) {
        const int base = value.toInt();
        if (BaseCodec::isValidBase(base) && !m_multiBases.contains(base)
            && m_multiBases.size() < 8)
            m_multiBases.append(base);
    }
    if (m_multiBases.isEmpty())
        m_multiBases = {2, 8, 10, 12, 16, 36, 60};
    if (!m_multiBases.contains(m_base) && m_multiBases.size() < 8)
        m_multiBases.append(m_base);
    if (m_calculatorSettings.rememberWindow) {
        const QByteArray geometry =
            settings.value(QStringLiteral("window/geometry")).toByteArray();
        if (!geometry.isEmpty())
            restoreGeometry(geometry);
    }

    m_wideKeys = width() >= 760;
    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("calculatorCentral"));
    auto *mainLayout = new QVBoxLayout(central);
    m_mainLayout = mainLayout;
    const int margin = m_calculatorSettings.compactMode ? 6 : 12;
    mainLayout->setContentsMargins(margin, margin, margin, margin);
    mainLayout->setSpacing(m_calculatorSettings.compactMode ? 4 : 10);

    // ------------------------------------------------------------------
    // 1. Header: mode switch (left) + base controls (right). Wraps to two
    //    lines on narrow windows.
    // ------------------------------------------------------------------
    auto *header = new QWidget(central);
    header->setObjectName(QStringLiteral("headerBar"));
    new UiStyle::FlowLayout(header, 0, 14, 8);

    m_modeCombo = new QComboBox(header);   // keeps the mode state; hidden
    m_modeCombo->setObjectName(QStringLiteral("modeSelector"));
    m_modeCombo->setAccessibleName(QStringLiteral("Calculator mode"));
    m_modeCombo->addItems({
        QStringLiteral("Standard"),
        QStringLiteral("Scientific"),
        QStringLiteral("Number Theory & Combinatorics"),
        QStringLiteral("Base Converter")
    });
    m_modeCombo->setCurrentIndex(int(m_mode));
    m_modeCombo->hide();

    auto *modeBar = new QFrame(header);
    modeBar->setObjectName(QStringLiteral("modeBar"));
    auto *modeBarLayout = new QHBoxLayout(modeBar);
    modeBarLayout->setContentsMargins(3, 3, 3, 3);
    modeBarLayout->setSpacing(2);
    auto *modeGroup = new QButtonGroup(modeBar);
    modeGroup->setExclusive(true);
    const QStringList modeLabels = {
        QStringLiteral("Standard"), QStringLiteral("Scientific"),
        QStringLiteral("Number Theory"), QStringLiteral("Converter")};
    const QStringList modeTips = {
        QStringLiteral("Standard"), QStringLiteral("Scientific"),
        QStringLiteral("Number Theory & Combinatorics"),
        QStringLiteral("Base Converter")};
    for (int index = 0; index < modeLabels.size(); ++index) {
        auto *segment = new QPushButton(modeLabels.at(index), modeBar);
        segment->setCheckable(true);
        segment->setToolTip(modeTips.at(index));
        segment->setAccessibleName(
            QStringLiteral("%1 mode").arg(modeTips.at(index)));
        UiStyle::setRole(segment, "seg");
        modeGroup->addButton(segment, index);
        modeBarLayout->addWidget(segment);
    }
    if (QAbstractButton *active = modeGroup->button(int(m_mode)))
        active->setChecked(true);
    connect(modeGroup, &QButtonGroup::idClicked, this,
            [this](int id) { m_modeCombo->setCurrentIndex(id); });
    connect(m_modeCombo, qOverload<int>(&QComboBox::currentIndexChanged),
            modeGroup, [modeGroup](int index) {
        if (QAbstractButton *button = modeGroup->button(index))
            button->setChecked(true);
    });
    header->layout()->addWidget(modeBar);

    auto *baseGroup = new QWidget(header);
    auto *baseGroupLayout = new QHBoxLayout(baseGroup);
    baseGroupLayout->setContentsMargins(0, 0, 0, 0);
    baseGroupLayout->setSpacing(6);
    auto *baseCaption = new QLabel(QStringLiteral("Base"), baseGroup);
    UiStyle::setRole(baseCaption, "caption");
    baseGroupLayout->addWidget(baseCaption);
    m_baseCombo = new QComboBox(baseGroup);
    m_baseCombo->setObjectName(QStringLiteral("baseCombo"));
    m_baseCombo->setAccessibleName(QStringLiteral("Number base"));
    m_baseCombo->setEditable(true);
    m_baseCombo->setInsertPolicy(QComboBox::NoInsert);
    m_baseCombo->setMaxVisibleItems(18);
    m_baseCombo->setMinimumWidth(92);
    m_baseCombo->setValidator(new QIntValidator(
        BaseCodec::kMinimumBase, BaseCodec::kMaximumBase, m_baseCombo));
    for (int base = BaseCodec::kMinimumBase;
         base <= BaseCodec::kMaximumBase; ++base)
        m_baseCombo->addItem(QString::number(base), base);
    m_baseCombo->setCurrentIndex(m_base - BaseCodec::kMinimumBase);
    baseGroupLayout->addWidget(m_baseCombo);

    auto *previousBaseButton =
        new QPushButton(QStringLiteral("Previous base"), baseGroup);
    previousBaseButton->setAccessibleName(QStringLiteral("Swap previous base"));
    UiStyle::setRole(previousBaseButton, "tool");
    baseGroupLayout->addWidget(previousBaseButton);
    connect(previousBaseButton, &QPushButton::clicked, this, [this] {
        const int previous = m_previousBase;
        if (BaseCodec::isValidBase(previous) && previous != m_base)
            setBase(previous);
    });

    auto *symbolsButton = new QPushButton(QStringLiteral("Symbols..."), baseGroup);
    symbolsButton->setObjectName(QStringLiteral("symbolsButton"));
    symbolsButton->setAccessibleName(QStringLiteral("Open digit symbols"));
    UiStyle::setRole(symbolsButton, "tool");
    baseGroupLayout->addWidget(symbolsButton);
    header->layout()->addWidget(baseGroup);
    mainLayout->addWidget(header);

    // ------------------------------------------------------------------
    // 2. Display card: expression, big result, status, progress.
    // ------------------------------------------------------------------
    auto *displayCard = new QFrame(central);
    displayCard->setObjectName(QStringLiteral("displayCard"));
    auto *cardLayout = new QVBoxLayout(displayCard);
    cardLayout->setContentsMargins(14, 8, 14, 8);
    cardLayout->setSpacing(4);

    m_expression = new ExpressionChipEdit(displayCard);
    m_expression->setObjectName(QStringLiteral("expressionLine"));
    m_expression->setAccessibleName(QStringLiteral("Expression line"));
    m_expression->setPlaceholderText(
        QStringLiteral("Type an expression, for example: (1 + 2) * 3"));
    m_expression->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_expression->setFixedHeight(46);   // re-scaled in applyLayoutStyle()
    m_expression->setTabChangesFocus(true);
    m_expressionHighlighter =
        new ExpressionHighlighter(m_expression->document());
    cardLayout->addWidget(m_expression);

    auto *cardRule = new QFrame(displayCard);
    cardRule->setObjectName(QStringLiteral("cardRule"));
    cardRule->setFixedHeight(1);
    cardLayout->addWidget(cardRule);

    m_displayScroll = new QScrollArea(displayCard);
    m_displayScroll->setObjectName(QStringLiteral("mainDisplay"));
    m_displayScroll->setAccessibleName(QStringLiteral("Main result display"));
    m_displayScroll->setWidgetResizable(false);
    m_displayScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_displayScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_displayScroll->setFrameShape(QFrame::NoFrame);
    m_display = new DigitDisplayWidget;
    m_display->setAccessibleName(QStringLiteral("Result digits"));
    m_displayScroll->setWidget(m_display);
    m_displayScroll->setMinimumHeight(m_display->minimumHeight() + 16);
    cardLayout->addWidget(m_displayScroll, 1);

    auto *footer = new QHBoxLayout;
    footer->setSpacing(8);
    m_statusLine = new QLabel(displayCard);
    m_statusLine->setObjectName(QStringLiteral("statusLine"));
    m_statusLine->setAccessibleName(QStringLiteral("Calculation status"));
    m_statusLine->setWordWrap(true);
    footer->addWidget(m_statusLine, 1);
    m_fullNumberButton = new QPushButton(
        QStringLiteral("Show full number"), displayCard);
    m_fullNumberButton->setAccessibleName(
        QStringLiteral("Show full number without scientific notation"));
    UiStyle::setRole(m_fullNumberButton, "tool");
    m_fullNumberButton->setVisible(false);
    footer->addWidget(m_fullNumberButton, 0, Qt::AlignRight | Qt::AlignVCenter);
    connect(m_fullNumberButton, &QPushButton::clicked,
            this, &MainWindow::showFullNumber);
    cardLayout->addLayout(footer);

    auto *progressRow = new QHBoxLayout;
    m_progressLabel = new QLabel(displayCard);
    m_progressLabel->setObjectName(QStringLiteral("calculationProgressLabel"));
    m_progressLabel->setAccessibleName(QStringLiteral("Calculation progress"));
    m_progressBar = new QProgressBar(displayCard);
    m_progressBar->setObjectName(QStringLiteral("calculationProgress"));
    m_progressBar->setAccessibleName(QStringLiteral("Calculation progress bar"));
    m_progressBar->setTextVisible(false);
    m_cancelButton = new QPushButton(QStringLiteral("Cancel"), displayCard);
    m_cancelButton->setObjectName(QStringLiteral("cancelCalculationButton"));
    m_cancelButton->setAccessibleName(QStringLiteral("Cancel calculation"));
    UiStyle::setRole(m_cancelButton, "tool");
    progressRow->addWidget(m_progressLabel);
    progressRow->addWidget(m_progressBar, 1);
    progressRow->addWidget(m_cancelButton);
    cardLayout->addLayout(progressRow);
    m_progressLabel->hide();
    m_progressBar->hide();
    m_cancelButton->hide();
    connect(m_cancelButton, &QPushButton::clicked,
            this, &MainWindow::cancelBackgroundWork);
    mainLayout->addWidget(displayCard);

    // ------------------------------------------------------------------
    // 3. Base chips (quick bases + two favourites) in a wrapping row.
    // ------------------------------------------------------------------
    auto *chipHost = new QWidget(central);
    chipHost->setObjectName(QStringLiteral("baseChips"));
    new UiStyle::FlowLayout(chipHost, 0, 6, 6);
    const QVector<int> bases = {2, 3, 8, 10, 12, 16, 20, 36, 60, 62,
                                100, 500, 1001};
    for (int base : bases) {
        auto *button = new QPushButton(QString::number(base), chipHost);
        button->setAccessibleName(QStringLiteral("Select base %1").arg(base));
        button->setToolTip(QStringLiteral("Switch to base %1").arg(base));
        button->setProperty("base", base);
        UiStyle::setRole(button, "chip");
        chipHost->layout()->addWidget(button);
        m_baseChips.append(button);
        connect(button, &QPushButton::clicked, this,
                [this, base] { setBase(base); });
    }
    for (int slot = 0; slot < 2; ++slot) {
        const QString key = QStringLiteral("calculator/favoriteBase%1")
                                .arg(slot + 1);
        const int favorite = qBound(
            BaseCodec::kMinimumBase,
            settings.value(key, slot == 0 ? 2 : 16).toInt(),
            BaseCodec::kMaximumBase);
        auto *button = new QPushButton(
            QStringLiteral("★ %1").arg(favorite), chipHost);
        button->setAccessibleName(
            QStringLiteral("Favorite base %1").arg(slot + 1));
        button->setToolTip(QStringLiteral(
            "Favorite base %1 - right-click to set it to the current base")
                               .arg(slot + 1));
        button->setProperty("favoriteBase", favorite);
        button->setProperty("base", favorite);
        UiStyle::setRole(button, "chipFav");
        button->setContextMenuPolicy(Qt::CustomContextMenu);
        chipHost->layout()->addWidget(button);
        m_baseChips.append(button);
        connect(button, &QPushButton::clicked, this, [this, button] {
            setBase(button->property("favoriteBase").toInt());
        });
        connect(button, &QWidget::customContextMenuRequested, this,
                [this, button, key, slot](const QPoint &point) {
            QMenu contextMenu(this);
            QAction *saveFavorite = contextMenu.addAction(
                QStringLiteral("Set current base (%1) as Favorite %2")
                    .arg(m_base).arg(slot + 1));
            if (contextMenu.exec(button->mapToGlobal(point)) == saveFavorite) {
                QSettings currentSettings;
                currentSettings.setValue(key, m_base);
                button->setProperty("favoriteBase", m_base);
                button->setProperty("base", m_base);
                button->setText(QStringLiteral("★ %1").arg(m_base));
                refreshBaseChips();
            }
        });
    }
    mainLayout->addWidget(chipHost);

    // ------------------------------------------------------------------
    // 4. Tools row (wraps): functions, digit index, copy, grid toggles.
    // ------------------------------------------------------------------
    auto *tools = new QWidget(central);
    tools->setObjectName(QStringLiteral("toolsBar"));
    new UiStyle::FlowLayout(tools, 0, 8, 6);

    auto *functionLibraryButton =
        new QPushButton(QStringLiteral("Functions..."), tools);
    functionLibraryButton->setObjectName(QStringLiteral("functionLibraryButton"));
    functionLibraryButton->setAccessibleName(QStringLiteral("Functions..."));
    UiStyle::setRole(functionLibraryButton, "tool");
    tools->layout()->addWidget(functionLibraryButton);
    connect(functionLibraryButton, &QPushButton::clicked,
            this, &MainWindow::showFunctionLibrary);

    auto *digitGroup = new QWidget(tools);
    auto *digitGroupLayout = new QHBoxLayout(digitGroup);
    digitGroupLayout->setContentsMargins(0, 0, 0, 0);
    digitGroupLayout->setSpacing(6);
    auto *digitCaption = new QLabel(QStringLiteral("Digit #"), digitGroup);
    UiStyle::setRole(digitCaption, "caption");
    digitGroupLayout->addWidget(digitCaption);
    m_digitIndex = new QSpinBox(digitGroup);
    m_digitIndex->setObjectName(QStringLiteral("digitIndex"));
    m_digitIndex->setAccessibleName(QStringLiteral("Digit index"));
    m_digitIndex->setRange(0, symbol.size() - 1);
    m_digitIndex->setKeyboardTracking(false);
    m_digitIndex->setMinimumWidth(84);
    digitGroupLayout->addWidget(m_digitIndex);
    auto *insertIndexButton = new QPushButton(QStringLiteral("Insert"), digitGroup);
    insertIndexButton->setAccessibleName(QStringLiteral("Insert digit index"));
    UiStyle::setRole(insertIndexButton, "tool");
    digitGroupLayout->addWidget(insertIndexButton);
    tools->layout()->addWidget(digitGroup);

    auto *copyButton = new QPushButton(QStringLiteral("Copy result..."), tools);
    copyButton->setAccessibleName(QStringLiteral("Copy result in a format"));
    UiStyle::setRole(copyButton, "tool");
    tools->layout()->addWidget(copyButton);
    auto *digitPanelButton =
        new QPushButton(QStringLiteral("Hide digit grid"), tools);
    digitPanelButton->setAccessibleName(QStringLiteral("Toggle digit grid"));
    UiStyle::setRole(digitPanelButton, "tool");
    tools->layout()->addWidget(digitPanelButton);
    auto *floatingGridButton =
        new QPushButton(QStringLiteral("Pop out grid"), tools);
    floatingGridButton->setAccessibleName(QStringLiteral("Pop out digit grid"));
    UiStyle::setRole(floatingGridButton, "tool");
    tools->layout()->addWidget(floatingGridButton);
    mainLayout->addWidget(tools);

    // ------------------------------------------------------------------
    // 5. Converter row (only visible in Base Converter mode).
    // ------------------------------------------------------------------
    m_converterControls = new QStackedWidget(central);
    auto *converterRow = new QWidget(m_converterControls);
    auto *converterLayout = new QHBoxLayout(converterRow);
    converterLayout->setContentsMargins(0, 0, 0, 0);
    converterLayout->setSpacing(8);
    auto *fromCaption = new QLabel(QStringLiteral("Convert from"), converterRow);
    UiStyle::setRole(fromCaption, "caption");
    converterLayout->addWidget(fromCaption);
    m_converterInputBase = new QComboBox(converterRow);
    m_converterInputBase->setAccessibleName(QStringLiteral("Converter input base"));
    m_converterInputBase->setEditable(true);
    m_converterInputBase->setValidator(new QIntValidator(
        BaseCodec::kMinimumBase, BaseCodec::kMaximumBase, m_converterInputBase));
    m_converterOutputBase = new QComboBox(converterRow);
    m_converterOutputBase->setAccessibleName(QStringLiteral("Converter output base"));
    m_converterOutputBase->setEditable(true);
    m_converterOutputBase->setValidator(new QIntValidator(
        BaseCodec::kMinimumBase, BaseCodec::kMaximumBase, m_converterOutputBase));
    for (int base = BaseCodec::kMinimumBase;
         base <= BaseCodec::kMaximumBase; ++base) {
        const QString label = QString::number(base);
        m_converterInputBase->addItem(label, base);
        m_converterOutputBase->addItem(label, base);
    }
    m_converterInputBase->setCurrentIndex(m_converterFrom - BaseCodec::kMinimumBase);
    m_converterOutputBase->setCurrentIndex(m_converterTo - BaseCodec::kMinimumBase);
    converterLayout->addWidget(m_converterInputBase, 1);
    auto *toCaption = new QLabel(QStringLiteral("to"), converterRow);
    UiStyle::setRole(toCaption, "caption");
    converterLayout->addWidget(toCaption);
    converterLayout->addWidget(m_converterOutputBase, 1);
    auto *convertAction = new QPushButton(QStringLiteral("Convert"), converterRow);
    convertAction->setObjectName(QStringLiteral("convertButton"));
    convertAction->setAccessibleName(QStringLiteral("Convert between bases"));
    UiStyle::setRole(convertAction, "tool");
    converterLayout->addWidget(convertAction);
    m_converterControls->addWidget(new QWidget(m_converterControls));
    m_converterControls->addWidget(converterRow);
    m_converterControls->setCurrentIndex(
        m_mode == Mode::BaseConverter ? 1 : 0);
    m_converterControls->setVisible(m_mode == Mode::BaseConverter);
    mainLayout->addWidget(m_converterControls);

    // ------------------------------------------------------------------
    // 6. Keys: [ function keypad over digit panel ] [ command pad ]
    // ------------------------------------------------------------------
    m_keysArea = new QWidget(central);
    m_keysArea->setObjectName(QStringLiteral("keysArea"));
    auto *keysGrid = new QGridLayout(m_keysArea);
    keysGrid->setContentsMargins(0, 0, 0, 0);
    keysGrid->setHorizontalSpacing(10);
    keysGrid->setVerticalSpacing(8);

    m_keypad = new QWidget(m_keysArea);
    m_keypad->setObjectName(QStringLiteral("modeKeypad"));
    m_keypadLayout = new QGridLayout(m_keypad);
    m_keypadLayout->setContentsMargins(0, 0, 0, 0);
    m_keypadLayout->setSpacing(6);

    m_digitPanel = new QWidget(m_keysArea);
    m_digitPanel->setObjectName(QStringLiteral("adaptiveDigitPanel"));
    m_digitLayout = new QGridLayout(m_digitPanel);
    m_digitLayout->setContentsMargins(0, 0, 0, 0);
    m_digitLayout->setSpacing(6);

    m_commandPad = new QWidget(m_keysArea);
    m_commandPad->setObjectName(QStringLiteral("commandPad"));
    m_commandPad->setMinimumWidth(124);
    auto *padLayout = new QGridLayout(m_commandPad);
    padLayout->setContentsMargins(0, 0, 0, 0);
    padLayout->setSpacing(6);
    auto addPadKey = [pad = m_commandPad, padLayout](
                         const QString &text, const char *role, int padRow,
                         int padColumn, int columnSpan,
                         const QString &accessible) {
        auto *button = new QPushButton(text, pad);
        button->setAccessibleName(accessible);
        button->setToolTip(accessible);
        UiStyle::styleKey(button, role);
        padLayout->addWidget(button, padRow, padColumn, 1, columnSpan);
        return button;
    };
    auto *clearKey = addPadKey(QStringLiteral("C"), "clear", 0, 0, 1,
                               QStringLiteral("Clear expression"));
    connect(clearKey, &QPushButton::clicked, this, &MainWindow::clearExpression);
    auto *backspaceKey = addPadKey(QStringLiteral("⌫"), "op", 0, 1, 1,
                                   QStringLiteral("Backspace"));
    connect(backspaceKey, &QPushButton::clicked, this, [this] {
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Backspace, Qt::NoModifier);
        QCoreApplication::sendEvent(m_expression, &press);
        m_expression->setFocus();
    });
    struct PadOperator {
        QString label;
        QString snippet;
        QString name;
        const char *role;
        int row;
        int column;
    };
    const PadOperator padOperators[] = {
        {QStringLiteral("÷"), QStringLiteral("/"), QStringLiteral("Divide"), "op", 1, 0},
        {QStringLiteral("×"), QStringLiteral("*"), QStringLiteral("Multiply"), "op", 1, 1},
        {QStringLiteral("−"), QStringLiteral("-"), QStringLiteral("Subtract"), "op", 2, 0},
        {QStringLiteral("+"), QStringLiteral("+"), QStringLiteral("Add"), "op", 2, 1},
        {QStringLiteral("^"), QStringLiteral("^"), QStringLiteral("Power"), "op", 3, 0},
        {QStringLiteral("%"), QStringLiteral("%"), QStringLiteral("Percent or modulo"), "op", 3, 1},
        {QStringLiteral("."), QStringLiteral("."), QStringLiteral("Radix point"), "fn", 4, 0},
        {QStringLiteral(","), QStringLiteral(","), QStringLiteral("Argument separator"), "fn", 4, 1},
    };
    for (const PadOperator &op : padOperators) {
        auto *key = addPadKey(op.label, op.role, op.row, op.column, 1, op.name);
        const QString snippet = op.snippet;
        connect(key, &QPushButton::clicked, this,
                [this, snippet] { insertSnippet(snippet); });
    }
    auto *equalsButton = addPadKey(QStringLiteral("="), "accent", 5, 0, 2,
                                   QStringLiteral("Evaluate expression"));
    equalsButton->setObjectName(QStringLiteral("equalsButton"));
    for (int padRow = 0; padRow < 6; ++padRow)
        padLayout->setRowStretch(padRow, 1);
    padLayout->setColumnStretch(0, 1);
    padLayout->setColumnStretch(1, 1);

    keysGrid->addWidget(m_keypad, 0, 0);
    keysGrid->addWidget(m_digitPanel, 1, 0);
    keysGrid->addWidget(m_commandPad, 0, 1, 2, 1);
    keysGrid->setColumnStretch(0, 5);
    keysGrid->setColumnStretch(1, 1);
    keysGrid->setRowStretch(0, 0);
    keysGrid->setRowStretch(1, 1);
    mainLayout->addWidget(m_keysArea, 1);

    auto *centralScroll = new QScrollArea(this);
    centralScroll->setObjectName(QStringLiteral("mainContentScrollArea"));
    centralScroll->setAccessibleName(QStringLiteral("Calculator controls"));
    centralScroll->setWidgetResizable(true);
    centralScroll->setFrameShape(QFrame::NoFrame);
    centralScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    centralScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    central->setMinimumSize(0, 0);
    centralScroll->setWidget(central);
    setCentralWidget(centralScroll);
    setDockOptions(QMainWindow::AllowTabbedDocks
                   | QMainWindow::AnimatedDocks
                   | QMainWindow::GroupedDragging);
    setWindowFlag(Qt::WindowStaysOnTopHint,
                  m_calculatorSettings.alwaysOnTop);
    statusBar()->setVisible(false);
    const QString appDataPath =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!appDataPath.isEmpty()) {
        QDir directory;
        if (!directory.mkpath(appDataPath))
            m_persistenceError = QStringLiteral("Cannot create the app data directory.");
        m_historyFilePath = QDir(appDataPath).filePath(
            QStringLiteral("history.json"));
        m_memoryFilePath = QDir(appDataPath).filePath(
            QStringLiteral("memory.json"));
    } else {
        m_persistenceError = QStringLiteral("App data location is unavailable.");
    }
    createDockPanels();
    const QByteArray windowState =
        settings.value(QStringLiteral("window/state")).toByteArray();
    if (m_calculatorSettings.rememberWindow && !windowState.isEmpty())
        restoreState(windowState);
    applyTheme();
    m_previewTimer = new QTimer(this);
    m_previewTimer->setObjectName(QStringLiteral("expressionPreviewTimer"));
    m_previewTimer->setSingleShot(true);
    m_previewTimer->setInterval(120);
    connect(m_previewTimer, &QTimer::timeout, this,
            [this] { evaluateExpression(false); });
    connect(equalsButton, &QPushButton::clicked, this,
            [this] { evaluateExpression(true); });
    connect(m_expression, &QPlainTextEdit::textChanged, this, [this] {
        if (m_evaluationCancel)
            m_evaluationCancel->store(true, std::memory_order_relaxed);
        ++m_evaluationGeneration;
        m_lastResult.success = false;
        updateBitPanel();
        m_expressionBase = m_mode == Mode::BaseConverter
            ? m_converterFrom : m_base;
        m_previewTimer->start();
    });
    m_expression->installEventFilter(this);
    connect(symbolsButton, &QPushButton::clicked,
            this, &MainWindow::openSymbolsPopup);
    connect(insertIndexButton, &QPushButton::clicked, this,
            &MainWindow::insertIndexDigit);
    connect(m_digitIndex, &QSpinBox::editingFinished, this,
            &MainWindow::insertIndexDigit);
    connect(copyButton, &QPushButton::clicked, this,
            &MainWindow::showCopyMenu);
    connect(digitPanelButton, &QPushButton::clicked, this, [this, digitPanelButton] {
        m_digitPanelVisible = !m_digitPanelVisible;
        m_digitPanel->setVisible(m_digitPanelVisible);
        digitPanelButton->setText(m_digitPanelVisible
                                      ? QStringLiteral("Hide digit grid")
                                      : QStringLiteral("Show digit grid"));
    });
    connect(floatingGridButton, &QPushButton::clicked,
            this, &MainWindow::openSymbolsPopup);
    connect(m_modeCombo, qOverload<int>(&QComboBox::currentIndexChanged),
            this, [this](int index) {
        setMode(static_cast<Mode>(qBound(0, index, 3)));
    });
    connect(m_baseCombo, qOverload<int>(&QComboBox::currentIndexChanged),
            this, [this](int index) {
        if (index >= 0)
            setBase(m_baseCombo->itemData(index).toInt());
    });
    connect(m_baseCombo->lineEdit(), &QLineEdit::editingFinished, this, [this] {
        bool ok = false;
        const int base = m_baseCombo->currentText().toInt(&ok);
        if (ok && BaseCodec::isValidBase(base)) {
            setBase(base);
        } else {
            m_baseCombo->setCurrentIndex(m_base - BaseCodec::kMinimumBase);
            m_statusLine->setText(
                QStringLiteral("Base must be between 2 and 1001."));
        }
    });
    connect(m_converterInputBase, qOverload<int>(&QComboBox::currentIndexChanged),
            this, [this](int index) {
        if (index < 0 || m_mode != Mode::BaseConverter)
            return;
        const int base = m_converterInputBase->itemData(index).toInt();
        if (BaseCodec::isValidBase(base)) {
            m_converterFrom = base;
            m_expressionBase = base;
            saveSettings();
            rebuildDigitPanel();
            if (m_symbolsDialog && m_symbolsModel) {
                m_symbolsModel->setBase(base);
                m_symbolsDialog->setWindowTitle(
                    QStringLiteral("Symbols — Base %1").arg(base));
            }
            evaluateExpression(false);
            updateHistoryPanel();
            updateMemoryPanel();
        }
    });
    connect(m_converterOutputBase,
            qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int index) {
        if (index < 0 || m_mode != Mode::BaseConverter)
            return;
        const int base = m_converterOutputBase->itemData(index).toInt();
        if (BaseCodec::isValidBase(base)) {
            m_converterTo = base;
            m_base = base;
            m_baseCombo->setCurrentIndex(base - BaseCodec::kMinimumBase);
            saveSettings();
            evaluateExpression(false);
            updateHistoryPanel();
            updateMemoryPanel();
        }
    });
    connect(convertAction, &QPushButton::clicked,
            this, [this] { evaluateExpression(true); });
    connect(m_baseCombo, qOverload<int>(&QComboBox::currentIndexChanged),
            this, [this] { refreshBaseChips(); });
    buildMenus();

    m_expression->setPlainText(QStringLiteral("0"));
    loadPersistentData();
    refreshBaseChips();
    updateRecentAndFavouriteDigits();
    rebuildKeypad();
    rebuildDigitPanel();
    updateHistoryPanel();
    updateMemoryPanel();
    updateStatus();
    updateDisplay();
    if (!m_persistenceError.isEmpty())
        m_statusLine->setText(m_persistenceError);
    QWidget::setTabOrder(m_expression, equalsButton);
    QWidget::setTabOrder(equalsButton, m_fullNumberButton);
    QWidget::setTabOrder(m_fullNumberButton, m_baseCombo);
    QWidget::setTabOrder(m_baseCombo, previousBaseButton);
    QWidget::setTabOrder(previousBaseButton, symbolsButton);
    QWidget::setTabOrder(symbolsButton, m_modeCombo);
    QWidget::setTabOrder(m_modeCombo, m_digitIndex);
    QWidget::setTabOrder(m_digitIndex, insertIndexButton);
    QWidget::setTabOrder(insertIndexButton, copyButton);
    QWidget::setTabOrder(copyButton, digitPanelButton);
    QWidget::setTabOrder(digitPanelButton, floatingGridButton);
    QWidget::setTabOrder(floatingGridButton, m_converterInputBase);
    QWidget::setTabOrder(m_converterInputBase, m_converterOutputBase);
    QWidget::setTabOrder(m_converterOutputBase, convertAction);
    if (QPushButton *firstKey = m_keypad->findChild<QPushButton *>()) {
        QWidget::setTabOrder(convertAction, firstKey);
        if (QPushButton *firstDigit = m_digitPanel->findChild<QPushButton *>())
            QWidget::setTabOrder(firstKey, firstDigit);
    }
    ensureAccessibleNames(this);
}

MainWindow::~MainWindow()
{
    cancelBackgroundWork();
    for (auto *watcher : std::as_const(m_evaluationWatchers))
        watcher->waitForFinished();
    for (auto *watcher : std::as_const(m_fullNumberWatchers))
        watcher->waitForFinished();
    for (auto *watcher : std::as_const(m_fractionWatchers))
        watcher->waitForFinished();
    for (auto *watcher : std::as_const(m_multiBaseWatchers))
        watcher->waitForFinished();
    for (auto *watcher : std::as_const(m_copyWatchers))
        watcher->waitForFinished();
    for (auto *watcher : std::as_const(m_historyRenderWatchers))
        watcher->waitForFinished();
    for (auto *watcher : std::as_const(m_memoryRenderWatchers))
        watcher->waitForFinished();
    for (auto *watcher : std::as_const(m_historyExportWatchers))
        watcher->waitForFinished();
    if (qApp)
        qApp->removeEventFilter(this);
}

void MainWindow::applyCommandLineArguments(const QStringList &arguments)
{
    const CalculatorCommandLine parsed =
        parseCalculatorCommandLine(arguments);
    QStringList messages = parsed.errors;
    if (parsed.base) {
        if (m_mode == Mode::BaseConverter) {
            m_converterInputBase->setCurrentIndex(
                *parsed.base - BaseCodec::kMinimumBase);
        } else {
            setBase(*parsed.base);
        }
    }

    if (parsed.hasValue) {
        const QStringList indexes =
            parsed.value.split(QLatin1Char(','), Qt::KeepEmptyParts);
        bool valid = !indexes.isEmpty();
        QVector<int> digitIndexes;
        for (const QString &field : indexes) {
            QString indexText = field.trimmed();
            if (indexText.startsWith(QLatin1Char('i'), Qt::CaseInsensitive))
                indexText.remove(0, 1);
            bool ok = false;
            const int index = indexText.toInt(&ok);
            if (!ok || index < 0 || index >= symbol.size()
                || index >= m_expressionBase) {
                valid = false;
                break;
            }
            digitIndexes.append(index);
        }
        if (valid) {
            m_expression->clear();
            QTextCursor cursor = m_expression->textCursor();
            for (int digit : digitIndexes) {
                QTextCharFormat format = cursor.charFormat();
                format.setProperty(kProtectedDigitProperty, digit);
                cursor.insertText(symbol.at(digit), format);
                format.clearProperty(kProtectedDigitProperty);
                cursor.setCharFormat(format);
            }
            m_expression->setTextCursor(cursor);
        } else {
            messages.append(QStringLiteral(
                "Ignoring invalid --value; expected comma-separated digit "
                "indexes valid in the selected base."));
        }
    }
    if (parsed.hasExpression)
        m_expression->setPlainText(parsed.expression);

    m_previewTimer->stop();
    evaluateExpression(false);
    if (!messages.isEmpty())
        m_statusLine->setText(messages.join(QLatin1Char(' ')));
    showNormal();
    raise();
    activateWindow();
    m_expression->setFocus();
}

void MainWindow::buildMenus()
{
    QMenu *fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
    QAction *copyAction = fileMenu->addAction(QStringLiteral("&Copy"));
    copyAction->setShortcut(QKeySequence::Copy);
    connect(copyAction, &QAction::triggered, this, [this] {
        const QString selected = m_expression->textCursor().selectedText();
        if (!selected.isEmpty())
            QApplication::clipboard()->setText(selected);
        else
            showCopyMenu();
    });
    QAction *pasteAction = fileMenu->addAction(QStringLiteral("&Paste"));
    pasteAction->setShortcut(QKeySequence::Paste);
    connect(pasteAction, &QAction::triggered,
            this, &MainWindow::pasteExpression);
    QAction *exportHistoryAction =
        fileMenu->addAction(QStringLiteral("Export history..."));
    connect(exportHistoryAction, &QAction::triggered,
            this, &MainWindow::exportHistory);
    fileMenu->addSeparator();
    QAction *exitAction = fileMenu->addAction(QStringLiteral("E&xit"));
    connect(exitAction, &QAction::triggered, this, &QWidget::close);

    QMenu *editMenu = menuBar()->addMenu(QStringLiteral("&Edit"));
    QAction *undoAction = editMenu->addAction(QStringLiteral("&Undo"));
    undoAction->setShortcut(QKeySequence::Undo);
    connect(undoAction, &QAction::triggered, m_expression,
            &QPlainTextEdit::undo);
    QAction *redoAction = editMenu->addAction(QStringLiteral("&Redo"));
    redoAction->setShortcut(QKeySequence::Redo);
    connect(redoAction, &QAction::triggered, m_expression,
            &QPlainTextEdit::redo);
    editMenu->addSeparator();
    QAction *clearEntryAction = editMenu->addAction(QStringLiteral("Clear entry (CE)"));
    connect(clearEntryAction, &QAction::triggered,
            this, &MainWindow::clearExpression);
    QAction *clearAllAction = editMenu->addAction(QStringLiteral("Clear all (C)"));
    connect(clearAllAction, &QAction::triggered,
            this, &MainWindow::clearExpression);

    QMenu *modeMenu = menuBar()->addMenu(QStringLiteral("&Mode"));
    auto *modeGroup = new QActionGroup(this);
    modeGroup->setExclusive(true);
    const QStringList modes = {
        QStringLiteral("Standard"),
        QStringLiteral("Scientific"),
        QStringLiteral("Number Theory & Combinatorics"),
        QStringLiteral("Base Converter")
    };
    for (int index = 0; index < modes.size(); ++index) {
        QAction *modeAction = modeMenu->addAction(modes.at(index));
        modeAction->setCheckable(true);
        modeGroup->addAction(modeAction);
        modeAction->setChecked(index == int(m_mode));
        connect(modeAction, &QAction::triggered, this, [this, index] {
            setMode(static_cast<Mode>(index));
        });
    }

    QMenu *viewMenu = menuBar()->addMenu(QStringLiteral("&View"));
    viewMenu->addAction(m_multiBaseDock->toggleViewAction());
    viewMenu->addAction(m_historyDock->toggleViewAction());
    viewMenu->addAction(m_memoryDock->toggleViewAction());
    QAction *digitGridAction =
        viewMenu->addAction(QStringLiteral("Digit grid"));
    digitGridAction->setCheckable(true);
    digitGridAction->setChecked(m_digitPanelVisible);
    connect(digitGridAction, &QAction::toggled, this, [this](bool visible) {
        m_digitPanelVisible = visible;
        m_digitPanel->setVisible(visible);
    });
    viewMenu->addSeparator();
    QAction *compactAction = viewMenu->addAction(QStringLiteral("Compact"));
    compactAction->setObjectName(QStringLiteral("compactModeAction"));
    compactAction->setCheckable(true);
    compactAction->setChecked(m_calculatorSettings.compactMode);
    connect(compactAction, &QAction::toggled, this, [this](bool compact) {
        m_calculatorSettings.compactMode = compact;
        m_mainLayout->setSpacing(compact ? 4 : 10);
        m_mainLayout->setContentsMargins(
            compact ? 6 : 12, compact ? 6 : 12,
            compact ? 6 : 12, compact ? 6 : 12);
        saveSettings();
    });
    QAction *alwaysOnTopAction =
        viewMenu->addAction(QStringLiteral("Always on top"));
    alwaysOnTopAction->setObjectName(QStringLiteral("alwaysOnTopAction"));
    alwaysOnTopAction->setCheckable(true);
    alwaysOnTopAction->setChecked(m_calculatorSettings.alwaysOnTop);
    connect(alwaysOnTopAction, &QAction::toggled, this, [this](bool enabled) {
        m_calculatorSettings.alwaysOnTop = enabled;
        setWindowFlag(Qt::WindowStaysOnTopHint, enabled);
        show();
        saveSettings();
    });
    viewMenu->addSeparator();
    QAction *zoomInAction = viewMenu->addAction(QStringLiteral("Zoom in"));
    zoomInAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Plus));
    connect(zoomInAction, &QAction::triggered, this, [this] {
        m_zoomStep = qMin(12, m_zoomStep + 1);
        applyZoom();
        saveSettings();
    });
    QAction *zoomOutAction = viewMenu->addAction(QStringLiteral("Zoom out"));
    zoomOutAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Minus));
    connect(zoomOutAction, &QAction::triggered, this, [this] {
        m_zoomStep = qMax(-6, m_zoomStep - 1);
        applyZoom();
        saveSettings();
    });
    QAction *resetZoomAction =
        viewMenu->addAction(QStringLiteral("Reset zoom"));
    resetZoomAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_0));
    connect(resetZoomAction, &QAction::triggered, this, [this] {
        m_zoomStep = 0;
        applyZoom();
        saveSettings();
    });
    QMenu *themeMenu = viewMenu->addMenu(QStringLiteral("Theme"));
    themeMenu->setObjectName(QStringLiteral("themeMenu"));
    auto *themeGroup = new QActionGroup(themeMenu);
    themeGroup->setExclusive(true);
    const QStringList themes = {
        QStringLiteral("System"), QStringLiteral("Light"),
        QStringLiteral("Dark"), QStringLiteral("High-contrast")
    };
    for (const QString &theme : themes) {
        QAction *themeAction = themeMenu->addAction(theme);
        themeAction->setCheckable(true);
        themeAction->setChecked(m_calculatorSettings.theme == theme);
        themeGroup->addAction(themeAction);
        connect(themeAction, &QAction::triggered, this, [this, theme] {
            m_calculatorSettings.theme = theme;
            applyTheme();
            saveSettings();
        });
    }

    QMenu *toolsMenu = menuBar()->addMenu(QStringLiteral("&Tools"));
    QAction *settingsAction = toolsMenu->addAction(QStringLiteral("&Settings..."));
    connect(settingsAction, &QAction::triggered,
            this, &MainWindow::showSettings);
    QAction *checkGlyphsAction =
        toolsMenu->addAction(QStringLiteral("&Check Glyphs"));
    connect(checkGlyphsAction, &QAction::triggered,
            this, &MainWindow::checkGlyphs);
    QAction *glyphReportAction =
        toolsMenu->addAction(QStringLiteral("Glyph &report"));
    connect(glyphReportAction, &QAction::triggered,
            this, &MainWindow::showGlyphReport);
    QAction *fractionInfoAction =
        toolsMenu->addAction(QStringLiteral("Fraction info"));
    connect(fractionInfoAction, &QAction::triggered,
            this, &MainWindow::showFractionInfo);

    QMenu *helpMenu = menuBar()->addMenu(QStringLiteral("&Help"));
    QAction *shortcutsAction = helpMenu->addAction(QStringLiteral("Shortcuts"));
    shortcutsAction->setShortcut(QKeySequence(Qt::Key_F1));
    connect(shortcutsAction, &QAction::triggered,
            this, &MainWindow::showShortcuts);
    QAction *aboutAction = helpMenu->addAction(QStringLiteral("&About"));
    connect(aboutAction, &QAction::triggered, this, [this] {
        QMessageBox::about(
            this, QStringLiteral("About NS Calculator"),
            QStringLiteral(
                "NS Calculator %1\n"
                "Tankala Labs Studio\n\n"
                "Build date: %2\n"
                "Qt %3\n\n"
                "Credits:\n"
                " - The Qt Project (Qt %3)\n"
                " - NS Calculator contributors\n"
                " - Font fallbacks: system fonts only "
                "(Segoe UI, Yu Gothic UI, MS Gothic, Microsoft YaHei UI, "
                "Noto Sans, DejaVu Sans); no fonts are bundled.\n\n"
                "License: pending (see LICENSE.todo).")
                .arg(QCoreApplication::applicationVersion(),
                    QString::fromLatin1(__DATE__),
                    QString::fromLatin1(QT_VERSION_STR)));
    });
}

void MainWindow::createDockPanels()
{
    m_historyDock = new QDockWidget(QStringLiteral("History"), this);
    m_historyDock->setObjectName(QStringLiteral("historyDock"));
    m_historyDock->setAccessibleName(QStringLiteral("History panel"));
    auto *historyContent = new QWidget(m_historyDock);
    auto *historyLayout = new QVBoxLayout(historyContent);
    historyLayout->setContentsMargins(10, 10, 10, 10);
    historyLayout->setSpacing(8);
    auto *historyControls = new QHBoxLayout;
    historyControls->addWidget(new QLabel(QStringLiteral("Show in"), historyContent));
    m_historyBaseSelector = new QComboBox(historyContent);
    m_historyBaseSelector->setAccessibleName(QStringLiteral("History display base"));
    m_historyBaseSelector->addItems({QStringLiteral("Current base"),
                                     QStringLiteral("Original base")});
    historyControls->addWidget(m_historyBaseSelector, 1);
    auto *exportButton = new QPushButton(QStringLiteral("Export..."), historyContent);
    exportButton->setAccessibleName(QStringLiteral("Export history"));
    historyControls->addWidget(exportButton);
    historyLayout->addLayout(historyControls);
    m_historyList = new QListWidget(historyContent);
    m_historyList->setAccessibleName(QStringLiteral("Calculation history"));
    m_historyList->setContextMenuPolicy(Qt::CustomContextMenu);
    historyLayout->addWidget(m_historyList, 1);
    auto *clearHistoryButton =
        new QPushButton(QStringLiteral("Clear all"), historyContent);
    clearHistoryButton->setAccessibleName(QStringLiteral("Clear all history"));
    historyLayout->addWidget(clearHistoryButton);
    m_historyDock->setWidget(historyContent);
    addDockWidget(Qt::RightDockWidgetArea, m_historyDock);
    m_historyDock->hide();

    m_historyClickTimer = new QTimer(this);
    m_historyClickTimer->setSingleShot(true);
    m_historyClickTimer->setInterval(260);
    connect(m_historyClickTimer, &QTimer::timeout,
            this, &MainWindow::restoreHistorySelection);
    connect(m_historyList, &QListWidget::itemClicked, this,
            [this](QListWidgetItem *item) {
        m_pendingHistoryRow = item->data(Qt::UserRole).toInt();
        m_historyClickTimer->start();
    });
    connect(m_historyList, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem *item) {
        m_historyClickTimer->stop();
        const int row = item->data(Qt::UserRole).toInt();
        if (row < 0 || row >= m_history.entries().size())
            return;
        const HistoryEntry &entry = m_history.entries().at(row);
        const int base = m_mode == Mode::BaseConverter
            ? m_converterFrom : m_expressionBase;
        insertValue(entry.result, base);
    });
    connect(m_historyBaseSelector, qOverload<int>(&QComboBox::currentIndexChanged),
            this, [this] { updateHistoryPanel(); });
    connect(exportButton, &QPushButton::clicked,
            this, &MainWindow::exportHistory);
    connect(clearHistoryButton, &QPushButton::clicked, this, [this] {
        if (m_history.entries().isEmpty())
            return;
        if (QMessageBox::question(
                this, QStringLiteral("Clear history"),
                QStringLiteral("Delete all history entries?"))
            != QMessageBox::Yes)
            return;
        m_history.clear();
        savePersistentData();
        updateHistoryPanel();
    });
    connect(m_historyList, &QWidget::customContextMenuRequested,
            this, [this](const QPoint &position) {
        QListWidgetItem *item = m_historyList->itemAt(position);
        if (!item)
            return;
        const int row = item->data(Qt::UserRole).toInt();
        if (row < 0 || row >= m_history.entries().size())
            return;
        QMenu contextMenu(m_historyList);
        QMenu *copyMenu = contextMenu.addMenu(QStringLiteral("Copy result as"));
        const QStringList formats = {
            QStringLiteral("Symbol string"), QStringLiteral("Index list"),
            QStringLiteral("Parenthesized indices"),
            QStringLiteral("Decimal value"), QStringLiteral("LaTeX")
        };
        for (int format = 0; format < formats.size(); ++format) {
            QAction *action = copyMenu->addAction(formats.at(format));
            action->setData(format);
        }
        QAction *pinAction = contextMenu.addAction(
            m_history.entries().at(row).pinned
                ? QStringLiteral("Unpin") : QStringLiteral("Pin"));
        QAction *deleteAction =
            contextMenu.addAction(QStringLiteral("Delete"));
        QAction *selected = contextMenu.exec(
            m_historyList->mapToGlobal(position));
        if (!selected)
            return;
        if (copyMenu->actions().contains(selected)) {
            copyHistoryEntry(row, selected->data().toInt());
        } else if (selected == pinAction) {
            const bool pinned = !m_history.entries().at(row).pinned;
            m_history.setPinned(row, pinned);
            savePersistentData();
            updateHistoryPanel();
        } else if (selected == deleteAction) {
            m_history.removeAt(row);
            savePersistentData();
            updateHistoryPanel();
        }
    });

    m_memoryDock = new QDockWidget(QStringLiteral("Memory & Variables"), this);
    m_memoryDock->setObjectName(QStringLiteral("memoryDock"));
    m_memoryDock->setAccessibleName(QStringLiteral("Memory and variables panel"));
    auto *memoryContent = new QWidget(m_memoryDock);
    auto *memoryLayout = new QVBoxLayout(memoryContent);
    memoryLayout->setContentsMargins(10, 10, 10, 10);
    memoryLayout->setSpacing(8);
    memoryLayout->addWidget(new QLabel(QStringLiteral("Memory list"), memoryContent));
    m_memoryList = new QListWidget(memoryContent);
    m_memoryList->setAccessibleName(QStringLiteral("Memory list"));
    m_memoryList->setContextMenuPolicy(Qt::CustomContextMenu);
    memoryLayout->addWidget(m_memoryList, 1);
    memoryLayout->addWidget(
        new QLabel(QStringLiteral("Variables x, y, z"), memoryContent));
    m_variableList = new QListWidget(memoryContent);
    m_variableList->setAccessibleName(QStringLiteral("Stored variables"));
    m_variableList->setContextMenuPolicy(Qt::CustomContextMenu);
    memoryLayout->addWidget(m_variableList, 1);
    auto *storeButtons = new QHBoxLayout;
    for (const QString &name : {QStringLiteral("x"), QStringLiteral("y"),
                                QStringLiteral("z")}) {
        auto *button = new QPushButton(
            QStringLiteral("Store to %1").arg(name), memoryContent);
        button->setAccessibleName(QStringLiteral("Store result to %1").arg(name));
        storeButtons->addWidget(button);
        connect(button, &QPushButton::clicked, this,
                [this, name] { saveVariable(name); });
    }
    memoryLayout->addLayout(storeButtons);
    m_memoryDock->setWidget(memoryContent);
    addDockWidget(Qt::RightDockWidgetArea, m_memoryDock);
    m_memoryDock->hide();
    connect(m_memoryList, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem *item) {
        const int index = item->data(Qt::UserRole).toInt();
        if (index >= 0 && index < m_memoryStack.size()) {
            const int base = m_mode == Mode::BaseConverter
                ? m_converterFrom : m_expressionBase;
            insertValue(m_memoryStack.values().at(index), base);
        }
    });
    connect(m_memoryList, &QWidget::customContextMenuRequested,
            this, [this](const QPoint &position) {
        QListWidgetItem *item = m_memoryList->itemAt(position);
        if (!item)
            return;
        const int index = item->data(Qt::UserRole).toInt();
        QMenu menu(m_memoryList);
        QAction *recall = menu.addAction(QStringLiteral("Recall"));
        QAction *remove = menu.addAction(QStringLiteral("Delete"));
        QAction *selected = menu.exec(m_memoryList->mapToGlobal(position));
        if (index < 0 || index >= m_memoryStack.size())
            return;
        if (selected == recall) {
            const int base = m_mode == Mode::BaseConverter
                ? m_converterFrom : m_expressionBase;
            insertValue(m_memoryStack.values().at(index), base);
        } else if (selected == remove) {
            m_memoryStack.removeAt(index);
            savePersistentData();
            updateMemoryPanel();
            updateStatus();
        }
    });
    connect(m_variableList, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem *item) {
        insertSnippet(item->data(Qt::UserRole).toString());
    });
    connect(m_variableList, &QWidget::customContextMenuRequested,
            this, [this](const QPoint &position) {
        QListWidgetItem *item = m_variableList->itemAt(position);
        if (!item)
            return;
        const QString name = item->data(Qt::UserRole).toString();
        QMenu menu(m_variableList);
        QAction *remove = menu.addAction(QStringLiteral("Delete variable"));
        if (menu.exec(m_variableList->mapToGlobal(position)) == remove) {
            m_variables.remove(name);
            savePersistentData();
            updateMemoryPanel();
            evaluateExpression(false);
        }
    });

    m_multiBaseDock = new QDockWidget(QStringLiteral("Multi-base"), this);
    m_multiBaseDock->setObjectName(QStringLiteral("multiBaseDock"));
    m_multiBaseDock->setAccessibleName(QStringLiteral("Multi-base panel"));
    auto *multiBaseContent = new QWidget(m_multiBaseDock);
    auto *multiBaseLayout = new QVBoxLayout(multiBaseContent);
    multiBaseLayout->setContentsMargins(10, 10, 10, 10);
    multiBaseLayout->setSpacing(8);
    auto *baseSelection = new QHBoxLayout;
    m_multiBaseEdit = new QLineEdit(multiBaseContent);
    m_multiBaseEdit->setAccessibleName(QStringLiteral("Multi-base list"));
    m_multiBaseEdit->setPlaceholderText(QStringLiteral("2, 8, 10, 12, 16, 36, 60"));
    QStringList baseTexts;
    for (int base : m_multiBases)
        baseTexts.append(QString::number(base));
    m_multiBaseEdit->setText(baseTexts.join(QStringLiteral(", ")));
    baseSelection->addWidget(m_multiBaseEdit, 1);
    auto *applyBases = new QPushButton(QStringLiteral("Apply"), multiBaseContent);
    applyBases->setAccessibleName(QStringLiteral("Apply multi-base selection"));
    baseSelection->addWidget(applyBases);
    multiBaseLayout->addLayout(baseSelection);
    auto *multiBaseScroll = new QScrollArea(multiBaseContent);
    multiBaseScroll->setWidgetResizable(true);
    m_multiBaseRows = new QWidget(multiBaseScroll);
    m_multiBaseRowsLayout = new QVBoxLayout(m_multiBaseRows);
    m_multiBaseRowsLayout->setContentsMargins(0, 0, 0, 0);
    m_multiBaseRowsLayout->setAlignment(Qt::AlignTop);
    multiBaseScroll->setWidget(m_multiBaseRows);
    multiBaseLayout->addWidget(multiBaseScroll, 1);
    m_multiBaseDock->setWidget(multiBaseContent);
    addDockWidget(Qt::RightDockWidgetArea, m_multiBaseDock);
    m_multiBaseDock->hide();
    connect(m_multiBaseDock, &QDockWidget::visibilityChanged, this,
            [this](bool visible) {
        updateResponsiveDocks();
        if (visible)
            refreshMultiBasePanel();
    });
    connect(applyBases, &QPushButton::clicked, this, [this] {
        QVector<int> bases;
        const QStringList fields =
            m_multiBaseEdit->text().split(QLatin1Char(','));
        for (const QString &field : fields) {
            bool ok = false;
            const int base = field.trimmed().toInt(&ok);
            if (!ok || !BaseCodec::isValidBase(base)) {
                m_statusLine->setText(
                    QStringLiteral("Multi-base values must be between 2 and 1001."));
                return;
            }
            if (!bases.contains(base))
                bases.append(base);
            if (bases.size() > 8) {
                m_statusLine->setText(
                    QStringLiteral("Choose no more than eight bases."));
                return;
            }
        }
        if (bases.isEmpty()) {
            m_statusLine->setText(QStringLiteral("Choose at least one base."));
            return;
        }
        m_multiBases = bases;
        QSettings settings;
        QVariantList saved;
        for (int base : bases)
            saved.append(base);
        settings.setValue(QStringLiteral("calculator/multiBases"), saved);
        refreshMultiBasePanel();
    });

    tabifyDockWidget(m_historyDock, m_multiBaseDock);
    tabifyDockWidget(m_multiBaseDock, m_memoryDock);
    connect(m_historyDock, &QDockWidget::visibilityChanged, this,
            [this] { updateResponsiveDocks(); });
}

void MainWindow::setMode(Mode mode)
{
    if (m_mode == mode)
        return;
    m_mode = mode;
    m_secondLayer = false;
    m_modeCombo->setCurrentIndex(int(mode));
    if (mode == Mode::BaseConverter) {
        m_converterFrom = m_expressionBase;
        m_converterTo = m_base;
        m_converterInputBase->setCurrentIndex(
            m_converterFrom - BaseCodec::kMinimumBase);
        m_converterOutputBase->setCurrentIndex(
            m_converterTo - BaseCodec::kMinimumBase);
        m_converterControls->setCurrentIndex(1);
        m_converterControls->setVisible(true);
    } else {
        m_base = m_expressionBase;
        m_baseCombo->setCurrentIndex(m_base - BaseCodec::kMinimumBase);
        m_converterControls->setCurrentIndex(0);
        m_converterControls->setVisible(false);
    }
    rebuildKeypad();
    rebuildDigitPanel();
    updateHistoryPanel();
    updateMemoryPanel();
    if (m_symbolsDialog && m_symbolsModel) {
        const int inputBase = mode == Mode::BaseConverter
            ? m_converterFrom : m_expressionBase;
        m_symbolsModel->setBase(inputBase);
        m_symbolsDialog->setWindowTitle(
            QStringLiteral("Symbols — Base %1").arg(inputBase));
    }
    evaluateExpression(false);
    saveSettings();
}

void MainWindow::rebuildKeypad()
{
    m_bitPanel = nullptr;
    m_bitButtons.clear();
    while (QLayoutItem *item = m_keypadLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (int index = 0; index < 16; ++index) {
        m_keypadLayout->setRowStretch(index, 0);
        m_keypadLayout->setColumnStretch(index, 0);
    }

    // Wide window: 6 columns; narrow window: 4 columns.
    const int cols = m_wideKeys ? 6 : 4;
    for (int index = 0; index < cols; ++index)
        m_keypadLayout->setColumnStretch(index, 1);
    int row = 0;

    auto snippetKey = [this](const QString &label, const QString &snippet,
                             const char *role = "fn") {
        auto *button = new QPushButton(label, m_keypad);
        button->setAccessibleName(label);
        UiStyle::styleKey(button, role);
        connect(button, &QPushButton::clicked, this, [this, snippet] {
            if (!snippet.isEmpty())
                insertSnippet(snippet);
        });
        return button;
    };
    auto actionKey = [this](const QString &label,
                            const std::function<void()> &action,
                            const char *role = "fn") {
        auto *button = new QPushButton(label, m_keypad);
        button->setAccessibleName(label);
        UiStyle::styleKey(button, role);
        connect(button, &QPushButton::clicked, this, action);
        return button;
    };
    // Places a group of keys in tidy rows; a short last row is stretched so
    // that every row always fills the full width.
    auto placeGroup = [this, cols, &row](const QVector<QWidget *> &items,
                                         int maxPerRow = 0) {
        const int perRow = maxPerRow > 0 ? qMin(maxPerRow, cols) : cols;
        int index = 0;
        while (index < items.size()) {
            const int count = qMin(int(items.size()) - index, perRow);
            const int baseSpan = cols / count;
            const int extra = cols % count;
            int column = 0;
            for (int item = 0; item < count; ++item) {
                const int span = baseSpan + (item < extra ? 1 : 0);
                m_keypadLayout->addWidget(items.at(index + item), row,
                                          column, 1, span);
                column += span;
            }
            index += count;
            ++row;
        }
    };

    if (m_mode == Mode::Standard) {
        auto *memoryRow = new QWidget(m_keypad);
        auto *memoryLayout = new QHBoxLayout(memoryRow);
        memoryLayout->setContentsMargins(0, 0, 0, 0);
        memoryLayout->setSpacing(6);
        auto addMemory = [this, memoryRow, memoryLayout](
                             const QString &label,
                             const std::function<void()> &action) {
            auto *button = new QPushButton(label, memoryRow);
            button->setAccessibleName(label);
            UiStyle::styleKey(button, "mem");
            memoryLayout->addWidget(button, 1);
            connect(button, &QPushButton::clicked, this, action);
        };
        addMemory(QStringLiteral("MC"), [this] {
            m_memoryStack.clear();
            savePersistentData();
            updateMemoryPanel();
            updateStatus();
        });
        addMemory(QStringLiteral("MR"), [this] {
            Value value;
            if (!m_memoryStack.recall(&value)) {
                m_statusLine->setText(QStringLiteral("Memory is empty."));
                return;
            }
            const int base = m_mode == Mode::BaseConverter
                ? m_converterFrom : m_expressionBase;
            insertValue(value, base);
        });
        addMemory(QStringLiteral("M+"), [this] {
            if (m_lastResult.success && m_memoryStack.add(m_lastResult.value)) {
                savePersistentData();
                updateMemoryPanel();
                updateStatus();
            } else {
                m_statusLine->setText(
                    QStringLiteral("M+ requires a stored value and valid result."));
            }
        });
        addMemory(QStringLiteral("M−"), [this] {
            if (m_lastResult.success
                && m_memoryStack.subtract(m_lastResult.value)) {
                savePersistentData();
                updateMemoryPanel();
                updateStatus();
            } else {
                m_statusLine->setText(
                    QStringLiteral("M− requires a stored value and valid result."));
            }
        });
        addMemory(QStringLiteral("MS"), [this] {
            if (!m_lastResult.success) {
                m_statusLine->setText(QStringLiteral("There is no result to store."));
                return;
            }
            m_memoryStack.store(m_lastResult.value);
            savePersistentData();
            updateMemoryPanel();
            updateStatus();
        });
        m_keypadLayout->addWidget(memoryRow, row, 0, 1, cols);
        ++row;

        placeGroup({
            snippetKey(QStringLiteral("("), QStringLiteral("(")),
            snippetKey(QStringLiteral(")"), QStringLiteral(")")),
            snippetKey(QStringLiteral("x²"), QStringLiteral("square()")),
            snippetKey(QStringLiteral("√x"), QStringLiteral("sqrt()")),
            snippetKey(QStringLiteral("1/x"), QStringLiteral("reciprocal()")),
            snippetKey(QStringLiteral("+/−"), QStringLiteral("-")),
            actionKey(QStringLiteral("Ans"), [this] {
                insertMarkedToken(QStringLiteral("ans"),
                                  QStringLiteral("variable:ans"));
            }),
            actionKey(QStringLiteral("PreAns"), [this] {
                insertMarkedToken(QStringLiteral("preans"),
                                  QStringLiteral("variable:preans"));
            })
        });
    } else if (m_mode == Mode::Scientific) {
        const QStringList functions = m_secondLayer
            ? QStringList{QStringLiteral("asin"), QStringLiteral("acos"),
                          QStringLiteral("atan"), QStringLiteral("sinh"),
                          QStringLiteral("cosh"), QStringLiteral("tanh")}
            : QStringList{QStringLiteral("sin"), QStringLiteral("cos"),
                          QStringLiteral("tan"), QStringLiteral("sqrt"),
                          QStringLiteral("ln"), QStringLiteral("log10")};
        QVector<QWidget *> functionKeys;
        for (const QString &name : functions)
            functionKeys.append(snippetKey(name, name + QStringLiteral("()")));
        placeGroup(functionKeys);

        placeGroup({
            actionKey(QStringLiteral("π"), [this] {
                insertMarkedToken(QStringLiteral("pi"),
                                  QStringLiteral("constant:pi"));
            }),
            actionKey(QStringLiteral("e"), [this] {
                insertMarkedToken(QStringLiteral("e"),
                                  QStringLiteral("constant:e"));
            }),
            actionKey(QStringLiteral("τ"), [this] {
                insertMarkedToken(QStringLiteral("tau"),
                                  QStringLiteral("constant:tau"));
            }),
            actionKey(QStringLiteral("φ"), [this] {
                insertMarkedToken(QStringLiteral("phi"),
                                  QStringLiteral("constant:phi"));
            }),
            snippetKey(QStringLiteral("("), QStringLiteral("(")),
            snippetKey(QStringLiteral(")"), QStringLiteral(")"))
        });

        auto *secondButton = actionKey(
            QStringLiteral("2nd"), [this] {
                m_secondLayer = !m_secondLayer;
                rebuildKeypad();
            });
        secondButton->setCheckable(true);
        secondButton->setChecked(m_secondLayer);
        auto *expButton = actionKey(QStringLiteral("EXP"), [this] {
            insertSnippet(QStringLiteral("*"));
            insertBaseInteger(10);
            insertSnippet(QStringLiteral("^()"), 2);
        });
        auto *angle = new QComboBox(m_keypad);
        angle->setAccessibleName(QStringLiteral("Angle unit"));
        angle->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        angle->addItems({QStringLiteral("Deg"), QStringLiteral("Rad"),
                         QStringLiteral("Grad")});
        angle->setCurrentIndex(m_angleUnit == AngleUnit::Degrees ? 0
                              : m_angleUnit == AngleUnit::Radians ? 1 : 2);
        connect(angle, qOverload<int>(&QComboBox::currentIndexChanged),
                this, [this](int index) {
            m_angleUnit = index == 1 ? AngleUnit::Radians
                          : index == 2 ? AngleUnit::Gradians
                                       : AngleUnit::Degrees;
            evaluateExpression(false);
        });
        placeGroup({secondButton, expButton, angle});
    } else if (m_mode == Mode::NumberTheory) {
        placeGroup({
            snippetKey(QStringLiteral("nCr"), QStringLiteral("ncr(,)")),
            snippetKey(QStringLiteral("nPr"), QStringLiteral("npr(,)")),
            snippetKey(QStringLiteral("n!"), QStringLiteral("!")),
            snippetKey(QStringLiteral("mod"), QStringLiteral("%")),
            snippetKey(QStringLiteral("Factor"), QStringLiteral("factorize()")),
            snippetKey(QStringLiteral("φ(n)"), QStringLiteral("totient()"))
        });
        placeGroup({
            snippetKey(QStringLiteral("gcd"), QStringLiteral("gcd(,)")),
            snippetKey(QStringLiteral("lcm"), QStringLiteral("lcm(,)")),
            snippetKey(QStringLiteral("modinv"), QStringLiteral("modinv(,)")),
            snippetKey(QStringLiteral("powmod"), QStringLiteral("powmod(,,)")),
            snippetKey(QStringLiteral("Prime?"), QStringLiteral("isprime()")),
            snippetKey(QStringLiteral("Next prime"), QStringLiteral("nextprime()"))
        });
        placeGroup({
            snippetKey(QStringLiteral("Digit sum"), QStringLiteral("digitsum()")),
            snippetKey(QStringLiteral("Digit count"), QStringLiteral("digitcount()")),
            snippetKey(QStringLiteral("Reverse"), QStringLiteral("reversedigits()")),
            snippetKey(QStringLiteral("Count digit"), QStringLiteral("countdigit(,)")),
            snippetKey(QStringLiteral("Digit root"), QStringLiteral("digitalroot()")),
            actionKey(QStringLiteral("Fraction info"), [this] {
                showFractionInfo();
            })
        });
        placeGroup({
            actionKey(QStringLiteral("AND"), [this] {
                insertMarkedToken(QStringLiteral("and"),
                                  QStringLiteral("operator:and"));
            }),
            actionKey(QStringLiteral("OR"), [this] {
                insertMarkedToken(QStringLiteral("or"),
                                  QStringLiteral("operator:or"));
            }),
            actionKey(QStringLiteral("XOR"), [this] {
                insertMarkedToken(QStringLiteral("xor"),
                                  QStringLiteral("operator:xor"));
            }),
            snippetKey(QStringLiteral("NOT"), QStringLiteral("not(,)")),
            actionKey(QStringLiteral("SHL"), [this] {
                insertMarkedToken(QStringLiteral("shl"),
                                  QStringLiteral("operator:shl"));
            }),
            actionKey(QStringLiteral("SHR"), [this] {
                insertMarkedToken(QStringLiteral("shr"),
                                  QStringLiteral("operator:shr"));
            })
        });

        m_bitPanel = new QWidget(m_keypad);
        m_bitPanel->setObjectName(QStringLiteral("integerBitPanel"));
        m_bitPanel->setAccessibleName(QStringLiteral("Integer bit panel"));
        auto *bitCaption = new QLabel(QStringLiteral("Bits"), m_bitPanel);
        UiStyle::setRole(bitCaption, "caption");
        auto *bitLayout = new UiStyle::FlowLayout(m_bitPanel, 2, 8, 4);
        bitLayout->addWidget(bitCaption);
        m_bitButtons.resize(8);
        for (int bit = 7; bit >= 0; --bit) {
            auto *check = new QCheckBox(QString::number(bit), m_bitPanel);
            check->setObjectName(
                QStringLiteral("bitCheckBox_%1").arg(bit));
            check->setAccessibleName(
                QStringLiteral("Toggle bit %1").arg(bit));
            m_bitButtons[bit] = check;
            bitLayout->addWidget(check);
            connect(check, &QCheckBox::toggled, this,
                    [this, bit](bool checked) {
                toggleBit(bit, checked);
            });
        }
        m_keypadLayout->addWidget(m_bitPanel, row, 0, 1, cols);
        ++row;
    } else {
        placeGroup({
            actionKey(QStringLiteral("Convert"), [this] {
                evaluateExpression(true);
            }),
            actionKey(QStringLiteral("Copy formats..."), [this] {
                showCopyMenu();
            }),
            actionKey(QStringLiteral("From -> To"), [this] {
                std::swap(m_converterFrom, m_converterTo);
                m_converterInputBase->setCurrentIndex(
                    m_converterFrom - BaseCodec::kMinimumBase);
                m_converterOutputBase->setCurrentIndex(
                    m_converterTo - BaseCodec::kMinimumBase);
                m_expressionBase = m_converterFrom;
                m_base = m_converterTo;
                m_baseCombo->setCurrentIndex(m_base - BaseCodec::kMinimumBase);
                m_baseCombo->setEditText(QString::number(m_base));
                if (m_symbolsDialog && m_symbolsModel) {
                    m_symbolsModel->setBase(m_converterFrom);
                    m_symbolsDialog->setWindowTitle(
                        QStringLiteral("Symbols — Base %1").arg(m_converterFrom));
                }
                rebuildDigitPanel();
                evaluateExpression(false);
            })
        }, m_wideKeys ? 3 : 1);
    }

    updateBitPanel();

    const QList<QPushButton *> keypadButtons =
        m_keypad->findChildren<QPushButton *>(QString(),
                                              Qt::FindDirectChildrenOnly);
    if (!keypadButtons.isEmpty()) {
        if (QWidget *convertButton =
                findChild<QWidget *>(QStringLiteral("convertButton")))
            QWidget::setTabOrder(convertButton, keypadButtons.first());
        for (qsizetype i = 1; i < keypadButtons.size(); ++i)
            QWidget::setTabOrder(keypadButtons.at(i - 1), keypadButtons.at(i));
    }
}

void MainWindow::showFunctionLibrary()
{
    struct FunctionOption {
        QString label;
        QString insertion;
        QString category;
    };
    const QVector<FunctionOption> options = {
        {QStringLiteral("negate(x)"), QStringLiteral("negate()"),
         QStringLiteral("Basic")},
        {QStringLiteral("abs(x)"), QStringLiteral("abs()"),
         QStringLiteral("Basic")},
        {QStringLiteral("sign(x)"), QStringLiteral("sign()"),
         QStringLiteral("Basic")},
        {QStringLiteral("reciprocal(x)"), QStringLiteral("reciprocal()"),
         QStringLiteral("Basic")},
        {QStringLiteral("square(x)"), QStringLiteral("square()"),
         QStringLiteral("Basic")},
        {QStringLiteral("cube(x)"), QStringLiteral("cube()"),
         QStringLiteral("Basic")},
        {QStringLiteral("sqrt(x)"), QStringLiteral("sqrt()"),
         QStringLiteral("Basic")},
        {QStringLiteral("cbrt(x)"), QStringLiteral("cbrt()"),
         QStringLiteral("Basic")},
        {QStringLiteral("nroot(n, x)"), QStringLiteral("nroot(,)"),
         QStringLiteral("Basic")},
        {QStringLiteral("power x^y"), QStringLiteral("^"),
         QStringLiteral("Basic")},
        {QStringLiteral("x mod y"), QStringLiteral(" mod "),
         QStringLiteral("Basic")},
        {QStringLiteral("x rem y"), QStringLiteral(" rem "),
         QStringLiteral("Basic")},
        {QStringLiteral("x div y"), QStringLiteral(" div "),
         QStringLiteral("Basic")},
        {QStringLiteral("percent %"), QStringLiteral("%"),
         QStringLiteral("Basic")},
        {QStringLiteral("floor(x)"), QStringLiteral("floor()"),
         QStringLiteral("Basic")},
        {QStringLiteral("ceil(x)"), QStringLiteral("ceil()"),
         QStringLiteral("Basic")},
        {QStringLiteral("round(x)"), QStringLiteral("round()"),
         QStringLiteral("Basic")},
        {QStringLiteral("trunc(x)"), QStringLiteral("trunc()"),
         QStringLiteral("Basic")},
        {QStringLiteral("frac(x)"), QStringLiteral("frac()"),
         QStringLiteral("Basic")},
        {QStringLiteral("int(x)"), QStringLiteral("int()"),
         QStringLiteral("Basic")},
        {QStringLiteral("min(x, ...)"), QStringLiteral("min(,)"),
         QStringLiteral("Basic")},
        {QStringLiteral("max(x, ...)"), QStringLiteral("max(,)"),
         QStringLiteral("Basic")},
        {QStringLiteral("exp(x)"), QStringLiteral("exp()"),
         QStringLiteral("Exponential and logarithmic")},
        {QStringLiteral("ln(x)"), QStringLiteral("ln()"),
         QStringLiteral("Exponential and logarithmic")},
        {QStringLiteral("log(x)"), QStringLiteral("log()"),
         QStringLiteral("Exponential and logarithmic")},
        {QStringLiteral("log2(x)"), QStringLiteral("log2()"),
         QStringLiteral("Exponential and logarithmic")},
        {QStringLiteral("logb(base, x)"), QStringLiteral("logb(,)"),
         QStringLiteral("Exponential and logarithmic")},
        {QStringLiteral("log in current base"), QStringLiteral("log_in_current_base()"),
         QStringLiteral("Exponential and logarithmic")},
        {QStringLiteral("b^x"), QStringLiteral("bpow()"),
         QStringLiteral("Exponential and logarithmic")},
        {QStringLiteral("2^x"), QStringLiteral("2^()"),
         QStringLiteral("Exponential and logarithmic")},
        {QStringLiteral("10^x"), QStringLiteral("10^()"),
         QStringLiteral("Exponential and logarithmic")},
        {QStringLiteral("sin(x)"), QStringLiteral("sin()"),
         QStringLiteral("Trigonometry")},
        {QStringLiteral("cos(x)"), QStringLiteral("cos()"),
         QStringLiteral("Trigonometry")},
        {QStringLiteral("tan(x)"), QStringLiteral("tan()"),
         QStringLiteral("Trigonometry")},
        {QStringLiteral("asin(x)"), QStringLiteral("asin()"),
         QStringLiteral("Trigonometry")},
        {QStringLiteral("acos(x)"), QStringLiteral("acos()"),
         QStringLiteral("Trigonometry")},
        {QStringLiteral("atan(x)"), QStringLiteral("atan()"),
         QStringLiteral("Trigonometry")},
        {QStringLiteral("atan2(y, x)"), QStringLiteral("atan2(,)"),
         QStringLiteral("Trigonometry")},
        {QStringLiteral("sinh(x)"), QStringLiteral("sinh()"),
         QStringLiteral("Trigonometry")},
        {QStringLiteral("cosh(x)"), QStringLiteral("cosh()"),
         QStringLiteral("Trigonometry")},
        {QStringLiteral("tanh(x)"), QStringLiteral("tanh()"),
         QStringLiteral("Trigonometry")},
        {QStringLiteral("asinh(x)"), QStringLiteral("asinh()"),
         QStringLiteral("Trigonometry")},
        {QStringLiteral("acosh(x)"), QStringLiteral("acosh()"),
         QStringLiteral("Trigonometry")},
        {QStringLiteral("atanh(x)"), QStringLiteral("atanh()"),
         QStringLiteral("Trigonometry")},
        {QStringLiteral("pi"), QStringLiteral("pi"),
         QStringLiteral("Constants")},
        {QStringLiteral("e"), QStringLiteral("e"),
         QStringLiteral("Constants")},
        {QStringLiteral("phi"), QStringLiteral("phi"),
         QStringLiteral("Constants")},
        {QStringLiteral("sqrt2"), QStringLiteral("sqrt2"),
         QStringLiteral("Constants")},
        {QStringLiteral("tau"), QStringLiteral("tau"),
         QStringLiteral("Constants")},
        {QStringLiteral("factorial n!"), QStringLiteral("!"),
         QStringLiteral("Combinatorics")},
        {QStringLiteral("double factorial n!!"), QStringLiteral("!!"),
         QStringLiteral("Combinatorics")},
        {QStringLiteral("nPr(n, r)"), QStringLiteral("npr(,)"),
         QStringLiteral("Combinatorics")},
        {QStringLiteral("nCr(n, r)"), QStringLiteral("ncr(,)"),
         QStringLiteral("Combinatorics")},
        {QStringLiteral("derangements(n)"), QStringLiteral("derangements()"),
         QStringLiteral("Combinatorics")},
        {QStringLiteral("Catalan(n)"), QStringLiteral("catalan()"),
         QStringLiteral("Combinatorics")},
        {QStringLiteral("Fibonacci(n)"), QStringLiteral("fibonacci()"),
         QStringLiteral("Combinatorics")},
        {QStringLiteral("Lucas(n)"), QStringLiteral("lucas()"),
         QStringLiteral("Combinatorics")},
        {QStringLiteral("Stirling2(n, k)"), QStringLiteral("stirling2(,)"),
         QStringLiteral("Combinatorics")},
        {QStringLiteral("Bell(n)"), QStringLiteral("bell()"),
         QStringLiteral("Combinatorics")},
        {QStringLiteral("multinomial(n, k1, ...)"),
         QStringLiteral("multinomial(,)"), QStringLiteral("Combinatorics")},
        {QStringLiteral("Gamma(x)"), QStringLiteral("gamma()"),
         QStringLiteral("Combinatorics")},
        {QStringLiteral("gcd(a, b)"), QStringLiteral("gcd(,)"),
         QStringLiteral("Number theory")},
        {QStringLiteral("lcm(a, b)"), QStringLiteral("lcm(,)"),
         QStringLiteral("Number theory")},
        {QStringLiteral("isPrime(n)"), QStringLiteral("isprime()"),
         QStringLiteral("Number theory")},
        {QStringLiteral("nextPrime(n)"), QStringLiteral("nextprime()"),
         QStringLiteral("Number theory")},
        {QStringLiteral("prevPrime(n)"), QStringLiteral("prevprime()"),
         QStringLiteral("Number theory")},
        {QStringLiteral("factorize(n)"), QStringLiteral("factorize()"),
         QStringLiteral("Number theory")},
        {QStringLiteral("totient(n)"), QStringLiteral("totient()"),
         QStringLiteral("Number theory")},
        {QStringLiteral("divisorCount(n)"), QStringLiteral("divisorcount()"),
         QStringLiteral("Number theory")},
        {QStringLiteral("divisorSum(n)"), QStringLiteral("divisorsum()"),
         QStringLiteral("Number theory")},
        {QStringLiteral("powmod(a, b, m)"), QStringLiteral("powmod(,,)"),
         QStringLiteral("Number theory")},
        {QStringLiteral("modinv(a, m)"), QStringLiteral("modinv(,)"),
         QStringLiteral("Number theory")},
        {QStringLiteral("isqrt(n)"), QStringLiteral("isqrt()"),
         QStringLiteral("Number theory")},
        {QStringLiteral("jacobi(a, n)"), QStringLiteral("jacobi(,)"),
         QStringLiteral("Number theory")},
        {QStringLiteral("multiplicative order(a, n)"),
         QStringLiteral("multiplicativeorder(,)"), QStringLiteral("Number theory")},
        {QStringLiteral("digitSum(n)"), QStringLiteral("digitsum()"),
         QStringLiteral("Digit tools")},
        {QStringLiteral("digitCount(n)"), QStringLiteral("digitcount()"),
         QStringLiteral("Digit tools")},
        {QStringLiteral("digitalRoot(n)"), QStringLiteral("digitalroot()"),
         QStringLiteral("Digit tools")},
        {QStringLiteral("reverseDigits(n)"), QStringLiteral("reversedigits()"),
         QStringLiteral("Digit tools")},
        {QStringLiteral("isPalindrome(n)"), QStringLiteral("ispalindrome()"),
         QStringLiteral("Digit tools")},
        {QStringLiteral("leadingZeros(n)"), QStringLiteral("leadingzeros()"),
         QStringLiteral("Digit tools")},
        {QStringLiteral("trailingZeros(n)"), QStringLiteral("trailingzeros()"),
         QStringLiteral("Digit tools")},
        {QStringLiteral("period(1/n)"), QStringLiteral("period()"),
         QStringLiteral("Digit tools")},
        {QStringLiteral("preperiod(1/n)"), QStringLiteral("preperiod()"),
         QStringLiteral("Digit tools")},
        {QStringLiteral("isTerminating(a/b)"), QStringLiteral("isterminating()"),
         QStringLiteral("Digit tools")},
        {QStringLiteral("shift left digits"), QStringLiteral("shiftleftdigits(,)"),
         QStringLiteral("Digit tools")},
        {QStringLiteral("shift right digits"), QStringLiteral("shiftrightdigits(,)"),
         QStringLiteral("Digit tools")},
        {QStringLiteral("sort digits ascending"), QStringLiteral("sortascending()"),
         QStringLiteral("Digit tools")},
        {QStringLiteral("sort digits descending"), QStringLiteral("sortdescending()"),
         QStringLiteral("Digit tools")},
        {QStringLiteral("count of digit(n, d)"), QStringLiteral("countdigit(,)"),
         QStringLiteral("Digit tools")},
        {QStringLiteral("and"), QStringLiteral(" and "), QStringLiteral("Bitwise")},
        {QStringLiteral("or"), QStringLiteral(" or "), QStringLiteral("Bitwise")},
        {QStringLiteral("xor"), QStringLiteral(" xor "), QStringLiteral("Bitwise")},
        {QStringLiteral("not(value, width)"), QStringLiteral("not(,)"),
         QStringLiteral("Bitwise")},
        {QStringLiteral("shl"), QStringLiteral(" shl "), QStringLiteral("Bitwise")},
        {QStringLiteral("shr"), QStringLiteral(" shr "), QStringLiteral("Bitwise")},
        {QStringLiteral("popcount(n)"), QStringLiteral("popcount()"),
         QStringLiteral("Bitwise")},
        {QStringLiteral("bit length(n)"), QStringLiteral("bitlength()"),
         QStringLiteral("Bitwise")},
        {QStringLiteral("rand()"), QStringLiteral("rand()"),
         QStringLiteral("Random")},
        {QStringLiteral("randInt(a, b)"), QStringLiteral("randint(,)"),
         QStringLiteral("Random")},
        {QStringLiteral("deg2rad(x)"), QStringLiteral("deg2rad()"),
         QStringLiteral("Conversion")},
        {QStringLiteral("rad2deg(x)"), QStringLiteral("rad2deg()"),
         QStringLiteral("Conversion")},
        {QStringLiteral("to-fraction(x)"), QStringLiteral("tofraction()"),
         QStringLiteral("Conversion")}
    };

    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Function library"));
    dialog.resize(560, 560);
    auto *layout = new QVBoxLayout(&dialog);
    auto *filter = new QLineEdit(&dialog);
    filter->setPlaceholderText(QStringLiteral("Search functions"));
    filter->setAccessibleName(QStringLiteral("Search function library"));
    layout->addWidget(filter);
    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("functionLibraryList"));
    list->setAccessibleName(QStringLiteral("Available functions"));
    layout->addWidget(list, 1);
    for (const FunctionOption &option : options) {
        auto *item = new QListWidgetItem(
            QStringLiteral("%1  [%2]").arg(option.label, option.category),
            list);
        item->setData(Qt::UserRole, option.insertion);
    }
    connect(filter, &QLineEdit::textChanged, list,
            [list](const QString &query) {
        for (int index = 0; index < list->count(); ++index) {
            QListWidgetItem *item = list->item(index);
            item->setHidden(!item->text().contains(
                query, Qt::CaseInsensitive));
        }
    });

    auto *buttons = new QDialogButtonBox(&dialog);
    auto *insertButton = buttons->addButton(
        QStringLiteral("Insert"), QDialogButtonBox::AcceptRole);
    insertButton->setObjectName(QStringLiteral("insertFunctionButton"));
    buttons->addButton(QDialogButtonBox::Cancel);
    insertButton->setEnabled(false);
    connect(list, &QListWidget::itemSelectionChanged, &dialog,
            [list, insertButton] {
        insertButton->setEnabled(list->currentItem() != nullptr);
    });
    QString insertion;
    const auto acceptSelection = [&dialog, list, &insertion] {
        if (QListWidgetItem *item = list->currentItem()) {
            insertion = item->data(Qt::UserRole).toString();
            dialog.accept();
        }
    };
    connect(insertButton, &QPushButton::clicked, &dialog, acceptSelection);
    connect(list, &QListWidget::itemDoubleClicked, &dialog,
            [acceptSelection](QListWidgetItem *) { acceptSelection(); });
    connect(buttons, &QDialogButtonBox::rejected,
            &dialog, &QDialog::reject);
    layout->addWidget(buttons);

    if (dialog.exec() == QDialog::Accepted && !insertion.isEmpty())
        insertSnippet(insertion);
}

void MainWindow::updateBitPanel()
{
    if (!m_bitPanel)
        return;
    bool valid = m_mode == Mode::NumberTheory && m_lastResult.success
        && m_lastResult.value.isExact()
        && m_lastResult.value.exactValue().isInteger()
        && !m_lastResult.value.exactValue().numerator().isNegative();
    BigUInt value;
    if (valid)
        value = m_lastResult.value.exactValue().numerator().magnitude();
    m_bitPanel->setEnabled(valid);
    for (int bit = 0; bit < m_bitButtons.size(); ++bit) {
        QCheckBox *check = m_bitButtons.at(bit);
        if (!check)
            continue;
        const QSignalBlocker blocker(check);
        check->setChecked(valid && value.testBit(std::size_t(bit)));
    }
}

void MainWindow::toggleBit(int bit, bool checked)
{
    Q_UNUSED(checked);
    if (!m_lastResult.success || !m_lastResult.value.isExact()
        || !m_lastResult.value.exactValue().isInteger()
        || m_lastResult.value.exactValue().numerator().isNegative()) {
        updateBitPanel();
        return;
    }
    BigUInt value = m_lastResult.value.exactValue().numerator().magnitude();
    const BigUInt mask = BigUInt(1) << std::size_t(bit);
    value = value.bitXor(mask);
    m_expression->clear();
    for (int digit : value.toBaseDigits(
             quint32(m_mode == Mode::BaseConverter
                         ? m_converterFrom : m_expressionBase)))
        insertSymbol(digit);
    evaluateExpression(false);
}

void MainWindow::rebuildDigitPanel()
{
    m_digitJump = nullptr;
    m_recentStrip = nullptr;
    m_recentHolder = nullptr;
    while (QLayoutItem *item = m_digitLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (int index = 0; index < 10; ++index)
        m_digitLayout->setRowStretch(index, 0);
    const int digitCols = m_wideKeys ? 8 : 4;
    for (int index = 0; index < 12; ++index)
        m_digitLayout->setColumnStretch(index, index < digitCols ? 1 : 0);
    const int inputBase = m_mode == Mode::BaseConverter
        ? m_converterFrom : m_expressionBase;
    m_digitGrid = nullptr;

    auto makeStrip = [this, inputBase, digitCols](
                         const QString &title, const QVector<int> &digits,
                         int row) {
        QVector<int> valid;
        for (int digit : digits) {
            if (digit >= 0 && digit < inputBase && digit < symbol.size())
                valid.append(digit);
        }
        auto *holder = new QScrollArea(m_digitPanel);
        holder->setFrameShape(QFrame::NoFrame);
        holder->setWidgetResizable(true);
        holder->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        holder->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        holder->setFixedHeight(36);
        auto *strip = new QWidget(holder);
        auto *layout = new QHBoxLayout(strip);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(4);
        if (title == QStringLiteral("Recent:")) {
            m_recentStrip = strip;
            m_recentHolder = holder;
        }
        auto *caption = new QLabel(title, strip);
        UiStyle::setRole(caption, "caption");
        layout->addWidget(caption);
        for (int digit : valid) {
            auto *button = new QPushButton(glyphForDisplay(digit), strip);
            button->setAccessibleName(QStringLiteral("digit index %1").arg(digit));
            button->setToolTip(QStringLiteral("Index %1 — %2")
                                   .arg(digit).arg(codePointText(symbol.at(digit))));
            UiStyle::setRole(button, "digitSmall");
            QFont buttonFont = button->font();
            buttonFont.setFamilies(calculatorFontFallbacks());
            button->setFont(buttonFont);
            layout->addWidget(button);
            connect(button, &QPushButton::clicked, this,
                    [this, digit] { insertSymbol(digit); });
            connect(button, &QWidget::customContextMenuRequested, this,
                    [this, digit](const QPoint &) {
                if (m_favouriteDigits.contains(digit))
                    m_favouriteDigits.removeAll(digit);
                else
                    m_favouriteDigits.append(digit);
                QVariantList saved;
                for (int favourite : m_favouriteDigits)
                    saved.append(favourite);
                QSettings settings;
                settings.setValue(QStringLiteral("calculator/favoriteDigits"),
                                  saved);
                rebuildDigitPanel();
            });
            button->setContextMenuPolicy(Qt::CustomContextMenu);
        }
        layout->addStretch(1);
        holder->setWidget(strip);
        holder->setVisible(!valid.isEmpty());
        m_digitLayout->addWidget(holder, row, 0, 1, digitCols);
    };

    QVector<int> recent;
    for (const QString &value : m_recentDigits)
        recent.append(value.toInt());
    makeStrip(QStringLiteral("Recent:"), recent, 0);
    makeStrip(QStringLiteral("Favourites:"), m_favouriteDigits, 1);

    if (inputBase <= 16) {
        for (int digit = 0; digit < 16; ++digit) {
            auto *button = new QPushButton(symbol.at(digit), m_digitPanel);
            button->setAccessibleName(QStringLiteral("digit index %1").arg(digit));
            button->setToolTip(QStringLiteral("Digit index %1").arg(digit));
            UiStyle::styleKey(button, "digit");
            button->setEnabled(digit < inputBase);
            QFont buttonFont = button->font();
            buttonFont.setFamilies(calculatorFontFallbacks());
            button->setFont(buttonFont);
            m_digitLayout->addWidget(button, 2 + digit / digitCols,
                                     digit % digitCols);
            connect(button, &QPushButton::clicked, this,
                    [this, digit] { insertSymbol(digit); });
        }
        for (int digitRow = 2; digitRow < 2 + 16 / digitCols; ++digitRow)
            m_digitLayout->setRowStretch(digitRow, 1);
    } else if (inputBase <= 62) {
        auto *scroll = new QScrollArea(m_digitPanel);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setMinimumHeight(110);
        const int perRow = m_wideKeys ? 10 : 5;
        auto *gridHost = new QWidget(scroll);
        auto *grid = new QGridLayout(gridHost);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(6);
        for (int digit = 0; digit < inputBase; ++digit) {
            auto *button = new QPushButton(glyphForDisplay(digit), gridHost);
            button->setAccessibleName(QStringLiteral("digit index %1").arg(digit));
            button->setToolTip(QStringLiteral("Digit index %1").arg(digit));
            UiStyle::styleKey(button, "digit");
            connect(button, &QPushButton::clicked, this,
                    [this, digit] { insertSymbol(digit); });
            connect(button, &QWidget::customContextMenuRequested, this,
                    [this, digit](const QPoint &) {
                if (m_favouriteDigits.contains(digit))
                    m_favouriteDigits.removeAll(digit);
                else
                    m_favouriteDigits.append(digit);
                QVariantList saved;
                for (int favourite : m_favouriteDigits)
                    saved.append(favourite);
                QSettings settings;
                settings.setValue(QStringLiteral("calculator/favoriteDigits"),
                                  saved);
                rebuildDigitPanel();
            });
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            grid->addWidget(button, digit / perRow, digit % perRow);
        }
        scroll->setWidget(gridHost);
        m_digitLayout->addWidget(scroll, 2, 0, 1, digitCols);
        m_digitLayout->setRowStretch(2, 1);
    } else {
        auto *jumpRow = new QWidget(m_digitPanel);
        auto *jumpLayout = new QHBoxLayout(jumpRow);
        jumpLayout->setContentsMargins(0, 0, 0, 0);
        jumpLayout->addWidget(new QLabel(QStringLiteral("Go to index"), jumpRow));
        m_digitJump = new QSpinBox(jumpRow);
        m_digitJump->setAccessibleName(QStringLiteral("Jump to digit index"));
        m_digitJump->setRange(0, inputBase - 1);
        m_digitJump->setValue(0);
        jumpLayout->addWidget(m_digitJump);
        auto *jumpButton = new QPushButton(QStringLiteral("Go"), jumpRow);
        jumpButton->setObjectName(QStringLiteral("digitJumpButton"));
        jumpButton->setAccessibleName(QStringLiteral("Go to digit index"));
        jumpLayout->addWidget(jumpButton);
        jumpLayout->addStretch(1);
        m_digitLayout->addWidget(jumpRow, 2, 0, 1, digitCols);

        auto *listView = new QListView(m_digitPanel);
        listView->setAccessibleName(QStringLiteral("Virtual digit grid"));
        listView->setViewMode(QListView::IconMode);
        listView->setResizeMode(QListView::Adjust);
        listView->setMovement(QListView::Static);
        listView->setWrapping(true);
        listView->setUniformItemSizes(true);
        listView->setGridSize(QSize(82, 72));
        listView->setSpacing(3);
        listView->setMinimumHeight(110);
        listView->setFrameShape(QFrame::NoFrame);
        auto *model = new SymbolsGridModel(listView);
        model->setBase(inputBase);
        listView->setModel(model);
        listView->setItemDelegate(new SymbolTileDelegate(listView));
        m_digitGrid = listView;
        auto jumpToIndex = [this, listView] {
            if (m_digitJump && m_digitJump->value() < listView->model()->rowCount()) {
                const QModelIndex index =
                    listView->model()->index(m_digitJump->value(), 0);
                listView->setCurrentIndex(index);
                listView->scrollTo(index, QAbstractItemView::PositionAtCenter);
            }
        };
        connect(jumpButton, &QPushButton::clicked, this, jumpToIndex);
        connect(m_digitJump, &QSpinBox::editingFinished, this, jumpToIndex);
        connect(listView, &QListView::clicked, this,
                [this](const QModelIndex &index) {
            insertSymbol(index.data(Qt::UserRole).toInt());
        });
        connect(listView, &QWidget::customContextMenuRequested,
                this, [this, listView](const QPoint &position) {
            const QModelIndex index = listView->indexAt(position);
            if (!index.isValid())
                return;
            const int digit = index.data(Qt::UserRole).toInt();
            QMenu contextMenu(listView);
            QAction *toggle = contextMenu.addAction(
                m_favouriteDigits.contains(digit)
                    ? QStringLiteral("Remove from favourites")
                    : QStringLiteral("Add to favourites"));
            if (contextMenu.exec(listView->mapToGlobal(position)) != toggle)
                return;
            if (m_favouriteDigits.contains(digit))
                m_favouriteDigits.removeAll(digit);
            else
                m_favouriteDigits.append(digit);
            QVariantList saved;
            for (int favourite : m_favouriteDigits)
                saved.append(favourite);
            QSettings settings;
            settings.setValue(QStringLiteral("calculator/favoriteDigits"),
                              saved);
            rebuildDigitPanel();
        });
        listView->setContextMenuPolicy(Qt::CustomContextMenu);
        m_digitLayout->addWidget(listView, 3, 0, 1, digitCols);
        m_digitLayout->setRowStretch(3, 1);
        QWidget::setTabOrder(m_digitJump, jumpButton);
        QWidget::setTabOrder(jumpButton, listView);
    }
}

void MainWindow::refreshRecentStrip()
{
    if (!m_recentStrip)
        return;
    auto *layout = qobject_cast<QHBoxLayout *>(m_recentStrip->layout());
    if (!layout)
        return;
    while (QLayoutItem *item = layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }

    auto *recentCaption = new QLabel(QStringLiteral("Recent:"), m_recentStrip);
    UiStyle::setRole(recentCaption, "caption");
    layout->addWidget(recentCaption);
    const int inputBase = m_mode == Mode::BaseConverter
        ? m_converterFrom : m_expressionBase;
    for (const QString &value : m_recentDigits) {
        bool ok = false;
        const int digit = value.toInt(&ok);
        if (!ok || digit < 0 || digit >= inputBase)
            continue;
        auto *button = new QPushButton(glyphForDisplay(digit), m_recentStrip);
        button->setAccessibleName(QStringLiteral("digit index %1").arg(digit));
        button->setToolTip(QStringLiteral("Index %1 — %2")
                               .arg(digit).arg(codePointText(symbol.at(digit))));
        UiStyle::setRole(button, "digitSmall");
        QFont buttonFont = button->font();
        buttonFont.setFamilies(calculatorFontFallbacks());
        button->setFont(buttonFont);
        connect(button, &QPushButton::clicked, this,
                [this, digit] { insertSymbol(digit); });
        connect(button, &QWidget::customContextMenuRequested, this,
                [this, digit](const QPoint &) {
            if (m_favouriteDigits.contains(digit))
                m_favouriteDigits.removeAll(digit);
            else
                m_favouriteDigits.append(digit);
            QVariantList saved;
            for (int favourite : m_favouriteDigits)
                saved.append(favourite);
            QSettings settings;
            settings.setValue(QStringLiteral("calculator/favoriteDigits"),
                              saved);
            rebuildDigitPanel();
        });
        button->setContextMenuPolicy(Qt::CustomContextMenu);
        layout->addWidget(button);
    }
    layout->addStretch(1);
    if (m_recentHolder)
        m_recentHolder->setVisible(layout->count() > 2);
}

void MainWindow::updateRecentAndFavouriteDigits()
{
    QSettings settings;
    if (m_recentDigits.isEmpty())
        m_recentDigits = settings.value(
            QStringLiteral("calculator/recentDigits")).toStringList();
    if (m_favouriteDigits.isEmpty()) {
        const QVariantList saved = settings.value(
            QStringLiteral("calculator/favoriteDigits")).toList();
        for (const QVariant &value : saved) {
            const int digit = value.toInt();
            if (digit >= 0 && digit < symbol.size()
                && !m_favouriteDigits.contains(digit))
                m_favouriteDigits.append(digit);
        }
    }
    rebuildDigitPanel();
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (m_displayScroll && m_display && event->type() == QEvent::Resize
        && watched == m_displayScroll->viewport()) {
        const int viewportWidth = m_displayScroll->viewport()->width();
        m_display->setMinimumWidth(viewportWidth);
        m_display->resize(qMax(viewportWidth, m_display->sizeHint().width()),
                          m_display->height());
    }
    if (event->type() == QEvent::Wheel) {
        auto *wheelEvent = static_cast<QWheelEvent *>(event);
        auto *widget = qobject_cast<QWidget *>(watched);
        if (widget && (widget == this || isAncestorOf(widget))
            && wheelEvent->modifiers().testFlag(Qt::ControlModifier)
            && wheelEvent->angleDelta().y() != 0) {
            m_zoomStep = qBound(
                -6, m_zoomStep + (wheelEvent->angleDelta().y() > 0 ? 1 : -1),
                12);
            applyZoom();
            saveSettings();
            wheelEvent->accept();
            return true;
        }
    }
    if (watched == m_expression && event->type() == QEvent::KeyPress) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        const int inputBase = m_mode == Mode::BaseConverter
            ? m_converterFrom : m_expressionBase;
        if (keyEvent->modifiers() == Qt::NoModifier
            && keyEvent->text().size() == 1) {
            const QChar character = keyEvent->text().at(0);
            if (character.isLetterOrNumber()
                && character.unicode() < 0x80) {
                QString lookup(character);
                int digit = symbol.indexOf(lookup);
                if (digit < 0 && inputBase <= 36
                    && m_calculatorSettings.caseInsensitiveLetters
                    && character.isLower())
                    digit = symbol.indexOf(lookup.toUpper());
                if (digit >= 0 && digit < inputBase) {
                    m_recentDigits.removeAll(QString::number(digit));
                    m_recentDigits.prepend(QString::number(digit));
                    while (m_recentDigits.size() > 16)
                        m_recentDigits.removeLast();
                    QSettings settings;
                    settings.setValue(QStringLiteral("calculator/recentDigits"),
                                      m_recentDigits);
                    refreshRecentStrip();
                }
            }
        }
        if (keyEvent->key() == Qt::Key_V
            && keyEvent->modifiers().testFlag(Qt::ControlModifier)) {
            pasteExpression();
            return true;
        }
        if (keyEvent->key() == Qt::Key_Return
            || keyEvent->key() == Qt::Key_Enter
            || keyEvent->key() == Qt::Key_Equal
            || keyEvent->text() == QStringLiteral("=")) {
            evaluateExpression(true);
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->modifiers().testFlag(Qt::ControlModifier)) {
        if (event->key() == Qt::Key_Plus || event->key() == Qt::Key_Equal) {
            m_zoomStep = qMin(12, m_zoomStep + 1);
            applyZoom();
            saveSettings();
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Minus) {
            m_zoomStep = qMax(-6, m_zoomStep - 1);
            applyZoom();
            saveSettings();
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_0) {
            m_zoomStep = 0;
            applyZoom();
            saveSettings();
            event->accept();
            return;
        }
    }
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        evaluateExpression(true);
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Equal
        || event->text() == QStringLiteral("=")) {
        evaluateExpression(true);
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Escape) {
        clearExpression();
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    cancelBackgroundWork();
    saveSettings();
    savePersistentData();
    QMainWindow::closeEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    updateResponsiveDocks();
    const bool wide = width() >= 760;
    if (wide != m_wideKeys && m_keypad && m_digitPanel && m_digitLayout) {
        m_wideKeys = wide;
        rebuildKeypad();
        rebuildDigitPanel();
    }
}

void MainWindow::refreshBaseChips()
{
    for (QPushButton *chip : std::as_const(m_baseChips)) {
        if (!chip)
            continue;
        const bool active = chip->property("base").toInt() == m_base;
        if (chip->property("active").toBool() == active)
            continue;
        chip->setProperty("active", active);
        UiStyle::repolish(chip);
    }
}

void MainWindow::applyLayoutStyle()
{
    const int pointSize = QApplication::font().pointSize() > 0
        ? QApplication::font().pointSize() : 15;
    const bool highContrast =
        m_calculatorSettings.theme == QStringLiteral("High-contrast");
    const QString sheet = UiStyle::buildStyleSheet(pointSize, highContrast);
    if (qApp->styleSheet() != sheet)
        qApp->setStyleSheet(sheet);
    if (m_expression)
        m_expression->setFixedHeight(
            int(std::lround(46.0 * pointSize / 15.0)));
}

void MainWindow::updateResponsiveDocks()
{
    if (!m_historyDock || !m_multiBaseDock)
        return;
    const bool narrow = width() < 700;
    m_narrowLayout = narrow;
    for (QDockWidget *dock : {m_historyDock, m_multiBaseDock}) {
        if (narrow) {
            if (dock->isVisible() && !dock->isFloating())
                presentDockAsFlyout(dock);
            else if (dock->isFloating() && dock->isVisible())
                alignFlyout(dock);   // keep glued to the right edge, no animation
        } else if (dock->isVisible() && dock->isFloating()) {
            dock->setFloating(false);
        }
    }
}

void MainWindow::presentDockAsFlyout(QDockWidget *dock)
{
    dock->setFloating(true);
    const int panelWidth = qBound(260, width() - 48, 360);
    const int panelHeight = qBound(240, height() - 120, 480);
    const int top = mapToGlobal(QPoint(0, 0)).y()
                    + (menuBar() ? menuBar()->height() : 0) + 8;
    const QPoint endPos(mapToGlobal(QPoint(0, 0)).x() + width() - panelWidth - 8, top);
    const QPoint startPos(endPos.x() + panelWidth + 24, top);   // just off-screen right
    dock->resize(panelWidth, panelHeight);
    dock->move(startPos);
    dock->show();
    dock->raise();
    auto *animation = new QPropertyAnimation(dock, "pos", this);
    animation->setDuration(180);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    animation->setStartValue(startPos);
    animation->setEndValue(endPos);
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

void MainWindow::alignFlyout(QDockWidget *dock)
{
    const int panelWidth = dock->width();
    const int top = mapToGlobal(QPoint(0, 0)).y()
                    + (menuBar() ? menuBar()->height() : 0) + 8;
    dock->move(mapToGlobal(QPoint(0, 0)).x() + width() - panelWidth - 8, top);
}

void MainWindow::setBase(int base)
{
    if (!BaseCodec::isValidBase(base) || base == m_base)
        return;
    m_previousBase = m_base;
    m_base = base;
    if (m_mode == Mode::BaseConverter) {
        m_converterTo = base;
        m_converterOutputBase->setCurrentIndex(
            base - BaseCodec::kMinimumBase);
    } else {
        m_expressionBase = base;
    }
    m_baseCombo->setCurrentIndex(base - BaseCodec::kMinimumBase);
    m_baseCombo->setEditText(QString::number(base));
    rebuildDigitPanel();
    if (m_symbolsDialog && m_symbolsModel) {
        const int inputBase = m_mode == Mode::BaseConverter
            ? m_converterFrom : m_expressionBase;
        m_symbolsModel->setBase(inputBase);
        m_symbolsDialog->setWindowTitle(
            QStringLiteral("Symbols — Base %1").arg(inputBase));
    }
    saveSettings();
    evaluateExpression(false);
    updateHistoryPanel();
    updateMemoryPanel();
}

void MainWindow::openSymbolsPopup()
{
    const int inputBase = m_mode == Mode::BaseConverter
        ? m_converterFrom : m_expressionBase;
    if (m_symbolsDialog) {
        if (m_symbolsModel)
            m_symbolsModel->setBase(inputBase);
        m_symbolsDialog->show();
        m_symbolsDialog->raise();
        m_symbolsDialog->activateWindow();
        return;
    }

    auto *dialog = new QDialog(this, Qt::Tool);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(
        QStringLiteral("Symbols — Base %1").arg(inputBase));
    dialog->resize(520, 430);
    auto *layout = new QVBoxLayout(dialog);
    auto *filter = new QLineEdit(dialog);
    filter->setAccessibleName(QStringLiteral("Jump to digit index"));
    filter->setValidator(new QIntValidator(0, 1000, filter));
    filter->setPlaceholderText(QStringLiteral("Jump to digit index..."));
    auto *view = new QListView(dialog);
    view->setAccessibleName(QStringLiteral("Digit symbols"));
    auto *model = new SymbolsGridModel(dialog);
    model->setBase(inputBase);
    view->setModel(model);
    view->setItemDelegate(new SymbolTileDelegate(view));
    view->setViewMode(QListView::IconMode);
    view->setResizeMode(QListView::Adjust);
    view->setMovement(QListView::Static);
    view->setWrapping(true);
    view->setUniformItemSizes(true);
    view->setSpacing(3);
    layout->addWidget(filter);
    layout->addWidget(view, 1);

    m_symbolsDialog = dialog;
    m_symbolsView = view;
    m_symbolsModel = model;
    connect(filter, &QLineEdit::editingFinished, this, [filter, view, model] {
        bool ok = false;
        const int index = filter->text().toInt(&ok);
        if (ok && index >= 0 && index < model->rowCount()) {
            const QModelIndex modelIndex = model->index(index, 0);
            view->setCurrentIndex(modelIndex);
            view->scrollTo(modelIndex, QAbstractItemView::PositionAtCenter);
        }
    });
    connect(view, &QListView::clicked, this, [this](const QModelIndex &index) {
        insertSymbol(index.data(Qt::UserRole).toInt());
    });
    connect(dialog, &QObject::destroyed, this, [this] {
        m_symbolsDialog = nullptr;
        m_symbolsView = nullptr;
        m_symbolsModel = nullptr;
    });
    ensureAccessibleNames(dialog);
    dialog->show();
}

void MainWindow::insertSymbol(int digit)
{
    const int inputBase = m_mode == Mode::BaseConverter
        ? m_converterFrom : m_expressionBase;
    if (digit < 0 || digit >= inputBase || digit >= symbol.size())
        return;
    QTextCursor cursor = m_expression->textCursor();
    QTextCharFormat format = cursor.charFormat();
    format.setProperty(kProtectedDigitProperty, digit);
    cursor.insertText(symbol.at(digit), format);
    m_expression->setTextCursor(cursor);
    m_expression->setFocus();
    QTextCharFormat typingFormat = cursor.charFormat();
    typingFormat.clearProperty(kProtectedDigitProperty);
    cursor.setCharFormat(typingFormat);
    m_expression->setTextCursor(cursor);
    m_recentDigits.removeAll(QString::number(digit));
    m_recentDigits.prepend(QString::number(digit));
    while (m_recentDigits.size() > 16)
        m_recentDigits.removeLast();
    QSettings settings;
    settings.setValue(QStringLiteral("calculator/recentDigits"), m_recentDigits);
    refreshRecentStrip();
}

void MainWindow::insertSnippet(const QString &text, int cursorOffset)
{
    QTextCursor cursor = m_expression->textCursor();
    cursor.insertText(text);
    if (cursorOffset >= 0)
        cursor.setPosition(cursor.position() - text.size() + cursorOffset);
    else if (text.endsWith(QLatin1Char(')'))) {
        const int comma = text.indexOf(QLatin1Char(','));
        if (comma >= 0)
            cursor.setPosition(cursor.position() - text.size() + comma);
        else if (text.endsWith(QStringLiteral("()")))
            cursor.setPosition(cursor.position() - 1);
    }
    m_expression->setTextCursor(cursor);
    m_expression->setFocus();
}

void MainWindow::insertMarkedToken(const QString &text,
                                   const QString &tokenType)
{
    QTextCursor cursor = m_expression->textCursor();
    QTextCharFormat format = cursor.charFormat();
    format.setProperty(kInsertedTokenProperty, tokenType);
    cursor.insertText(text, format);
    m_expression->setTextCursor(cursor);
    format.clearProperty(kInsertedTokenProperty);
    cursor.setCharFormat(format);
    m_expression->setTextCursor(cursor);
    m_expression->setFocus();
}

void MainWindow::insertBaseInteger(quint32 value)
{
    const int base = m_mode == Mode::BaseConverter
        ? m_converterFrom : m_expressionBase;
    const QVector<int> digits = BigUInt(value).toBaseDigits(quint32(base));
    for (int digit : digits)
        insertSymbol(digit);
}

void MainWindow::insertIndexDigit()
{
    const int digit = m_digitIndex->value();
    const int base = m_mode == Mode::BaseConverter
        ? m_converterFrom : m_expressionBase;
    if (digit >= base) {
        m_statusLine->setText(
            QStringLiteral("Digit index %1 is not valid in base %2.")
                .arg(digit).arg(base));
        m_expression->setFocus();
        return;
    }
    insertSymbol(digit);
}

QString MainWindow::formattedText(const FormattedNumber &formatted,
                                  bool decorateRepeating)
{
    QString result;
    if (formatted.negative)
        result.append(QLatin1Char('-'));
    for (int digit : formatted.integerDigits)
        result.append(symbol.at(digit));
    if (!formatted.fractionalDigits.isEmpty()) {
        result.append(QLatin1Char('.'));
        const int repeatStart = formatted.repeatingStart;
        const int repeatEnd = repeatStart + formatted.repeatingLength;
        for (int index = 0; index < formatted.fractionalDigits.size(); ++index) {
            if (decorateRepeating && repeatStart == index)
                result.append(QLatin1Char('('));
            result.append(symbol.at(formatted.fractionalDigits.at(index)));
            if (decorateRepeating && repeatEnd == index + 1)
                result.append(QLatin1Char(')'));
        }
    }
    if (formatted.approximate)
        result.prepend(QStringLiteral("≈"));
    return result;
}

void MainWindow::showCopyMenu()
{
    QMenu menu(this);
    const QStringList labels = {
        QStringLiteral("Symbol string"),
        QStringLiteral("Index list"),
        QStringLiteral("Parenthesized indices"),
        QStringLiteral("Decimal value (exact fraction + expansion)"),
        QStringLiteral("LaTeX")
    };
    for (int format = 0; format < labels.size(); ++format) {
        QAction *action = menu.addAction(labels.at(format));
        connect(action, &QAction::triggered, this,
                [this, format] { copyResult(format); });
    }
    menu.exec(QCursor::pos());
}

void MainWindow::showFractionInfo()
{
    if (!m_lastResult.success || !m_lastResult.value.isExact()) {
        m_statusLine->setText(
            QStringLiteral("Fraction info requires an exact result."));
        return;
    }
    if (m_fractionCancel)
        m_fractionCancel->store(true, std::memory_order_relaxed);
    m_fractionCancel.reset();
    const quint64 generation = ++m_fractionGeneration;
    const Rational value = m_lastResult.value.exactValue();
    const int base = m_mode == Mode::BaseConverter
        ? m_converterTo : m_base;
    const auto cancel = std::make_shared<std::atomic_bool>(false);
    m_fractionCancel = cancel;
    const quint64 workGeneration = beginBackgroundWork(
        QStringLiteral("Searching repeating expansion..."), cancel);
    auto *watcher = new QFutureWatcher<FractionInfo>(this);
    m_fractionWatchers.append(watcher);
    connect(watcher, &QFutureWatcher<FractionInfo>::finished,
            this, [this, watcher, cancel, generation] {
        const FractionInfo info = watcher->result();
        m_fractionWatchers.removeAll(watcher);
        watcher->deleteLater();
        finishBackgroundWork(cancel);
        if (generation != m_fractionGeneration)
            return;
        if (m_fractionCancel == cancel)
            m_fractionCancel.reset();
        if (cancel->load(std::memory_order_relaxed)) {
            m_statusLine->setText(QStringLiteral("Fraction search cancelled."));
        } else if (!info.valid) {
            m_statusLine->setText(
                QStringLiteral("Fraction info unavailable."));
        } else {
            m_statusLine->setText(info.terminating
                ? QStringLiteral("Terminating expansion; preperiod %1.")
                      .arg(info.preperiod)
                : info.cycleFound
                    ? QStringLiteral(
                          "Repeating expansion; preperiod %1, period %2.")
                          .arg(info.preperiod).arg(info.period)
                    : QStringLiteral("Repeat search limit reached."));
        }
    });
    const QPointer<MainWindow> guarded(this);
    watcher->setFuture(QtConcurrent::run(
        [value, base, cancel, guarded, workGeneration] {
        return BaseCodec::fractionInfo(
            value, base, 10000, cancel.get(),
            [guarded, workGeneration](quint64 completed, quint64 total) {
                if (!guarded)
                    return;
                QMetaObject::invokeMethod(
                    guarded.data(),
                    [guarded, workGeneration, completed, total] {
                        if (guarded)
                            guarded->updateBackgroundProgress(
                                workGeneration, completed, total);
                    },
                    Qt::QueuedConnection);
            });
    }));
}

void MainWindow::copyResult(int format)
{
    if (!m_lastResult.success) {
        m_statusLine->setText(QStringLiteral("There is no result to copy."));
        return;
    }
    if (m_copyCancel)
        m_copyCancel->store(true, std::memory_order_relaxed);
    m_copyCancel.reset();
    const quint64 generation = ++m_copyGeneration;
    const Value value = m_lastResult.value;
    const int outputBase = m_mode == Mode::BaseConverter
        ? m_converterTo : m_base;
    DisplaySettings settings;
    settings.style = DisplayStyle::Repeating;
    settings.fractionalDigits = m_fractionalDigits;
    settings.maxRepeatingSearch = 10000;
    settings.scientificThreshold = 0;
    const auto cancel = std::make_shared<std::atomic_bool>(false);
    m_copyCancel = cancel;
    const quint64 workGeneration = beginBackgroundWork(
        QStringLiteral("Formatting result for copy..."), cancel);
    auto *watcher = new QFutureWatcher<QString>(this);
    m_copyWatchers.append(watcher);
    connect(watcher, &QFutureWatcher<QString>::finished,
            this, [this, watcher, cancel, generation] {
        const QString output = watcher->result();
        m_copyWatchers.removeAll(watcher);
        watcher->deleteLater();
        finishBackgroundWork(cancel);
        if (generation != m_copyGeneration)
            return;
        if (m_copyCancel == cancel)
            m_copyCancel.reset();
        if (cancel->load(std::memory_order_relaxed)) {
            m_statusLine->setText(QStringLiteral("Copy formatting cancelled."));
        } else if (output.isEmpty()) {
            m_statusLine->setText(
                QStringLiteral("Cannot format the result."));
        } else {
            QApplication::clipboard()->setText(output);
            m_statusLine->setText(QStringLiteral("Copied result."));
        }
    });

    const QPointer<MainWindow> guarded(this);
    watcher->setFuture(QtConcurrent::run(
        [value, outputBase, settings, format, cancel, guarded,
         workGeneration] {
        const auto reportProgress =
            [guarded, workGeneration](quint64 completed, quint64 total) {
            if (!guarded)
                return;
            QMetaObject::invokeMethod(
                guarded.data(),
                [guarded, workGeneration, completed, total] {
                    if (guarded)
                        guarded->updateBackgroundProgress(
                            workGeneration, completed, total);
                },
                Qt::QueuedConnection);
        };
        const FormattedNumber encoded = BaseCodec::format(
            value, outputBase, settings, cancel.get(), reportProgress);
        if (!encoded.valid || cancel->load(std::memory_order_relaxed))
            return QString();

        QString output;
        if (format == 0) {
            output = MainWindow::formattedText(encoded, true);
        } else if (format == 1 || format == 2) {
            QStringList indexes;
            for (int digit : encoded.integerDigits)
                indexes.append(QString::number(digit));
            if (!encoded.fractionalDigits.isEmpty()) {
                indexes.append(QStringLiteral("."));
                for (int digit : encoded.fractionalDigits)
                    indexes.append(QString::number(digit));
            }
            if (format == 1) {
                output = indexes.join(QLatin1Char(' '));
            } else {
                QStringList bracketed;
                for (const QString &index : indexes)
                    bracketed.append(index == QStringLiteral(".")
                                         ? index
                                         : QStringLiteral("(%1)").arg(index));
                output = bracketed.join(QString());
            }
            if (encoded.negative)
                output.prepend(QLatin1Char('-'));
        } else if (format == 3) {
            DisplaySettings decimalSettings = settings;
            decimalSettings.style = value.isExact()
                ? DisplayStyle::Repeating : DisplayStyle::Fixed;
            const FormattedNumber decimal = BaseCodec::format(
                value, 10, decimalSettings, cancel.get(), reportProgress);
            if (!decimal.valid)
                return QString();
            if (value.isExact()) {
                const Rational &rational = value.exactValue();
                output = QStringLiteral("dec:%1/%2\nDecimal expansion: %3")
                    .arg(rational.numerator().toString())
                    .arg(rational.denominator().toString())
                    .arg(MainWindow::formattedText(decimal, true));
            } else {
                output = QStringLiteral("dec:%1")
                    .arg(MainWindow::formattedText(decimal, false).mid(1));
            }
        } else if (value.isApproximate()) {
            DisplaySettings decimalSettings = settings;
            decimalSettings.style = DisplayStyle::Fixed;
            const FormattedNumber decimal = BaseCodec::format(
                value, 10, decimalSettings, cancel.get(), reportProgress);
            if (!decimal.valid)
                return QString();
            output = QStringLiteral("\\approx %1")
                .arg(MainWindow::formattedText(decimal, false).mid(1));
        } else {
            const Rational &rational = value.exactValue();
            const FormattedNumber decimal = BaseCodec::format(
                value, 10, settings, cancel.get(), reportProgress);
            if (!decimal.valid)
                return QString();
            if (rational.denominator() == BigUInt(1)) {
                output = MainWindow::formattedText(decimal, true);
            } else if (decimal.repeatingStart >= 0) {
                QString before;
                QString repeat;
                for (int digit : decimal.integerDigits)
                    before.append(symbol.at(digit));
                if (!decimal.fractionalDigits.isEmpty())
                    before.append(QLatin1Char('.'));
                for (int i = 0; i < decimal.fractionalDigits.size(); ++i) {
                    if (i >= decimal.repeatingStart)
                        repeat.append(symbol.at(
                            decimal.fractionalDigits.at(i)));
                    else
                        before.append(symbol.at(
                            decimal.fractionalDigits.at(i)));
                }
                if (decimal.negative)
                    before.prepend(QLatin1Char('-'));
                output = before
                    + QStringLiteral("\\overline{%1}").arg(repeat);
            } else {
                output = QStringLiteral("\\frac{%1}{%2}")
                    .arg(rational.numerator().toString())
                    .arg(rational.denominator().toString());
            }
        }
        if (encoded.approximate && !value.isApproximate())
            output.prepend(QStringLiteral("\\approx "));
        return cancel->load(std::memory_order_relaxed)
            ? QString() : output;
    }));
}

void MainWindow::pasteExpression()
{
    const QString clipboardText = QApplication::clipboard()->text();
    QString candidate = clipboardText.trimmed();
    if (candidate.isEmpty())
        return;

    Value value;
    bool parsed = false;
    const int newline = candidate.indexOf(QLatin1Char('\n'));
    if (candidate.startsWith(QStringLiteral("dec:"), Qt::CaseInsensitive)
        && newline >= 0)
        candidate = candidate.left(newline).trimmed();

    QString parserInput = candidate;
    int parserBase = m_mode == Mode::BaseConverter
        ? m_converterFrom : m_expressionBase;
    const bool approximateLatex =
        candidate.startsWith(QStringLiteral("\\approx "));
    if (candidate.startsWith(QStringLiteral("\\approx "))) {
        parserInput = candidate.mid(8);
        parserBase = 10;
    } else if (candidate.startsWith(QStringLiteral("\\frac{"))) {
        static const QRegularExpression fraction(
            QStringLiteral("^\\\\frac\\{([+-]?\\d+)\\}\\{(\\d+)\\}$"));
        const QRegularExpressionMatch match = fraction.match(candidate);
        if (match.hasMatch()) {
            bool numeratorOk = false;
            bool denominatorOk = false;
            const BigInt numerator =
                BigInt::fromDecimal(match.captured(1), &numeratorOk);
            const BigUInt denominator =
                BigUInt::fromDecimal(match.captured(2), &denominatorOk);
            Rational rational;
            if (numeratorOk && denominatorOk
                && Rational::make(numerator, denominator, &rational)) {
                value = Value(std::move(rational));
                parsed = true;
            }
        }
    } else if (candidate.contains(QStringLiteral("\\overline{"))) {
        parserInput.replace(QStringLiteral("\\overline{"), QStringLiteral("("));
        parserInput.replace(QLatin1Char('}'), QLatin1Char(')'));
        parserBase = 10;
    }
    if (approximateLatex) {
        bool ok = false;
        const double approximate = parserInput.toDouble(&ok);
        if (!ok) {
            m_statusLine->setText(
                QStringLiteral("Invalid approximate decimal."));
            return;
        }
        value = Value::approximate(approximate);
        parsed = true;
    }
    if (!parsed) {
        const PasteParseResult paste =
            PasteParser::parse(parserInput, parserBase);
        if (paste.success) {
            value = paste.value;
            parsed = true;
        } else if (!candidate.startsWith(QStringLiteral("dec:"),
                                         Qt::CaseInsensitive)
                   && !candidate.startsWith(QStringLiteral("\\approx "))) {
            m_expression->insertPlainText(clipboardText);
            return;
        } else {
            m_statusLine->setText(paste.error);
            return;
        }
    }

    const int inputBase = m_mode == Mode::BaseConverter
        ? m_converterFrom : m_expressionBase;
    DisplaySettings settings;
    settings.style = DisplayStyle::Repeating;
    settings.fractionalDigits = m_fractionalDigits;
    settings.maxRepeatingSearch = 10000;
    settings.scientificThreshold = 0;
    const FormattedNumber encoded = BaseCodec::format(value, inputBase, settings);
    if (!encoded.valid) {
        m_statusLine->setText(QStringLiteral("Cannot paste this value."));
        return;
    }
    QTextCursor cursor = m_expression->textCursor();
    if (encoded.negative)
        cursor.insertText(QStringLiteral("-"));
    auto insertDigit = [&cursor](int digit) {
        QTextCharFormat format = cursor.charFormat();
        format.setProperty(kProtectedDigitProperty, digit);
        cursor.insertText(symbol.at(digit), format);
        format.clearProperty(kProtectedDigitProperty);
        cursor.setCharFormat(format);
    };
    for (int digit : encoded.integerDigits)
        insertDigit(digit);
    if (!encoded.fractionalDigits.isEmpty()) {
        cursor.insertText(QStringLiteral("."));
        for (int index = 0; index < encoded.fractionalDigits.size(); ++index) {
            if (index == encoded.repeatingStart)
                cursor.insertText(QStringLiteral("("));
            insertDigit(encoded.fractionalDigits.at(index));
            if (encoded.repeatingStart >= 0
                && index + 1
                    == encoded.repeatingStart + encoded.repeatingLength)
                cursor.insertText(QStringLiteral(")"));
        }
    }
    m_expression->setTextCursor(cursor);
    m_expression->setFocus();
    for (int digit : encoded.integerDigits + encoded.fractionalDigits) {
        m_recentDigits.removeAll(QString::number(digit));
        m_recentDigits.prepend(QString::number(digit));
    }
    while (m_recentDigits.size() > 16)
        m_recentDigits.removeLast();
    QSettings settingsStore;
    settingsStore.setValue(QStringLiteral("calculator/recentDigits"),
                           m_recentDigits);
    rebuildDigitPanel();
}

bool MainWindow::tokenizeExpression(TokenList *tokens, QString *error) const
{
    if (!tokens)
        return false;
    tokens->clear();
    const QString text = m_expression->toPlainText();
    QSet<int> protectedDigitPositions;
    QMap<int, QString> insertedTokens;
    for (QTextBlock block = m_expression->document()->begin();
         block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid())
                continue;
            const QTextCharFormat format = fragment.charFormat();
            const int start = fragment.position();
            if (format.hasProperty(kProtectedDigitProperty)) {
                for (int offset = 0; offset < fragment.length(); ++offset)
                    protectedDigitPositions.insert(start + offset);
            }
            if (format.hasProperty(kInsertedTokenProperty))
                insertedTokens.insert(
                    start, format.property(kInsertedTokenProperty).toString());
        }
    }

    auto isProtected = [&protectedDigitPositions](int position) {
        return protectedDigitPositions.contains(position);
    };
    int position = 0;
    const QString operators = QStringLiteral("+-*/^%(),!");
    const int inputBase = m_mode == Mode::BaseConverter
        ? m_converterFrom : m_expressionBase;
    while (position < text.size()) {
        if (text.at(position).isSpace()) {
            ++position;
            continue;
        }
        const int start = position;
        const auto inserted = insertedTokens.constFind(position);
        if (inserted != insertedTokens.cend()) {
            const QString tokenType = inserted.value();
            const int separator = tokenType.indexOf(QLatin1Char(':'));
            if (separator > 0) {
                const QString kind = tokenType.left(separator);
                const QString name = tokenType.mid(separator + 1);
                if (kind == QStringLiteral("constant"))
                    tokens->append(Token::constant(name, position));
                else if (kind == QStringLiteral("variable"))
                    tokens->append(Token::variable(name, position));
                else if (kind == QStringLiteral("operator"))
                    tokens->append(Token::operation(name, position));
                position += text.mid(position).startsWith(name)
                    ? name.size() : 1;
                continue;
            }
        }
        const QChar character = text.at(position);
        if (character == QLatin1Char('(') && !isProtected(position)) {
            tokens->append(Token::leftParen(position++));
            continue;
        }
        if (character == QLatin1Char(')') && !isProtected(position)) {
            tokens->append(Token::rightParen(position++));
            continue;
        }
        if (character == QLatin1Char(',') && !isProtected(position)) {
            tokens->append(Token::separator(position++));
            continue;
        }
        if (character == QLatin1Char('!')
            && !isProtected(position)) {
            tokens->append(Token::postfix(QStringLiteral("!"), position++));
            continue;
        }
        if (operators.contains(character) && !isProtected(position)) {
            tokens->append(Token::operation(
                character == QLatin1Char('%') ? QStringLiteral("mod")
                                              : QString(character),
                position++));
            continue;
        }

        QString word;
        while (position < text.size() && !text.at(position).isSpace()
               && (!operators.contains(text.at(position))
                   || isProtected(position)))
            ++position;
        word = text.mid(start, position - start);
        const QString lowered = word.toLower();

        if (isFunctionName(lowered)
            && text.mid(position).trimmed().startsWith(QLatin1Char('('))) {
            tokens->append(Token::function(lowered, start));
            continue;
        }
        if (word.size() == 1
            && (lowered == QStringLiteral("x")
                || lowered == QStringLiteral("y")
                || lowered == QStringLiteral("z"))) {
            Value stored;
            const int digitIndex = symbol.indexOf(word);
            if (m_variables.get(lowered, &stored)
                || digitIndex < 0 || digitIndex >= inputBase) {
                tokens->append(Token::variable(lowered, start));
                continue;
            }
        }

        QVector<int> digits;
        int radixPosition = -1;
        int characterPosition = start;
        for (int offset = 0; offset < word.size();) {
            const uint codePoint = word.at(offset).isHighSurrogate()
                && offset + 1 < word.size()
                && word.at(offset + 1).isLowSurrogate()
                ? QChar::surrogateToUcs4(word.at(offset), word.at(offset + 1))
                : word.at(offset).unicode();
            const int codeUnits = codePoint > 0xffff ? 2 : 1;
            const char32_t scalar = static_cast<char32_t>(codePoint);
            const QString glyph = QString::fromUcs4(&scalar, 1);
            if (glyph == QStringLiteral(".")
                && !isProtected(characterPosition)) {
                if (radixPosition >= 0) {
                    if (error)
                        *error = QStringLiteral("A number may contain only one radix point.");
                    return false;
                }
                radixPosition = digits.size();
                offset += codeUnits;
                characterPosition += codeUnits;
                continue;
            }
            int digit = symbol.indexOf(glyph);
            if (digit < 0 && inputBase <= 36
                && m_calculatorSettings.caseInsensitiveLetters
                && glyph.size() == 1
                && glyph.at(0).isLower())
                digit = symbol.indexOf(glyph.toUpper());
            if (digit < 0) {
                if (error)
                    *error = QStringLiteral("Unrecognized expression token at position %1.")
                                 .arg(characterPosition + 1);
                return false;
            }
            if (digit >= inputBase) {
                if (error)
                    *error = QStringLiteral(
                        "Digit index %1 is not valid in base %2.")
                                 .arg(digit).arg(inputBase);
                return false;
            }
            digits.append(digit);
            offset += codeUnits;
            characterPosition += codeUnits;
        }
        if (digits.isEmpty() && (lowered == QStringLiteral("ans")
            || lowered == QStringLiteral("preans")
            || lowered == QStringLiteral("m"))) {
            tokens->append(Token::variable(lowered, start));
            continue;
        }
        if (digits.isEmpty()
            && (lowered == QStringLiteral("pi")
                || lowered == QStringLiteral("e")
                || lowered == QStringLiteral("tau")
                || lowered == QStringLiteral("phi")
                || lowered == QStringLiteral("sqrt2"))) {
            tokens->append(Token::constant(lowered, start));
            continue;
        }
        if (digits.isEmpty()) {
            if (error)
                *error = QStringLiteral("Expected a digit at position %1.")
                             .arg(start + 1);
            return false;
        }
        if (radixPosition < 0)
            radixPosition = digits.size();
        tokens->append(Token::numberLiteral(digits, radixPosition,
                                             inputBase,
                                             false, start));
    }
    if (tokens->isEmpty()) {
        if (error)
            *error = QStringLiteral("Expression is empty.");
        return false;
    }
    if (error)
        error->clear();
    return true;
}

quint64 MainWindow::beginBackgroundWork(
    const QString &description,
    const std::shared_ptr<std::atomic_bool> &cancel)
{
    m_workCancellation.append(cancel);
    ++m_activeBackgroundWork;
    const quint64 generation = ++m_backgroundWorkGeneration;
    m_progressLabel->setText(description);
    m_progressBar->setRange(0, 0);
    m_progressLabel->show();
    m_progressBar->show();
    m_cancelButton->setEnabled(true);
    m_cancelButton->show();
    return generation;
}

void MainWindow::finishBackgroundWork(
    const std::shared_ptr<std::atomic_bool> &cancel)
{
    m_workCancellation.removeAll(cancel);
    m_activeBackgroundWork = qMax(0, m_activeBackgroundWork - 1);
    if (m_activeBackgroundWork == 0) {
        m_progressLabel->hide();
        m_progressBar->hide();
        m_cancelButton->hide();
    }
}

void MainWindow::updateBackgroundProgress(quint64 generation,
                                          quint64 completed,
                                          quint64 total)
{
    if (generation != m_backgroundWorkGeneration
        || m_activeBackgroundWork == 0)
        return;
    if (total == 0) {
        m_progressBar->setRange(0, 0);
        return;
    }
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(int(qMin(
        100.0, 100.0 * double(completed) / double(total))));
}

void MainWindow::cancelBackgroundWork()
{
    if (m_workCancellation.isEmpty())
        return;
    for (const auto &cancel : std::as_const(m_workCancellation)) {
        if (cancel)
            cancel->store(true, std::memory_order_relaxed);
    }
    m_cancelButton->setEnabled(false);
    m_progressLabel->setText(QStringLiteral("Cancellation requested..."));
}

void MainWindow::evaluateExpression(bool committed)
{
    if (committed && m_previewTimer)
        m_previewTimer->stop();
    if (m_evaluationCancel)
        m_evaluationCancel->store(true, std::memory_order_relaxed);
    m_evaluationCancel.reset();
    const quint64 generation = ++m_evaluationGeneration;
    m_lastResult.success = false;
    updateBitPanel();
    TokenList tokens;
    QString error;
    const QString expression = m_expression->toPlainText();
    if (!tokenizeExpression(&tokens, &error)) {
        if (committed) {
            m_display->setError(QStringLiteral("Expression error"));
            m_statusLine->setText(error);
            HistoryEntry entry;
            entry.expression = expression;
            entry.result = Value::error(error);
            entry.base = m_mode == Mode::BaseConverter
                ? m_converterFrom : m_expressionBase;
            entry.angleUnit = m_angleUnit;
            entry.details = error;
            m_history.add(entry);
            updateHistoryPanel();
            savePersistentData();
        } else {
            m_display->setError(QStringLiteral("Preview unavailable"));
            m_statusLine->setText(error);
        }
        refreshMultiBasePanel();
        return;
    }

    EvaluationContext context;
    context.settings = m_calculatorSettings;
    context.settings.base = m_mode == Mode::BaseConverter
        ? m_converterFrom : m_expressionBase;
    context.settings.angleUnit = m_angleUnit;
    context.variables = m_variables.values();
    context.ans = m_ans;
    context.preAns = m_preAns;
    m_memoryStack.recall(&context.memory);
    const int displayBase = m_mode == Mode::BaseConverter
        ? m_converterTo : m_base;
    const DisplaySettings displaySettings = m_calculatorSettings.display;
    const auto cancel = std::make_shared<std::atomic_bool>(false);
    m_evaluationCancel = cancel;
    const quint64 workGeneration = beginBackgroundWork(
        QStringLiteral("Evaluating expression..."), cancel);
    auto *watcher = new QFutureWatcher<EvaluationWorkResult>(this);
    m_evaluationWatchers.append(watcher);
    connect(watcher, &QFutureWatcher<EvaluationWorkResult>::finished,
            this, [this, watcher, cancel, generation, expression, committed] {
        const EvaluationWorkResult work = watcher->result();
        m_evaluationWatchers.removeAll(watcher);
        watcher->deleteLater();
        finishBackgroundWork(cancel);
        if (generation != m_evaluationGeneration)
            return;
        if (m_evaluationCancel == cancel)
            m_evaluationCancel.reset();
        completeEvaluation(committed, generation, expression, work);
    });

    const QPointer<MainWindow> guarded(this);
    watcher->setFuture(QtConcurrent::run(
        [tokens = std::move(tokens), context, displayBase, displaySettings,
         cancel, guarded, workGeneration] {
        const auto reportProgress =
            [guarded, workGeneration](quint64 completed, quint64 total) {
            if (!guarded)
                return;
            QMetaObject::invokeMethod(
                guarded.data(),
                [guarded, workGeneration, completed, total] {
                    if (guarded)
                        guarded->updateBackgroundProgress(
                            workGeneration, completed, total);
                },
                Qt::QueuedConnection);
        };
        EvaluationWorkResult work;
        work.evaluation = Evaluator::evaluate(
            tokens, context, cancel.get(),
            [&reportProgress](const EvaluationProgress &progress) {
                reportProgress(progress.completed, progress.total);
            });
        if (work.evaluation.success
            && !cancel->load(std::memory_order_relaxed)) {
            if (work.evaluation.value.isExact()) {
                work.fractionInfo = BaseCodec::fractionInfo(
                    work.evaluation.value.exactValue(), displayBase, 300,
                    cancel.get(), reportProgress);
            }
        }
        if (work.evaluation.success
            && !cancel->load(std::memory_order_relaxed)) {
            work.formatted = BaseCodec::format(
                work.evaluation.value, displayBase, displaySettings,
                cancel.get(), reportProgress);
        }
        if (cancel->load(std::memory_order_relaxed)) {
            work.evaluation.success = false;
            work.evaluation.error = QStringLiteral("Operation cancelled.");
            work.evaluation.value =
                Value::error(work.evaluation.error);
        }
        return work;
    }));
}

void MainWindow::completeEvaluation(bool committed, quint64 generation,
                                    const QString &expression,
                                    const EvaluationWorkResult &work)
{
    Q_UNUSED(generation);
    m_lastResult = work.evaluation;
    if (!m_lastResult.success) {
        if (m_lastResult.error == QStringLiteral("Operation cancelled.")) {
            m_display->setError(QStringLiteral("Cancelled"));
            m_statusLine->setText(QStringLiteral("Calculation cancelled."));
            updateBitPanel();
            refreshMultiBasePanel();
            return;
        }
        if (committed) {
            m_display->setError(QStringLiteral("Evaluation error"));
            updateStatus(&m_lastResult, &work.fractionInfo);
            HistoryEntry entry;
            entry.expression = expression;
            entry.result = m_lastResult.value.isError()
                ? m_lastResult.value : Value::error(m_lastResult.error);
            entry.remainder = m_lastResult.remainder;
            entry.base = m_mode == Mode::BaseConverter
                ? m_converterFrom : m_expressionBase;
            entry.angleUnit = m_angleUnit;
            entry.details = m_lastResult.details.isEmpty()
                ? m_lastResult.error : m_lastResult.details;
            m_history.add(entry);
            updateHistoryPanel();
            savePersistentData();
        } else {
            m_display->setError(QStringLiteral("Preview unavailable"));
            updateStatus(&m_lastResult);
        }
        updateBitPanel();
        refreshMultiBasePanel();
        return;
    }
    if (committed) {
        m_preAns = m_ans;
        m_ans = m_lastResult.value;
        HistoryEntry entry;
        entry.expression = expression;
        entry.result = m_lastResult.value;
        entry.remainder = m_lastResult.remainder;
        entry.base = m_mode == Mode::BaseConverter
            ? m_converterFrom : m_expressionBase;
        entry.angleUnit = m_angleUnit;
        entry.details = m_lastResult.details;
        m_history.add(entry);
        m_history.setLimit(m_calculatorSettings.historyLimit);
        savePersistentData();
        updateHistoryPanel();
        updateMemoryPanel();
    }
    updateDisplay(&m_lastResult, &work.formatted);
    updateStatus(&m_lastResult);
    updateBitPanel();
    refreshMultiBasePanel();
}

void MainWindow::updateStatus(const EvaluationResult *result,
                              const FractionInfo *fractionInfo)
{
    const QString angle = m_angleUnit == AngleUnit::Degrees
        ? QStringLiteral("degrees")
        : m_angleUnit == AngleUnit::Radians
            ? QStringLiteral("radians") : QStringLiteral("gradians");
    const int displayBase = m_mode == Mode::BaseConverter
        ? m_converterTo : m_base;
    QString description = QStringLiteral("Base %1 (%2) · %3 · %4")
        .arg(displayBase).arg(baseName(displayBase))
        .arg(result && result->success && result->value.isApproximate()
                 ? QStringLiteral("approximate") : QStringLiteral("exact"))
        .arg(angle);
    if (m_mode != Mode::BaseConverter && m_expressionBase != m_base)
        description += QStringLiteral(" · expression digits remain in base %1")
                           .arg(m_expressionBase);
    if (result && result->success) {
        if (result->value.isApproximate()) {
            description += QStringLiteral(" · fixed precision");
        } else if (fractionInfo && fractionInfo->valid) {
            if (fractionInfo->terminating) {
                description += QStringLiteral(" · terminating");
            } else if (fractionInfo->cycleFound) {
                description += QStringLiteral(" · repeating, period %1")
                                  .arg(fractionInfo->period);
            } else {
                description += QStringLiteral(" · repeat search limit reached");
            }
        }
    } else if (result && !result->success && !result->error.isEmpty()) {
        description += QStringLiteral(" · %1").arg(result->error);
    }
    if (m_memoryStack.size() > 0)
        description += QStringLiteral(" · M(%1)").arg(m_memoryStack.size());
    if (!m_persistenceError.isEmpty())
        description += QStringLiteral(" · %1").arg(m_persistenceError);
    m_statusLine->setText(description);
}

void MainWindow::updateDisplay(const EvaluationResult *result,
                               const FormattedNumber *preformatted)
{
    if (!result || !result->success) {
        m_fullNumberButton->setVisible(false);
        return;
    }
    const int displayBase = m_mode == Mode::BaseConverter
        ? m_converterTo : m_base;
    if (!preformatted) {
        m_display->setError(QStringLiteral("Display formatting unavailable"));
        m_fullNumberButton->setVisible(false);
        return;
    }
    const FormattedNumber formatted = *preformatted;
    if (!formatted.valid) {
        m_display->setError(QStringLiteral("Cannot format value"));
        m_fullNumberButton->setVisible(false);
        return;
    }
    m_display->setBase(displayBase);
    m_display->setValue(formatted);
    m_fullNumberButton->setVisible(
        formatted.scientificExponent.has_value());
}

void MainWindow::showFullNumber()
{
    if (!m_lastResult.success)
        return;
    if (m_fullNumberCancel)
        m_fullNumberCancel->store(true, std::memory_order_relaxed);
    m_fullNumberCancel.reset();
    const quint64 generation = ++m_fullNumberGeneration;
    const Value value = m_lastResult.value;
    const int base = m_mode == Mode::BaseConverter ? m_converterTo : m_base;
    DisplaySettings settings = m_calculatorSettings.display;
    settings.scientificThreshold = 0;
    settings.style = DisplayStyle::Repeating;
    settings.maxRepeatingSearch =
        qMax(settings.maxRepeatingSearch, 10000);
    const auto cancel = std::make_shared<std::atomic_bool>(false);
    m_fullNumberCancel = cancel;
    const quint64 workGeneration = beginBackgroundWork(
        QStringLiteral("Formatting full number..."), cancel);
    auto *watcher = new QFutureWatcher<FullNumberWorkResult>(this);
    m_fullNumberWatchers.append(watcher);
    connect(watcher, &QFutureWatcher<FullNumberWorkResult>::finished,
            this, [this, watcher, cancel, generation] {
        const FullNumberWorkResult result = watcher->result();
        m_fullNumberWatchers.removeAll(watcher);
        watcher->deleteLater();
        finishBackgroundWork(cancel);
        if (generation != m_fullNumberGeneration)
            return;
        if (m_fullNumberCancel == cancel)
            m_fullNumberCancel.reset();
        if (cancel->load(std::memory_order_relaxed)) {
            m_statusLine->setText(QStringLiteral("Formatting cancelled."));
            return;
        }
        showFullNumberDialog(result);
    });
    const QPointer<MainWindow> guarded(this);
    watcher->setFuture(QtConcurrent::run(
        [value, base, settings, cancel, guarded, workGeneration] {
        const auto reportProgress =
            [guarded, workGeneration](quint64 completed, quint64 total) {
            if (!guarded)
                return;
            QMetaObject::invokeMethod(
                guarded.data(),
                [guarded, workGeneration, completed, total] {
                    if (guarded)
                        guarded->updateBackgroundProgress(
                            workGeneration, completed, total);
                },
                Qt::QueuedConnection);
        };
        FullNumberWorkResult result;
        result.value = value;
        result.formatted = BaseCodec::format(
            value, base, settings, cancel.get(), reportProgress);
        result.text = result.formatted.valid
            ? MainWindow::formattedText(result.formatted, true)
            : QStringLiteral("The full value could not be formatted.");
        return result;
    }));
}

void MainWindow::showFullNumberDialog(const FullNumberWorkResult &result)
{
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Full number"));
    dialog.resize(760, 520);
    auto *layout = new QVBoxLayout(&dialog);
    auto *text = new QPlainTextEdit(&dialog);
    text->setAccessibleName(QStringLiteral("Full number digits"));
    text->setReadOnly(true);
    text->setLineWrapMode(QPlainTextEdit::NoWrap);
    text->setPlainText(result.text);
    layout->addWidget(text, 1);
    if (!result.value.isApproximate()
        && (!result.formatted.valid || result.formatted.truncated)) {
        auto *exactValue = new QLabel(
            QStringLiteral("Exact value (decimal numerator/denominator): %1")
                .arg(result.value.exactValue().toString()),
            &dialog);
        exactValue->setWordWrap(true);
        exactValue->setAccessibleName(QStringLiteral("Exact fraction value"));
        layout->addWidget(exactValue);
    }
    auto *buttons = new QDialogButtonBox(&dialog);
    auto *copyButton = buttons->addButton(
        QStringLiteral("Copy full"), QDialogButtonBox::ActionRole);
    copyButton->setAccessibleName(QStringLiteral("Copy full number"));
    buttons->addButton(QDialogButtonBox::Close);
    connect(copyButton, &QPushButton::clicked, &dialog, [text] {
        QApplication::clipboard()->setText(text->toPlainText());
    });
    connect(buttons, &QDialogButtonBox::rejected,
            &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    ensureAccessibleNames(&dialog);
    dialog.exec();
}

void MainWindow::showSettings()
{
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Settings"));
    dialog.resize(520, 720);
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *digits = new QSpinBox(&dialog);
    digits->setAccessibleName(QStringLiteral("Fractional digit count"));
    digits->setRange(1, 200);
    digits->setValue(m_fractionalDigits);
    form->addRow(QStringLiteral("Fractional digits"), digits);

    auto *style = new QComboBox(&dialog);
    style->setAccessibleName(QStringLiteral("Display style"));
    style->addItems({QStringLiteral("Automatic"), QStringLiteral("Fixed"),
                     QStringLiteral("Repeating"), QStringLiteral("Fraction")});
    style->setCurrentIndex(int(m_calculatorSettings.display.style));
    form->addRow(QStringLiteral("Display style"), style);

    auto *rounding = new QComboBox(&dialog);
    rounding->setAccessibleName(QStringLiteral("Rounding mode"));
    rounding->addItems({QStringLiteral("Half up"), QStringLiteral("Half even"),
                        QStringLiteral("Toward zero"), QStringLiteral("Floor"),
                        QStringLiteral("Ceiling")});
    rounding->setCurrentIndex(int(m_calculatorSettings.display.roundingMode));
    form->addRow(QStringLiteral("Rounding mode"), rounding);

    auto *grouping = new QComboBox(&dialog);
    grouping->setAccessibleName(QStringLiteral("Digit grouping"));
    grouping->addItems({QStringLiteral("Off"), QStringLiteral("Automatic"),
                        QStringLiteral("Custom")});
    grouping->setCurrentIndex(int(m_calculatorSettings.display.groupingMode));
    form->addRow(QStringLiteral("Digit grouping"), grouping);
    auto *groupSize = new QSpinBox(&dialog);
    groupSize->setAccessibleName(QStringLiteral("Custom digit group size"));
    groupSize->setRange(2, 8);
    groupSize->setValue(m_calculatorSettings.display.customGroupSize);
    form->addRow(QStringLiteral("Custom group size"), groupSize);

    auto *indexLine = new QCheckBox(QStringLiteral("Show index line"), &dialog);
    indexLine->setAccessibleName(QStringLiteral("Show index line"));
    indexLine->setChecked(m_calculatorSettings.showIndexLine);
    form->addRow(indexLine);
    auto *indexBrackets = new QComboBox(&dialog);
    indexBrackets->setAccessibleName(QStringLiteral("Index bracket style"));
    indexBrackets->addItems({QStringLiteral("(10) Parentheses"),
                             QStringLiteral("[10] Square brackets"),
                             QStringLiteral("10 No brackets")});
    indexBrackets->setCurrentIndex(m_calculatorSettings.indexBracketStyle);
    form->addRow(QStringLiteral("Index bracket style"), indexBrackets);

    auto *angle = new QComboBox(&dialog);
    angle->setAccessibleName(QStringLiteral("Angle unit"));
    angle->addItems({QStringLiteral("Degrees"), QStringLiteral("Radians"),
                     QStringLiteral("Gradians")});
    angle->setCurrentIndex(int(m_angleUnit));
    form->addRow(QStringLiteral("Angle unit"), angle);
    auto *repeatSearch = new QSpinBox(&dialog);
    repeatSearch->setAccessibleName(QStringLiteral("Maximum repeating search"));
    repeatSearch->setRange(0, 100000);
    repeatSearch->setValue(m_calculatorSettings.display.maxRepeatingSearch);
    form->addRow(QStringLiteral("Maximum repeating search"), repeatSearch);
    auto *scientificThreshold = new QSpinBox(&dialog);
    scientificThreshold->setAccessibleName(QStringLiteral("Scientific threshold"));
    scientificThreshold->setRange(1, 1000000);
    scientificThreshold->setValue(
        m_calculatorSettings.display.scientificThreshold);
    form->addRow(QStringLiteral("Scientific threshold"), scientificThreshold);
    auto *historyLimit = new QSpinBox(&dialog);
    historyLimit->setAccessibleName(QStringLiteral("History size"));
    historyLimit->setRange(1, 10000);
    historyLimit->setValue(m_calculatorSettings.historyLimit);
    form->addRow(QStringLiteral("History size"), historyLimit);
    auto *historyPersistence =
        new QCheckBox(QStringLiteral("Persist history"), &dialog);
    historyPersistence->setAccessibleName(QStringLiteral("Persist history"));
    historyPersistence->setChecked(m_calculatorSettings.historyPersistence);
    form->addRow(historyPersistence);
    auto *sizeCap = new QSpinBox(&dialog);
    sizeCap->setAccessibleName(QStringLiteral("Number size cap in bits"));
    sizeCap->setRange(1024, 10000000);
    sizeCap->setValue(int(m_calculatorSettings.rationalBitLimit));
    form->addRow(QStringLiteral("Number size cap (bits)"), sizeCap);
    auto *factorialLimit = new QSpinBox(&dialog);
    factorialLimit->setAccessibleName(QStringLiteral("Factorial limit"));
    factorialLimit->setRange(1, 20000);
    factorialLimit->setValue(int(m_calculatorSettings.factorialLimit));
    form->addRow(QStringLiteral("Factorial limit"), factorialLimit);
    auto *caseInsensitive =
        new QCheckBox(QStringLiteral("Case-insensitive letters through base 36"),
                      &dialog);
    caseInsensitive->setAccessibleName(
        QStringLiteral("Case-insensitive letters"));
    caseInsensitive->setChecked(m_calculatorSettings.caseInsensitiveLetters);
    form->addRow(caseInsensitive);
    auto *theme = new QComboBox(&dialog);
    theme->setAccessibleName(QStringLiteral("Theme"));
    theme->addItems({QStringLiteral("System"), QStringLiteral("Light"),
                     QStringLiteral("Dark"), QStringLiteral("High-contrast")});
    theme->setCurrentText(m_calculatorSettings.theme);
    form->addRow(QStringLiteral("Theme"), theme);
    auto *fontSize = new QSpinBox(&dialog);
    fontSize->setAccessibleName(QStringLiteral("Font size"));
    fontSize->setRange(8, 48);
    fontSize->setValue(m_calculatorSettings.fontSize);
    form->addRow(QStringLiteral("Font size"), fontSize);
    auto *alwaysOnTop =
        new QCheckBox(QStringLiteral("Always on top"), &dialog);
    alwaysOnTop->setAccessibleName(QStringLiteral("Always on top"));
    alwaysOnTop->setChecked(m_calculatorSettings.alwaysOnTop);
    form->addRow(alwaysOnTop);
    auto *compact = new QCheckBox(QStringLiteral("Compact mode"), &dialog);
    compact->setAccessibleName(QStringLiteral("Compact mode"));
    compact->setChecked(m_calculatorSettings.compactMode);
    form->addRow(compact);
    auto *rememberBase =
        new QCheckBox(QStringLiteral("Remember base"), &dialog);
    rememberBase->setAccessibleName(QStringLiteral("Remember base"));
    rememberBase->setChecked(m_calculatorSettings.rememberBase);
    form->addRow(rememberBase);
    auto *rememberWindow =
        new QCheckBox(QStringLiteral("Remember window position and size"),
                      &dialog);
    rememberWindow->setAccessibleName(QStringLiteral("Remember window"));
    rememberWindow->setChecked(m_calculatorSettings.rememberWindow);
    form->addRow(rememberWindow);
    auto *randomSeed = new QLineEdit(
        QString::number(m_calculatorSettings.randomSeed), &dialog);
    randomSeed->setAccessibleName(QStringLiteral("Random seed"));
    randomSeed->setValidator(new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("^\\d{0,20}$")), randomSeed));
    form->addRow(QStringLiteral("Random seed"), randomSeed);
    layout->addLayout(form);

    auto *buttons = new QDialogButtonBox(&dialog);
    auto *applyButton = buttons->addButton(
        QStringLiteral("Apply"), QDialogButtonBox::ApplyRole);
    auto *defaultsButton = buttons->addButton(
        QStringLiteral("Reset defaults"), QDialogButtonBox::ResetRole);
    auto *closeButton = buttons->addButton(
        QDialogButtonBox::Close);
    layout->addWidget(buttons);

    auto apply = [this, digits, style, rounding, grouping, groupSize,
                  indexLine, indexBrackets, angle, repeatSearch,
                  scientificThreshold, historyLimit, historyPersistence,
                  sizeCap, factorialLimit, caseInsensitive, theme, fontSize,
                  alwaysOnTop, compact, rememberBase, rememberWindow,
                  randomSeed] {
        CalculatorSettings settings = m_calculatorSettings;
        settings.base = m_base;
        settings.display.fractionalDigits = digits->value();
        settings.display.style = DisplayStyle(style->currentIndex());
        settings.display.roundingMode =
            RoundingMode(rounding->currentIndex());
        settings.display.groupingMode =
            GroupingMode(grouping->currentIndex());
        settings.display.customGroupSize = groupSize->value();
        settings.display.maxRepeatingSearch = repeatSearch->value();
        settings.display.scientificThreshold =
            scientificThreshold->value();
        settings.historyLimit = historyLimit->value();
        settings.historyPersistence = historyPersistence->isChecked();
        settings.rationalBitLimit = std::size_t(sizeCap->value());
        settings.factorialLimit = quint32(factorialLimit->value());
        settings.caseInsensitiveLetters = caseInsensitive->isChecked();
        settings.showIndexLine = indexLine->isChecked();
        settings.indexBracketStyle = indexBrackets->currentIndex();
        settings.angleUnit = AngleUnit(angle->currentIndex());
        settings.theme = theme->currentText();
        settings.fontSize = fontSize->value();
        settings.alwaysOnTop = alwaysOnTop->isChecked();
        settings.compactMode = compact->isChecked();
        settings.rememberBase = rememberBase->isChecked();
        settings.rememberWindow = rememberWindow->isChecked();
        bool seedOk = false;
        const quint64 seed = randomSeed->text().toULongLong(&seedOk);
        if (seedOk)
            settings.randomSeed = seed;
        applySettings(settings);
    };
    connect(digits, qOverload<int>(&QSpinBox::valueChanged), &dialog,
            [apply] { apply(); });
    connect(style, qOverload<int>(&QComboBox::currentIndexChanged), &dialog,
            [apply] { apply(); });
    connect(rounding, qOverload<int>(&QComboBox::currentIndexChanged), &dialog,
            [apply] { apply(); });
    connect(grouping, qOverload<int>(&QComboBox::currentIndexChanged), &dialog,
            [apply] { apply(); });
    connect(groupSize, qOverload<int>(&QSpinBox::valueChanged), &dialog,
            [apply] { apply(); });
    connect(indexLine, &QCheckBox::toggled, &dialog, [apply] { apply(); });
    connect(indexBrackets, qOverload<int>(&QComboBox::currentIndexChanged),
            &dialog, [apply] { apply(); });
    connect(angle, qOverload<int>(&QComboBox::currentIndexChanged), &dialog,
            [apply] { apply(); });
    connect(repeatSearch, qOverload<int>(&QSpinBox::valueChanged), &dialog,
            [apply] { apply(); });
    connect(scientificThreshold, qOverload<int>(&QSpinBox::valueChanged),
            &dialog, [apply] { apply(); });
    connect(historyLimit, qOverload<int>(&QSpinBox::valueChanged), &dialog,
            [apply] { apply(); });
    connect(historyPersistence, &QCheckBox::toggled, &dialog,
            [apply] { apply(); });
    connect(sizeCap, qOverload<int>(&QSpinBox::valueChanged), &dialog,
            [apply] { apply(); });
    connect(factorialLimit, qOverload<int>(&QSpinBox::valueChanged), &dialog,
            [apply] { apply(); });
    connect(caseInsensitive, &QCheckBox::toggled, &dialog,
            [apply] { apply(); });
    connect(theme, qOverload<int>(&QComboBox::currentIndexChanged), &dialog,
            [apply] { apply(); });
    connect(fontSize, qOverload<int>(&QSpinBox::valueChanged), &dialog,
            [apply] { apply(); });
    connect(alwaysOnTop, &QCheckBox::toggled, &dialog,
            [apply] { apply(); });
    connect(compact, &QCheckBox::toggled, &dialog, [apply] { apply(); });
    connect(rememberBase, &QCheckBox::toggled, &dialog,
            [apply] { apply(); });
    connect(rememberWindow, &QCheckBox::toggled, &dialog,
            [apply] { apply(); });
    connect(randomSeed, &QLineEdit::editingFinished, &dialog,
            [apply] { apply(); });
    connect(applyButton, &QPushButton::clicked, &dialog, [apply] { apply(); });
    connect(defaultsButton, &QPushButton::clicked, &dialog, [=, this] {
        const CalculatorSettings defaults;
        digits->setValue(defaults.display.fractionalDigits);
        style->setCurrentIndex(int(defaults.display.style));
        rounding->setCurrentIndex(int(defaults.display.roundingMode));
        grouping->setCurrentIndex(int(defaults.display.groupingMode));
        groupSize->setValue(defaults.display.customGroupSize);
        repeatSearch->setValue(defaults.display.maxRepeatingSearch);
        scientificThreshold->setValue(
            defaults.display.scientificThreshold);
        historyLimit->setValue(defaults.historyLimit);
        historyPersistence->setChecked(defaults.historyPersistence);
        sizeCap->setValue(int(defaults.rationalBitLimit));
        factorialLimit->setValue(int(defaults.factorialLimit));
        caseInsensitive->setChecked(defaults.caseInsensitiveLetters);
        indexLine->setChecked(defaults.showIndexLine);
        indexBrackets->setCurrentIndex(defaults.indexBracketStyle);
        angle->setCurrentIndex(int(defaults.angleUnit));
        theme->setCurrentText(defaults.theme);
        fontSize->setValue(defaults.fontSize);
        alwaysOnTop->setChecked(defaults.alwaysOnTop);
        compact->setChecked(defaults.compactMode);
        rememberBase->setChecked(defaults.rememberBase);
        rememberWindow->setChecked(defaults.rememberWindow);
        randomSeed->setText(QString::number(defaults.randomSeed));
        m_base = defaults.base;
        m_expressionBase = defaults.base;
        m_baseCombo->setCurrentIndex(defaults.base - BaseCodec::kMinimumBase);
        apply();
    });
    connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    ensureAccessibleNames(&dialog);
    dialog.exec();
}

void MainWindow::applySettings(const CalculatorSettings &settings)
{
    const bool wasPersistingHistory =
        m_calculatorSettings.historyPersistence;
    const bool topChanged =
        m_calculatorSettings.alwaysOnTop != settings.alwaysOnTop;
    m_calculatorSettings = settings;
    m_calculatorSettings.base = m_base;
    m_fractionalDigits = settings.display.fractionalDigits;
    m_angleUnit = settings.angleUnit;
    m_history.setLimit(settings.historyLimit);
    m_display->setIndexLine(settings.showIndexLine,
                            settings.indexBracketStyle);
    m_mainLayout->setSpacing(settings.compactMode ? 4 : 10);
    m_mainLayout->setContentsMargins(
        settings.compactMode ? 6 : 12, settings.compactMode ? 6 : 12,
        settings.compactMode ? 6 : 12, settings.compactMode ? 6 : 12);
    if (topChanged) {
        setWindowFlag(Qt::WindowStaysOnTopHint, settings.alwaysOnTop);
        show();
    }
    applyTheme();
    if (QAction *compactAction =
            findChild<QAction *>(QStringLiteral("compactModeAction")))
        compactAction->setChecked(settings.compactMode);
    if (QAction *topAction =
            findChild<QAction *>(QStringLiteral("alwaysOnTopAction")))
        topAction->setChecked(settings.alwaysOnTop);
    if (QMenu *themeMenu = findChild<QMenu *>(QStringLiteral("themeMenu"))) {
        for (QAction *action : themeMenu->actions())
            action->setChecked(action->text() == settings.theme);
    }
    if (!wasPersistingHistory && settings.historyPersistence
        && m_history.entries().isEmpty() && !m_historyFilePath.isEmpty()) {
        HistoryModel loaded;
        QString error;
        if (HistoryModel::loadFromFile(m_historyFilePath, &loaded,
                                       settings.historyLimit, &error))
            m_history = std::move(loaded);
        else
            m_persistenceError = QStringLiteral("Cannot load history: %1")
                                     .arg(error);
    }
    updateHistoryPanel();
    updateMemoryPanel();
    saveSettings();
    savePersistentData();
    evaluateExpression(false);
    refreshMultiBasePanel();
}

void MainWindow::applyTheme()
{
    QPalette palette = m_systemPalette;
    if (m_calculatorSettings.theme == QStringLiteral("Dark")) {
        palette.setColor(QPalette::Window, QColor(QStringLiteral("#202124")));
        palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#F1F3F4")));
        palette.setColor(QPalette::Base, QColor(QStringLiteral("#17181A")));
        palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#292A2D")));
        palette.setColor(QPalette::Text, QColor(QStringLiteral("#F1F3F4")));
        palette.setColor(QPalette::Button, QColor(QStringLiteral("#303134")));
        palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#F1F3F4")));
        palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#8AB4F8")));
        palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#202124")));
        palette.setColor(QPalette::Mid, QColor(QStringLiteral("#68717D")));
        palette.setColor(QPalette::PlaceholderText,
                         QColor(QStringLiteral("#9AA0A6")));
    } else if (m_calculatorSettings.theme
               == QStringLiteral("High-contrast")) {
        palette.setColor(QPalette::Window, Qt::black);
        palette.setColor(QPalette::WindowText, Qt::white);
        palette.setColor(QPalette::Base, Qt::black);
        palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#202020")));
        palette.setColor(QPalette::Text, Qt::white);
        palette.setColor(QPalette::Button, Qt::black);
        palette.setColor(QPalette::ButtonText, Qt::white);
        palette.setColor(QPalette::Highlight, Qt::yellow);
        palette.setColor(QPalette::HighlightedText, Qt::black);
        palette.setColor(QPalette::BrightText, Qt::yellow);
        palette.setColor(QPalette::Link, Qt::cyan);
        palette.setColor(QPalette::LinkVisited, QColor(Qt::magenta));
        palette.setColor(QPalette::Mid, Qt::white);
        palette.setColor(QPalette::PlaceholderText, Qt::yellow);
    } else if (m_calculatorSettings.theme == QStringLiteral("Light")) {
        palette.setColor(QPalette::Window, QColor(QStringLiteral("#F8FAFC")));
        palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#172033")));
        palette.setColor(QPalette::Base, Qt::white);
        palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#F1F5F9")));
        palette.setColor(QPalette::Text, QColor(QStringLiteral("#172033")));
        palette.setColor(QPalette::Button, QColor(QStringLiteral("#E2E8F0")));
        palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#172033")));
        palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#2563EB")));
        palette.setColor(QPalette::HighlightedText, Qt::white);
        palette.setColor(QPalette::Mid, QColor(QStringLiteral("#94A3B8")));
    } else {
        palette.setColor(QPalette::BrightText, QColor(QStringLiteral("#B3261E")));
    }
    QApplication::setPalette(palette);
    if (m_expressionHighlighter)
        m_expressionHighlighter->setTheme(m_calculatorSettings.theme);
    applyZoom();
}

void MainWindow::applyZoom()
{
    const double scale = std::pow(1.1, double(m_zoomStep));
    const int pointSize = qBound(
        7, int(std::lround(double(m_calculatorSettings.fontSize) * scale)), 48);
    QFont applicationFont = QApplication::font();
    applicationFont.setPointSize(pointSize);
    QApplication::setFont(applicationFont);
    applyLayoutStyle();
}

void MainWindow::loadPersistentData()
{
    m_history = HistoryModel(m_calculatorSettings.historyLimit);
    if (m_calculatorSettings.historyPersistence
        && !m_historyFilePath.isEmpty()) {
        QString error;
        if (!HistoryModel::loadFromFile(
                m_historyFilePath, &m_history,
                m_calculatorSettings.historyLimit, &error))
            m_persistenceError = QStringLiteral("Cannot load history: %1")
                                     .arg(error);
        m_history.setLimit(m_calculatorSettings.historyLimit);
    }

    if (m_memoryFilePath.isEmpty() || !QFile::exists(m_memoryFilePath))
        return;
    QFile file(m_memoryFilePath);
    if (!file.open(QIODevice::ReadOnly)) {
        m_persistenceError = QStringLiteral("Cannot read memory data: %1")
                                 .arg(file.errorString());
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        m_persistenceError = QStringLiteral("Cannot load memory data: %1")
            .arg(parseError.error != QJsonParseError::NoError
                     ? parseError.errorString()
                     : QStringLiteral("expected a JSON object"));
        return;
    }
    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("version")).toInt(-1) < 1) {
        m_persistenceError =
            QStringLiteral("Memory data has no supported version.");
        return;
    }
    m_memoryStack =
        MemoryStack::fromJson(root.value(QStringLiteral("memory")).toObject());
    m_variables = VariableModel::fromJson(
        root.value(QStringLiteral("variables")).toObject());
    bool ansOk = false;
    const Value ans =
        valueFromJson(root.value(QStringLiteral("ans")).toObject(), &ansOk);
    if (ansOk && !ans.isError())
        m_ans = ans;
    bool preAnsOk = false;
    const Value preAns = valueFromJson(
        root.value(QStringLiteral("preAns")).toObject(), &preAnsOk);
    if (preAnsOk && !preAns.isError())
        m_preAns = preAns;
}

void MainWindow::savePersistentData()
{
    QStringList errors;
    if (m_calculatorSettings.historyPersistence
        && !m_historyFilePath.isEmpty()) {
        QString error;
        if (!m_history.saveToFile(m_historyFilePath, &error))
            errors.append(QStringLiteral("Cannot save history: %1").arg(error));
    }
    if (m_memoryFilePath.isEmpty()) {
        errors.append(QStringLiteral("Memory data path is unavailable."));
    } else {
        QJsonObject root;
        root.insert(QStringLiteral("version"), 1);
        root.insert(QStringLiteral("memory"), m_memoryStack.toJson());
        root.insert(QStringLiteral("variables"), m_variables.toJson());
        root.insert(QStringLiteral("ans"), valueToJson(m_ans));
        root.insert(QStringLiteral("preAns"), valueToJson(m_preAns));
        QSaveFile file(m_memoryFilePath);
        if (!file.open(QIODevice::WriteOnly)) {
            errors.append(QStringLiteral("Cannot save memory data: %1")
                              .arg(file.errorString()));
        } else {
            const QByteArray data =
                QJsonDocument(root).toJson(QJsonDocument::Indented);
            if (file.write(data) != data.size()) {
                errors.append(QStringLiteral("Cannot save memory data: %1")
                                  .arg(file.errorString()));
                file.cancelWriting();
            } else if (!file.commit()) {
                errors.append(QStringLiteral("Cannot save memory data: %1")
                                  .arg(file.errorString()));
            }
        }
    }
    m_persistenceError = errors.join(QStringLiteral("; "));
    if (m_statusLine) {
        if (!m_persistenceError.isEmpty())
            m_statusLine->setText(m_persistenceError);
        else
            updateStatus();
    }
}

void MainWindow::updateHistoryPanel()
{
    if (!m_historyList)
        return;
    if (m_historyFormatCancel)
        m_historyFormatCancel->store(true, std::memory_order_relaxed);
    m_historyFormatCancel.reset();
    const quint64 generation = ++m_historyFormatGeneration;
    const QVector<HistoryEntry> entries = m_history.entries();
    const bool originalBase = m_historyBaseSelector
        && m_historyBaseSelector->currentIndex() == 1;
    const int currentBase = m_mode == Mode::BaseConverter
        ? m_converterTo : m_base;
    DisplaySettings historyDisplay = m_calculatorSettings.display;
    historyDisplay.style = DisplayStyle::Auto;
    historyDisplay.scientificThreshold = 60;
    const auto cancel = std::make_shared<std::atomic_bool>(false);
    m_historyFormatCancel = cancel;
    const quint64 workGeneration = beginBackgroundWork(
        QStringLiteral("Formatting history..."), cancel);
    auto *watcher = new QFutureWatcher<QStringList>(this);
    m_historyRenderWatchers.append(watcher);
    connect(watcher, &QFutureWatcher<QStringList>::finished,
            this, [this, watcher, cancel, generation, entries] {
        const QStringList rendered = watcher->result();
        m_historyRenderWatchers.removeAll(watcher);
        watcher->deleteLater();
        finishBackgroundWork(cancel);
        if (generation != m_historyFormatGeneration)
            return;
        if (m_historyFormatCancel == cancel)
            m_historyFormatCancel.reset();
        if (cancel->load(std::memory_order_relaxed))
            return;
        m_historyList->clear();
        for (int row = 0; row < entries.size(); ++row) {
            const HistoryEntry &entry = entries.at(row);
            const QString display = rendered.value(
                row, QStringLiteral("Unavailable"));
        const QString timestamp = entry.timestamp.toLocalTime().toString(
            QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        const QString angleUnit =
            entry.angleUnit == AngleUnit::Degrees
                ? QStringLiteral("degrees")
                : entry.angleUnit == AngleUnit::Radians
                    ? QStringLiteral("radians")
                    : QStringLiteral("gradians");
        auto *item = new QListWidgetItem(
            QStringLiteral("%1%2 = %3    [base %4]  %5 · %6%7")
                .arg(entry.pinned ? QStringLiteral("★ ") : QString())
                .arg(entry.expression, display)
                .arg(entry.base)
                .arg(timestamp)
                .arg(angleUnit)
                .arg(entry.approximate
                         ? QStringLiteral("  (approximate)")
                         : QString()));
        item->setData(Qt::UserRole, row);
        item->setToolTip(QStringLiteral("%1\n%2\nBase %3 · %4 · %5%6")
                             .arg(entry.expression, display)
                             .arg(entry.base)
                             .arg(timestamp)
                             .arg(angleUnit)
                             .arg(entry.details.isEmpty()
                                      ? QString()
                                      : QStringLiteral("\n%1")
                                            .arg(entry.details)));
        m_historyList->addItem(item);
        }
    });
    const QPointer<MainWindow> guarded(this);
    watcher->setFuture(QtConcurrent::run(
        [entries, originalBase, currentBase, historyDisplay,
         cancel, guarded, workGeneration] {
        QStringList rendered;
        rendered.reserve(entries.size());
        for (int row = 0; row < entries.size(); ++row) {
            if (cancel->load(std::memory_order_relaxed))
                break;
            const HistoryEntry &entry = entries.at(row);
            const int displayBase = originalBase ? entry.base : currentBase;
            const FormattedNumber formatted = BaseCodec::format(
                entry.result, displayBase, historyDisplay, cancel.get(),
                [guarded, workGeneration, row, count = entries.size()]
                (quint64 completed, quint64 total) {
                    if (!guarded)
                        return;
                    const quint64 scaledTotal = quint64(qMax(1, count)) * 1000;
                    const quint64 scaledDone = quint64(row) * 1000
                        + (total == 0 ? 0
                           : qMin(quint64(1000),
                                  quint64(1000) * completed / total));
                    QMetaObject::invokeMethod(
                        guarded.data(),
                        [guarded, workGeneration, scaledDone, scaledTotal] {
                            if (guarded)
                                guarded->updateBackgroundProgress(
                                    workGeneration, scaledDone, scaledTotal);
                        },
                        Qt::QueuedConnection);
                });
            if (cancel->load(std::memory_order_relaxed))
                break;
            if (formatted.valid)
                rendered.append(MainWindow::formattedText(formatted, true));
            else
                rendered.append(entry.result.isError()
                    ? QStringLiteral("Error: %1")
                          .arg(entry.result.errorMessage())
                    : QStringLiteral("Unavailable"));
            const quint64 completed = quint64(row + 1) * 1000;
            const quint64 total = quint64(qMax(1, entries.size())) * 1000;
            if (guarded) {
                QMetaObject::invokeMethod(
                    guarded.data(),
                    [guarded, workGeneration, completed, total] {
                        if (guarded)
                            guarded->updateBackgroundProgress(
                                workGeneration, completed, total);
                    },
                    Qt::QueuedConnection);
            }
        }
        return rendered;
    }));
}

void MainWindow::updateMemoryPanel()
{
    if (!m_memoryList || !m_variableList)
        return;
    if (m_memoryFormatCancel)
        m_memoryFormatCancel->store(true, std::memory_order_relaxed);
    m_memoryFormatCancel.reset();
    const quint64 generation = ++m_memoryFormatGeneration;
    const int base = m_mode == Mode::BaseConverter
        ? m_converterFrom : m_expressionBase;
    DisplaySettings memoryDisplay = m_calculatorSettings.display;
    memoryDisplay.style = DisplayStyle::Auto;
    memoryDisplay.scientificThreshold = 60;
    const QVector<Value> memoryValues = m_memoryStack.values();
    const QMap<QString, Value> variables = m_variables.values();
    const auto cancel = std::make_shared<std::atomic_bool>(false);
    m_memoryFormatCancel = cancel;
    const quint64 workGeneration = beginBackgroundWork(
        QStringLiteral("Formatting memory and variables..."), cancel);
    auto *watcher = new QFutureWatcher<QStringList>(this);
    m_memoryRenderWatchers.append(watcher);
    connect(watcher, &QFutureWatcher<QStringList>::finished,
            this, [this, watcher, cancel, generation, memoryValues, variables] {
        const QStringList rendered = watcher->result();
        m_memoryRenderWatchers.removeAll(watcher);
        watcher->deleteLater();
        finishBackgroundWork(cancel);
        if (generation != m_memoryFormatGeneration)
            return;
        if (m_memoryFormatCancel == cancel)
            m_memoryFormatCancel.reset();
        if (cancel->load(std::memory_order_relaxed))
            return;
        m_memoryList->clear();
        for (int index = 0; index < memoryValues.size(); ++index) {
            auto *item = new QListWidgetItem(
                QStringLiteral("%1: %2").arg(index + 1)
                    .arg(rendered.value(index,
                                        QStringLiteral("Unavailable"))));
            item->setData(Qt::UserRole, index);
            m_memoryList->addItem(item);
        }
        m_variableList->clear();
        int index = memoryValues.size();
        for (auto it = variables.cbegin(); it != variables.cend();
             ++it, ++index) {
            auto *item = new QListWidgetItem(
                QStringLiteral("%1 = %2").arg(
                    it.key(),
                    rendered.value(index,
                                   QStringLiteral("Unavailable"))));
            item->setData(Qt::UserRole, it.key());
            m_variableList->addItem(item);
        }
    });
    const QPointer<MainWindow> guarded(this);
    watcher->setFuture(QtConcurrent::run(
        [memoryValues, variables, base, memoryDisplay, cancel,
         guarded, workGeneration] {
        QStringList rendered;
        const int totalCount = memoryValues.size() + variables.size();
        rendered.reserve(totalCount);
        const auto appendValue = [&rendered, cancel, guarded, workGeneration,
                                  totalCount, base, memoryDisplay]
                                 (const Value &value, int index) {
            if (cancel->load(std::memory_order_relaxed))
                return;
            const FormattedNumber formatted = BaseCodec::format(
                value, base, memoryDisplay, cancel.get(),
                [guarded, workGeneration, index, totalCount]
                (quint64 completed, quint64 total) {
                    if (!guarded)
                        return;
                    const quint64 scaledTotal =
                        quint64(qMax(1, totalCount)) * 1000;
                    const quint64 scaledDone = quint64(index) * 1000
                        + (total == 0 ? 0
                           : qMin(quint64(1000),
                                  quint64(1000) * completed / total));
                    QMetaObject::invokeMethod(
                        guarded.data(),
                        [guarded, workGeneration, scaledDone, scaledTotal] {
                            if (guarded)
                                guarded->updateBackgroundProgress(
                                    workGeneration, scaledDone, scaledTotal);
                        },
                        Qt::QueuedConnection);
                });
            if (cancel->load(std::memory_order_relaxed))
                return;
            rendered.append(formatted.valid
                ? MainWindow::formattedText(formatted, true)
                : QStringLiteral("Unavailable"));
            if (guarded) {
                const quint64 completed = quint64(index + 1) * 1000;
                const quint64 total = quint64(qMax(1, totalCount)) * 1000;
                QMetaObject::invokeMethod(
                    guarded.data(),
                    [guarded, workGeneration, completed, total] {
                        if (guarded)
                            guarded->updateBackgroundProgress(
                                workGeneration, completed, total);
                    },
                    Qt::QueuedConnection);
            }
        };
        for (int index = 0; index < memoryValues.size(); ++index)
            appendValue(memoryValues.at(index), index);
        int index = memoryValues.size();
        for (auto it = variables.cbegin(); it != variables.cend(); ++it)
            appendValue(it.value(), index++);
        return rendered;
    }));
}

void MainWindow::refreshMultiBasePanel()
{
    if (!m_multiBaseRowsLayout)
        return;
    if (m_multiBaseCancel)
        m_multiBaseCancel->store(true, std::memory_order_relaxed);
    m_multiBaseCancel.reset();
    const quint64 generation = ++m_multiBaseGeneration;
    if (!m_multiBaseDock->isVisible())
        return;
    if (!m_lastResult.success) {
        while (QLayoutItem *item = m_multiBaseRowsLayout->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        m_multiBaseRowsLayout->addWidget(
            new QLabel(QStringLiteral("No valid result to display."),
                       m_multiBaseRows));
        return;
    }
    const Value value = m_lastResult.value;
    const QVector<int> bases = m_multiBases;
    const DisplaySettings displaySettings = m_calculatorSettings.display;
    const auto cancel = std::make_shared<std::atomic_bool>(false);
    m_multiBaseCancel = cancel;
    const quint64 workGeneration = beginBackgroundWork(
        QStringLiteral("Formatting multiple bases..."), cancel);
    auto *watcher = new QFutureWatcher<QVector<MultiBaseRowData>>(this);
    m_multiBaseWatchers.append(watcher);
    connect(watcher, &QFutureWatcher<QVector<MultiBaseRowData>>::finished,
            this, [this, watcher, cancel, generation] {
        const QVector<MultiBaseRowData> rows = watcher->result();
        m_multiBaseWatchers.removeAll(watcher);
        watcher->deleteLater();
        finishBackgroundWork(cancel);
        if (generation != m_multiBaseGeneration || !m_multiBaseRowsLayout)
            return;
        if (m_multiBaseCancel == cancel)
            m_multiBaseCancel.reset();
        if (cancel->load(std::memory_order_relaxed)) {
            while (QLayoutItem *item = m_multiBaseRowsLayout->takeAt(0)) {
                delete item->widget();
                delete item;
            }
            m_multiBaseRowsLayout->addWidget(
                new QLabel(QStringLiteral("Formatting cancelled."),
                           m_multiBaseRows));
            return;
        }
        while (QLayoutItem *item = m_multiBaseRowsLayout->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        for (const MultiBaseRowData &row : rows) {
            auto *rowWidget = new QWidget(m_multiBaseRows);
            auto *rowLayout = new QHBoxLayout(rowWidget);
            rowLayout->setContentsMargins(0, 0, 0, 0);
            auto *baseButton = new QPushButton(
                QStringLiteral("Base %1").arg(row.base), rowWidget);
            baseButton->setAccessibleName(
                QStringLiteral("Switch calculator to base %1").arg(row.base));
            baseButton->setMinimumWidth(76);
            connect(baseButton, &QPushButton::clicked, this,
                    [this, base = row.base] { setBase(base); });
            rowLayout->addWidget(baseButton);
            auto *digits = new QLabel(rowWidget);
            digits->setTextFormat(Qt::RichText);
            digits->setText(row.indexedText);
            digits->setMinimumHeight(52);
            digits->setSizePolicy(QSizePolicy::MinimumExpanding,
                                  QSizePolicy::Preferred);
            digits->setToolTip(row.displayText);
            rowLayout->addWidget(digits, 1);
            auto *copy = new QPushButton(QStringLiteral("Copy"), rowWidget);
            copy->setAccessibleName(
                QStringLiteral("Copy base %1 result").arg(row.base));
            connect(copy, &QPushButton::clicked, this,
                    [text = row.displayText] {
                QApplication::clipboard()->setText(text);
            });
            rowLayout->addWidget(copy);
            ensureAccessibleNames(rowWidget);
            m_multiBaseRowsLayout->addWidget(rowWidget);
        }
    });
    const QPointer<MainWindow> guarded(this);
    watcher->setFuture(QtConcurrent::run(
        [value, bases, displaySettings, cancel, guarded, workGeneration] {
            QVector<MultiBaseRowData> rows;
            rows.reserve(bases.size());
            DisplaySettings multiBaseDisplay = displaySettings;
            multiBaseDisplay.style = DisplayStyle::Auto;
            for (int baseIndex = 0; baseIndex < bases.size(); ++baseIndex) {
                if (cancel->load(std::memory_order_relaxed))
                    break;
                const int base = bases.at(baseIndex);
                MultiBaseRowData row;
                row.base = base;
                const FormattedNumber formatted =
                    BaseCodec::format(
                        value, base, multiBaseDisplay, cancel.get(),
                        [guarded, workGeneration, baseIndex, baseCount = bases.size()]
                        (quint64 completed, quint64 total) {
                            if (!guarded)
                                return;
                            const quint64 perBase = 1000;
                            const quint64 withinBase = total == 0 ? 0
                                : qMin(perBase,
                                    perBase * completed / total);
                            const quint64 overall =
                                quint64(baseIndex) * perBase + withinBase;
                            const quint64 overallTotal =
                                quint64(baseCount) * perBase;
                            QMetaObject::invokeMethod(
                                guarded.data(),
                                [guarded, workGeneration, overall,
                                 overallTotal] {
                                    if (guarded)
                                        guarded->updateBackgroundProgress(
                                            workGeneration, overall,
                                            overallTotal);
                                },
                                Qt::QueuedConnection);
                        });
                if (cancel->load(std::memory_order_relaxed))
                    break;
                if (!formatted.valid) {
                    row.displayText = QStringLiteral("Unavailable");
                    row.indexedText = row.displayText;
                    rows.append(std::move(row));
                    continue;
                }
                QString html =
                    QStringLiteral("<div style='white-space:nowrap'>");
                if (formatted.approximate) {
                    row.displayText.append(QStringLiteral("≈"));
                    html += QStringLiteral("<b>≈</b>");
                }
                if (formatted.negative) {
                    row.displayText.append(QLatin1Char('-'));
                    html += QStringLiteral("-");
                }
                auto addDigit = [&row, &html](int digit, bool repeating) {
                    const QString glyph = glyphForDisplay(digit).toHtmlEscaped();
                    row.displayText.append(symbol.at(digit));
                    html += QStringLiteral(
                        "<span style='display:inline-block;min-width:30px;"
                        "text-align:center;border:1px solid #CBD5E1;"
                        "border-radius:3px;padding:2px'>%1<br>"
                        "<small>(%2)</small></span>")
                                .arg(repeating
                                         ? QStringLiteral(
                                               "<span style='text-decoration:"
                                               "overline'>%1</span>").arg(glyph)
                                         : glyph)
                                .arg(digit);
                };
                for (int digit : formatted.integerDigits)
                    addDigit(digit, false);
                if (!formatted.fractionalDigits.isEmpty()) {
                    row.displayText.append(QLatin1Char('.'));
                    html += QStringLiteral("<span>.</span>");
                    for (int index = 0;
                         index < formatted.fractionalDigits.size(); ++index) {
                        if (index == formatted.repeatingStart)
                            row.displayText.append(QLatin1Char('('));
                        const bool repeating =
                            formatted.repeatingStart >= 0
                            && index >= formatted.repeatingStart
                            && index < formatted.repeatingStart
                                          + formatted.repeatingLength;
                        addDigit(formatted.fractionalDigits.at(index),
                                 repeating);
                        if (formatted.repeatingStart >= 0
                            && index + 1
                                == formatted.repeatingStart
                                   + formatted.repeatingLength)
                            row.displayText.append(QLatin1Char(')'));
                    }
                }
                if (formatted.scientificExponent) {
                    const QString marker =
                        QStringLiteral("×%1^").arg(base);
                    row.displayText.append(marker);
                    html += QStringLiteral(
                        "<span style='padding:0 6px'>%1</span>").arg(marker);
                    const BigInt exponent = *formatted.scientificExponent;
                    if (exponent.isNegative()) {
                        row.displayText.append(QLatin1Char('-'));
                        html += QStringLiteral("-");
                    }
                    for (int digit : exponent.magnitude().toBaseDigits(
                             quint32(base))) {
                        addDigit(digit, false);
                    }
                }
                row.indexedText = html + QStringLiteral("</div>");
                rows.append(std::move(row));
                if (guarded) {
                    const quint64 completed =
                        quint64(baseIndex + 1) * 1000;
                    const quint64 total = quint64(bases.size()) * 1000;
                    QMetaObject::invokeMethod(
                        guarded.data(),
                        [guarded, workGeneration, completed, total] {
                            if (guarded)
                                guarded->updateBackgroundProgress(
                                    workGeneration, completed, total);
                        },
                        Qt::QueuedConnection);
                }
            }
            return rows;
        }));
}

void MainWindow::restoreHistorySelection()
{
    const int row = m_pendingHistoryRow;
    if (row < 0 || row >= m_history.entries().size())
        return;
    const HistoryEntry &entry = m_history.entries().at(row);
    if (m_mode == Mode::BaseConverter) {
        m_converterInputBase->setCurrentIndex(
            entry.base - BaseCodec::kMinimumBase);
    } else {
        setBase(entry.base);
    }
    m_expression->setPlainText(entry.expression);
    m_expression->setFocus();
}

void MainWindow::insertValue(const Value &value, int base)
{
    if (value.isError()) {
        m_statusLine->setText(value.errorMessage());
        return;
    }
    if (!BaseCodec::isValidBase(base)) {
        m_statusLine->setText(QStringLiteral("Cannot insert value in this base."));
        return;
    }
    QTextCursor cursor = m_expression->textCursor();
    auto insertDigit = [&cursor](int digit) {
        QTextCharFormat format = cursor.charFormat();
        format.setProperty(kProtectedDigitProperty, digit);
        cursor.insertText(symbol.at(digit), format);
        format.clearProperty(kProtectedDigitProperty);
        cursor.setCharFormat(format);
    };
    if (value.isExact()) {
        const Rational &rational = value.exactValue();
        if (rational.numerator().isNegative())
            cursor.insertText(QStringLiteral("-"));
        for (int digit : rational.numerator().magnitude().toBaseDigits(
                 quint32(base)))
            insertDigit(digit);
        if (rational.denominator() != BigUInt(1)) {
            cursor.insertText(QStringLiteral("/"));
            for (int digit : rational.denominator().toBaseDigits(
                     quint32(base)))
                insertDigit(digit);
        }
    } else {
        DisplaySettings settings = m_calculatorSettings.display;
        settings.style = DisplayStyle::Fixed;
        settings.scientificThreshold = 0;
        const FormattedNumber formatted = BaseCodec::format(value, base, settings);
        if (!formatted.valid) {
            m_statusLine->setText(QStringLiteral("Cannot insert this value."));
            return;
        }
        if (formatted.negative)
            cursor.insertText(QStringLiteral("-"));
        for (int digit : formatted.integerDigits)
            insertDigit(digit);
        if (!formatted.fractionalDigits.isEmpty()) {
            cursor.insertText(QStringLiteral("."));
            for (int digit : formatted.fractionalDigits)
                insertDigit(digit);
        }
    }
    m_expression->setTextCursor(cursor);
    m_expression->setFocus();
}

void MainWindow::saveVariable(const QString &name)
{
    if (!m_lastResult.success) {
        m_statusLine->setText(QStringLiteral("There is no successful result to store."));
        return;
    }
    if (!m_variables.set(name, m_lastResult.value)) {
        m_statusLine->setText(QStringLiteral("Variable name must be x, y, or z."));
        return;
    }
    savePersistentData();
    updateMemoryPanel();
    evaluateExpression(false);
}

void MainWindow::copyHistoryEntry(int row, int format)
{
    if (row < 0 || row >= m_history.entries().size())
        return;
    const HistoryEntry &entry = m_history.entries().at(row);
    const EvaluationResult previousResult = m_lastResult;
    const int previousBase = m_base;
    const int previousOutputBase = m_converterTo;
    m_lastResult.success = !entry.result.isError();
    m_lastResult.value = entry.result;
    if (m_mode == Mode::BaseConverter)
        m_converterTo = entry.base;
    else
        m_base = entry.base;
    copyResult(format);
    m_lastResult = previousResult;
    m_base = previousBase;
    m_converterTo = previousOutputBase;
}

void MainWindow::exportHistory()
{
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Export history"), QString(),
        QStringLiteral("JSON (*.json);;Text (*.txt);;CSV (*.csv)"));
    if (path.isEmpty())
        return;
    if (m_historyExportCancel)
        m_historyExportCancel->store(true, std::memory_order_relaxed);
    m_historyExportCancel.reset();
    const quint64 generation = ++m_historyExportGeneration;
    const QVector<HistoryEntry> entries = m_history.entries();
    const int historyLimit = m_history.limit();
    DisplaySettings exportDisplay = m_calculatorSettings.display;
    exportDisplay.style = DisplayStyle::Auto;
    exportDisplay.scientificThreshold = 60;
    const QString suffix = QFileInfo(path).suffix().toLower();
    const auto cancel = std::make_shared<std::atomic_bool>(false);
    m_historyExportCancel = cancel;
    const quint64 workGeneration = beginBackgroundWork(
        QStringLiteral("Exporting history..."), cancel);
    auto *watcher = new QFutureWatcher<HistoryExportResult>(this);
    m_historyExportWatchers.append(watcher);
    connect(watcher, &QFutureWatcher<HistoryExportResult>::finished,
            this, [this, watcher, cancel, generation] {
        const HistoryExportResult result = watcher->result();
        m_historyExportWatchers.removeAll(watcher);
        watcher->deleteLater();
        finishBackgroundWork(cancel);
        if (generation != m_historyExportGeneration)
            return;
        if (m_historyExportCancel == cancel)
            m_historyExportCancel.reset();
        if (cancel->load(std::memory_order_relaxed))
            m_statusLine->setText(QStringLiteral("History export cancelled."));
        else if (!result.success)
            m_statusLine->setText(
                QStringLiteral("Cannot export history: %1").arg(result.error));
        else
            m_statusLine->setText(QStringLiteral("History exported."));
    });

    const QPointer<MainWindow> guarded(this);
    watcher->setFuture(QtConcurrent::run(
        [path, suffix, entries, historyLimit, exportDisplay,
         cancel, guarded, workGeneration] {
        const auto reportProgress =
            [guarded, workGeneration](quint64 completed, quint64 total) {
            if (!guarded)
                return;
            QMetaObject::invokeMethod(
                guarded.data(),
                [guarded, workGeneration, completed, total] {
                    if (guarded)
                        guarded->updateBackgroundProgress(
                            workGeneration, completed, total);
                },
                Qt::QueuedConnection);
        };
        QByteArray data;
        if (suffix == QStringLiteral("json")) {
            HistoryModel snapshot(qMax(historyLimit, entries.size()));
            snapshot.setLimit(qMax(historyLimit, entries.size()));
            for (int index = entries.size() - 1; index >= 0; --index) {
                if (cancel->load(std::memory_order_relaxed))
                    return HistoryExportResult{false, QString()};
                snapshot.add(entries.at(index));
                reportProgress(
                    quint64(entries.size() - index),
                    quint64(qMax(1, entries.size())));
            }
            data = QJsonDocument(snapshot.toJson())
                       .toJson(QJsonDocument::Indented);
        } else if (suffix == QStringLiteral("csv")) {
            QStringList lines = {QStringLiteral(
                "\"expression\",\"result\",\"timestamp\",\"base\",\"angle\",\"approximate\",\"pinned\"")};
            const auto csvField = [](QString field) {
                field.replace(QLatin1Char('"'), QStringLiteral("\"\""));
                return QStringLiteral("\"%1\"").arg(field);
            };
            for (int index = 0; index < entries.size(); ++index) {
                if (cancel->load(std::memory_order_relaxed))
                    return HistoryExportResult{false, QString()};
                const HistoryEntry &entry = entries.at(index);
                const FormattedNumber formatted = BaseCodec::format(
                    entry.result, entry.base, exportDisplay, cancel.get(),
                    [reportProgress, index, count = entries.size()]
                    (quint64 completed, quint64 total) {
                        reportProgress(
                            quint64(index) * 1000
                                + (total == 0 ? 0
                                   : qMin(quint64(1000),
                                          quint64(1000) * completed / total)),
                            quint64(qMax(1, count)) * 1000);
                    });
                if (cancel->load(std::memory_order_relaxed))
                    return HistoryExportResult{false, QString()};
                const QString result = formatted.valid
                    ? MainWindow::formattedText(formatted, true)
                    : entry.result.errorMessage();
                lines.append(QStringList{
                    csvField(entry.expression), csvField(result),
                    csvField(entry.timestamp.toString(Qt::ISODateWithMs)),
                    QString::number(entry.base),
                    QString::number(int(entry.angleUnit)),
                    entry.approximate ? QStringLiteral("true")
                                      : QStringLiteral("false"),
                    entry.pinned ? QStringLiteral("true")
                                 : QStringLiteral("false")
                }.join(QLatin1Char(',')));
                reportProgress(quint64(index + 1) * 1000,
                               quint64(qMax(1, entries.size())) * 1000);
            }
            data = lines.join(QLatin1Char('\n')).toUtf8();
        } else {
            QStringList lines;
            for (int entryIndex = 0; entryIndex < entries.size();
                 ++entryIndex) {
                if (cancel->load(std::memory_order_relaxed))
                    return HistoryExportResult{false, QString()};
                const HistoryEntry &entry = entries.at(entryIndex);
                const FormattedNumber formatted = BaseCodec::format(
                    entry.result, entry.base, exportDisplay, cancel.get(),
                    [reportProgress, entryIndex, count = entries.size()]
                    (quint64 completed, quint64 total) {
                        reportProgress(
                            quint64(entryIndex) * 1000
                                + (total == 0 ? 0
                                   : qMin(quint64(1000),
                                          quint64(1000) * completed / total)),
                            quint64(qMax(1, count)) * 1000);
                    });
                if (cancel->load(std::memory_order_relaxed))
                    return HistoryExportResult{false, QString()};
                QStringList indexes;
                if (formatted.valid) {
                    for (int digit : formatted.integerDigits)
                        indexes.append(QStringLiteral("i%1").arg(digit));
                    if (!formatted.fractionalDigits.isEmpty()) {
                        indexes.append(QStringLiteral("."));
                        for (int index = 0;
                             index < formatted.fractionalDigits.size(); ++index) {
                            if (index == formatted.repeatingStart)
                                indexes.append(QStringLiteral("("));
                            indexes.append(QStringLiteral("i%1").arg(
                                formatted.fractionalDigits.at(index)));
                            if (formatted.repeatingStart >= 0
                                && index + 1 == formatted.repeatingStart
                                                       + formatted.repeatingLength)
                                indexes.append(QStringLiteral(")"));
                        }
                    }
                    if (formatted.negative)
                        indexes.prepend(QStringLiteral("-"));
                    if (formatted.approximate)
                        indexes.prepend(QStringLiteral("≈"));
                } else {
                    indexes.append(entry.result.errorMessage());
                }
                lines.append(QStringLiteral("%1 = %2  [base %3, %4]")
                    .arg(entry.expression,
                         indexes.join(QLatin1Char(' ')))
                    .arg(entry.base)
                    .arg(entry.timestamp.toString(Qt::ISODateWithMs)));
                reportProgress(quint64(entryIndex + 1) * 1000,
                               quint64(qMax(1, entries.size())) * 1000);
            }
            data = lines.join(QLatin1Char('\n')).toUtf8();
        }
        if (cancel->load(std::memory_order_relaxed))
            return HistoryExportResult{false, QString()};
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            return HistoryExportResult{false, file.errorString()};
        if (file.write(data) != data.size()) {
            const QString error = file.errorString();
            file.cancelWriting();
            return HistoryExportResult{false, error};
        }
        if (cancel->load(std::memory_order_relaxed)) {
            file.cancelWriting();
            return HistoryExportResult{false, QString()};
        }
        if (!file.commit())
            return HistoryExportResult{false, file.errorString()};
        return HistoryExportResult{true, QString()};
    }));
}

void MainWindow::checkGlyphs()
{
    QStringList unsupported;
    for (int index = 0; index < symbol.size(); ++index) {
        const QVector<uint> points = symbol.at(index).toUcs4();
        bool supported = !points.isEmpty();
        for (uint point : points)
            supported &= fontSupports(point);
        if (!supported)
            unsupported.append(QStringLiteral("%1 (%2, %3)")
                                   .arg(index)
                                   .arg(codePointText(symbol.at(index)))
                                   .arg(symbol.at(index)));
    }

    QHash<quint32, QVector<int>> glyphOwners;
    QFont selectedFont = QApplication::font();
    selectedFont.setFamilies(calculatorFontFallbacks());
    const QRawFont raw = QRawFont::fromFont(selectedFont);
    if (raw.isValid()) {
        for (int index = 0; index < symbol.size(); ++index) {
            const QVector<quint32> glyphs =
                raw.glyphIndexesForString(symbol.at(index));
            if (!glyphs.isEmpty() && glyphs.first() != 0)
                glyphOwners[glyphs.first()].append(index);
        }
    }
    QStringList duplicates;
    for (auto it = glyphOwners.cbegin(); it != glyphOwners.cend(); ++it) {
        const QVector<int> indexes = it.value();
        if (indexes.size() < 2)
            continue;
        for (int i = 0; i < indexes.size(); ++i) {
            for (int j = i + 1; j < indexes.size(); ++j) {
                duplicates.append(QStringLiteral("%1 (%2) = %3 (%4)")
                    .arg(indexes.at(i)).arg(symbol.at(indexes.at(i)))
                    .arg(indexes.at(j)).arg(symbol.at(indexes.at(j))));
            }
        }
    }

    m_glyphReport = QStringLiteral(
        "Checked %1 digit symbols using the configured font fallbacks.\n\n"
        "No glyph (%2):\n%3\n\n"
        "Identical glyph mappings in the selected font (%4):\n%5")
        .arg(symbol.size())
        .arg(unsupported.size())
        .arg(unsupported.isEmpty() ? QStringLiteral("None")
                                   : unsupported.join(QStringLiteral(", ")))
        .arg(duplicates.size())
        .arg(duplicates.isEmpty() ? QStringLiteral("None")
                                  : duplicates.join(QStringLiteral("\n")));
    QMessageBox::information(this, QStringLiteral("Check Glyphs"),
                             QStringLiteral("%1 digit symbols checked; %2 have no glyph.")
                                 .arg(symbol.size()).arg(unsupported.size()));
}

void MainWindow::showGlyphReport()
{
    if (m_glyphReport.isEmpty())
        checkGlyphs();
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Glyph report"));
    dialog.resize(760, 500);
    auto *layout = new QVBoxLayout(&dialog);
    auto *report = new QPlainTextEdit(&dialog);
    report->setAccessibleName(QStringLiteral("Glyph report details"));
    report->setReadOnly(true);
    report->setPlainText(m_glyphReport);
    layout->addWidget(report);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    ensureAccessibleNames(&dialog);
    dialog.exec();
}

void MainWindow::showShortcuts()
{
    QMessageBox::information(
        this, QStringLiteral("Shortcuts"),
        QStringLiteral("Enter / =: evaluate expression\n"
                       "Escape: clear expression\n"
                       "Ctrl+Z / Ctrl+Y: undo / redo\n"
                       "Ctrl+C / Ctrl+V: copy / paste\n"
                       "Ctrl++ / Ctrl+- / Ctrl+0: zoom in / out / reset\n"
                       "Ctrl+mouse wheel: zoom in / out\n"
                       "Type a digit symbol valid in the current base to enter it.\n"
                       "Digit #: type an index, then press Enter to insert it.\n"
                       "Tab / Shift+Tab: move between controls\n"
                       "Click a digit tile to insert it."));
}

void MainWindow::clearExpression()
{
    m_expression->clear();
    m_display->setError(QStringLiteral("Enter an expression"));
    m_statusLine->setText(QStringLiteral("Expression cleared."));
}

void MainWindow::saveSettings()
{
    QSettings settings;
    m_calculatorSettings.base = m_base;
    settings.setValue(QStringLiteral("calculator/preferences"),
                      QJsonDocument(m_calculatorSettings.toJson())
                          .toJson(QJsonDocument::Compact));
    if (m_calculatorSettings.rememberBase)
        settings.setValue(QStringLiteral("calculator/base"), m_base);
    else
        settings.remove(QStringLiteral("calculator/base"));
    settings.setValue(QStringLiteral("calculator/fractionalDigits"),
                      m_fractionalDigits);
    settings.setValue(QStringLiteral("calculator/converterFrom"),
                      m_converterFrom);
    settings.setValue(QStringLiteral("calculator/converterTo"),
                      m_converterTo);
    settings.setValue(QStringLiteral("calculator/mode"), int(m_mode));
    settings.setValue(QStringLiteral("calculator/zoomStep"), m_zoomStep);
    if (m_calculatorSettings.rememberWindow) {
        settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
        settings.setValue(QStringLiteral("window/state"), saveState());
    } else {
        settings.remove(QStringLiteral("window/geometry"));
        settings.remove(QStringLiteral("window/state"));
    }
}
