#pragma once

#include <QByteArray>
#include <QKeySequence>
#include <QList>
#include <QMainWindow>
#include <QPointer>
#include <QString>

class QLineEdit;
class QLabel;
class QMenu;
class QSystemTrayIcon;
class HomePage;
class WorkspaceView;
class QCloseEvent;
class QResizeEvent;
class TitleBar;
class ActivityBar;
class StatusBar;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

public slots:
    void openTool(const QString &id);
    void openPdfFile(const QString &path);
    void openDemoWorkspace();
    void demoCloseActivePane();

private slots:
    void goHome();
    void openCommandPalette();
    void handleActivity(const QString &id);
    void handleActiveToolChanged(const QString &toolId);

private:
    HomePage *ensureHomePage();
    HomePage *createHomePage();
    void openNewHomeTab();
    void openSettingsTab();
    void applyWindowStyle();
    void applyWindowRegion();
    void toggleMaximize();
    bool closeToSystemTray() const;
    void minimizeToTray();
    void restoreFromTray();
    void showClipboardTab();
    void showTerminalTab();
    bool applyHotkeys(const QKeySequence &showMain, const QKeySequence &clipboardPopup);
    bool applyTerminalShortcut(const QKeySequence &sequence);

    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
#ifdef Q_OS_WIN
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;
    int windowHitTest(const QPoint &global) const;
    int windowHitTestLocal(const QPoint &local) const;
#endif

    TitleBar *m_titleBar = nullptr;
    ActivityBar *m_activity = nullptr;
    StatusBar *m_status = nullptr;
    QPointer<HomePage> m_home;
    QList<QPointer<HomePage>> m_homePages;
    WorkspaceView *m_workspace = nullptr;
    QSize m_regionSize;
    qreal m_regionDpr = 0.0;
    bool m_regionMaximized = false;
    bool m_regionValid = false;
    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_trayMenu = nullptr;
    QKeySequence m_showHotkey;
    QKeySequence m_clipboardHotkey;
    QKeySequence m_terminalHotkey;
    bool m_hotkeysRegistered = false;
    bool m_terminalHotkeyRegistered = false;
    bool m_forceQuit = false;
    bool m_trayHintShown = false;
};
