#include "tools/CalculatorTool.h"

#include "core/ToolRegistry.h"
#include "ui/IconFactory.h"
#include "ui/RoundedComboBox.h"

#include <QActionGroup>
#include <QComboBox>
#include <QFont>
#include <QFontMetrics>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QResizeEvent>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariant>

#include <cmath>
#include <limits>

namespace {

class ExpressionParser {
public:
    explicit ExpressionParser(const QString &text)
        : m_text(text)
    {
    }

    double parse(bool *ok)
    {
        m_ok = true;
        m_pos = 0;
        const double value = expression();
        skip();
        if (m_pos < m_text.size())
            m_ok = false;
        if (ok)
            *ok = m_ok;
        return m_ok ? value : 0.0;
    }

private:
    void skip()
    {
        while (m_pos < m_text.size() && m_text.at(m_pos).isSpace())
            ++m_pos;
    }

    bool match(QChar character)
    {
        skip();
        if (m_pos < m_text.size() && m_text.at(m_pos) == character) {
            ++m_pos;
            return true;
        }
        return false;
    }

    double expression()
    {
        double value = term();
        while (m_ok) {
            if (match(QLatin1Char('+'))) {
                value += term();
            } else if (match(QLatin1Char('-'))) {
                value -= term();
            } else {
                break;
            }
        }
        return value;
    }

    double term()
    {
        double value = power();
        while (m_ok) {
            if (match(QLatin1Char('*'))) {
                value *= power();
            } else if (match(QLatin1Char('/'))) {
                const double divisor = power();
                if (qFuzzyIsNull(divisor)) {
                    m_ok = false;
                    return 0.0;
                }
                value /= divisor;
            } else {
                break;
            }
        }
        return value;
    }

    double power()
    {
        double value = unary();
        if (match(QLatin1Char('^')))
            value = std::pow(value, power());
        return value;
    }

    double unary()
    {
        if (match(QLatin1Char('+')))
            return unary();
        if (match(QLatin1Char('-')))
            return -unary();
        return primary();
    }

    double primary()
    {
        skip();
        if (match(QLatin1Char('('))) {
            const double value = expression();
            if (!match(QLatin1Char(')')))
                m_ok = false;
            return value;
        }

        const int start = m_pos;
        bool hasDot = false;
        while (m_pos < m_text.size()) {
            const QChar character = m_text.at(m_pos);
            if (character.isDigit()) {
                ++m_pos;
            } else if (character == QLatin1Char('.') && !hasDot) {
                hasDot = true;
                ++m_pos;
            } else {
                break;
            }
        }

        if (start == m_pos) {
            m_ok = false;
            return 0.0;
        }

        bool converted = false;
        double value = m_text.mid(start, m_pos - start).toDouble(&converted);
        if (!converted) {
            m_ok = false;
            return 0.0;
        }

        if (match(QLatin1Char('%')))
            value /= 100.0;

        return value;
    }

