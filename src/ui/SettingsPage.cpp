#include "ui/SettingsPage.h"

#include "core/AutoStart.h"
#include "ui/RoundedComboBox.h"
#include "ui/Shortcuts.h"

#include <QAbstractButton>
#include <QComboBox>
#include <QFocusEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyCombination>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QVariantAnimation>

#include <utility>

namespace {

class ToggleSwitch : public QAbstractButton {
public:
    explicit ToggleSwitch(QWidget *parent = nullptr)
        : QAbstractButton(parent)
    {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setFixedSize(44, 24);
        setAccessibleName(QStringLiteral("开机时自动启动"));
        setToolTip(QStringLiteral("登录 Windows 后自动启动 mTools"));

        m_animation = new QVariantAnimation(this);
        m_animation->setDuration(140);
        m_animation->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_animation, &QVariantAnimation::valueChanged, this,
                [this](const QVariant &value) {
                    m_position = value.toDouble();
                    update();
                });
        connect(this, &QAbstractButton::toggled, this, [this](bool checked) {
            m_animation->stop();
            m_animation->setStartValue(m_position);
            m_animation->setEndValue(checked ? 1.0 : 0.0);
            m_animation->start();
        });
    }

    void setCheckedImmediately(bool checked)
    {
        m_animation->stop();
        {
            const QSignalBlocker blocker(this);
            QAbstractButton::setChecked(checked);
        }
        m_position = checked ? 1.0 : 0.0;
        update();
    }

protected:
    void focusInEvent(QFocusEvent *event) override
    {
        m_keyboardFocus = event->reason() == Qt::TabFocusReason
            || event->reason() == Qt::BacktabFocusReason
            || event->reason() == Qt::ShortcutFocusReason;
        update();
        QAbstractButton::focusInEvent(event);
    }

    void focusOutEvent(QFocusEvent *event) override
    {
        m_keyboardFocus = false;
        update();
        QAbstractButton::focusOutEvent(event);
    }

    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const auto mix = [](const QColor &from, const QColor &to, qreal t) {
            return QColor(qRound(from.red() + (to.red() - from.red()) * t),
                          qRound(from.green() + (to.green() - from.green()) * t),
                          qRound(from.blue() + (to.blue() - from.blue()) * t),
                          qRound(from.alpha() + (to.alpha() - from.alpha()) * t));
        };

        const QRectF track = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const QColor offTrack(44, 50, 54);
        const QColor onTrack(69, 124, 190);
        painter.setPen(Qt::NoPen);
        painter.setBrush(isEnabled() ? mix(offTrack, onTrack, m_position)
                                     : QColor(35, 40, 43));
        painter.drawRoundedRect(track, track.height() / 2.0, track.height() / 2.0);

        const qreal knobSize = 18.0;
        const qreal knobX = 3.0 + m_position * (width() - knobSize - 6.0);
        painter.setBrush(isEnabled() ? QColor(241, 246, 243)
                                     : QColor(107, 116, 112));
        painter.drawEllipse(QRectF(knobX, 3.0, knobSize, knobSize));

        if (hasFocus() && m_keyboardFocus) {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(QColor(138, 180, 248, 200), 1.0));
            const QRectF ring = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
            painter.drawRoundedRect(ring, ring.height() / 2.0, ring.height() / 2.0);
        }
    }

private:
    QVariantAnimation *m_animation = nullptr;
    qreal m_position = 0.0;
    bool m_keyboardFocus = false;
};

} // namespace

