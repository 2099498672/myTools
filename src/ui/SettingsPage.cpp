#include "ui/SettingsPage.h"

#include "core/AutoStart.h"
#include "core/PdfHistory.h"
#include "ui/RoundedComboBox.h"
#include "ui/Shortcuts.h"

#include <QAbstractButton>
#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFocusEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyCombination>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <QVector>

#include <algorithm>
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

    auto *historyCard = new QFrame(this);
    historyCard->setObjectName(QStringLiteral("SettingsCard"));
    historyCard->setAttribute(Qt::WA_StyledBackground, true);
    auto *historyLayout = new QVBoxLayout(historyCard);
    historyLayout->setContentsMargins(18, 16, 18, 16);
    historyLayout->setSpacing(10);

    auto *historySection = new QLabel(QStringLiteral("文件历史"), historyCard);
    historySection->setObjectName(QStringLiteral("SettingsSection"));
    historyLayout->addWidget(historySection);

    auto *historyRow = new QHBoxLayout;
    historyRow->setContentsMargins(0, 2, 0, 0);
    historyRow->setSpacing(16);
    auto *historyLabel = new QLabel(QStringLiteral("PDF 最近打开记录上限"), historyCard);
    historyLabel->setObjectName(QStringLiteral("SettingsLabel"));
    historyRow->addWidget(historyLabel);
    historyRow->addStretch(1);

    m_pdfHistoryLimit = new QSpinBox(historyCard);
    m_pdfHistoryLimit->setRange(1, 10000);
    m_pdfHistoryLimit->setValue(PdfHistory::limit());
    m_pdfHistoryLimit->setSuffix(QStringLiteral(" 条"));
    m_pdfHistoryLimit->setFixedWidth(140);
    m_pdfHistoryLimit->setFixedHeight(32);
    historyRow->addWidget(m_pdfHistoryLimit);
    historyLayout->addLayout(historyRow);

    auto *historyNote = new QLabel(
        QStringLiteral("只记录 PDF 文件路径，默认 1000 条，同一个文件不会重复。"
                       "文件不存在时会提示并自动移除记录。"),
        historyCard);
    historyNote->setObjectName(QStringLiteral("SettingsNote"));
    historyNote->setWordWrap(true);
    historyLayout->addWidget(historyNote);

    connect(m_pdfHistoryLimit, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [](int value) { PdfHistory::setLimit(value); });

    outer->addWidget(historyCard);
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
    outer->addSpacing(12);

    auto *recordCard = new QFrame(this);
    recordCard->setObjectName(QStringLiteral("SettingsCard"));
    recordCard->setAttribute(Qt::WA_StyledBackground, true);
    auto *recordLayout = new QVBoxLayout(recordCard);
    recordLayout->setContentsMargins(18, 16, 18, 16);
    recordLayout->setSpacing(8);

    auto *recordSection = new QLabel(QStringLiteral("会话记录"), recordCard);
    recordSection->setObjectName(QStringLiteral("SettingsSection"));
    recordLayout->addWidget(recordSection);

    auto addDirRow = [this, recordCard, recordLayout](SessionRecorder::Kind kind,
                                                       const QString &name) {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 2, 0, 0);
        row->setSpacing(8);
        auto *kindLabel = new QLabel(name, recordCard);
        kindLabel->setObjectName(QStringLiteral("SettingsLabel"));
        kindLabel->setFixedWidth(54);
        row->addWidget(kindLabel);

        auto *path = new QLabel(recordCard);
        path->setObjectName(QStringLiteral("SettingsPath"));
        path->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        path->setTextInteractionFlags(Qt::TextSelectableByMouse);
        row->addWidget(path, 1);
        m_recordDirs[int(kind)] = path;

        auto *change = new QPushButton(QStringLiteral("更改"), recordCard);
        change->setObjectName(QStringLiteral("ToolButton"));
        change->setCursor(Qt::PointingHandCursor);
        change->setFixedHeight(26);
        row->addWidget(change);
        auto *openDir = new QPushButton(QStringLiteral("打开"), recordCard);
        openDir->setObjectName(QStringLiteral("ToolButton"));
        openDir->setCursor(Qt::PointingHandCursor);
        openDir->setFixedHeight(26);
        row->addWidget(openDir);
        recordLayout->addLayout(row);

        connect(change, &QPushButton::clicked, this,
                [this, kind] { chooseRecordingDirectory(kind); });
        connect(openDir, &QPushButton::clicked, this, [kind] {
            const QString dir = SessionRecorder::directory(kind);
            QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
        });
    };
    addDirRow(SessionRecorder::Kind::Serial, QStringLiteral("串口"));
    addDirRow(SessionRecorder::Kind::Terminal, QStringLiteral("终端"));
    addDirRow(SessionRecorder::Kind::SSH, QStringLiteral("SSH"));

    m_recordList = new QListWidget(recordCard);
    m_recordList->setObjectName(QStringLiteral("RecordList"));
    m_recordList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_recordList->setTextElideMode(Qt::ElideMiddle);
    m_recordList->setWordWrap(false);
    m_recordList->setMinimumHeight(150);
    m_recordList->setMaximumHeight(220);
    recordLayout->addWidget(m_recordList);

    auto *recordButtons = new QHBoxLayout;
    recordButtons->setContentsMargins(0, 0, 0, 0);
    recordButtons->setSpacing(8);
    auto makeRecordButton = [recordCard](const QString &text) {
        auto *button = new QPushButton(text, recordCard);
        button->setObjectName(QStringLiteral("ToolButton"));
        button->setCursor(Qt::PointingHandCursor);
        button->setFixedHeight(26);
        return button;
    };
    m_openRecord = makeRecordButton(QStringLiteral("打开"));
    m_copyRecord = makeRecordButton(QStringLiteral("复制文件"));
    m_deleteRecord = makeRecordButton(QStringLiteral("删除"));
    recordButtons->addWidget(m_openRecord);
    recordButtons->addWidget(m_copyRecord);
    recordButtons->addWidget(m_deleteRecord);
    recordButtons->addStretch(1);
    auto *refreshRecord = makeRecordButton(QStringLiteral("刷新"));
    recordButtons->addWidget(refreshRecord);
    recordLayout->addLayout(recordButtons);

    auto *recordNote = new QLabel(
        QStringLiteral("勾选串口 / 终端 / SSH 工具栏中的“记录到文件”开始记录。"
                       "文件按开始时间命名，可同时记录多个会话。"),
        recordCard);
    recordNote->setObjectName(QStringLiteral("SettingsNote"));
    recordNote->setWordWrap(true);
    recordLayout->addWidget(recordNote);

    connect(m_openRecord, &QPushButton::clicked, this,
            &SettingsPage::openSelectedRecording);
    connect(m_copyRecord, &QPushButton::clicked, this,
            &SettingsPage::copySelectedRecording);
    connect(m_deleteRecord, &QPushButton::clicked, this,
            &SettingsPage::deleteSelectedRecording);
    connect(refreshRecord, &QPushButton::clicked, this,
            &SettingsPage::refreshRecordings);
    connect(m_recordList, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem *) { openSelectedRecording(); });
    connect(m_recordList, &QListWidget::currentRowChanged, this,
            [this](int) { updateRecordButtons(); });

    updateRecordingPaths();
    refreshRecordings();
    outer->addWidget(recordCard);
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

void SettingsPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    updateRecordingPaths();
    refreshRecordings();
}

void SettingsPage::updateRecordingPaths()
{
    for (int i = 0; i < 3; ++i) {
        if (!m_recordDirs[i])
            continue;
        const QString path = QDir::toNativeSeparators(
            SessionRecorder::directory(static_cast<SessionRecorder::Kind>(i)));
        m_recordDirs[i]->setText(path);
        m_recordDirs[i]->setToolTip(path);
    }
}

void SettingsPage::updateRecordButtons()
{
    const bool hasSelection = !selectedRecordingPath().isEmpty();
    if (m_openRecord)
        m_openRecord->setEnabled(hasSelection);
    if (m_copyRecord)
        m_copyRecord->setEnabled(hasSelection);
    if (m_deleteRecord)
        m_deleteRecord->setEnabled(hasSelection);
}

QString SettingsPage::selectedRecordingPath() const
{
    if (!m_recordList || !m_recordList->currentItem())
        return {};
    return m_recordList->currentItem()->data(Qt::UserRole).toString();
}

void SettingsPage::refreshRecordings()
{
    if (!m_recordList)
        return;

    struct Entry {
        QFileInfo info;
        SessionRecorder::Kind kind;
    };
    QVector<Entry> entries;
    for (int i = 0; i < 3; ++i) {
        const auto kind = static_cast<SessionRecorder::Kind>(i);
        const QString directory = SessionRecorder::directory(kind);
        QDir dir(directory);
        if (!dir.exists())
            continue;
        const QString prefix = SessionRecorder::prefix(kind) + QLatin1Char('_');
        const QFileInfoList files =
            dir.entryInfoList({QStringLiteral("*.log"), QStringLiteral("*.txt")},
                              QDir::Files, QDir::Time);
        for (const QFileInfo &info : files) {
            if (info.fileName().startsWith(prefix))
                entries.append({info, kind});
        }
    }
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        return a.info.lastModified() > b.info.lastModified();
    });

    m_recordList->clear();
    for (const Entry &entry : entries) {
        const qint64 size = entry.info.size();
        QString sizeText;
        if (size < 1024)
            sizeText = QStringLiteral("%1 B").arg(size);
        else if (size < 1024 * 1024)
            sizeText = QStringLiteral("%1 KB").arg(size / 1024.0, 0, 'f', 1);
        else
            sizeText = QStringLiteral("%1 MB").arg(size / (1024.0 * 1024.0), 0, 'f', 1);
        const QString when =
            entry.info.lastModified().toString(QStringLiteral("MM-dd HH:mm"));
        auto *item = new QListWidgetItem(
            QStringLiteral("%1    %2    %3")
                .arg(entry.info.fileName(), sizeText, when));
        item->setData(Qt::UserRole, entry.info.absoluteFilePath());
        item->setToolTip(
            QStringLiteral("%1\n%2\n大小：%3\n修改时间：%4")
                .arg(SessionRecorder::prefix(entry.kind),
                     QDir::toNativeSeparators(entry.info.absoluteFilePath()),
                     sizeText,
                     entry.info.lastModified().toString(
                         QStringLiteral("yyyy-MM-dd HH:mm:ss"))));
        m_recordList->addItem(item);
    }
    if (entries.isEmpty()) {
        auto *empty = new QListWidgetItem(QStringLiteral("暂无会话记录"));
        empty->setFlags(Qt::NoItemFlags);
        empty->setForeground(QColor(QStringLiteral("#6f7975")));
        m_recordList->addItem(empty);
    } else {
        m_recordList->setCurrentRow(0);
    }
    updateRecordButtons();
}

