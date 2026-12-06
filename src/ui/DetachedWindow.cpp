#include "ui/DetachedWindow.h"

#include "core/ToolRegistry.h"
#include "ui/WorkspaceView.h"

#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QShowEvent>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <dwmapi.h>
#endif

DetachedWindow::DetachedWindow(QWidget *parent)
    : QWidget(parent, Qt::Window | Qt::WindowSystemMenuHint | Qt::WindowMinMaxButtonsHint
                          | Qt::WindowCloseButtonHint)
{
    setObjectName(QStringLiteral("DetachedWindow"));
    setAttribute(Qt::WA_StyledBackground, true);
    setAttribute(Qt::WA_DeleteOnClose, true);
    setProperty("mtoolsWindow", true);
    setWindowIcon(QApplication::windowIcon());
    setMinimumSize(640, 460);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(0);

    m_workspace = new WorkspaceView(this);
    layout->addWidget(m_workspace);

    connect(m_workspace, &WorkspaceView::empty, this, &QWidget::close);
    connect(m_workspace, &WorkspaceView::activeToolChanged, this,
            &DetachedWindow::updateWindowTitle);
    updateWindowTitle(QString());
}

void DetachedWindow::showTabs(QVector<Pane::Tab> tabs, int activeIndex,
                              const QPoint &globalPos, const QSize &preferredSize)
{
    if (tabs.isEmpty()) {
        close();
        return;
    }

    m_workspace->adoptTabs(tabs, activeIndex);

    QScreen *screen = QGuiApplication::screenAt(globalPos);
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect available = screen ? screen->availableGeometry()
                                   : QRect(0, 0, 1280, 800);

    QSize target = preferredSize.isValid() ? preferredSize : QSize(900, 700);
    target.setWidth(qBound(640, target.width(), qMax(640, available.width() - 40)));
    target.setHeight(qBound(460, target.height(), qMax(460, available.height() - 40)));
    resize(target);

    QPoint pos = globalPos - QPoint(70, 24);
    pos.setX(qBound(available.left(), pos.x(),
                    qMax(available.left(), available.right() - target.width() + 1)));
    pos.setY(qBound(available.top(), pos.y(),
                    qMax(available.top(), available.bottom() - target.height() + 1)));
    move(pos);

    show();
    raise();
    activateWindow();
}

bool DetachedWindow::hasTool(const QString &toolId) const
{
    if (!m_workspace)
        return false;

    const QList<Pane *> panes = m_workspace->findChildren<Pane *>();
    for (Pane *pane : panes) {
        if (pane && pane->hasTool(toolId))
            return true;
    }
    return false;
}

bool DetachedWindow::activateTool(const QString &toolId)
{
    return m_workspace && m_workspace->activateTool(toolId);
}

void DetachedWindow::focusCurrentView()
{
    if (!m_workspace)
        return;
    if (Pane *pane = m_workspace->activePane())
        pane->focusCurrentView();
}

void DetachedWindow::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    applyDarkFrame();
}

void DetachedWindow::applyDarkFrame()
{
#ifdef Q_OS_WIN
    HWND hwnd = reinterpret_cast<HWND>(winId());
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    const int corner = 2;
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner,
                          sizeof(corner));
#endif
}

void DetachedWindow::updateWindowTitle(const QString &toolId)
{
    QString name;
    if (toolId == QStringLiteral("home")) {
        name = QStringLiteral("全部工具");
    } else if (const ToolInfo *info = ToolRegistry::instance().find(toolId)) {
        name = info->name;
    }

    // Windows appends the executable/product name to native frames; avoid
    // repeating "mTools" twice in the title bar.
    if (name.isEmpty())
        setWindowTitle(QStringLiteral("mTools"));
    else
        setWindowTitle(name);
}