SettingsPage::SettingsPage(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("SettingsPage"));

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(28, 24, 28, 24);
    outer->setSpacing(6);

    auto *title = new QLabel(QStringLiteral("设置"), this);
    title->setObjectName(QStringLiteral("SettingsTitle"));
    outer->addWidget(title);

    auto *subtitle = new QLabel(QStringLiteral("窗口、启动与交互"), this);
    subtitle->setObjectName(QStringLiteral("SettingsSubtitle"));
    outer->addWidget(subtitle);
    outer->addSpacing(14);

    auto *windowCard = new QFrame(this);
    windowCard->setObjectName(QStringLiteral("SettingsCard"));
    windowCard->setAttribute(Qt::WA_StyledBackground, true);
    auto *windowLayout = new QVBoxLayout(windowCard);
    windowLayout->setContentsMargins(18, 16, 18, 16);
    windowLayout->setSpacing(10);

    auto *windowSection = new QLabel(QStringLiteral("窗口"), windowCard);
    windowSection->setObjectName(QStringLiteral("SettingsSection"));
    windowLayout->addWidget(windowSection);

    auto *windowRow = new QHBoxLayout;
    windowRow->setContentsMargins(0, 2, 0, 0);
    windowRow->setSpacing(16);
    auto *windowLabel = new QLabel(QStringLiteral("关闭主窗口时"), windowCard);
    windowLabel->setObjectName(QStringLiteral("SettingsLabel"));
    windowRow->addWidget(windowLabel);
    windowRow->addStretch(1);

    m_closeAction = new RoundedComboBox(windowCard);
    m_closeAction->addItem(QStringLiteral("最小化到系统托盘"));
    m_closeAction->addItem(QStringLiteral("退出程序"));
    m_closeAction->setMinimumWidth(250);
    m_closeAction->setFixedHeight(32);

    const bool toTray = QSettings()
                            .value(QStringLiteral("window/closeAction"),
                                   QStringLiteral("tray"))
                            .toString()
        != QStringLiteral("close");
    m_closeAction->setCurrentIndex(toTray ? 0 : 1);
    windowRow->addWidget(m_closeAction);
    windowLayout->addLayout(windowRow);

    auto *windowNote = new QLabel(
        QStringLiteral("点击主窗口右上角 X 时执行。选择会自动保存。"), windowCard);
    windowNote->setObjectName(QStringLiteral("SettingsNote"));
    windowNote->setWordWrap(true);
    windowLayout->addWidget(windowNote);

    outer->addWidget(windowCard);
    outer->addSpacing(12);

    auto *startupCard = new QFrame(this);
    startupCard->setObjectName(QStringLiteral("SettingsCard"));
    startupCard->setAttribute(Qt::WA_StyledBackground, true);
    auto *startupLayout = new QVBoxLayout(startupCard);
    startupLayout->setContentsMargins(18, 16, 18, 16);
    startupLayout->setSpacing(10);

    auto *startupSection = new QLabel(QStringLiteral("启动"), startupCard);
    startupSection->setObjectName(QStringLiteral("SettingsSection"));
    startupLayout->addWidget(startupSection);

    auto *startupRow = new QHBoxLayout;
    startupRow->setContentsMargins(0, 2, 0, 0);
    startupRow->setSpacing(16);
    auto *startupLabel = new QLabel(QStringLiteral("开机时自动启动"), startupCard);
    startupLabel->setObjectName(QStringLiteral("SettingsLabel"));
    startupRow->addWidget(startupLabel);
    startupRow->addStretch(1);

    auto *autoStart = new ToggleSwitch(startupCard);
    autoStart->setObjectName(QStringLiteral("SettingsAutoStartToggle"));
    autoStart->setCheckedImmediately(AutoStart::isEnabled());
    autoStart->setEnabled(AutoStart::isSupported());
    startupRow->addWidget(autoStart);

    startupLayout->addLayout(startupRow);

    auto *startupNote = new QLabel(
        QStringLiteral("登录 Windows 后自动启动 mTools。此选项写入当前用户的启动项，"
                       "不需要管理员权限。"),
        startupCard);
    startupNote->setObjectName(QStringLiteral("SettingsNote"));
    startupNote->setWordWrap(true);
    startupLayout->addWidget(startupNote);

    m_autoStartError = new QLabel(startupCard);
    m_autoStartError->setObjectName(QStringLiteral("SettingsError"));
    m_autoStartError->setWordWrap(true);
    m_autoStartError->hide();
    startupLayout->addWidget(m_autoStartError);

    outer->addWidget(startupCard);
    outer->addSpacing(12);

    auto *shortcutCard = new QFrame(this);
    shortcutCard->setObjectName(QStringLiteral("SettingsCard"));
    shortcutCard->setAttribute(Qt::WA_StyledBackground, true);
    auto *shortcutLayout = new QVBoxLayout(shortcutCard);
    shortcutLayout->setContentsMargins(18, 16, 18, 16);
    shortcutLayout->setSpacing(10);

    auto *shortcutSection = new QLabel(QStringLiteral("快捷键"), shortcutCard);
    shortcutSection->setObjectName(QStringLiteral("SettingsSection"));
    shortcutLayout->addWidget(shortcutSection);

    auto addShortcutRow = [shortcutCard, shortcutLayout](const QString &labelText) {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 2, 0, 0);
        row->setSpacing(16);
        auto *label = new QLabel(labelText, shortcutCard);
        label->setObjectName(QStringLiteral("SettingsLabel"));
        row->addWidget(label);
        row->addStretch(1);

        auto *edit = new QKeySequenceEdit(shortcutCard);
        edit->setObjectName(QStringLiteral("SettingsShortcutEdit"));
        edit->setMaximumSequenceLength(1);
        edit->setMinimumWidth(190);
        edit->setFixedHeight(32);
        edit->setToolTip(QStringLiteral("点击后按下组合键"));
        row->addWidget(edit);
        shortcutLayout->addLayout(row);
        return edit;
    };

    m_showShortcut = addShortcutRow(QStringLiteral("显示主窗口"));
    m_clipboardShortcut = addShortcutRow(QStringLiteral("打开剪贴板"));
    m_terminalShortcut = addShortcutRow(QStringLiteral("打开终端"));

    QSettings shortcutSettings;
    m_savedShow = QKeySequence(
        shortcutSettings
            .value(QString::fromLatin1(Shortcuts::kShowMainKey),
                   QString::fromLatin1(Shortcuts::kShowMainDefault))
            .toString());
    m_savedClipboard = QKeySequence(
        shortcutSettings
            .value(QString::fromLatin1(Shortcuts::kClipboardKey),
                   QString::fromLatin1(Shortcuts::kClipboardDefault))
            .toString());
    m_savedTerminal = QKeySequence(
        shortcutSettings
            .value(QString::fromLatin1(Shortcuts::kTerminalKey),
                   QString::fromLatin1(Shortcuts::kTerminalDefault))
            .toString());
    if (m_savedShow.isEmpty())
        m_savedShow = QKeySequence(QString::fromLatin1(Shortcuts::kShowMainDefault));
    if (m_savedClipboard.isEmpty()) {
        m_savedClipboard =
            QKeySequence(QString::fromLatin1(Shortcuts::kClipboardDefault));
    }
    if (m_savedTerminal.isEmpty())
        m_savedTerminal = QKeySequence(QString::fromLatin1(Shortcuts::kTerminalDefault));
    m_showShortcut->setKeySequence(m_savedShow);
    m_clipboardShortcut->setKeySequence(m_savedClipboard);
    m_terminalShortcut->setKeySequence(m_savedTerminal);

    auto *shortcutNote = new QLabel(
        QStringLiteral("点击输入框后按下组合键；三个快捷键在程序运行期间全局生效，"
                       "且至少包含 Ctrl、Alt 或 Win。默认 Alt+W 主窗口、Alt+Q 剪贴板、"
                       "Alt+E 终端，都在左手区域，适合单手操作。"),
        shortcutCard);
    shortcutNote->setObjectName(QStringLiteral("SettingsNote"));
    shortcutNote->setWordWrap(true);

    auto *shortcutFooter = new QHBoxLayout;
    shortcutFooter->setContentsMargins(0, 0, 0, 0);
    shortcutFooter->setSpacing(8);
    shortcutFooter->addWidget(shortcutNote, 1);

    auto *reset = new QPushButton(QStringLiteral("恢复默认"), shortcutCard);
    reset->setObjectName(QStringLiteral("ToolButton"));
    reset->setCursor(Qt::PointingHandCursor);
    reset->setFixedHeight(26);
    shortcutFooter->addWidget(reset);
    shortcutLayout->addLayout(shortcutFooter);

    m_shortcutError = new QLabel(shortcutCard);
    m_shortcutError->setObjectName(QStringLiteral("SettingsError"));
    m_shortcutError->setWordWrap(true);
    m_shortcutError->hide();
    shortcutLayout->addWidget(m_shortcutError);

    outer->addWidget(shortcutCard);
    outer->addStretch(1);

    connect(m_closeAction, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int index) {
                const bool useTray = index == 0;
                QSettings().setValue(QStringLiteral("window/closeAction"),
                                     useTray ? QStringLiteral("tray")
                                             : QStringLiteral("close"));
                emit closeActionChanged(useTray);
            });
    connect(autoStart, &QAbstractButton::toggled, this,
            [this, autoStart](bool enabled) {
                QString errorMessage;
                if (AutoStart::setEnabled(enabled, &errorMessage)) {
                    m_autoStartError->hide();
                    return;
                }

                autoStart->setCheckedImmediately(!enabled);
                m_autoStartError->setText(
                    errorMessage.isEmpty()
                        ? QStringLiteral("无法修改开机自启设置。")
                        : errorMessage);
                m_autoStartError->show();
            });
    connect(m_showShortcut, &QKeySequenceEdit::editingFinished, this,
            &SettingsPage::applyShortcuts);
    connect(m_clipboardShortcut, &QKeySequenceEdit::editingFinished, this,
            &SettingsPage::applyShortcuts);
    connect(m_terminalShortcut, &QKeySequenceEdit::editingFinished, this,
            &SettingsPage::applyShortcuts);
    connect(reset, &QPushButton::clicked, this, &SettingsPage::resetShortcuts);
}

