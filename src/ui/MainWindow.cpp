#include "ui/MainWindow.h"

#include "core/ToolRegistry.h"
#include "tools/PdfTool.h"
#include "ui/ActivityBar.h"
#include "ui/DetachedWindow.h"
#include "ui/HomePage.h"
#include "ui/IconFactory.h"
#include "ui/SettingsPage.h"
#include "ui/Shortcuts.h"
#include "ui/StatusBar.h"
#include "ui/TitleBar.h"
#include "ui/WorkspaceView.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QCursor>
#include <QDialog>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadialGradient>
#include <QResizeEvent>
#include <QKeyCombination>
#include <QRegion>
#include <QScreen>
#include <QSettings>
#include <QShortcut>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <windowsx.h>
#  include <dwmapi.h>
#endif

namespace {

#ifdef Q_OS_WIN
constexpr int kHotkeyShowMain = 0x4D54;
constexpr int kHotkeyClipboard = 0x4D55;
constexpr int kHotkeyTerminal = 0x4D56;

#ifndef MOD_NOREPEAT
#  define MOD_NOREPEAT 0x4000
#endif

bool toNativeHotkey(const QKeySequence &sequence, UINT &modifiers, UINT &virtualKey)
{
    if (sequence.isEmpty() || sequence.count() != 1)
        return false;

    const QKeyCombination combination = sequence[0];
    const Qt::KeyboardModifiers qtModifiers = combination.keyboardModifiers();
    if (!(qtModifiers & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)))
        return false;

    modifiers = 0;
    if (qtModifiers & Qt::ControlModifier)
        modifiers |= MOD_CONTROL;
    if (qtModifiers & Qt::AltModifier)
        modifiers |= MOD_ALT;
    if (qtModifiers & Qt::ShiftModifier)
        modifiers |= MOD_SHIFT;
    if (qtModifiers & Qt::MetaModifier)
        modifiers |= MOD_WIN;

    const Qt::Key key = combination.key();
    virtualKey = 0;
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        virtualKey = UINT('A' + (key - Qt::Key_A));
    else if (key >= Qt::Key_0 && key <= Qt::Key_9)
        virtualKey = UINT('0' + (key - Qt::Key_0));
    else if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
        virtualKey = UINT(VK_F1 + (key - Qt::Key_F1));

    if (virtualKey == 0) {
        switch (key) {
        case Qt::Key_Space: virtualKey = VK_SPACE; break;
        case Qt::Key_Tab: virtualKey = VK_TAB; break;
        case Qt::Key_Backspace: virtualKey = VK_BACK; break;
        case Qt::Key_Return:
        case Qt::Key_Enter: virtualKey = VK_RETURN; break;
        case Qt::Key_Escape: virtualKey = VK_ESCAPE; break;
        case Qt::Key_Insert: virtualKey = VK_INSERT; break;
        case Qt::Key_Delete: virtualKey = VK_DELETE; break;
        case Qt::Key_Home: virtualKey = VK_HOME; break;
        case Qt::Key_End: virtualKey = VK_END; break;
        case Qt::Key_PageUp: virtualKey = VK_PRIOR; break;
        case Qt::Key_PageDown: virtualKey = VK_NEXT; break;
        case Qt::Key_Left: virtualKey = VK_LEFT; break;
        case Qt::Key_Right: virtualKey = VK_RIGHT; break;
        case Qt::Key_Up: virtualKey = VK_UP; break;
        case Qt::Key_Down: virtualKey = VK_DOWN; break;
        case Qt::Key_Print: virtualKey = VK_SNAPSHOT; break;
        case Qt::Key_Pause: virtualKey = VK_PAUSE; break;
        case Qt::Key_Minus: virtualKey = VK_OEM_MINUS; break;
        case Qt::Key_Equal: virtualKey = VK_OEM_PLUS; break;
        case Qt::Key_Comma: virtualKey = VK_OEM_COMMA; break;
        case Qt::Key_Period: virtualKey = VK_OEM_PERIOD; break;
        case Qt::Key_Slash: virtualKey = VK_OEM_2; break;
        case Qt::Key_Semicolon: virtualKey = VK_OEM_1; break;
        case Qt::Key_Apostrophe: virtualKey = VK_OEM_7; break;
        case Qt::Key_BracketLeft: virtualKey = VK_OEM_4; break;
        case Qt::Key_Backslash: virtualKey = VK_OEM_5; break;
        case Qt::Key_BracketRight: virtualKey = VK_OEM_6; break;
        case Qt::Key_QuoteLeft: virtualKey = VK_OEM_3; break;
        default: break;
        }
    }

    return virtualKey != 0;
}
#endif

DetachedWindow *findDetachedToolWindow(const QString &toolId)
{
    if (auto *active = qobject_cast<DetachedWindow *>(QApplication::activeWindow())) {
        if (active->hasTool(toolId))
            return active;
    }

    const QWidgetList windows = QApplication::topLevelWidgets();
    for (QWidget *widget : windows) {
        auto *window = qobject_cast<DetachedWindow *>(widget);
        if (window && window->hasTool(toolId))
            return window;
    }
    return nullptr;
}

class RootWidget : public QWidget {
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        painter.fillRect(rect(), QColor(QStringLiteral("#0b0d0f")));

