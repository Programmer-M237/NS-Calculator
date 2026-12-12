#pragma once

#include "core/basecodec.h"
#include "core/evaluator.h"
#include "core/history.h"
#include "core/memory.h"

#include <QMainWindow>
#include <QList>
#include <QPalette>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QFutureWatcher>
#include <QMoveEvent>

#include <atomic>
#include <memory>

class QComboBox;
class QCheckBox;
class QCloseEvent;
class QDialog;
class QDockWidget;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QListView;
class QListWidget;
class QSpinBox;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QTimer;
class QWidget;
class QGridLayout;
class QEvent;
class QVBoxLayout;
class QResizeEvent;

class DigitDisplayWidget;
class ExpressionHighlighter;
class SymbolsGridModel;

struct MultiBaseRowData {
    int base = 10;
    QString displayText;
    QString indexedText;
};

struct EvaluationWorkResult {
    EvaluationResult evaluation;
    FormattedNumber formatted;
    FractionInfo fractionInfo;
};

struct FullNumberWorkResult {
    Value value;
    FormattedNumber formatted;
    QString text;
};

struct HistoryExportResult {
    bool success = false;
    QString error;
};

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
    void applyCommandLineArguments(const QStringList &arguments);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class Mode {
        Standard,
        Scientific,
        NumberTheory,
        BaseConverter
    };

    void buildMenus();
    void setMode(Mode mode);
    void rebuildKeypad();
    void rebuildDigitPanel();
    void refreshRecentStrip();
    void updateRecentAndFavouriteDigits();
    void setBase(int base);
    void openSymbolsPopup();
    void insertSymbol(int digit);
    void insertSnippet(const QString &text, int cursorOffset = -1);
    void insertMarkedToken(const QString &text, const QString &tokenType);
    void insertBaseInteger(quint32 value);
    void insertIndexDigit();
    void pasteExpression();
    void showCopyMenu();
    void showFractionInfo();
    void copyResult(int format);
    static QString formattedText(const FormattedNumber &formatted,
                                 bool decorateRepeating);
    void evaluateExpression(bool committed);
    void completeEvaluation(bool committed, quint64 generation,
                            const QString &expression,
                            const EvaluationWorkResult &work);
    bool tokenizeExpression(TokenList *tokens, QString *error) const;
    void updateStatus(const EvaluationResult *result = nullptr,
                      const FractionInfo *fractionInfo = nullptr);
    void updateDisplay(const EvaluationResult *result = nullptr,
                       const FormattedNumber *formatted = nullptr);
    void showFullNumber();
    void showFullNumberDialog(const FullNumberWorkResult &result);
    void showSettings();
    void applyZoom();
    void checkGlyphs();
    void refreshBaseChips();
    void applyLayoutStyle();
    void showFunctionLibrary();
    void updateBitPanel();
    void toggleBit(int bit, bool checked);
    quint64 beginBackgroundWork(
        const QString &description,
        const std::shared_ptr<std::atomic_bool> &cancel);
    void finishBackgroundWork(
        const std::shared_ptr<std::atomic_bool> &cancel);
    void updateBackgroundProgress(quint64 generation,
                                  quint64 completed, quint64 total);
    void cancelBackgroundWork();
    void showGlyphReport();
    void showShortcuts();
    void clearExpression();
    void createDockPanels();
    void updateResponsiveDocks();
    void presentDockAsFlyout(QDockWidget *dock);
    void alignFlyout(QDockWidget *dock);
    void loadPersistentData();
    void savePersistentData();
    void updateHistoryPanel();
    void updateMemoryPanel();
    void refreshMultiBasePanel();
    void applySettings(const CalculatorSettings &settings);
    void applyTheme();
    void restoreHistorySelection();
    void insertValue(const Value &value, int base);
    void copyHistoryEntry(int row, int format);
    void exportHistory();
    void saveVariable(const QString &name);
    void saveSettings();

    QPlainTextEdit *m_expression = nullptr;
    ExpressionHighlighter *m_expressionHighlighter = nullptr;
    DigitDisplayWidget *m_display = nullptr;
    QScrollArea *m_displayScroll = nullptr;
    QPushButton *m_fullNumberButton = nullptr;
    QPushButton *m_cancelButton = nullptr;
    QLabel *m_progressLabel = nullptr;
    QProgressBar *m_progressBar = nullptr;
    QComboBox *m_baseCombo = nullptr;
    QComboBox *m_modeCombo = nullptr;
    QComboBox *m_converterInputBase = nullptr;
    QComboBox *m_converterOutputBase = nullptr;
    QSpinBox *m_digitIndex = nullptr;
    QSpinBox *m_digitJump = nullptr;
    QLabel *m_statusLine = nullptr;
    QTimer *m_previewTimer = nullptr;
    QWidget *m_digitPanel = nullptr;
    QWidget *m_recentStrip = nullptr;
    QWidget *m_keypad = nullptr;
    QWidget *m_keysArea = nullptr;
    QWidget *m_commandPad = nullptr;
    QWidget *m_recentHolder = nullptr;
    QVector<QPushButton *> m_baseChips;
    QWidget *m_bitPanel = nullptr;
    QVector<QCheckBox *> m_bitButtons;
    QVBoxLayout *m_mainLayout = nullptr;
    QGridLayout *m_digitLayout = nullptr;
    QGridLayout *m_keypadLayout = nullptr;
    QStackedWidget *m_converterControls = nullptr;
    QPointer<QListView> m_digitGrid;
    QPointer<QDialog> m_symbolsDialog;
    QPointer<QListView> m_symbolsView;
    SymbolsGridModel *m_symbolsModel = nullptr;
    QDockWidget *m_historyDock = nullptr;
    QDockWidget *m_multiBaseDock = nullptr;
    QDockWidget *m_memoryDock = nullptr;
    QListWidget *m_historyList = nullptr;
    QListWidget *m_memoryList = nullptr;
    QListWidget *m_variableList = nullptr;
    QComboBox *m_historyBaseSelector = nullptr;
    QWidget *m_multiBaseRows = nullptr;
    QVBoxLayout *m_multiBaseRowsLayout = nullptr;
    QLineEdit *m_multiBaseEdit = nullptr;
    QTimer *m_historyClickTimer = nullptr;
    QStringList m_recentDigits;
    QVector<int> m_favouriteDigits;
    QVector<int> m_multiBases;
    QList<QFutureWatcher<EvaluationWorkResult> *> m_evaluationWatchers;
    QList<QFutureWatcher<FullNumberWorkResult> *> m_fullNumberWatchers;
    QList<QFutureWatcher<FractionInfo> *> m_fractionWatchers;
    QList<QFutureWatcher<QVector<MultiBaseRowData>> *> m_multiBaseWatchers;
    QList<QFutureWatcher<QString> *> m_copyWatchers;
    QList<QFutureWatcher<QStringList> *> m_historyRenderWatchers;
    QList<QFutureWatcher<QStringList> *> m_memoryRenderWatchers;
    QList<QFutureWatcher<HistoryExportResult> *> m_historyExportWatchers;
    QList<std::shared_ptr<std::atomic_bool>> m_workCancellation;
    std::shared_ptr<std::atomic_bool> m_evaluationCancel;
    std::shared_ptr<std::atomic_bool> m_fullNumberCancel;
    std::shared_ptr<std::atomic_bool> m_fractionCancel;
    std::shared_ptr<std::atomic_bool> m_multiBaseCancel;
    std::shared_ptr<std::atomic_bool> m_copyCancel;
    std::shared_ptr<std::atomic_bool> m_historyFormatCancel;
    std::shared_ptr<std::atomic_bool> m_memoryFormatCancel;
    std::shared_ptr<std::atomic_bool> m_historyExportCancel;
    HistoryModel m_history;
    MemoryStack m_memoryStack;
    VariableModel m_variables;
    CalculatorSettings m_calculatorSettings;
    EvaluationResult m_lastResult;
    Value m_ans;
    Value m_preAns;
    int m_base = 10;
    int m_expressionBase = 10;
    int m_previousBase = 10;
    int m_converterFrom = 10;
    int m_converterTo = 16;
    int m_fractionalDigits = 12;
    AngleUnit m_angleUnit = AngleUnit::Degrees;
    int m_pendingHistoryRow = -1;
    quint64 m_multiBaseGeneration = 0;
    quint64 m_evaluationGeneration = 0;
    quint64 m_fullNumberGeneration = 0;
    quint64 m_fractionGeneration = 0;
    quint64 m_copyGeneration = 0;
    quint64 m_historyFormatGeneration = 0;
    quint64 m_memoryFormatGeneration = 0;
    quint64 m_historyExportGeneration = 0;
    quint64 m_backgroundWorkGeneration = 0;
    int m_activeBackgroundWork = 0;
    QString m_historyFilePath;
    QString m_memoryFilePath;
    QString m_persistenceError;
    QPalette m_systemPalette;
    Mode m_mode = Mode::Standard;
    int m_zoomStep = 0;
    bool m_secondLayer = false;
    bool m_digitPanelVisible = true;
    bool m_narrowLayout = false;
    bool m_wideKeys = true;
    QString m_glyphReport;
};