void SettingsPage::setShortcutApplier(
    std::function<bool(const QKeySequence &, const QKeySequence &)> applier)
{
    m_shortcutApplier = std::move(applier);
}

void SettingsPage::setTerminalShortcutApplier(
    std::function<bool(const QKeySequence &)> applier)
{
    m_terminalShortcutApplier = std::move(applier);
}

void SettingsPage::applyShortcuts()
{
    const QKeySequence showMain = m_showShortcut->keySequence();
    const QKeySequence clipboardPopup = m_clipboardShortcut->keySequence();
    const QKeySequence terminal = m_terminalShortcut->keySequence();

    const auto fail = [this](const QString &message) {
        m_shortcutError->setText(message);
        m_shortcutError->show();
        const QSignalBlocker blockShow(m_showShortcut);
        const QSignalBlocker blockClipboard(m_clipboardShortcut);
        const QSignalBlocker blockTerminal(m_terminalShortcut);
        m_showShortcut->setKeySequence(m_savedShow);
        m_clipboardShortcut->setKeySequence(m_savedClipboard);
        m_terminalShortcut->setKeySequence(m_savedTerminal);
    };

    const auto hasModifier = [](const QKeySequence &sequence) {
        if (sequence.isEmpty() || sequence.count() != 1)
            return false;
        const Qt::KeyboardModifiers modifiers = sequence[0].keyboardModifiers();
        return modifiers.testFlag(Qt::ControlModifier)
            || modifiers.testFlag(Qt::AltModifier)
            || modifiers.testFlag(Qt::MetaModifier);
    };

    if (showMain.isEmpty() || clipboardPopup.isEmpty() || terminal.isEmpty()) {
        fail(QStringLiteral("三个快捷键都不能为空。"));
        return;
    }
    if (showMain == clipboardPopup || showMain == terminal
        || clipboardPopup == terminal) {
        fail(QStringLiteral("快捷键不能重复。"));
        return;
    }
    if (!hasModifier(showMain) || !hasModifier(clipboardPopup)
        || !hasModifier(terminal)) {
        fail(QStringLiteral("快捷键至少需要包含 Ctrl、Alt 或 Win。"));
        return;
    }
    if (terminal == QKeySequence(QStringLiteral("Ctrl+K"))) {
        fail(QStringLiteral("Ctrl+K 已用于命令面板。"));
        return;
    }
    if (m_terminalShortcutApplier && !m_terminalShortcutApplier(terminal)) {
        fail(QStringLiteral("该终端快捷键与应用内其他操作冲突。"));
        return;
    }
    if (m_shortcutApplier && !m_shortcutApplier(showMain, clipboardPopup)) {
        if (m_terminalShortcutApplier)
            m_terminalShortcutApplier(m_savedTerminal);
        fail(QStringLiteral("快捷键已被其他程序占用，或系统无法注册。"));
        return;
    }

    QSettings settings;
    settings.setValue(QString::fromLatin1(Shortcuts::kShowMainKey),
                      showMain.toString(QKeySequence::PortableText));
    settings.setValue(QString::fromLatin1(Shortcuts::kClipboardKey),
                      clipboardPopup.toString(QKeySequence::PortableText));
    settings.setValue(QString::fromLatin1(Shortcuts::kTerminalKey),
                      terminal.toString(QKeySequence::PortableText));
    m_savedShow = showMain;
    m_savedClipboard = clipboardPopup;
    m_savedTerminal = terminal;
    m_shortcutError->hide();
}

void SettingsPage::resetShortcuts()
{
    const QKeySequence showMain(
        QString::fromLatin1(Shortcuts::kShowMainDefault));
    const QKeySequence clipboardPopup(
        QString::fromLatin1(Shortcuts::kClipboardDefault));
    const QKeySequence terminal(
        QString::fromLatin1(Shortcuts::kTerminalDefault));

    const QSignalBlocker blockShow(m_showShortcut);
    const QSignalBlocker blockClipboard(m_clipboardShortcut);
    const QSignalBlocker blockTerminal(m_terminalShortcut);
    m_showShortcut->setKeySequence(showMain);
    m_clipboardShortcut->setKeySequence(clipboardPopup);
    m_terminalShortcut->setKeySequence(terminal);
    applyShortcuts();
}