        QRadialGradient green(QPointF(width() * 0.08, -60.0), width() * 0.8);
        green.setColorAt(0.0, QColor(138, 180, 248, 14));
        green.setColorAt(1.0, QColor(138, 180, 248, 0));
        painter.fillRect(rect(), green);

        QRadialGradient blue(QPointF(width() * 0.98, -80.0), width() * 0.6);
        blue.setColorAt(0.0, QColor(127, 178, 240, 13));
        blue.setColorAt(1.0, QColor(127, 178, 240, 0));
        painter.fillRect(rect(), blue);

        QPainterPath frame;
        const qreal radius = window() && window()->isMaximized() ? 0.0 : 14.5;
        frame.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5),
                             radius, radius);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(255, 255, 255, 32), 1.0));
        painter.drawPath(frame);
    }
};

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setProperty("mtoolsWindow", true);
    QApplication::setQuitOnLastWindowClosed(false);
    setWindowTitle(QStringLiteral("mTools — 桌面工具合集"));
    setMinimumSize(1100, 700);
    resize(1360, 860);
    setAcceptDrops(true);

    auto *root = new RootWidget(this);
    root->setObjectName(QStringLiteral("Root"));
    root->setAttribute(Qt::WA_StyledBackground, true);

    auto *rootLayout = new QVBoxLayout(root);
    rootLayout->setContentsMargins(2, 2, 2, 2);
    rootLayout->setSpacing(0);

    m_titleBar = new TitleBar(root);
    rootLayout->addWidget(m_titleBar);

    auto *body = new QWidget(root);
    auto *bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);

    m_activity = new ActivityBar(body);
    bodyLayout->addWidget(m_activity);

    auto *workspacePage = new QWidget(body);
    workspacePage->setObjectName(QStringLiteral("WorkspacePage"));
    auto *workspaceLayout = new QVBoxLayout(workspacePage);
    workspaceLayout->setContentsMargins(8, 8, 8, 8);
    workspaceLayout->setSpacing(0);

    m_workspace = new WorkspaceView(workspacePage);
    m_workspace->setHomeFactory([this] { return createHomePage(); });
    workspaceLayout->addWidget(m_workspace, 1);
    bodyLayout->addWidget(workspacePage, 1);
    rootLayout->addWidget(body, 1);

    m_status = new StatusBar(root);
    m_status->setPath(QStringLiteral("D:\\work\\mytool"));
    rootLayout->addWidget(m_status);

    setCentralWidget(root);

    qApp->installEventFilter(this);

    m_workspace->openHome(ensureHomePage());
    m_activity->setActive(QStringLiteral("home"));

    connect(m_workspace, &WorkspaceView::activeToolChanged, this,
            &MainWindow::handleActiveToolChanged);
    connect(m_workspace, &WorkspaceView::empty, this, [this] {
        // Closing the last pane is allowed: leave the workspace empty instead
        // of immediately reopening the home tab. The activity bar / Ctrl+K can
        // still open a new home or tool.
        m_activity->setActive(QString());
        m_status->showMessage(QString());
    });

    connect(m_titleBar, &TitleBar::commandPaletteRequested, this,
            &MainWindow::openCommandPalette);
    connect(m_titleBar, &TitleBar::minimizeRequested, this, &QWidget::showMinimized);
    connect(m_titleBar, &TitleBar::maximizeRequested, this, &MainWindow::toggleMaximize);
    connect(m_titleBar, &TitleBar::closeRequested, this, &QWidget::close);
    connect(m_activity, &ActivityBar::actionTriggered, this, &MainWindow::handleActivity);

    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        m_tray = new QSystemTrayIcon(QApplication::windowIcon(), this);
        m_tray->setToolTip(QStringLiteral("mTools"));
        m_trayMenu = new QMenu(this);

        QAction *showAction = m_trayMenu->addAction(QStringLiteral("显示主窗口"));
        connect(showAction, &QAction::triggered, this, &MainWindow::restoreFromTray);
        QAction *settingsAction = m_trayMenu->addAction(QStringLiteral("设置…"));
        connect(settingsAction, &QAction::triggered, this, [this] {
            restoreFromTray();
            openSettingsTab();
        });
        m_trayMenu->addSeparator();
        QAction *quitAction = m_trayMenu->addAction(QStringLiteral("退出 mTools"));
        connect(quitAction, &QAction::triggered, this, [this] {
            m_forceQuit = true;
            qApp->quit();
        });

        m_tray->setContextMenu(m_trayMenu);
        connect(m_tray, &QSystemTrayIcon::activated, this,
                [this](QSystemTrayIcon::ActivationReason reason) {
                    if (reason == QSystemTrayIcon::Trigger
                        || reason == QSystemTrayIcon::DoubleClick) {
                        restoreFromTray();
                    }
                });
    }
    m_titleBar->setCloseActionHint(closeToSystemTray());

    auto *paletteShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+K")), this);
    connect(paletteShortcut, &QShortcut::activated, this, [this] {
        if (m_workspace && m_workspace->isHomeActive()) {
            if (Pane *pane = m_workspace->activePane()) {
                if (auto *home = qobject_cast<HomePage *>(pane->currentView())) {
                    home->focusSearch();
                    return;
                }
            }
        }
        openCommandPalette();
    });

    applyWindowStyle();
    applyWindowRegion();
    m_titleBar->setMaximized(false);

    QSettings hotkeySettings;
    // Migrate the old three-modifier defaults to compact left-hand combinations,
    // without touching shortcuts the user has customised.
    if (!hotkeySettings.value(QString::fromLatin1(Shortcuts::kCompactDefaultsKey), false)
             .toBool()) {
        const auto migrate = [&hotkeySettings](const char *key, const char *legacy,
                                                const char *current) {
            const QString value =
                hotkeySettings.value(QString::fromLatin1(key)).toString();
            if (value.isEmpty() || value == QString::fromLatin1(legacy))
                hotkeySettings.setValue(QString::fromLatin1(key),
                                        QString::fromLatin1(current));
        };
        migrate(Shortcuts::kShowMainKey, Shortcuts::kShowMainLegacyDefault,
                Shortcuts::kShowMainDefault);
        migrate(Shortcuts::kClipboardKey, Shortcuts::kClipboardLegacyDefault,
                Shortcuts::kClipboardDefault);
        hotkeySettings.setValue(QString::fromLatin1(Shortcuts::kCompactDefaultsKey), true);
    }

    // The requested mapping swaps the previous main/clipboard defaults and moves
    // the terminal shortcut to Alt+E. Only migrate the known old compact values;
    // preserve any custom combination the user has already chosen.
    if (!hotkeySettings.value(QString::fromLatin1(Shortcuts::kUserMappingV2Key), false)
             .toBool()) {
        const QString showValue =
            hotkeySettings.value(QString::fromLatin1(Shortcuts::kShowMainKey)).toString();
        const QString clipboardValue =
            hotkeySettings.value(QString::fromLatin1(Shortcuts::kClipboardKey)).toString();
        const QString terminalValue =
            hotkeySettings.value(QString::fromLatin1(Shortcuts::kTerminalKey)).toString();

        if (showValue == QString::fromLatin1(Shortcuts::kShowMainCompactDefault)
            && clipboardValue
                   == QString::fromLatin1(Shortcuts::kClipboardCompactDefault)) {
            hotkeySettings.setValue(QString::fromLatin1(Shortcuts::kShowMainKey),
                                    QString::fromLatin1(Shortcuts::kShowMainDefault));
            hotkeySettings.setValue(QString::fromLatin1(Shortcuts::kClipboardKey),
                                    QString::fromLatin1(Shortcuts::kClipboardDefault));
        }
        if (terminalValue.isEmpty()
            || terminalValue == QString::fromLatin1(Shortcuts::kTerminalCompactDefault)) {
            hotkeySettings.setValue(QString::fromLatin1(Shortcuts::kTerminalKey),
                                    QString::fromLatin1(Shortcuts::kTerminalDefault));
        }
        hotkeySettings.setValue(QString::fromLatin1(Shortcuts::kUserMappingV2Key), true);
    }

    const QKeySequence showMain(
        hotkeySettings.value(QString::fromLatin1(Shortcuts::kShowMainKey),
                             QString::fromLatin1(Shortcuts::kShowMainDefault))
            .toString());
    const QKeySequence clipboardPopup(
        hotkeySettings.value(QString::fromLatin1(Shortcuts::kClipboardKey),
                             QString::fromLatin1(Shortcuts::kClipboardDefault))
            .toString());
    if (!applyHotkeys(showMain, clipboardPopup)) {
        const QKeySequence defaultShow(
            QString::fromLatin1(Shortcuts::kShowMainDefault));
        const QKeySequence defaultClipboard(
            QString::fromLatin1(Shortcuts::kClipboardDefault));
        if (applyHotkeys(defaultShow, defaultClipboard)) {
            // Keep the saved state in sync with the shortcuts actually active.
            hotkeySettings.setValue(QString::fromLatin1(Shortcuts::kShowMainKey),
                                    defaultShow.toString(QKeySequence::PortableText));
            hotkeySettings.setValue(QString::fromLatin1(Shortcuts::kClipboardKey),
                                    defaultClipboard.toString(QKeySequence::PortableText));
        }
    }

    const QKeySequence defaultTerminal(
        QString::fromLatin1(Shortcuts::kTerminalDefault));
    QKeySequence terminalSequence(
        hotkeySettings.value(QString::fromLatin1(Shortcuts::kTerminalKey),
                             QString::fromLatin1(Shortcuts::kTerminalDefault))
            .toString());
    if (terminalSequence.isEmpty())
        terminalSequence = defaultTerminal;
    if (!applyTerminalShortcut(terminalSequence)) {
        if (applyTerminalShortcut(defaultTerminal)) {
            hotkeySettings.setValue(QString::fromLatin1(Shortcuts::kTerminalKey),
                                    defaultTerminal.toString(QKeySequence::PortableText));
        }
    }
}