    QString m_text;
    int m_pos = 0;
    bool m_ok = true;
};

QString formatNumber(double value)
{
    if (!std::isfinite(value))
        return QStringLiteral("错误");
    QString text = QString::number(value, 'g', 12);
    if (text == QStringLiteral("-0"))
        text = QStringLiteral("0");
    return text;
}

quint64 maskBits(quint64 value, int bits)
{
    if (bits >= 64)
        return value;
    if (bits <= 0)
        return 0;
    return value & ((quint64(1) << bits) - 1);
}

qint64 signedBits(quint64 value, int bits)
{
    value = maskBits(value, bits);
    if (bits >= 64)
        return static_cast<qint64>(value);
    const quint64 sign = quint64(1) << (bits - 1);
    if (value & sign)
        return static_cast<qint64>(value | ~maskBits(~quint64(0), bits));
    return static_cast<qint64>(value);
}

QString formatInteger(quint64 value, int bits, int base)
{
    const quint64 masked = maskBits(value, bits);
    switch (base) {
    case 16:
        return QString::number(masked, 16).toUpper();
    case 10:
        return QString::number(signedBits(masked, bits), 10);
    case 8:
        return QString::number(masked, 8);
    case 2:
        return QString::number(masked, 2);
    default:
        break;
    }
    return QStringLiteral("0");
}

bool parseIntegerText(const QString &text, int base, int bits, quint64 *value)
{
    if (!value || text.isEmpty() || text == QStringLiteral("-"))
        return false;

    bool ok = false;
    if (base == 10) {
        const qint64 parsed = text.toLongLong(&ok, 10);
        if (ok)
            *value = maskBits(static_cast<quint64>(parsed), bits);
    } else {
        const quint64 parsed = text.toULongLong(&ok, base);
        if (ok)
            *value = maskBits(parsed, bits);
    }
    return ok;
}

int digitValue(QChar character)
{
    if (character >= QLatin1Char('0') && character <= QLatin1Char('9'))
        return character.unicode() - QLatin1Char('0').unicode();
    if (character >= QLatin1Char('A') && character <= QLatin1Char('F'))
        return character.unicode() - QLatin1Char('A').unicode() + 10;
    if (character >= QLatin1Char('a') && character <= QLatin1Char('f'))
        return character.unicode() - QLatin1Char('a').unicode() + 10;
    return -1;
}

void repolish(QWidget *widget)
{
    if (!widget)
        return;
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

void fitLabelFont(QLabel *label, int maximum, int minimum)
{
    if (!label || label->text().isEmpty() || label->width() <= 0)
        return;

    const int available = qMax(40, label->width() - 12);
    QFont font = label->font();
    int size = maximum;
    while (size > minimum) {
        font.setPixelSize(size);
        const QFontMetrics metrics(font);
        if (metrics.horizontalAdvance(label->text()) <= available)
            break;
        --size;
    }
    label->setStyleSheet(QStringLiteral("font-size:%1px;").arg(size));
}

int baseIndex(int base)
{
    switch (base) {
    case 16:
        return 0;
    case 10:
        return 1;
    case 8:
        return 2;
    case 2:
        return 3;
    default:
        break;
    }
    return 1;
}

class ProgramParser {
public:
    ProgramParser(const QVector<CalculatorProgramToken> &tokens, int bits)
        : m_tokens(tokens)
        , m_bits(bits)
    {
    }

    bool parse(quint64 *result, QString *error)
    {
        m_ok = true;
        m_error.clear();
        m_pos = 0;
        const quint64 value = parseBitOr();
        if (m_ok && m_pos != m_tokens.size())
            fail(QStringLiteral("表达式不完整"));
        if (m_ok) {
            if (result)
                *result = value;
            if (error)
                error->clear();
            return true;
        }
        if (error)
            *error = m_error;
        return false;
    }

private:
    quint64 mask(quint64 value) const
    {
        return maskBits(value, m_bits);
    }

    qint64 asSigned(quint64 value) const
    {
        return signedBits(value, m_bits);
    }

    void fail(const QString &message)
    {
        if (m_ok) {
            m_ok = false;
            m_error = message;
        }
    }

    bool matchSymbol(const QString &symbol)
    {
        if (m_pos < m_tokens.size() && !m_tokens.at(m_pos).isNumber
            && m_tokens.at(m_pos).symbol == symbol) {
            ++m_pos;
            return true;
        }
        return false;
    }

    quint64 parseBitOr()
    {
        quint64 value = parseBitXor();
        while (m_ok && matchSymbol(QStringLiteral("|")))
            value = mask(value | parseBitXor());
        return value;
    }

    quint64 parseBitXor()
    {
        quint64 value = parseBitAnd();
        while (m_ok && matchSymbol(QStringLiteral("^")))
            value = mask(value ^ parseBitAnd());
        return value;
    }

    quint64 parseBitAnd()
    {
        quint64 value = parseShift();
        while (m_ok && matchSymbol(QStringLiteral("&")))
            value = mask(value & parseShift());
        return value;
    }

    quint64 parseShift()
    {
        quint64 value = parseAdd();
        while (m_ok) {
            if (matchSymbol(QStringLiteral("<<"))) {
                const quint64 right = parseAdd();
                value = mask(value << (right & 63));
            } else if (matchSymbol(QStringLiteral(">>"))) {
                const quint64 right = parseAdd();
                value = mask(value >> (right & 63));
            } else {
                break;
            }
        }
        return value;
    }

    quint64 parseAdd()
    {
        quint64 value = parseMultiply();
        while (m_ok) {
            if (matchSymbol(QStringLiteral("+"))) {
                value = mask(value + parseMultiply());
            } else if (matchSymbol(QStringLiteral("-"))) {
                value = mask(value - parseMultiply());
            } else {
                break;
            }
        }
        return value;
    }

    quint64 parseMultiply()
    {
        quint64 value = parseUnary();
        while (m_ok) {
            if (matchSymbol(QStringLiteral("*"))) {
                value = mask(value * parseUnary());
            } else if (matchSymbol(QStringLiteral("/"))) {
                const quint64 right = parseUnary();
                const qint64 divisor = asSigned(right);
                if (divisor == 0) {
                    fail(QStringLiteral("不能除以零"));
                    return 0;
                }
                const qint64 left = asSigned(value);
                qint64 quotient = 0;
                if (left == std::numeric_limits<qint64>::min() && divisor == -1)
                    quotient = left;
                else
                    quotient = left / divisor;
                value = mask(static_cast<quint64>(quotient));
            } else if (matchSymbol(QStringLiteral("%"))) {
                const quint64 right = parseUnary();
                const qint64 divisor = asSigned(right);
                if (divisor == 0) {
                    fail(QStringLiteral("不能除以零"));
                    return 0;
                }
                const qint64 left = asSigned(value);
                if (left == std::numeric_limits<qint64>::min() && divisor == -1)
                    value = 0;
                else
                    value = mask(static_cast<quint64>(left % divisor));
            } else {
                break;
            }
        }
        return value;
    }

    quint64 parseUnary()
    {
        if (matchSymbol(QStringLiteral("~")))
            return mask(~parseUnary());
        if (matchSymbol(QStringLiteral("-")))
            return mask(quint64(0) - parseUnary());
        if (matchSymbol(QStringLiteral("+")))
            return parseUnary();
        return parsePrimary();
    }

    quint64 parsePrimary()
    {
        if (m_pos >= m_tokens.size()) {
            fail(QStringLiteral("表达式不完整"));
            return 0;
        }
        if (m_tokens.at(m_pos).isNumber) {
            const quint64 value = m_tokens.at(m_pos).value;
            ++m_pos;
            return mask(value);
        }
        if (matchSymbol(QStringLiteral("("))) {
            const quint64 value = parseBitOr();
            if (!matchSymbol(QStringLiteral(")")))
                fail(QStringLiteral("括号不匹配"));
            return value;
        }
        fail(QStringLiteral("表达式不完整"));
        return 0;
    }

    QVector<CalculatorProgramToken> m_tokens;
    int m_bits = 64;
    int m_pos = 0;
    bool m_ok = true;
    QString m_error;
};

} // namespace

CalculatorTool::CalculatorTool(QWidget *parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(12, 12, 12, 12);
    outer->setSpacing(0);

    m_panel = new QWidget(this);
    m_panel->setObjectName(QStringLiteral("CalcPanel"));
    m_panel->setMaximumWidth(1240);
    m_panel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    outer->addWidget(m_panel, 1, Qt::AlignHCenter);

    auto *panelLayout = new QVBoxLayout(m_panel);
    panelLayout->setContentsMargins(14, 10, 14, 14);
    panelLayout->setSpacing(10);

    auto *header = new QWidget(m_panel);
    header->setObjectName(QStringLiteral("CalcHeader"));
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(10);

    m_modeButton = new QToolButton(header);
    m_modeButton->setObjectName(QStringLiteral("CalcMenuButton"));
    m_modeButton->setIcon(IconFactory::icon(QStringLiteral("menu"),
                                             QColor(QStringLiteral("#cfd8d3")), 16));
    m_modeButton->setIconSize(QSize(16, 16));
    m_modeButton->setFixedSize(30, 30);
    m_modeButton->setCursor(Qt::PointingHandCursor);
    m_modeButton->setPopupMode(QToolButton::InstantPopup);
    m_modeButton->setToolTip(QStringLiteral("切换模式"));

    auto *modeMenu = new QMenu(m_modeButton);
    auto *modeGroup = new QActionGroup(modeMenu);
    modeGroup->setExclusive(true);
    QAction *standardAction = modeMenu->addAction(QStringLiteral("标准"));
    standardAction->setCheckable(true);
    standardAction->setChecked(true);
    QAction *programmerAction = modeMenu->addAction(QStringLiteral("程序员"));
    programmerAction->setCheckable(true);
    modeGroup->addAction(standardAction);
    modeGroup->addAction(programmerAction);
    m_modeButton->setMenu(modeMenu);

    m_modeTitle = new QLabel(QStringLiteral("标准"), header);
    m_modeTitle->setObjectName(QStringLiteral("CalcModeTitle"));

    m_historyButton = new QPushButton(QStringLiteral("历史"), header);
    m_historyButton->setObjectName(QStringLiteral("CalcHistoryToggle"));
    m_historyButton->setCheckable(true);
    m_historyButton->setChecked(true);
    m_historyButton->setCursor(Qt::PointingHandCursor);
    m_historyButton->setFocusPolicy(Qt::NoFocus);
    m_historyButton->setFixedHeight(26);

    headerLayout->addWidget(m_modeButton);
    headerLayout->addWidget(m_modeTitle);
    headerLayout->addStretch(1);
    headerLayout->addWidget(m_historyButton);
    panelLayout->addWidget(header);

    auto *body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(12);

    m_pages = new QStackedWidget(m_panel);
    m_pages->setObjectName(QStringLiteral("CalcPages"));
    m_pages->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    body->addWidget(m_pages, 1);

    auto *standardPage = new QWidget(m_pages);
    auto *standardLayout = new QVBoxLayout(standardPage);
    standardLayout->setContentsMargins(6, 4, 6, 4);
    standardLayout->setSpacing(10);

    m_expression = new QLineEdit(standardPage);
    m_expression->setObjectName(QStringLiteral("CalcExpression"));
    m_expression->setAlignment(Qt::AlignRight);
    m_expression->setPlaceholderText(QStringLiteral("输入表达式，例如 (12+8)*3"));
    m_expression->setMinimumHeight(36);
    m_expression->setMaximumHeight(46);
    standardLayout->addWidget(m_expression);

    m_result = new QLabel(QStringLiteral("0"), standardPage);
    m_result->setObjectName(QStringLiteral("CalcResult"));
    m_result->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_result->setMinimumHeight(66);
    m_result->setTextInteractionFlags(Qt::TextSelectableByMouse);
    standardLayout->addWidget(m_result);

    auto *keypad = new QGridLayout;
    keypad->setSpacing(8);

    struct Key {
        const char *text;
        const char *role;
    };
    const Key keys[5][4] = {
        {{"AC", "CalcFunction"}, {"⌫", "CalcFunction"}, {"%", "CalcFunction"}, {"÷", "CalcOperator"}},
        {{"7", "CalcKey"}, {"8", "CalcKey"}, {"9", "CalcKey"}, {"×", "CalcOperator"}},
        {{"4", "CalcKey"}, {"5", "CalcKey"}, {"6", "CalcKey"}, {"−", "CalcOperator"}},
        {{"1", "CalcKey"}, {"2", "CalcKey"}, {"3", "CalcKey"}, {"+", "CalcOperator"}},
        {{"±", "CalcFunction"}, {"0", "CalcKey"}, {".", "CalcKey"}, {"=", "CalcEqual"}},
    };

    for (int row = 0; row < 5; ++row) {
        keypad->setRowStretch(row, 1);
        for (int column = 0; column < 4; ++column) {
            keypad->setColumnStretch(column, 1);
            const QString text = QString::fromUtf8(keys[row][column].text);
            auto *button = new QPushButton(text, standardPage);
            button->setObjectName(QString::fromLatin1(keys[row][column].role));
            button->setFocusPolicy(Qt::NoFocus);
            button->setCursor(Qt::PointingHandCursor);
            button->setMinimumHeight(42);
            button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            keypad->addWidget(button, row, column);

            if (text == QStringLiteral("AC")) {
                connect(button, &QPushButton::clicked, this, &CalculatorTool::clearAll);
            } else if (text == QStringLiteral("⌫")) {
                connect(button, &QPushButton::clicked, this, &CalculatorTool::backspace);
            } else if (text == QStringLiteral("±")) {
                connect(button, &QPushButton::clicked, this, &CalculatorTool::toggleSign);
            } else if (text == QStringLiteral("=")) {
                connect(button, &QPushButton::clicked, this, &CalculatorTool::evaluate);
            } else {
                connect(button, &QPushButton::clicked, this,
                        [this, text] { appendToken(text); });
            }
        }
    }

    standardLayout->addLayout(keypad, 1);
    m_pages->addWidget(standardPage);

    auto *programmerPage = new QWidget(m_pages);
    auto *programmerLayout = new QVBoxLayout(programmerPage);
    programmerLayout->setContentsMargins(6, 4, 6, 4);
    programmerLayout->setSpacing(8);

    m_progExpression = new QLabel(programmerPage);
    m_progExpression->setObjectName(QStringLiteral("CalcProgramExpression"));
    m_progExpression->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_progExpression->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_progExpression->setMinimumHeight(18);
    programmerLayout->addWidget(m_progExpression);

    m_progValue = new QLabel(QStringLiteral("0"), programmerPage);
    m_progValue->setObjectName(QStringLiteral("CalcProgramValue"));
    m_progValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_progValue->setMinimumHeight(58);
    m_progValue->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_progValue->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    programmerLayout->addWidget(m_progValue);

    auto *baseLayout = new QGridLayout;
    baseLayout->setContentsMargins(0, 0, 0, 0);
    baseLayout->setSpacing(2);
    const struct {
        const char *name;
        Base base;
    } baseRows[4] = {
        {"HEX", Base::Hex},
        {"DEC", Base::Dec},
        {"OCT", Base::Oct},
        {"BIN", Base::Bin},
    };

    for (int i = 0; i < 4; ++i) {
        auto *rowButton = new QPushButton(programmerPage);
        rowButton->setObjectName(QStringLiteral("CalcBaseRow"));
        rowButton->setCursor(Qt::PointingHandCursor);
        rowButton->setFocusPolicy(Qt::NoFocus);
        rowButton->setMinimumHeight(27);
        rowButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        auto *rowLayout = new QHBoxLayout(rowButton);
        rowLayout->setContentsMargins(10, 0, 10, 0);
        rowLayout->setSpacing(8);
        auto *nameLabel = new QLabel(QString::fromLatin1(baseRows[i].name), rowButton);
        nameLabel->setObjectName(QStringLiteral("CalcBaseName"));
        auto *valueLabel = new QLabel(QStringLiteral("0"), rowButton);
        valueLabel->setObjectName(QStringLiteral("CalcBaseValue"));
        valueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        valueLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        valueLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        rowLayout->addWidget(nameLabel);
        rowLayout->addStretch(1);
        rowLayout->addWidget(valueLabel, 1);

        const Base base = baseRows[i].base;
        connect(rowButton, &QPushButton::clicked, this,
                [this, base] { setProgrammerBase(base); });
        baseLayout->addWidget(rowButton, i, 0);
        m_baseRows[i] = rowButton;
        m_baseValues[i] = valueLabel;
    }
    programmerLayout->addLayout(baseLayout);

    auto *optionsLayout = new QHBoxLayout;
    optionsLayout->setContentsMargins(0, 0, 0, 0);
    optionsLayout->setSpacing(8);

    m_bitToggle = new QToolButton(programmerPage);
    m_bitToggle->setObjectName(QStringLiteral("CalcOptionButton"));
    m_bitToggle->setText(QStringLiteral("位"));
    m_bitToggle->setIcon(IconFactory::icon(QStringLiteral("grid"),
                                            QColor(QStringLiteral("#9aa9a3")), 13));
    m_bitToggle->setIconSize(QSize(13, 13));
    m_bitToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_bitToggle->setCheckable(true);
    m_bitToggle->setCursor(Qt::PointingHandCursor);
    m_bitToggle->setFocusPolicy(Qt::NoFocus);
    m_bitToggle->setToolTip(QStringLiteral("显示 64 位开关"));

    m_wordCombo = new RoundedComboBox(programmerPage);
    m_wordCombo->setObjectName(QStringLiteral("CalcWordSize"));
    m_wordCombo->addItem(QStringLiteral("QWORD"), 64);
    m_wordCombo->addItem(QStringLiteral("DWORD"), 32);
    m_wordCombo->addItem(QStringLiteral("WORD"), 16);
    m_wordCombo->addItem(QStringLiteral("BYTE"), 8);
    m_wordCombo->setCurrentIndex(0);
    m_wordCombo->setCursor(Qt::PointingHandCursor);

    optionsLayout->addWidget(m_bitToggle);
    optionsLayout->addStretch(1);
    optionsLayout->addWidget(m_wordCombo);
    programmerLayout->addLayout(optionsLayout);

    m_bitPanel = new QWidget(programmerPage);
    m_bitPanel->setObjectName(QStringLiteral("CalcBitPanel"));
    m_bitPanel->setVisible(false);
    auto *bitLayout = new QGridLayout(m_bitPanel);
    bitLayout->setContentsMargins(0, 3, 0, 3);
    bitLayout->setSpacing(3);
    for (int i = 0; i < 64; ++i) {
        auto *bitButton = new QToolButton(m_bitPanel);
        bitButton->setObjectName(QStringLiteral("CalcBit"));
        bitButton->setFocusPolicy(Qt::NoFocus);
        bitButton->setCursor(Qt::PointingHandCursor);
        bitButton->setMinimumSize(20, 22);
        bitButton->setMaximumHeight(30);
        bitButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        const int bit = 63 - i;
        bitButton->setToolTip(QStringLiteral("Bit %1").arg(bit));
        connect(bitButton, &QToolButton::clicked, this,
                [this, bit] { programToggleBit(bit); });
        bitLayout->addWidget(bitButton, i / 16, i % 16);
        m_bitButtons[i] = bitButton;
    }
    for (int column = 0; column < 16; ++column)
        bitLayout->setColumnStretch(column, 1);
    programmerLayout->addWidget(m_bitPanel);

    auto *bitOpsLayout = new QHBoxLayout;
    bitOpsLayout->setContentsMargins(0, 0, 0, 0);
    bitOpsLayout->setSpacing(6);
    const QStringList bitOps = {QStringLiteral("AND"), QStringLiteral("OR"),
                                QStringLiteral("XOR"), QStringLiteral("NOT")};
    for (const QString &op : bitOps) {
        auto *button = new QPushButton(op, programmerPage);
        button->setObjectName(QStringLiteral("CalcBitOp"));
        button->setFocusPolicy(Qt::NoFocus);
        button->setCursor(Qt::PointingHandCursor);
        button->setMinimumHeight(30);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        if (op == QStringLiteral("NOT")) {
            connect(button, &QPushButton::clicked, this, &CalculatorTool::programNot);
        } else if (op == QStringLiteral("AND")) {
            connect(button, &QPushButton::clicked, this,
                    [this] { programOperation(QStringLiteral("&")); });
        } else if (op == QStringLiteral("OR")) {
            connect(button, &QPushButton::clicked, this,
                    [this] { programOperation(QStringLiteral("|")); });
        } else {
            connect(button, &QPushButton::clicked, this,
                    [this] { programOperation(QStringLiteral("^")); });
        }
        bitOpsLayout->addWidget(button, 1);
    }
    programmerLayout->addLayout(bitOpsLayout);

    auto *progKeypad = new QGridLayout;
    progKeypad->setSpacing(6);
    for (int column = 0; column < 5; ++column)
        progKeypad->setColumnStretch(column, 1);
    for (int row = 0; row < 6; ++row)
        progKeypad->setRowStretch(row, 1);

    auto addProgKey = [&](int row, int column, const QString &text,
                          const QString &role) -> QPushButton * {
        auto *button = new QPushButton(text, programmerPage);
        button->setObjectName(role);
        button->setFocusPolicy(Qt::NoFocus);
        button->setCursor(Qt::PointingHandCursor);
        button->setMinimumHeight(38);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        progKeypad->addWidget(button, row, column);
        return button;
    };

    const QStringList hexDigits = {QStringLiteral("A"), QStringLiteral("B"),
                                   QStringLiteral("C"), QStringLiteral("D"),
                                   QStringLiteral("E"), QStringLiteral("F")};
    for (int i = 0; i < hexDigits.size(); ++i) {
        const QString digit = hexDigits.at(i);
        auto *button = addProgKey(i, 0, digit, QStringLiteral("CalcKey"));
        button->setToolTip(QStringLiteral("%1 = %2").arg(digit).arg(i + 10));
        connect(button, &QPushButton::clicked, this,
                [this, digit] { programDigit(digit); });
        m_progDigitKeys.insert(digit, button);
    }

    auto addDigit = [&](int row, int column, const QString &digit) {
        auto *button = addProgKey(row, column, digit, QStringLiteral("CalcKey"));
        connect(button, &QPushButton::clicked, this,
                [this, digit] { programDigit(digit); });
        m_progDigitKeys.insert(digit, button);
    };

    auto *shiftLeft = addProgKey(0, 1, QStringLiteral("<<"), QStringLiteral("CalcOperator"));
    connect(shiftLeft, &QPushButton::clicked, this,
            [this] { programOperation(QStringLiteral("<<")); });
    auto *shiftRight = addProgKey(0, 2, QStringLiteral(">>"), QStringLiteral("CalcOperator"));
    connect(shiftRight, &QPushButton::clicked, this,
            [this] { programOperation(QStringLiteral(">>")); });

    auto *clear = addProgKey(0, 3, QStringLiteral("C"), QStringLiteral("CalcFunction"));
    clear->setToolTip(QStringLiteral("清除"));
    connect(clear, &QPushButton::clicked, this, &CalculatorTool::programClear);

    auto *back = addProgKey(0, 4, QStringLiteral("⌫"), QStringLiteral("CalcFunction"));
    back->setToolTip(QStringLiteral("退格"));
    connect(back, &QPushButton::clicked, this, &CalculatorTool::programBackspace);

    auto *leftParen = addProgKey(1, 1, QStringLiteral("("), QStringLiteral("CalcFunction"));
    connect(leftParen, &QPushButton::clicked, this,
            [this] { programParen(QStringLiteral("(")); });
    auto *rightParen = addProgKey(1, 2, QStringLiteral(")"), QStringLiteral("CalcFunction"));
    connect(rightParen, &QPushButton::clicked, this,
            [this] { programParen(QStringLiteral(")")); });
    auto *percent = addProgKey(1, 3, QStringLiteral("%"), QStringLiteral("CalcFunction"));
    connect(percent, &QPushButton::clicked, this,
            [this] { programOperation(QStringLiteral("%")); });
    auto *divide = addProgKey(1, 4, QStringLiteral("÷"), QStringLiteral("CalcOperator"));
    connect(divide, &QPushButton::clicked, this,
            [this] { programOperation(QStringLiteral("/")); });

    addDigit(2, 1, QStringLiteral("7"));
    addDigit(2, 2, QStringLiteral("8"));
    addDigit(2, 3, QStringLiteral("9"));
    auto *multiply = addProgKey(2, 4, QStringLiteral("×"), QStringLiteral("CalcOperator"));
    connect(multiply, &QPushButton::clicked, this,
            [this] { programOperation(QStringLiteral("*")); });

    addDigit(3, 1, QStringLiteral("4"));
    addDigit(3, 2, QStringLiteral("5"));
    addDigit(3, 3, QStringLiteral("6"));
    auto *subtract = addProgKey(3, 4, QStringLiteral("−"), QStringLiteral("CalcOperator"));
    connect(subtract, &QPushButton::clicked, this,
            [this] { programOperation(QStringLiteral("-")); });

    addDigit(4, 1, QStringLiteral("1"));
    addDigit(4, 2, QStringLiteral("2"));
    addDigit(4, 3, QStringLiteral("3"));
    auto *add = addProgKey(4, 4, QStringLiteral("+"), QStringLiteral("CalcOperator"));
    connect(add, &QPushButton::clicked, this,
            [this] { programOperation(QStringLiteral("+")); });

    auto *sign = addProgKey(5, 1, QStringLiteral("±"), QStringLiteral("CalcFunction"));
    connect(sign, &QPushButton::clicked, this, &CalculatorTool::programToggleSign);
    addDigit(5, 2, QStringLiteral("0"));
    auto *dot = addProgKey(5, 3, QStringLiteral("."), QStringLiteral("CalcKey"));
    dot->setEnabled(false);
    dot->setToolTip(QStringLiteral("程序员模式不支持小数"));
    auto *equals = addProgKey(5, 4, QStringLiteral("="), QStringLiteral("CalcEqual"));
    connect(equals, &QPushButton::clicked, this, &CalculatorTool::programEquals);

    programmerLayout->addLayout(progKeypad, 1);
    m_pages->addWidget(programmerPage);

    m_historyPanel = new QWidget(m_panel);
    m_historyPanel->setObjectName(QStringLiteral("CalcHistoryPanel"));
    m_historyPanel->setMinimumWidth(240);
    m_historyPanel->setMaximumWidth(300);
    m_historyPanel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    auto *historyLayout = new QVBoxLayout(m_historyPanel);
    historyLayout->setContentsMargins(12, 0, 0, 0);
    historyLayout->setSpacing(6);

    auto *historyHeader = new QHBoxLayout;
    historyHeader->setContentsMargins(0, 0, 0, 0);
    auto *historyTitle = new QLabel(QStringLiteral("历史"), m_historyPanel);
    historyTitle->setObjectName(QStringLiteral("CalcHistoryTitle"));
    auto *clearHistory = new QPushButton(QStringLiteral("清空"), m_historyPanel);
    clearHistory->setObjectName(QStringLiteral("CalcHistoryClear"));
    clearHistory->setCursor(Qt::PointingHandCursor);
    clearHistory->setFixedHeight(22);
    historyHeader->addWidget(historyTitle);
    historyHeader->addStretch(1);
    historyHeader->addWidget(clearHistory);
    historyLayout->addLayout(historyHeader);

    m_history = new QListWidget(m_historyPanel);
    m_history->setObjectName(QStringLiteral("CalcHistory"));
    m_history->setFrameShape(QFrame::NoFrame);
    m_history->setWordWrap(true);
    m_history->setFocusPolicy(Qt::NoFocus);
    historyLayout->addWidget(m_history, 1);
    body->addWidget(m_historyPanel, 0);

    panelLayout->addLayout(body, 1);

    connect(standardAction, &QAction::triggered, this,
            [this] { setMode(Mode::Standard); });
    connect(programmerAction, &QAction::triggered, this,
            [this] { setMode(Mode::Programmer); });
    connect(m_historyButton, &QPushButton::toggled, this, [this](bool checked) {
        m_historyVisible = checked;
        m_historyAutoHidden = false;
        m_historyUserOverride = true;
        updateResponsiveLayout();
    });
    connect(m_bitToggle, &QToolButton::toggled, this, [this](bool checked) {
        m_bitPanel->setVisible(checked);
    });
    connect(m_wordCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int index) {
                setProgrammerWordBits(m_wordCombo->itemData(index).toInt());
                setFocus(Qt::OtherFocusReason);
            });
    connect(clearHistory, &QPushButton::clicked, this, [this] {
        m_history->clear();
    });

