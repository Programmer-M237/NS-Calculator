#pragma once

#include <QKeyEvent>
#include <QPlainTextEdit>
#include <QTextCursor>
#include <QTextFormat>

namespace ExpressionChipEditProperties {
constexpr int ProtectedDigit = QTextFormat::UserProperty + 1;
constexpr int InsertedToken = QTextFormat::UserProperty + 2;
}

class ExpressionChipEdit final : public QPlainTextEdit {
public:
    explicit ExpressionChipEdit(QWidget *parent = nullptr)
        : QPlainTextEdit(parent)
    {
        setUndoRedoEnabled(true);
    }

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        const bool backwards = event->key() == Qt::Key_Backspace;
        if ((backwards || event->key() == Qt::Key_Delete)
            && !textCursor().hasSelection()) {
            const QString text = toPlainText();
            const int cursorPosition = textCursor().position();
            const int target = backwards ? cursorPosition - 1
                                         : cursorPosition;
            if (target >= 0 && target < text.size()) {
                int start = target;
                int end = target + 1;
                if (isLiteralCharacter(text, target)) {
                    while (start > 0 && isLiteralCharacter(text, start - 1))
                        --start;
                    while (end < text.size() && isLiteralCharacter(text, end))
                        ++end;
                }
                QTextCursor edit = textCursor();
                edit.setPosition(start);
                edit.setPosition(end, QTextCursor::KeepAnchor);
                edit.removeSelectedText();
                setTextCursor(edit);
                event->accept();
                return;
            }
        }
        QPlainTextEdit::keyPressEvent(event);
    }

private:
    bool isLiteralCharacter(const QString &text, int position) const
    {
        const QChar character = text.at(position);
        if (character.isLetterOrNumber() || character == QLatin1Char('_')
            || character == QLatin1Char('.'))
            return true;
        QTextCursor cursor(document());
        cursor.setPosition(position + 1);
        const QTextCharFormat format = cursor.charFormat();
        return format.property(ExpressionChipEditProperties::ProtectedDigit)
                   .isValid()
            || format.property(ExpressionChipEditProperties::InsertedToken)
                   .isValid();
    }
};