MainWindow::~MainWindow()
{
    qApp->removeEventFilter(this);
#ifdef Q_OS_WIN
    if (m_hotkeysRegistered) {
        UnregisterHotKey(reinterpret_cast<HWND>(winId()), kHotkeyShowMain);
        UnregisterHotKey(reinterpret_cast<HWND>(winId()), kHotkeyClipboard);
        m_hotkeysRegistered = false;
    }
    if (m_terminalHotkeyRegistered) {
        UnregisterHotKey(reinterpret_cast<HWND>(winId()), kHotkeyTerminal);
        m_terminalHotkeyRegistered = false;
    }
#endif
}

HomePage *MainWindow::ensureHomePage()
{
    return m_home ? m_home.data() : createHomePage();
}

HomePage *MainWindow::createHomePage()
{
    auto *home = new HomePage;
    connect(home, &HomePage::toolActivated, this, &MainWindow::openTool);
    connect(home, &HomePage::commandPaletteRequested, this,
            &MainWindow::openCommandPalette);
    m_homePages.append(home);
    if (!m_home)
        m_home = home;
    return home;
}

void MainWindow::openNewHomeTab()
{
    HomePage *home = createHomePage();
    m_workspace->openNewHomeTab(home);
    m_activity->setActive(QStringLiteral("home"));
    m_status->showMessage(QString());
}