    connect(m_expression, &QLineEdit::returnPressed, this, &CalculatorTool::evaluate);
    connect(m_history, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        if (!item)
            return;

        if (m_mode == Mode::Programmer) {
            bool ok = false;
            quint64 value = item->data(Qt::UserRole + 1).toULongLong(&ok);
            if (!ok) {
                const QString text = item->data(Qt::UserRole).toString();
                const qint64 parsed = text.toLongLong(&ok, 10);
                if (ok)
                    value = static_cast<quint64>(parsed);
            }
            if (!ok)
                return;

            int bits = item->data(Qt::UserRole + 2).toInt();
            if (bits <= 0)
                bits = m_progBits;
            {
                const QSignalBlocker blocker(m_wordCombo);
                const int index = m_wordCombo->findData(bits);
                if (index >= 0)
                    m_wordCombo->setCurrentIndex(index);
            }
            m_progBits = bits;
            m_progLastValue = maskBits(value, bits);
            m_progTokens.clear();
            m_progEntry.clear();
            clearProgramError();
            updateProgrammerUi();
            return;
        }

        const QString value = item->data(Qt::UserRole).toString();
        if (!value.isEmpty()) {
            m_expression->setText(value);
            m_result->setText(value);
            m_result->setProperty("error", false);
            repolish(m_result);
            fitValueFonts();
            m_expression->setFocus();
        }
    });

    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(escape, &QShortcut::activated, this, [this] {
        if (m_mode == Mode::Programmer)
            programClear();
        else
            clearAll();
    });

    m_pages->setCurrentIndex(0);
    m_historyPanel->setVisible(true);
    updateProgrammerUi();
    updateResponsiveLayout();
    m_expression->setFocus();
}