void SettingsPage::chooseRecordingDirectory(SessionRecorder::Kind kind)
{
    QString start = SessionRecorder::directory(kind);
    if (!QDir(start).exists())
        start = QDir::homePath();
    const QString directory = QFileDialog::getExistingDirectory(
        this, QStringLiteral("选择记录文件目录"), start);
    if (directory.isEmpty())
        return;
    QSettings().setValue(SessionRecorder::settingKey(kind),
                         QDir::cleanPath(directory));
    updateRecordingPaths();
    refreshRecordings();
}

void SettingsPage::openSelectedRecording()
{
    const QString path = selectedRecordingPath();
    if (!path.isEmpty())
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void SettingsPage::copySelectedRecording()
{
    const QString path = selectedRecordingPath();
    if (path.isEmpty())
        return;

    auto *mime = new QMimeData;
    mime->setUrls({QUrl::fromLocalFile(path)});
    QApplication::clipboard()->setMimeData(mime);

    if (m_copyRecord) {
        m_copyRecord->setText(QStringLiteral("已复制"));
        m_copyRecord->setToolTip(QStringLiteral("文件已复制到剪贴板，可在资源管理器中粘贴"));
        QTimer::singleShot(1400, m_copyRecord, [button = m_copyRecord] {
            button->setText(QStringLiteral("复制文件"));
            button->setToolTip(QString());
        });
    }
}

void SettingsPage::deleteSelectedRecording()
{
    const QString path = selectedRecordingPath();
    if (path.isEmpty())
        return;
    const auto answer = QMessageBox::question(
        this, QStringLiteral("删除记录"),
        QStringLiteral("确定删除这条记录吗？\n%1").arg(QDir::toNativeSeparators(path)),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;
    if (!QFile::remove(path)) {
        QMessageBox::warning(
            this, QStringLiteral("删除失败"),
            QStringLiteral("文件可能正在被记录，或没有删除权限。\n%1").arg(path));
        return;
    }
    refreshRecordings();
}
