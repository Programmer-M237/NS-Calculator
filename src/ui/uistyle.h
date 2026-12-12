#pragma once

// UI layout and styling helpers for NS Calculator.
//
// Colours are NOT defined here: every colour is derived from the active
// QPalette (which applyTheme() sets), so Light, Dark, High-contrast and System
// themes keep working unchanged. This file only decides sizes, spacing,
// shapes, font hierarchy and key roles.

#include <QApplication>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QLayout>
#include <QList>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QPixmap>
#include <QPolygonF>
#include <QSizePolicy>
#include <QString>
#include <QStyle>
#include <QWidget>

#include <algorithm>
#include <cmath>

namespace UiStyle {

// ---------------------------------------------------------------------------
// Wrapping horizontal layout (chips, toolbars). Items flow left to right and
// wrap to a new line when the row is full.
// ---------------------------------------------------------------------------
class FlowLayout final : public QLayout {
public:
    explicit FlowLayout(QWidget *parent, int margin = 0, int hSpacing = 6,
                        int vSpacing = 6)
        : QLayout(parent), m_hSpacing(hSpacing), m_vSpacing(vSpacing)
    {
        setContentsMargins(margin, margin, margin, margin);
    }

    ~FlowLayout() override
    {
        while (QLayoutItem *item = takeAt(0))
            delete item;
    }