void CalculatorTool::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);

    if (width() > 0) {
        const int targetWidth = qBound(360, width() - 24, 1240);
        if (m_panel->width() != targetWidth)
            m_panel->setFixedWidth(targetWidth);
    }

    if (!m_historyUserOverride && width() > 0) {
        if (width() < 760 && m_historyVisible) {
            m_historyVisible = false;
            m_historyAutoHidden = true;
        } else if (width() >= 760 && m_historyAutoHidden && !m_historyVisible) {
            m_historyVisible = true;
            m_historyAutoHidden = false;
        }
    }

    updateResponsiveLayout();
    fitValueFonts();
}

void CalculatorTool::keyPressEvent(QKeyEvent *event)
{
    if (m_mode != Mode::Programmer) {
        QWidget::keyPressEvent(event);
        return;
    }

    const QString text = event->text();
    const int key = event->key();

    if (key == Qt::Key_Return || key == Qt::Key_Enter || text == QStringLiteral("=")) {
        programEquals();
        event->accept();
        return;
    }
    if (key == Qt::Key_Backspace) {
        programBackspace();
        event->accept();
        return;
    }
    if (key == Qt::Key_Escape || key == Qt::Key_Delete) {
        programClear();
        event->accept();
        return;
    }
    if (text == QStringLiteral("~")) {
        programNot();
        event->accept();
        return;
    }
    if (text == QStringLiteral("+") || text == QStringLiteral("-")
        || text == QStringLiteral("*") || text == QStringLiteral("/")
        || text == QStringLiteral("%") || text == QStringLiteral("&")
        || text == QStringLiteral("|") || text == QStringLiteral("^")) {
        programOperation(text);
        event->accept();
        return;
    }
    if (text == QStringLiteral("(") || text == QStringLiteral(")")) {
        programParen(text);
        event->accept();
        return;
    }
    if (!text.isEmpty()) {
        QChar character = text.at(0).toUpper();
        const int digit = digitValue(character);
        if (digit >= 0 && digit < int(m_progBase)) {
            programDigit(QString(character));
            event->accept();
            return;
        }
    }

    QWidget::keyPressEvent(event);
}