void MainWindow::openTool(const QString &id)
{
    if (!ToolRegistry::instance().find(id))
        return;

    m_workspace->openTool(id);
    for (const QPointer<HomePage> &home : m_homePages) {
        if (home)
            home->noteToolOpened(id);
    }
}

void MainWindow::goHome()
{
    if (m_workspace->activateHome()) {
        m_activity->setActive(QStringLiteral("home"));
        m_status->showMessage(QString());
        return;
    }

    m_workspace->openHome(ensureHomePage());
    m_activity->setActive(QStringLiteral("home"));
    m_status->showMessage(QString());
}

void MainWindow::handleActiveToolChanged(const QString &toolId)
{
    if (toolId.isEmpty()) {
        m_activity->setActive(QString());
        return;
    }

    if (toolId == QStringLiteral("home")) {
        m_activity->setActive(QStringLiteral("home"));
        m_status->showMessage(QString());
        return;
    }

    const QStringList activityTools = {
        QStringLiteral("explorer"), QStringLiteral("terminal"), QStringLiteral("ssh"),
        QStringLiteral("serial"), QStringLiteral("browser"), QStringLiteral("calc"),
        QStringLiteral("clipboard"), QStringLiteral("settings"),
    };
    m_activity->setActive(activityTools.contains(toolId) ? toolId : QString());
}

void MainWindow::handleActivity(const QString &id)
{
    if (id == QStringLiteral("home")) {
        // Reuse the detached home page when the workspace is empty so closing
        // and reopening the last tab does not accumulate hidden pages.
        if (m_workspace->isEmpty())
            m_workspace->openHome(ensureHomePage());
        else
            openNewHomeTab();
        m_activity->setActive(QStringLiteral("home"));
        m_status->showMessage(QString());
        return;
    }
    if (id == QStringLiteral("command")) {
        openCommandPalette();
        return;
    }
    if (id == QStringLiteral("settings")) {
        openSettingsTab();
        return;
    }
    if (ToolRegistry::instance().find(id)) {
        openTool(id);
        return;
    }

    m_status->showMessage(QStringLiteral("该工具正在开发中"));
}

void MainWindow::toggleMaximize()
{
    if (isMaximized())
        showNormal();
    else
        showMaximized();
}

bool MainWindow::closeToSystemTray() const
{
    return QSettings().value(QStringLiteral("window/closeAction"),
                             QStringLiteral("tray")).toString()
        != QStringLiteral("close");
}

void MainWindow::minimizeToTray()
{
    if (!m_tray) {
        showMinimized();
        return;
    }

    hide();
    m_tray->show();
    if (!m_trayHintShown) {
        m_trayHintShown = true;
        m_tray->showMessage(QStringLiteral("mTools"),
                            QStringLiteral("已最小化到系统托盘，双击图标恢复。"),
                            QSystemTrayIcon::Information, 2500);
    }
}

void MainWindow::restoreFromTray()
{
    if (m_tray)
        m_tray->hide();
    if (isMinimized())
        showNormal();
    else
        show();
    raise();
    activateWindow();
}

void MainWindow::openPdfFile(const QString &path)
{
    if (!m_workspace || path.isEmpty())
        return;

    if (!m_workspace->activateTool(QStringLiteral("pdf")))
        m_workspace->openTool(QStringLiteral("pdf"));

    restoreFromTray();

    if (Pane *pane = m_workspace->activePane()) {
        if (auto *pdf = pane->findChild<PdfTool *>()) {
            pdf->openPdf(path);
            pdf->setFocus();
        }
    }
}

void MainWindow::showTerminalTab()
{
    const QString toolId = QStringLiteral("terminal");

    if (m_workspace->activateTool(toolId)) {
        restoreFromTray();
        if (Pane *pane = m_workspace->activePane())
            pane->focusCurrentView();
        QTimer::singleShot(0, this, [this, toolId] {
            if (!m_workspace->activateTool(toolId))
                return;
            if (Pane *pane = m_workspace->activePane())
                pane->focusCurrentView();
        });
        return;
    }

    if (DetachedWindow *detached = findDetachedToolWindow(toolId)) {
        if (detached->isMinimized())
            detached->showNormal();
        else
            detached->show();
        detached->raise();
        detached->activateWindow();
        if (detached->activateTool(toolId))
            detached->focusCurrentView();
        QTimer::singleShot(150, detached, [detached, toolId] {
            if (detached->activateTool(toolId))
                detached->focusCurrentView();
        });
        return;
    }

    restoreFromTray();
    openTool(toolId);
}