    void addItem(QLayoutItem *item) override { m_items.append(item); }
    int count() const override { return int(m_items.size()); }
    QLayoutItem *itemAt(int index) const override
    {
        return index >= 0 && index < m_items.size() ? m_items.at(index)
                                                     : nullptr;
    }
    QLayoutItem *takeAt(int index) override
    {
        return index >= 0 && index < m_items.size() ? m_items.takeAt(index)
                                                     : nullptr;
    }
    Qt::Orientations expandingDirections() const override { return {}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override
    {
        return doLayout(QRect(0, 0, width, 0), true);
    }
    void setGeometry(const QRect &rect) override
    {
        QLayout::setGeometry(rect);
        doLayout(rect, false);
    }
    QSize sizeHint() const override { return minimumSize(); }
    QSize minimumSize() const override
    {
        QSize size;
        for (QLayoutItem *item : m_items)
            size = size.expandedTo(item->minimumSize());
        const QMargins m = contentsMargins();
        return size + QSize(m.left() + m.right(), m.top() + m.bottom());
    }

private:
    int doLayout(const QRect &rect, bool testOnly) const
    {
        const QMargins m = contentsMargins();
        const QRect area = rect.adjusted(m.left(), m.top(), -m.right(),
                                         -m.bottom());
        int x = area.x();
        int y = area.y();
        int lineHeight = 0;
        for (QLayoutItem *item : m_items) {
            if (item->isEmpty())
                continue;
            const QSize hint = item->sizeHint();
            int nextX = x + hint.width() + m_hSpacing;
            if (nextX - m_hSpacing > area.right() + 1 && lineHeight > 0) {
                x = area.x();
                y += lineHeight + m_vSpacing;
                nextX = x + hint.width() + m_hSpacing;
                lineHeight = 0;
            }
            if (!testOnly)
                item->setGeometry(QRect(QPoint(x, y), hint));
            x = nextX;
            lineHeight = std::max(lineHeight, hint.height());
        }
        return y + lineHeight - rect.y() + m.bottom();
    }

    QList<QLayoutItem *> m_items;
    int m_hSpacing;
    int m_vSpacing;
};

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------
inline void setRole(QWidget *widget, const char *role)
{
    widget->setProperty("role", QString::fromLatin1(role));
}

// Role + "fill the grid cell" size policy, for keypad keys.
inline void styleKey(QWidget *widget, const char *role)
{
    setRole(widget, role);
    widget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

inline void repolish(QWidget *widget)
{
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

inline QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(a.redF() * (1.0 - t) + b.redF() * t,
                            a.greenF() * (1.0 - t) + b.greenF() * t,
                            a.blueF() * (1.0 - t) + b.blueF() * t);
}

inline QString hex(const QColor &color)
{
    return color.name(QColor::HexRgb);
}

// Draws a small chevron into a PNG in the temp folder and returns its path
// (for the combo box / spin box arrows, which QSS cannot draw by itself).
inline QString arrowImage(const QColor &color, bool up)
{
    const QString directory =
        QDir(QDir::tempPath()).filePath(QStringLiteral("nscalculator-ui"));
    QDir().mkpath(directory);
    const QString path = QDir(directory).filePath(
        QStringLiteral("chevron_%1_%2.png")
            .arg(up ? QStringLiteral("up") : QStringLiteral("down"),
                 hex(color).mid(1)));
    if (!QFile::exists(path)) {
        QPixmap pixmap(24, 24);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(color, 2.6, Qt::SolidLine, Qt::RoundCap,
                            Qt::RoundJoin));
        QPolygonF line;
        if (up)
            line << QPointF(6, 15) << QPointF(12, 9) << QPointF(18, 15);
        else
            line << QPointF(6, 9) << QPointF(12, 15) << QPointF(18, 9);
        painter.drawPolyline(line);
        painter.end();
        pixmap.save(path, "PNG");
    }
    return QDir::fromNativeSeparators(path);
}

// ---------------------------------------------------------------------------
// The application style sheet. basePt is the "Font size" setting (times zoom);
// every size below is scaled from it so zoom and the font-size setting still
// work. Colours come from the current QApplication palette.
// ---------------------------------------------------------------------------
inline QString roleRule(const QString &role, const QString &bg,
                        const QString &hover, const QString &press,
                        const QString &fg, const QString &disabledBg,
                        const QString &extra)
{
    return QStringLiteral(
               "QPushButton[role=\"%1\"] { background: %2; color: %3; %7 }\n"
               "QPushButton[role=\"%1\"]:hover { background: %4; }\n"
               "QPushButton[role=\"%1\"]:pressed { background: %5; }\n"
               "QPushButton[role=\"%1\"]:disabled { background: %6; "
               "color: palette(mid); }\n")
        .arg(role, bg, fg, hover, press, disabledBg, extra);
}

inline QString buildStyleSheet(int basePt, bool highContrast)
{
    const QPalette pal = QApplication::palette();
    const QColor win = pal.color(QPalette::Window);
    const QColor base = pal.color(QPalette::Base);
    const QColor text = pal.color(QPalette::Text);
    const QColor btn = pal.color(QPalette::Button);
    const QColor btnText = pal.color(QPalette::ButtonText);
    const QColor hi = pal.color(QPalette::Highlight);
    const QColor hiText = pal.color(QPalette::HighlightedText);
    const QColor mid = pal.color(QPalette::Mid);
    const bool dark = win.lightness() < 128;

    const QColor border = highContrast ? mid : mix(mid, base, 0.55);
    const QColor muted = mix(text, base, highContrast ? 0.20 : 0.42);
    const QColor fnBg = dark ? btn : mix(btn, text, 0.05);
    const QColor digitBg = dark ? mix(btn, text, 0.10) : base;
    const QColor opBg = mix(btn, hi, dark ? 0.30 : 0.22);
    const QColor segTrack = dark ? mix(win, text, 0.06) : mix(win, text, 0.06);
    const QColor danger = dark ? QColor(QStringLiteral("#F28B82"))
                               : QColor(QStringLiteral("#B3261E"));
    auto hov = [&](const QColor &c) { return hex(mix(c, text, 0.09)); };
    auto prs = [&](const QColor &c) { return hex(mix(c, text, 0.17)); };

    const double s = std::max(0.5, basePt / 15.0);
    auto px = [&](double value) {
        return QString::number(int(std::lround(value * s)));
    };
    auto pt = [&](double value, int minimum) {
        return QString::number(
            std::max(minimum, int(std::lround(value * s))));
    };

    QHash<QString, QString> t;
    t[QStringLiteral("win")] = hex(win);
    t[QStringLiteral("base")] = hex(base);
    t[QStringLiteral("text")] = hex(text);
    t[QStringLiteral("btnText")] = hex(btnText);
    t[QStringLiteral("key")] = hex(btn);
    t[QStringLiteral("keyHover")] = hov(btn);
    t[QStringLiteral("keyPress")] = prs(btn);
    t[QStringLiteral("acc")] = hex(hi);
    t[QStringLiteral("accHover")] = hex(mix(hi, text, 0.12));
    t[QStringLiteral("accPress")] = hex(mix(hi, text, 0.24));
    t[QStringLiteral("accText")] = hex(hiText);
    t[QStringLiteral("border")] = hex(border);
    t[QStringLiteral("borderStrong")] = hex(mid);
    t[QStringLiteral("muted")] = hex(muted);
    t[QStringLiteral("seg")] = hex(segTrack);
    t[QStringLiteral("danger")] = hex(danger);
    t[QStringLiteral("arrowDown")] = arrowImage(text, false);
    t[QStringLiteral("arrowUp")] = arrowImage(text, true);
    // Font sizes (pt): one calm UI size, a bigger key size, big digit keys.
    t[QStringLiteral("ui")] = pt(11, 8);
    t[QStringLiteral("small")] = pt(9.5, 7);
    t[QStringLiteral("keyPt")] = pt(12, 8);
    t[QStringLiteral("keyBig")] = pt(14, 9);
    t[QStringLiteral("digitPt")] = pt(15, 9);
    t[QStringLiteral("expr")] = pt(14, 9);
    // Control sizes (px).
    t[QStringLiteral("ctl")] = px(28);
    t[QStringLiteral("keyH")] = px(38);
    t[QStringLiteral("memH")] = px(28);
    t[QStringLiteral("chipH")] = px(24);
    t[QStringLiteral("chipR")] = px(12);
    t[QStringLiteral("segH")] = px(28);
    t[QStringLiteral("segR")] = px(9);
    t[QStringLiteral("smallDigit")] = px(30);

    QString css = QStringLiteral(
        "QWidget { font-size: @ui@pt; }\n"
        "QMainWindow, QDialog { background: @win@; }\n"
        "QScrollArea { background: transparent; border: none; }\n"
        "QScrollArea > QWidget > QWidget { background: transparent; }\n"

        // ---- Display card -------------------------------------------------
        "QFrame#displayCard { background: @base@; border: 1px solid @border@; "
        "border-radius: 12px; }\n"
        "QFrame#cardRule { background: @border@; border: none; }\n"
        "QPlainTextEdit#expressionLine { background: transparent; "
        "border: none; padding: 0px 2px; font-size: @expr@pt; "
        "selection-background-color: @acc@; selection-color: @accText@; }\n"
        "QLabel#statusLine { color: @muted@; font-size: @small@pt; "
        "padding: 0px 2px; }\n"
        "QLabel[role=\"caption\"] { color: @muted@; font-size: @small@pt; }\n"
        "QFrame#modeBar { background: @seg@; border: 1px solid @border@; "
        "border-radius: @segR@px; }\n"

        // ---- Plain buttons ------------------------------------------------
        "QPushButton { background: @key@; color: @btnText@; "
        "border: 1px solid @border@; border-radius: 8px; padding: 0px 12px; "
        "min-height: @ctl@px; }\n"
        "QPushButton:hover { background: @keyHover@; "
        "border-color: @borderStrong@; }\n"
        "QPushButton:pressed { background: @keyPress@; }\n"
        "QPushButton:checked { background: @acc@; color: @accText@; "
        "border-color: @acc@; }\n"
        "QPushButton:disabled { color: @muted@; background: @win@; }\n"
        "QPushButton:focus { border-color: @acc@; }\n"
        "QDialogButtonBox QPushButton, QMessageBox QPushButton "
        "{ min-width: 72px; }\n");

    // ---- Key roles --------------------------------------------------------
    const QString keyExtra = QStringLiteral(
        "border: 1px solid @border@; border-radius: 8px; padding: 0px 4px; "
        "min-height: @keyH@px; font-size: @keyPt@pt;");
    css += roleRule(QStringLiteral("fn"), hex(fnBg), hov(fnBg), prs(fnBg),
                    hex(btnText), hex(win), keyExtra);
    css += QStringLiteral("QPushButton[role=\"fn\"]:checked { background: @acc@; "
                          "color: @accText@; border-color: @acc@; }\n");
    css += roleRule(QStringLiteral("mem"), QStringLiteral("transparent"),
                    hov(win), prs(win), hex(btnText), QStringLiteral("transparent"),
                    QStringLiteral("border: 1px solid transparent; "
                                   "border-radius: 8px; padding: 0px 4px; "
                                   "min-height: @memH@px; font-size: @small@pt;"));
    css += roleRule(QStringLiteral("digit"), hex(digitBg), hov(digitBg),
                    prs(digitBg), hex(btnText), hex(win),
                    QStringLiteral("border: 1px solid @border@; "
                                   "border-radius: 8px; padding: 0px; "
                                   "min-height: @keyH@px; font-size: @digitPt@pt;"));
    css += roleRule(QStringLiteral("digitSmall"), hex(digitBg), hov(digitBg),
                    prs(digitBg), hex(btnText), hex(win),
                    QStringLiteral("border: 1px solid @border@; "
                                   "border-radius: 7px; padding: 0px 4px; "
                                   "min-width: @smallDigit@px; "
                                   "min-height: @smallDigit@px; "
                                   "font-size: @keyPt@pt;"));
    css += roleRule(QStringLiteral("op"), hex(opBg), hov(opBg), prs(opBg),
                    hex(btnText), hex(win),
                    QStringLiteral("border: 1px solid @border@; "
                                   "border-radius: 8px; padding: 0px; "
                                   "min-height: @keyH@px; "
                                   "font-size: @keyBig@pt; font-weight: 600;"));
    css += roleRule(QStringLiteral("clear"), hex(opBg), hov(opBg), prs(opBg),
                    hex(danger), hex(win),
                    QStringLiteral("border: 1px solid @border@; "
                                   "border-radius: 8px; padding: 0px; "
                                   "min-height: @keyH@px; "
                                   "font-size: @keyBig@pt; font-weight: 700;"));
    css += roleRule(QStringLiteral("accent"), hex(hi),
                    hex(mix(hi, text, 0.12)), hex(mix(hi, text, 0.24)),
                    hex(hiText), hex(win),
                    QStringLiteral("border: 1px solid @acc@; "
                                   "border-radius: 8px; padding: 0px; "
                                   "min-height: @keyH@px; "
                                   "font-size: @keyBig@pt; font-weight: 700;"));
    css += roleRule(QStringLiteral("tool"), QStringLiteral("transparent"),
                    hov(win), prs(win), hex(btnText), QStringLiteral("transparent"),
                    QStringLiteral("border: 1px solid @border@; "
                                   "border-radius: 8px; padding: 0px 12px; "
                                   "min-height: @ctl@px;"));
    css += roleRule(QStringLiteral("chip"), QStringLiteral("transparent"),
                    hov(win), prs(win), hex(btnText), QStringLiteral("transparent"),
                    QStringLiteral("border: 1px solid @border@; "
                                   "border-radius: @chipR@px; padding: 0px 11px; "
                                   "min-height: @chipH@px; font-size: @small@pt;"));
    css += roleRule(QStringLiteral("chipFav"), QStringLiteral("transparent"),
                    hov(win), prs(win), hex(btnText), QStringLiteral("transparent"),
                    QStringLiteral("border: 1px dashed @acc@; "
                                   "border-radius: @chipR@px; padding: 0px 11px; "
                                   "min-height: @chipH@px; font-size: @small@pt;"));
    css += QStringLiteral(
        "QPushButton[role=\"chip\"][active=\"true\"], "
        "QPushButton[role=\"chipFav\"][active=\"true\"] { background: @acc@; "
        "color: @accText@; border: 1px solid @acc@; }\n");
    css += roleRule(QStringLiteral("seg"), QStringLiteral("transparent"),
                    hov(segTrack), prs(segTrack), hex(btnText),
                    QStringLiteral("transparent"),
                    QStringLiteral("border: 1px solid transparent; "
                                   "border-radius: @segR@px; padding: 0px 14px; "
                                   "min-height: @segH@px;"));
    css += QStringLiteral(
        "QPushButton[role=\"seg\"]:checked { background: @base@; "
        "color: @text@; border: 1px solid @border@; font-weight: 600; }\n");

    // ---- Inputs -----------------------------------------------------------
    css += QStringLiteral(
        "QComboBox { background: @key@; color: @btnText@; "
        "border: 1px solid @border@; border-radius: 8px; padding: 0px 8px; "
        "min-height: @ctl@px; }\n"
        "QComboBox:hover { border-color: @borderStrong@; }\n"
        "QComboBox:focus, QComboBox:on { border-color: @acc@; }\n"
        "QComboBox::drop-down { subcontrol-origin: padding; "
        "subcontrol-position: center right; width: 22px; border: none; }\n"
        "QComboBox::down-arrow { image: url(\"@arrowDown@\"); "
        "width: 10px; height: 10px; }\n"
        "QComboBox QAbstractItemView { background: @base@; "
        "border: 1px solid @border@; selection-background-color: @acc@; "
        "selection-color: @accText@; outline: 0; padding: 3px; }\n"
        "QLineEdit { background: @base@; border: 1px solid @border@; "
        "border-radius: 8px; padding: 0px 8px; min-height: @ctl@px; "
        "selection-background-color: @acc@; selection-color: @accText@; }\n"
        "QLineEdit:focus { border-color: @acc@; }\n"
        "QComboBox QLineEdit, QAbstractSpinBox QLineEdit { border: none; "
        "background: transparent; padding: 0px; min-height: 0px; }\n"
        "QSpinBox { background: @key@; color: @btnText@; "
        "border: 1px solid @border@; border-radius: 8px; "
        "padding: 0px 22px 0px 8px; min-height: @ctl@px; min-width: 64px; }\n"
        "QSpinBox:focus { border-color: @acc@; }\n"
        "QSpinBox::up-button { subcontrol-origin: border; "
        "subcontrol-position: top right; width: 20px; border: none; "
        "background: transparent; }\n"
        "QSpinBox::down-button { subcontrol-origin: border; "
        "subcontrol-position: bottom right; width: 20px; border: none; "
        "background: transparent; }\n"
        "QSpinBox::up-arrow { image: url(\"@arrowUp@\"); "
        "width: 8px; height: 8px; }\n"
        "QSpinBox::down-arrow { image: url(\"@arrowDown@\"); "
        "width: 8px; height: 8px; }\n"
        "QCheckBox { spacing: 5px; }\n"
        "QProgressBar { background: @seg@; border: none; border-radius: 3px; "
        "max-height: 6px; }\n"
        "QProgressBar::chunk { background: @acc@; border-radius: 3px; }\n"

        // ---- Lists and scroll bars -------------------------------------------
        "QListView, QListWidget, QPlainTextEdit, QTextEdit { "
        "background: @base@; border: 1px solid @border@; border-radius: 8px; "
        "outline: 0; }\n"
        "QListWidget::item { padding: 5px 8px; border-radius: 6px; }\n"
        "QListWidget::item:hover:!selected { background: @keyHover@; }\n"
        "QListWidget::item:selected { background: @acc@; color: @accText@; }\n"
        "QScrollBar:vertical { background: transparent; width: 11px; "
        "margin: 2px; }\n"
        "QScrollBar:horizontal { background: transparent; height: 11px; "
        "margin: 2px; }\n"
        "QScrollBar::handle:vertical { background: @borderStrong@; "
        "border-radius: 3px; min-height: 30px; }\n"
        "QScrollBar::handle:horizontal { background: @borderStrong@; "
        "border-radius: 3px; min-width: 30px; }\n"
        "QScrollBar::handle:vertical:hover, QScrollBar::handle:horizontal:hover "
        "{ background: @muted@; }\n"
        "QScrollBar::add-line, QScrollBar::sub-line { width: 0px; height: 0px; "
        "}\n"
        "QScrollBar::add-page, QScrollBar::sub-page { background: transparent; "
        "}\n");

    for (auto it = t.cbegin(); it != t.cend(); ++it)
        css.replace(QLatin1Char('@') + it.key() + QLatin1Char('@'), it.value());
    return css;
}

} // namespace UiStyle