void CalculatorTool::setMode(Mode mode)
{
    m_mode = mode;
    m_pages->setCurrentIndex(mode == Mode::Standard ? 0 : 1);
    m_modeTitle->setText(mode == Mode::Standard ? QStringLiteral("标准")
                                               : QStringLiteral("程序员"));
    if (mode == Mode::Standard) {
        m_expression->setFocus();
        fitValueFonts();
    } else {
        updateProgrammerUi();
        setFocus(Qt::OtherFocusReason);
    }
    updateResponsiveLayout();
}

void CalculatorTool::updateResponsiveLayout()
{
    if (!m_historyPanel)
        return;

    m_historyPanel->setVisible(m_historyVisible);
    if (m_historyButton) {
        const QSignalBlocker blocker(m_historyButton);
        m_historyButton->setChecked(m_historyVisible);
    }
}

void CalculatorTool::fitValueFonts()
{
    fitLabelFont(m_progValue, 46, 16);
    fitLabelFont(m_result, 42, 18);
}

void CalculatorTool::setProgrammerBase(Base base)
{
    if (m_progError) {
        clearProgramError();
    }
    if (m_progBase == base) {
        updateProgrammerUi();
        return;
    }

    m_progLastValue = maskBits(programCurrentValue(), m_progBits);
    m_progBase = base;
    if (!m_progEntry.isEmpty())
        m_progEntry = programValueText(m_progLastValue, m_progBase);
    updateProgrammerUi();
}