void MainWindow::showClipboardTab()
{
    const QString toolId = QStringLiteral("clipboard");

    // Main workspace first.
    if (m_workspace->activateTool(toolId)) {
        restoreFromTray();
        if (Pane *pane = m_workspace->activePane())
            pane->focusCurrentView();
        QTimer::singleShot(0, this, [this, toolId] {
            if (!m_workspace->activateTool(toolId))
                return;
            if (Pane *pane = m_workspace->activePane())
                pane->focusCurrentView();
        });
        return;
    }

    // Otherwise focus the existing detached clipboard instead of creating a
    // duplicate view in the main window.
    if (DetachedWindow *detached = findDetachedToolWindow(toolId)) {
        if (detached->isMinimized())
            detached->showNormal();
        else
            detached->show();
        detached->raise();
        detached->activateWindow();
        if (detached->activateTool(toolId))
            detached->focusCurrentView();
        // Window activation on Windows can finish after activateWindow()
        // returns; focus again once the activation has settled.
        QTimer::singleShot(150, detached, [detached, toolId] {
            if (detached->activateTool(toolId))
                detached->focusCurrentView();
        });
        return;
    }

    // Nothing open yet: create the tab in the main window.
    restoreFromTray();
    openTool(toolId);
}

bool MainWindow::applyHotkeys(const QKeySequence &showMain,
                              const QKeySequence &clipboardPopup)
{
#ifdef Q_OS_WIN
    UINT showModifiers = 0;
    UINT showKey = 0;
    UINT clipboardModifiers = 0;
    UINT clipboardKey = 0;
    if (!toNativeHotkey(showMain, showModifiers, showKey)
        || !toNativeHotkey(clipboardPopup, clipboardModifiers, clipboardKey)
        || showMain == clipboardPopup) {
        return false;
    }

    HWND hwnd = reinterpret_cast<HWND>(winId());
    const QKeySequence oldShow = m_showHotkey;
    const QKeySequence oldClipboard = m_clipboardHotkey;

    if (m_hotkeysRegistered) {
        UnregisterHotKey(hwnd, kHotkeyShowMain);
        UnregisterHotKey(hwnd, kHotkeyClipboard);
        m_hotkeysRegistered = false;
    }

    const bool showOk = RegisterHotKey(hwnd, kHotkeyShowMain,
                                       showModifiers | MOD_NOREPEAT, showKey);
    const bool clipboardOk = RegisterHotKey(hwnd, kHotkeyClipboard,
                                            clipboardModifiers | MOD_NOREPEAT,
                                            clipboardKey);
    if (!showOk || !clipboardOk) {
        if (showOk)
            UnregisterHotKey(hwnd, kHotkeyShowMain);
        if (clipboardOk)
            UnregisterHotKey(hwnd, kHotkeyClipboard);

        UINT oldShowModifiers = 0;
        UINT oldShowKey = 0;
        UINT oldClipboardModifiers = 0;
        UINT oldClipboardKey = 0;
        if (toNativeHotkey(oldShow, oldShowModifiers, oldShowKey)
            && toNativeHotkey(oldClipboard, oldClipboardModifiers, oldClipboardKey)) {
            const bool oldShowOk = RegisterHotKey(
                hwnd, kHotkeyShowMain, oldShowModifiers | MOD_NOREPEAT, oldShowKey);
            const bool oldClipboardOk = RegisterHotKey(
                hwnd, kHotkeyClipboard, oldClipboardModifiers | MOD_NOREPEAT,
                oldClipboardKey);
            m_hotkeysRegistered = oldShowOk && oldClipboardOk;
            if (!oldShowOk)
                UnregisterHotKey(hwnd, kHotkeyShowMain);
            if (!oldClipboardOk)
                UnregisterHotKey(hwnd, kHotkeyClipboard);
        }
        return false;
    }

    m_showHotkey = showMain;
    m_clipboardHotkey = clipboardPopup;
    m_hotkeysRegistered = true;
    return true;
#else
    m_showHotkey = showMain;
    m_clipboardHotkey = clipboardPopup;
    m_hotkeysRegistered = true;
    return true;
#endif
}

bool MainWindow::applyTerminalShortcut(const QKeySequence &sequence)
{
    if (sequence.isEmpty() || sequence.count() != 1)
        return false;

    const Qt::KeyboardModifiers modifiers = sequence[0].keyboardModifiers();
    if (!(modifiers & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)))
        return false;

    // The command palette is the one app-level shortcut that is too central to
    // let the terminal shortcut shadow it.
    if (sequence == QKeySequence(QStringLiteral("Ctrl+K")))
        return false;
    if (sequence == m_showHotkey || sequence == m_clipboardHotkey)
        return false;

#ifdef Q_OS_WIN
    UINT nativeModifiers = 0;
    UINT nativeKey = 0;
    if (!toNativeHotkey(sequence, nativeModifiers, nativeKey))
        return false;

    HWND hwnd = reinterpret_cast<HWND>(winId());
    const QKeySequence oldSequence = m_terminalHotkey;
    if (m_terminalHotkeyRegistered) {
        UnregisterHotKey(hwnd, kHotkeyTerminal);
        m_terminalHotkeyRegistered = false;
    }

    if (!RegisterHotKey(hwnd, kHotkeyTerminal, nativeModifiers | MOD_NOREPEAT,
                        nativeKey)) {
        UINT oldModifiers = 0;
        UINT oldKey = 0;
        if (toNativeHotkey(oldSequence, oldModifiers, oldKey)) {
            m_terminalHotkeyRegistered = RegisterHotKey(
                hwnd, kHotkeyTerminal, oldModifiers | MOD_NOREPEAT, oldKey);
        }
        return false;
    }

    m_terminalHotkey = sequence;
    m_terminalHotkeyRegistered = true;
