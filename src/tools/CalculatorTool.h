#pragma once

#include <QHash>
#include <QString>
#include <QVector>
#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QResizeEvent;
class QKeyEvent;
class QStackedWidget;
class QToolButton;

struct CalculatorProgramToken {
    bool isNumber = false;
    quint64 value = 0;
    QString symbol;
};

struct ToolInfo;

class CalculatorTool : public QWidget {
    Q_OBJECT
public:
    explicit CalculatorTool(QWidget *parent = nullptr);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    enum class Mode { Standard, Programmer };
    enum class Base { Hex = 16, Dec = 10, Oct = 8, Bin = 2 };

    void setMode(Mode mode);
    void setProgrammerBase(Base base);
    void setProgrammerWordBits(int bits);
    void updateResponsiveLayout();
    void fitValueFonts();

    // 标准模式
    void appendToken(const QString &token);
    void evaluate();
    void clearAll();
    void backspace();
    void toggleSign();
    void addHistory(const QString &line, const QString &decimalResult);

    // 程序员模式
    void programDigit(const QString &digit);
    void programOperation(const QString &op);
    void programParen(const QString &paren);
    void programEquals();
    void programClear();
    void programBackspace();
    void programToggleSign();
    void programNot();
    void programToggleBit(int bit);
    bool commitProgramEntry();
    void clearProgramState();
    void updateProgrammerUi();
    void updateBaseRows();
    void updateBitButtons();
    void updateProgrammerKeyStates();
    quint64 programCurrentValue() const;
    QString programValueText(quint64 value, Base base) const;
    QString programExpressionText() const;
    bool evaluateProgramExpression(quint64 *result, QString *error) const;
    void setProgramError(const QString &text);
    void clearProgramError();

    Mode m_mode = Mode::Standard;

    QWidget *m_panel = nullptr;
    QStackedWidget *m_pages = nullptr;
    QLabel *m_modeTitle = nullptr;
    QToolButton *m_modeButton = nullptr;
    QPushButton *m_historyButton = nullptr;
    QWidget *m_historyPanel = nullptr;
    QListWidget *m_history = nullptr;
    bool m_historyVisible = true;
    bool m_historyAutoHidden = false;
    bool m_historyUserOverride = false;

    QLineEdit *m_expression = nullptr;
    QLabel *m_result = nullptr;

    QLabel *m_progExpression = nullptr;
    QLabel *m_progValue = nullptr;
    QPushButton *m_baseRows[4] = {};
    QLabel *m_baseValues[4] = {};
    QComboBox *m_wordCombo = nullptr;
    QToolButton *m_bitToggle = nullptr;
    QWidget *m_bitPanel = nullptr;
    QToolButton *m_bitButtons[64] = {};
    QVector<CalculatorProgramToken> m_progTokens;
    QHash<QString, QPushButton *> m_progDigitKeys;
    QString m_progEntry;
    QString m_progErrorText;
    quint64 m_progLastValue = 0;
    Base m_progBase = Base::Dec;
    int m_progBits = 64;
    bool m_progError = false;
    bool m_progEntryReplace = false;
};

ToolInfo makeCalculatorTool();