void CalculatorTool::setProgrammerWordBits(int bits)
{
    if (bits != 8 && bits != 16 && bits != 32 && bits != 64)
        return;
    if (bits == m_progBits)
        return;

    const quint64 current = programCurrentValue();
    const bool hadEntry = !m_progEntry.isEmpty();
    m_progBits = bits;
    m_progLastValue = maskBits(current, bits);
    if (hadEntry)
        m_progEntry = programValueText(m_progLastValue, m_progBase);
    else
        m_progEntry.clear();

    for (CalculatorProgramToken &token : m_progTokens) {
        if (token.isNumber)
            token.value = maskBits(token.value, bits);
    }

    if (m_wordCombo) {
        const QSignalBlocker blocker(m_wordCombo);
        const int index = m_wordCombo->findData(bits);
        if (index >= 0)
            m_wordCombo->setCurrentIndex(index);
    }
    clearProgramError();
    updateProgrammerUi();
}

quint64 CalculatorTool::programCurrentValue() const
{
    if (!m_progEntry.isEmpty()) {
        quint64 value = 0;
        if (parseIntegerText(m_progEntry, int(m_progBase), m_progBits, &value))
            return value;
    }
    return maskBits(m_progLastValue, m_progBits);
}

QString CalculatorTool::programValueText(quint64 value, Base base) const
{
    return formatInteger(value, m_progBits, int(base));
}

QString CalculatorTool::programExpressionText() const
{
    QStringList parts;
    for (const CalculatorProgramToken &token : m_progTokens) {
        if (token.isNumber)
            parts.append(programValueText(token.value, m_progBase));
        else
            parts.append(token.symbol);
    }
    if (!m_progEntry.isEmpty())
        parts.append(m_progEntry);
    return parts.join(QLatin1Char(' '));
}

bool CalculatorTool::evaluateProgramExpression(quint64 *result, QString *error) const
{
    ProgramParser parser(m_progTokens, m_progBits);
    return parser.parse(result, error);
}

void CalculatorTool::setProgramError(const QString &text)
{
    m_progError = true;
    m_progErrorText = text;
    updateProgrammerUi();
}

void CalculatorTool::clearProgramError()
{
    m_progError = false;
    m_progErrorText.clear();
}