#else
    m_terminalHotkey = sequence;
    m_terminalHotkeyRegistered = true;
#endif

    if (m_activity) {
        m_activity->setItemTip(
            QStringLiteral("terminal"),
            QStringLiteral("终端 (%1)").arg(sequence.toString(QKeySequence::NativeText)));
    }
    return true;
}

void MainWindow::openSettingsTab()
{
    if (m_workspace->activateTool(QStringLiteral("settings"))) {
        m_activity->setActive(QStringLiteral("settings"));
        return;
    }

    auto *page = new SettingsPage;
    page->setShortcutApplier(
        [this](const QKeySequence &showMain, const QKeySequence &clipboardPopup) {
            return applyHotkeys(showMain, clipboardPopup);
        });
    page->setTerminalShortcutApplier(
        [this](const QKeySequence &sequence) { return applyTerminalShortcut(sequence); });
    connect(page, &SettingsPage::closeActionChanged, this, [this](bool toTray) {
        if (m_titleBar)
            m_titleBar->setCloseActionHint(toTray);
        if (!toTray && m_tray)
            m_tray->hide();
    });
    m_workspace->openWidgetTool(QStringLiteral("settings"), QStringLiteral("设置"),
                                QStringLiteral("sliders"), page, true);
    m_activity->setActive(QStringLiteral("settings"));
}

void MainWindow::openCommandPalette()
{
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("CommandPalette"));
    dialog.setWindowFlags(Qt::Popup | Qt::FramelessWindowHint
                          | Qt::NoDropShadowWindowHint);
    dialog.setAttribute(Qt::WA_TranslucentBackground, true);

    auto *outer = new QVBoxLayout(&dialog);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto *panel = new QFrame(&dialog);
    panel->setObjectName(QStringLiteral("PalettePanel"));
    panel->setAttribute(Qt::WA_StyledBackground, true);
    outer->addWidget(panel);

    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *edit = new QLineEdit(panel);
    edit->setObjectName(QStringLiteral("PaletteInput"));
    edit->setPlaceholderText(QStringLiteral("搜索工具或命令…"));
    edit->setFixedHeight(52);
    layout->addWidget(edit);

    auto *list = new QListWidget(panel);
    list->setObjectName(QStringLiteral("PaletteList"));
    list->setFocusPolicy(Qt::NoFocus);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    layout->addWidget(list, 1);

    auto *homeItem = new QListWidgetItem(
        IconFactory::icon(QStringLiteral("grid"), QColor(QStringLiteral("#8B948F")), 14),
        QStringLiteral("回到工具主页"), list);
    homeItem->setData(Qt::UserRole, QStringLiteral("home"));
    homeItem->setToolTip(QStringLiteral("切回全部工具标签页"));
    for (const ToolInfo &info : ToolRegistry::instance().tools()) {
        auto *item = new QListWidgetItem(
            IconFactory::icon(info.icon.isEmpty() ? QStringLiteral("file") : info.icon,
                              QColor(QStringLiteral("#8B948F")), 14),
            info.name, list);
        item->setData(Qt::UserRole, info.id);
        item->setToolTip(info.description);
    }
    list->setIconSize(QSize(14, 14));
    list->setCurrentRow(0);
    list->setMouseTracking(true);
    list->viewport()->setMouseTracking(true);
    connect(list, &QListWidget::itemEntered, &dialog, [list](QListWidgetItem *item) {
        if (item)
            list->setCurrentItem(item);
    });

    auto moveSelection = [list](int delta) {
        const int count = list->count();
        if (count == 0)
            return;
        int row = list->currentRow();
        for (int step = 0; step < count; ++step) {
            row = (row + delta + count) % count;
            if (!list->item(row)->isHidden()) {
                list->setCurrentRow(row);
                break;
            }
        }
    };

    auto *up = new QShortcut(QKeySequence(Qt::Key_Up), &dialog);
    auto *down = new QShortcut(QKeySequence(Qt::Key_Down), &dialog);
    connect(up, &QShortcut::activated, &dialog, [moveSelection] { moveSelection(-1); });
    connect(down, &QShortcut::activated, &dialog, [moveSelection] { moveSelection(1); });

    auto activate = [this, &dialog, list] {
        QListWidgetItem *item = list->currentItem();
        if (!item)
            return;
        const QString id = item->data(Qt::UserRole).toString();
        dialog.accept();
        if (id == QStringLiteral("home"))
            goHome();
        else
            openTool(id);
    };

    connect(edit, &QLineEdit::textChanged, &dialog, [list](const QString &text) {
        for (int i = 0; i < list->count(); ++i) {
            QListWidgetItem *item = list->item(i);
            const bool match = text.isEmpty() || item->text().contains(text, Qt::CaseInsensitive);
            item->setHidden(!match);
        }
        for (int i = 0; i < list->count(); ++i) {
            if (!list->item(i)->isHidden()) {
                list->setCurrentRow(i);
                break;
            }
        }
    });
    connect(edit, &QLineEdit::returnPressed, &dialog, activate);
    connect(list, &QListWidget::itemClicked, &dialog, [activate](QListWidgetItem *) { activate(); });

    dialog.resize(620, 420);

    const QRect hintRect = m_titleBar ? m_titleBar->commandHintGlobalRect() : QRect();
    int x = hintRect.center().x() - dialog.width() / 2;
    int y = hintRect.top();
    if (QScreen *display = screen()) {
        const QRect available = display->availableGeometry();
        x = qBound(available.left() + 8, x, available.right() - dialog.width() - 8);
        y = qMin(y, available.bottom() - dialog.height() - 8);
    }
    dialog.move(x, y);
    QTimer::singleShot(0, edit, [edit] {
        if (QWidget *window = edit->window())
            window->activateWindow();
        edit->setFocus(Qt::PopupFocusReason);
    });
    dialog.exec();
}

