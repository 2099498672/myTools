#include "ui/SettingsPage.h"

#include "ui/RoundedComboBox.h"
#include "ui/Shortcuts.h"

#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyCombination>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <utility>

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

    auto *subtitle = new QLabel(QStringLiteral("窗口与交互"), this);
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
    m_clipboardShortcut = addShortcutRow(QStringLiteral("剪贴板快速选择"));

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
    if (m_savedShow.isEmpty())
        m_savedShow = QKeySequence(QString::fromLatin1(Shortcuts::kShowMainDefault));
    if (m_savedClipboard.isEmpty()) {
        m_savedClipboard =
            QKeySequence(QString::fromLatin1(Shortcuts::kClipboardDefault));
    }
    m_showShortcut->setKeySequence(m_savedShow);
    m_clipboardShortcut->setKeySequence(m_savedClipboard);

    auto *shortcutNote = new QLabel(
        QStringLiteral("点击输入框后按下组合键，至少包含 Ctrl、Alt 或 Win。"), shortcutCard);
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
    connect(m_showShortcut, &QKeySequenceEdit::editingFinished, this,
            &SettingsPage::applyShortcuts);
    connect(m_clipboardShortcut, &QKeySequenceEdit::editingFinished, this,
            &SettingsPage::applyShortcuts);
    connect(reset, &QPushButton::clicked, this, &SettingsPage::resetShortcuts);
}

void SettingsPage::setShortcutApplier(
    std::function<bool(const QKeySequence &, const QKeySequence &)> applier)
{
    m_shortcutApplier = std::move(applier);
}

void SettingsPage::applyShortcuts()
{
    const QKeySequence showMain = m_showShortcut->keySequence();
    const QKeySequence clipboardPopup = m_clipboardShortcut->keySequence();

    const auto fail = [this](const QString &message) {
        m_shortcutError->setText(message);
        m_shortcutError->show();
        const QSignalBlocker blockShow(m_showShortcut);
        const QSignalBlocker blockClipboard(m_clipboardShortcut);
        m_showShortcut->setKeySequence(m_savedShow);
        m_clipboardShortcut->setKeySequence(m_savedClipboard);
    };

    const auto hasModifier = [](const QKeySequence &sequence) {
        if (sequence.isEmpty() || sequence.count() != 1)
            return false;
        const Qt::KeyboardModifiers modifiers = sequence[0].keyboardModifiers();
        return modifiers.testFlag(Qt::ControlModifier)
            || modifiers.testFlag(Qt::AltModifier)
            || modifiers.testFlag(Qt::MetaModifier);
    };

    if (showMain.isEmpty() || clipboardPopup.isEmpty()) {
        fail(QStringLiteral("两个快捷键都不能为空。"));
        return;
    }
    if (showMain == clipboardPopup) {
        fail(QStringLiteral("两个快捷键不能相同。"));
        return;
    }
    if (!hasModifier(showMain) || !hasModifier(clipboardPopup)) {
        fail(QStringLiteral("快捷键至少需要包含 Ctrl、Alt 或 Win。"));
        return;
    }
    if (m_shortcutApplier && !m_shortcutApplier(showMain, clipboardPopup)) {
        fail(QStringLiteral("快捷键已被其他程序占用，或系统无法注册。"));
        return;
    }

    QSettings settings;
    settings.setValue(QString::fromLatin1(Shortcuts::kShowMainKey),
                      showMain.toString(QKeySequence::PortableText));
    settings.setValue(QString::fromLatin1(Shortcuts::kClipboardKey),
                      clipboardPopup.toString(QKeySequence::PortableText));
    m_savedShow = showMain;
    m_savedClipboard = clipboardPopup;
    m_shortcutError->hide();
}

void SettingsPage::resetShortcuts()
{
    const QKeySequence showMain(
        QString::fromLatin1(Shortcuts::kShowMainDefault));
    const QKeySequence clipboardPopup(
        QString::fromLatin1(Shortcuts::kClipboardDefault));

    const QSignalBlocker blockShow(m_showShortcut);
    const QSignalBlocker blockClipboard(m_clipboardShortcut);
    m_showShortcut->setKeySequence(showMain);
    m_clipboardShortcut->setKeySequence(clipboardPopup);
    applyShortcuts();
}