void CalculatorTool::updateProgrammerUi()
{
    if (!m_progValue || !m_progExpression)
        return;

    const quint64 current = programCurrentValue();
    m_progValue->setProperty("error", m_progError);
    repolish(m_progValue);

    if (m_progError) {
        m_progValue->setText(QStringLiteral("错误"));
        m_progExpression->setText(m_progErrorText);
    } else {
        m_progValue->setText(m_progEntry.isEmpty()
                                 ? programValueText(current, m_progBase)
                                 : m_progEntry);
        m_progExpression->setText(programExpressionText());
    }
    m_progExpression->setToolTip(m_progExpression->text());
    m_progValue->setToolTip(m_progValue->text());

    updateBaseRows();
    updateBitButtons();
    updateProgrammerKeyStates();
    fitValueFonts();
}

void CalculatorTool::updateBaseRows()
{
    const quint64 current = programCurrentValue();
    const int active = baseIndex(int(m_progBase));
    static const int bases[4] = {16, 10, 8, 2};

    for (int i = 0; i < 4; ++i) {
        if (!m_baseValues[i])
            continue;
        const QString text = formatInteger(current, m_progBits, bases[i]);
        m_baseValues[i]->setText(text);
        m_baseValues[i]->setToolTip(text);
        m_baseValues[i]->setProperty("active", i == active);
        repolish(m_baseValues[i]);

        if (m_baseRows[i]) {
            m_baseRows[i]->setProperty("active", i == active);
            repolish(m_baseRows[i]);
        }
    }
}

void CalculatorTool::updateBitButtons()
{
    const quint64 current = programCurrentValue();
    for (int i = 0; i < 64; ++i) {
        auto *button = m_bitButtons[i];
        if (!button)
            continue;
        const int bit = 63 - i;
        const bool enabled = bit < m_progBits;
        const bool on = enabled && ((current & (quint64(1) << bit)) != 0);
        button->setEnabled(enabled);
        button->setText(enabled ? (on ? QStringLiteral("1") : QStringLiteral("0"))
                                : QStringLiteral("·"));
        button->setProperty("on", on);
        button->setToolTip(enabled ? QStringLiteral("Bit %1").arg(bit)
                                   : QStringLiteral("Bit %1（当前字长不可用）").arg(bit));
        repolish(button);
    }
}

void CalculatorTool::updateProgrammerKeyStates()
{
    const int base = int(m_progBase);
    for (auto it = m_progDigitKeys.begin(); it != m_progDigitKeys.end(); ++it) {
        if (it.key().isEmpty())
            continue;
        const int digit = digitValue(it.key().at(0));
        it.value()->setEnabled(digit >= 0 && digit < base);
    }
}

bool CalculatorTool::commitProgramEntry()
{
    if (m_progEntry.isEmpty())
        return true;

    quint64 value = 0;
    if (!parseIntegerText(m_progEntry, int(m_progBase), m_progBits, &value)) {
        setProgramError(QStringLiteral("输入无效"));
        return false;
    }

    CalculatorProgramToken token;
    token.isNumber = true;
    token.value = value;
    m_progTokens.append(token);
    m_progLastValue = value;
    m_progEntry.clear();
    m_progEntryReplace = false;
    return true;
}

void CalculatorTool::clearProgramState()
{
    m_progTokens.clear();
    m_progEntry.clear();
    m_progLastValue = 0;
    m_progEntryReplace = false;
    clearProgramError();
}

void CalculatorTool::programDigit(const QString &digit)
{
    if (m_progError)
        clearProgramError();

    if (m_progEntryReplace) {
        m_progEntry.clear();
        m_progEntryReplace = false;
    }

    if (m_progEntry.isEmpty() && !m_progTokens.isEmpty()) {
        const CalculatorProgramToken &last = m_progTokens.last();
        if (last.isNumber || (!last.isNumber && last.symbol == QStringLiteral(")")))
            m_progTokens.clear();
    }

    if (m_progEntry == QStringLiteral("0"))
        m_progEntry.clear();
    if (m_progEntry == QStringLiteral("-0"))
        m_progEntry = QStringLiteral("-");
    m_progEntry.append(digit);

    quint64 value = 0;
    if (parseIntegerText(m_progEntry, int(m_progBase), m_progBits, &value))
        m_progLastValue = value;

    updateProgrammerUi();
}

void CalculatorTool::programOperation(const QString &op)
{
    if (m_progError)
        clearProgramError();

    if (!m_progEntry.isEmpty() && !commitProgramEntry())
        return;

    if (m_progTokens.isEmpty()) {
        CalculatorProgramToken seed;
        seed.isNumber = true;
        seed.value = maskBits(m_progLastValue, m_progBits);
        m_progTokens.append(seed);
    }

    if (!m_progTokens.isEmpty()) {
        CalculatorProgramToken &last = m_progTokens.last();
        if (!last.isNumber) {
            if (last.symbol == QStringLiteral(")")) {
                CalculatorProgramToken token;
                token.symbol = op;
                m_progTokens.append(token);
            } else if (last.symbol == QStringLiteral("(")) {
                if (op == QStringLiteral("-")) {
                    CalculatorProgramToken token;
                    token.symbol = op;
                    m_progTokens.append(token);
                }
            } else {
                last.symbol = op;
            }
        } else {
            CalculatorProgramToken token;
            token.symbol = op;
            m_progTokens.append(token);
        }
    }

    updateProgrammerUi();
}

void CalculatorTool::programParen(const QString &paren)
{
    if (m_progError)
        clearProgramError();

    if (paren == QStringLiteral("(")) {
        if (!m_progEntry.isEmpty() && !commitProgramEntry())
            return;
        if (!m_progTokens.isEmpty()) {
            const CalculatorProgramToken &last = m_progTokens.last();
            if (last.isNumber || (!last.isNumber && last.symbol == QStringLiteral(")"))) {
                CalculatorProgramToken multiply;
                multiply.symbol = QStringLiteral("*");
                m_progTokens.append(multiply);
            }
        }
        CalculatorProgramToken token;
        token.symbol = QStringLiteral("(");
        m_progTokens.append(token);
    } else {
        if (!m_progEntry.isEmpty() && !commitProgramEntry())
            return;

        int depth = 0;
        for (const CalculatorProgramToken &token : m_progTokens) {
            if (!token.isNumber) {
                if (token.symbol == QStringLiteral("("))
                    ++depth;
                else if (token.symbol == QStringLiteral(")"))
                    --depth;
            }
        }
        if (depth <= 0 || m_progTokens.isEmpty())
            return;

        const CalculatorProgramToken &last = m_progTokens.last();
        if (last.isNumber || (!last.isNumber && last.symbol == QStringLiteral(")"))) {
            CalculatorProgramToken token;
            token.symbol = QStringLiteral(")");
            m_progTokens.append(token);
        }
    }
    updateProgrammerUi();
}