void MainWindow::openDemoWorkspace()
{
    openTool(QStringLiteral("json"));
    if (!m_workspace)
        return;

    m_workspace->openTool(QStringLiteral("base64"));

    QTimer::singleShot(120, this, [this] {
        if (!m_workspace)
            return;
        m_workspace->splitActive(Qt::Horizontal, false);
        m_workspace->openTool(QStringLiteral("timestamp"));
        m_workspace->splitActive(Qt::Vertical, false);
        m_workspace->openTool(QStringLiteral("uuid"));
    });
}

void MainWindow::demoCloseActivePane()
{
    if (m_workspace)
        m_workspace->closeActivePane();
}

void MainWindow::applyWindowStyle()
{
#ifdef Q_OS_WIN
    HWND handle = reinterpret_cast<HWND>(winId());
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(handle, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    const int corner = 2;
    DwmSetWindowAttribute(handle, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner,
                          sizeof(corner));

    // Qt::FramelessWindowHint creates a WS_POPUP window without sizing or
    // maximize-box bits. Windows then refuses to show Aero Snap / the Win11
    // snap bar while the window is dragged to the screen edge. Add the style
    // bits without WS_CAPTION: the client rect stays full-window (no native
    // title bar) while Windows treats the window as snap-able.
    LONG_PTR style = GetWindowLongPtr(handle, GWL_STYLE);
    style |= WS_THICKFRAME | WS_MAXIMIZEBOX | WS_MINIMIZEBOX | WS_SYSMENU;
    SetWindowLongPtr(handle, GWL_STYLE, style);
    SetWindowPos(handle, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE
                     | SWP_FRAMECHANGED);
#endif
}

void MainWindow::applyWindowRegion()
{
#ifdef Q_OS_WIN
    HWND handle = reinterpret_cast<HWND>(winId());
    if (isMaximized()) {
        if (m_regionValid && m_regionMaximized)
            return;
        SetWindowRgn(handle, nullptr, TRUE);
        m_regionMaximized = true;
        m_regionValid = true;
        return;
    }

    RECT client;
    GetClientRect(handle, &client);
    const QSize current(client.right, client.bottom);
    const qreal dpr = devicePixelRatioF();
    if (m_regionValid && !m_regionMaximized && m_regionSize == current
        && qFuzzyCompare(m_regionDpr, dpr)) {
        return;
    }

    const int radius = qMax(1, qRound(15.0 * dpr));
    HRGN region = CreateRoundRectRgn(0, 0, client.right + 1, client.bottom + 1,
                                     radius * 2, radius * 2);
    SetWindowRgn(handle, region, TRUE);
    m_regionSize = current;
    m_regionDpr = dpr;
    m_regionMaximized = false;
    m_regionValid = true;
#endif
}

bool MainWindow::event(QEvent *event)
{
    if (event->type() == QEvent::WindowStateChange && m_titleBar) {
        m_titleBar->setMaximized(isMaximized());
        applyWindowRegion();
    }
    return QMainWindow::event(event);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    applyWindowRegion();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (!m_forceQuit && closeToSystemTray()) {
        event->ignore();
        minimizeToTray();
        return;
    }

    m_forceQuit = true;
    event->accept();
    QApplication::quit();
}

#ifdef Q_OS_WIN
int MainWindow::windowHitTestLocal(const QPoint &local) const
{
    const int border = 6;

    if (!isMaximized()) {
        const bool left = local.x() < border;
        const bool right = local.x() >= width() - border;
        const bool top = local.y() < border;
        const bool bottom = local.y() >= height() - border;

        if (top && left) return HTTOPLEFT;
        if (top && right) return HTTOPRIGHT;
        if (bottom && left) return HTBOTTOMLEFT;
        if (bottom && right) return HTBOTTOMRIGHT;
        if (left) return HTLEFT;
        if (right) return HTRIGHT;
        if (top) return HTTOP;
        if (bottom) return HTBOTTOM;
    }

    if (m_titleBar) {
        const QPoint titleLocal = m_titleBar->mapFrom(this, local);
        if (m_titleBar->rect().contains(titleLocal)) {
            QWidget *child = m_titleBar->childAt(titleLocal);
            for (QWidget *widget = child; widget && widget != m_titleBar;
                 widget = widget->parentWidget()) {
                if (qobject_cast<QAbstractButton *>(widget))
                    return HTCLIENT;
            }
            return HTCAPTION;
        }
    }

    return HTCLIENT;
}

int MainWindow::windowHitTest(const QPoint &global) const
{
    return windowHitTestLocal(mapFromGlobal(global));
}

bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
    MSG *msg = static_cast<MSG *>(message);

    if (msg->message == WM_HOTKEY) {
        const int id = int(msg->wParam);
        if (id == kHotkeyShowMain) {
            restoreFromTray();
            return true;
        }
        if (id == kHotkeyClipboard) {
            showClipboardTab();
            return true;
        }
        if (id == kHotkeyTerminal) {
            showTerminalTab();
            return true;
        }
    }

    if (msg->message == WM_GETMINMAXINFO) {
        auto *info = reinterpret_cast<MINMAXINFO *>(msg->lParam);
        HMONITOR monitor = MonitorFromWindow(msg->hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO monitorInfo;
        monitorInfo.cbSize = sizeof(monitorInfo);
        if (GetMonitorInfo(monitor, &monitorInfo)) {
            info->ptMaxPosition.x = monitorInfo.rcWork.left - monitorInfo.rcMonitor.left;
            info->ptMaxPosition.y = monitorInfo.rcWork.top - monitorInfo.rcMonitor.top;
            info->ptMaxSize.x = monitorInfo.rcWork.right - monitorInfo.rcWork.left;
            info->ptMaxSize.y = monitorInfo.rcWork.bottom - monitorInfo.rcWork.top;
            return true;
        }
    }

    if (msg->message == WM_NCHITTEST) {
        POINT point;
        point.x = GET_X_LPARAM(msg->lParam);
        point.y = GET_Y_LPARAM(msg->lParam);
        ScreenToClient(msg->hwnd, &point);

        // WM_NCHITTEST coordinates are native pixels, while Qt widget geometry
        // and mapFromGlobal() use device-independent pixels. Convert first, or
        // high-DPI windows treat the whole lower-right area as the resize corner.
        const qreal ratio = devicePixelRatioF();
        const QPoint local(qRound(point.x / ratio), qRound(point.y / ratio));
        *result = windowHitTestLocal(local);
        return true;
    }

    return QMainWindow::nativeEvent(eventType, message, result);
}
#endif

namespace {

QString localPdfFromMime(const QMimeData *mime)
{
    if (!mime || !mime->hasUrls())
        return QString();

    for (const QUrl &url : mime->urls()) {
        if (!url.isLocalFile())
            continue;
        const QString path = url.toLocalFile();
        const QFileInfo info(path);
        if (info.isFile() && info.suffix().compare(QStringLiteral("pdf"),
                                                   Qt::CaseInsensitive)
                == 0) {
            return path;
        }
    }
    return QString();
}

} // namespace

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    const QEvent::Type type = event->type();
    if (type == QEvent::DragEnter || type == QEvent::DragMove
        || type == QEvent::Drop) {
        auto *widget = qobject_cast<QWidget *>(watched);
        if (!widget || widget->window() != this)
            return QMainWindow::eventFilter(watched, event);

        const QObject *dragSource =
            type == QEvent::Drop
            ? static_cast<QDropEvent *>(event)->source()
            : static_cast<QDragMoveEvent *>(event)->source();
        // Internal drags (file explorer to terminal, tab/pane moves) keep their
        // existing drop target behavior. Only external file drops open a PDF.
        if (dragSource)
            return QMainWindow::eventFilter(watched, event);

        if (type == QEvent::Drop) {
            auto *dropEvent = static_cast<QDropEvent *>(event);
            const QString path = localPdfFromMime(dropEvent->mimeData());
            if (!path.isEmpty()) {
                dropEvent->setDropAction(Qt::CopyAction);
                dropEvent->accept();
                QTimer::singleShot(0, this,
                                   [this, path] { openPdfFile(path); });
                return true;
            }
        } else {
            auto *dragEvent = static_cast<QDragMoveEvent *>(event);
            if (!localPdfFromMime(dragEvent->mimeData()).isEmpty()) {
                dragEvent->setDropAction(Qt::CopyAction);
                dragEvent->accept();
                return true;
            }
        }
    }

    if (event->type() == QEvent::Show) {
        auto *widget = qobject_cast<QWidget *>(watched);
        if (widget && (widget->windowType() == Qt::Popup
                       || widget->windowType() == Qt::ToolTip)) {
            QTimer::singleShot(0, widget, [widget] {
                if (!widget || !widget->isVisible())
                    return;
                const QRect clip = widget->rect().adjusted(1, 1, -1, -1);
                if (clip.width() <= 0 || clip.height() <= 0)
                    return;
                QPainterPath path;
                path.addRoundedRect(QRectF(clip), 8.0, 8.0);
                widget->setMask(QRegion(path.toFillPolygon().toPolygon()));
            });
        }
    }

#ifdef Q_OS_WIN
    if (event->type() == QEvent::MouseButtonPress) {
        auto *widget = qobject_cast<QWidget *>(watched);
        if (widget && widget->window() == this) {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->button() == Qt::LeftButton) {
                const int hit = windowHitTest(mouseEvent->globalPosition().toPoint());
                if (hit != HTCLIENT && hit != HTCAPTION) {
                    // WebView2 turns the widget tree into native windows, so the
                    // top-level no longer receives edge hit tests. Restore native
                    // resize behavior by starting it from the Qt mouse event.
                    HWND hwnd = reinterpret_cast<HWND>(winId());
                    const QPoint global = mouseEvent->globalPosition().toPoint();
                    ReleaseCapture();
                    SendMessage(hwnd, WM_NCLBUTTONDOWN, hit,
                                MAKELPARAM(global.x(), global.y()));
                    return true;
                }
            }
        }
    }
#endif
    return QMainWindow::eventFilter(watched, event);
}