void CalculatorTool::programEquals()
{
    if (m_progError) {
        clearProgramError();
        updateProgrammerUi();
        return;
    }

    if (!m_progEntry.isEmpty() && !commitProgramEntry())
        return;
    if (m_progTokens.isEmpty()) {
        updateProgrammerUi();
        return;
    }

    const CalculatorProgramToken &last = m_progTokens.last();
    if (!last.isNumber && last.symbol != QStringLiteral(")")) {
        setProgramError(QStringLiteral("表达式不完整"));
        return;
    }

    const QString expression = programExpressionText();
    quint64 result = 0;
    QString error;
    if (!evaluateProgramExpression(&result, &error)) {
        setProgramError(error);
        return;
    }

    m_progLastValue = maskBits(result, m_progBits);
    m_progEntry.clear();
    m_progEntryReplace = false;
    m_progTokens.clear();
    clearProgramError();
    updateProgrammerUi();

    const QString line = expression + QStringLiteral(" = ")
        + programValueText(m_progLastValue, m_progBase);
    auto *item = new QListWidgetItem(line, m_history);
    item->setData(Qt::UserRole,
                  QString::number(signedBits(m_progLastValue, m_progBits)));
    item->setData(Qt::UserRole + 1, QVariant::fromValue<qulonglong>(m_progLastValue));
    item->setData(Qt::UserRole + 2, m_progBits);
    item->setToolTip(line);
    m_history->scrollToBottom();
    while (m_history->count() > 60)
        delete m_history->takeItem(0);
}

void CalculatorTool::programClear()
{
    clearProgramState();
    updateProgrammerUi();
}

void CalculatorTool::programBackspace()
{
    if (m_progError)
        clearProgramError();

    if (!m_progEntry.isEmpty()) {
        m_progEntry.chop(1);
        m_progEntryReplace = false;
        if (m_progEntry == QStringLiteral("-"))
            m_progEntry.clear();
        updateProgrammerUi();
        return;
    }

    if (!m_progTokens.isEmpty()) {
        m_progTokens.removeLast();
        if (!m_progTokens.isEmpty() && m_progTokens.last().isNumber)
            m_progLastValue = m_progTokens.last().value;
        updateProgrammerUi();
    }
}

void CalculatorTool::programToggleSign()
{
    if (m_progError)
        clearProgramError();

    quint64 value = programCurrentValue();
    value = maskBits(quint64(0) - value, m_progBits);
    m_progLastValue = value;
    if (!m_progTokens.isEmpty()) {
        const CalculatorProgramToken &last = m_progTokens.last();
        if (last.isNumber || (!last.isNumber && last.symbol == QStringLiteral(")")))
            m_progTokens.clear();
    }
    m_progEntry = programValueText(value, m_progBase);
    m_progEntryReplace = true;
    updateProgrammerUi();
}

void CalculatorTool::programNot()
{
    if (m_progError)
        clearProgramError();

    quint64 value = maskBits(~programCurrentValue(), m_progBits);
    m_progLastValue = value;
    if (!m_progTokens.isEmpty()) {
        const CalculatorProgramToken &last = m_progTokens.last();
        if (last.isNumber || (!last.isNumber && last.symbol == QStringLiteral(")")))
            m_progTokens.clear();
    }
    m_progEntry = programValueText(value, m_progBase);
    m_progEntryReplace = true;
    updateProgrammerUi();
}

void CalculatorTool::programToggleBit(int bit)
{
    if (bit < 0 || bit >= m_progBits)
        return;
    if (m_progError)
        clearProgramError();

    quint64 value = programCurrentValue();
    value = maskBits(value ^ (quint64(1) << bit), m_progBits);
    m_progLastValue = value;
    if (!m_progTokens.isEmpty()) {
        const CalculatorProgramToken &last = m_progTokens.last();
        if (last.isNumber || (!last.isNumber && last.symbol == QStringLiteral(")")))
            m_progTokens.clear();
    }
    m_progEntry = programValueText(value, m_progBase);
    m_progEntryReplace = true;
    updateProgrammerUi();
}

void CalculatorTool::appendToken(const QString &token)
{
    m_expression->insert(token);
    m_expression->setFocus();
}

void CalculatorTool::evaluate()
{
    QString expression = m_expression->text().trimmed();
    if (expression.isEmpty())
        return;

    expression.replace(QStringLiteral("×"), QStringLiteral("*"));
    expression.replace(QStringLiteral("÷"), QStringLiteral("/"));
    expression.replace(QStringLiteral("−"), QStringLiteral("-"));

    bool ok = false;
    ExpressionParser parser(expression);
    const double value = parser.parse(&ok);

    if (!ok) {
        m_result->setText(QStringLiteral("错误"));
        m_result->setProperty("error", true);
        repolish(m_result);
        return;
    }

    const QString result = formatNumber(value);
    m_result->setProperty("error", false);
    repolish(m_result);
    m_result->setText(result);
    fitValueFonts();

    addHistory(QStringLiteral("%1 = %2").arg(m_expression->text().trimmed(), result),
               result);
}

void CalculatorTool::addHistory(const QString &line, const QString &decimalResult)
{
    if (!m_history)
        return;
    auto *item = new QListWidgetItem(line, m_history);
    item->setData(Qt::UserRole, decimalResult);
    item->setToolTip(line);
    m_history->scrollToBottom();
    while (m_history->count() > 60)
        delete m_history->takeItem(0);
}

void CalculatorTool::clearAll()
{
    m_expression->clear();
    m_result->setText(QStringLiteral("0"));
    m_result->setProperty("error", false);
    repolish(m_result);
    m_expression->setFocus();
}

void CalculatorTool::backspace()
{
    m_expression->backspace();
    m_expression->setFocus();
}

void CalculatorTool::toggleSign()
{
    QString text = m_expression->text();
    if (text.startsWith(QLatin1Char('-')))
        text.remove(0, 1);
    else if (!text.isEmpty())
        text.prepend(QLatin1Char('-'));
    m_expression->setText(text);
    m_expression->setFocus();
}

ToolInfo makeCalculatorTool()
{
    ToolInfo info;
    info.id = QStringLiteral("calc");
    info.name = QStringLiteral("计算器");
    info.description = QStringLiteral("标准 / 程序员模式、进制转换、位运算、历史记录");
    info.category = QStringLiteral("效率");
    info.badge = QStringLiteral("=");
    info.icon = QStringLiteral("calculator");
    info.scrollable = false;
    info.create = [](QWidget *parent) -> QWidget * { return new CalculatorTool(parent); };
    return info;
}
