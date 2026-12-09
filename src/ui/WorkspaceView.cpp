#include "ui/WorkspaceView.h"

#include "core/ToolRegistry.h"
#include "ui/DetachedWindow.h"
#include "ui/ToolPage.h"

#include <QApplication>
#include <QDataStream>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QIODevice>
#include <QMimeData>
#include <QPainter>
#include <QShortcut>
#include <QSplitter>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariantAnimation>

#include <functional>

namespace {

quint64 g_nextPaneId = 1;

Pane::Tab makeHomeTab(QWidget *view)
{
    return Pane::Tab(new ToolPage(QStringLiteral("home"), QStringLiteral("全部工具"),
                                  QStringLiteral("grid"), view, false, true));
}

QRect interpolate(const QRect &from, const QRect &to, qreal t)
{
    QRect rect;
    rect.setLeft(qRound(from.left() + (to.left() - from.left()) * t));
    rect.setTop(qRound(from.top() + (to.top() - from.top()) * t));
    rect.setRight(qRound(from.right() + (to.right() - from.right()) * t));
    rect.setBottom(qRound(from.bottom() + (to.bottom() - from.bottom()) * t));
    return rect;
}

} // namespace

class DropOverlay : public QWidget {
public:
    DropOverlay()
        : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                              | Qt::WindowTransparentForInput | Qt::NoDropShadowWindowHint)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setProperty("mtoolsWindow", true);
    }

    void showAt(const QRect &rect, const QString &label, bool center)
    {
        m_label = label;
        m_center = center;
        ++m_token;

        if (!isVisible()) {
            setGeometry(rect);
            m_opacity = 0.0;
            show();
            raise();
            update();
            animateOpacity(1.0, 120);
        } else {
            animateGeometry(rect);
            animateOpacity(1.0, 80);
        }
    }

    void fadeOut()
    {
        if (!isVisible())
            return;
        const int token = ++m_token;
        animateOpacity(0.0, 90, [this, token] {
            if (token == m_token)
                hide();
        });
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QRectF rect = QRectF(this->rect()).adjusted(1, 1, -1, -1);
        const int fillAlpha = int((m_center ? 30 : 54) * m_opacity);
        const int borderAlpha = int(215 * m_opacity);
        const int textAlpha = int(250 * m_opacity);

        painter.setPen(QPen(QColor(138, 180, 248, borderAlpha), 1.5, Qt::DashLine));
        painter.setBrush(QColor(138, 180, 248, fillAlpha));
        painter.drawRoundedRect(rect, 9, 9);

        if (m_opacity > 0.15) {
            QFont font = this->font();
            font.setPixelSize(12);
            font.setBold(true);
            painter.setFont(font);
            painter.setPen(QColor(206, 247, 231, textAlpha));
            painter.drawText(this->rect(), Qt::AlignCenter, m_label);
        }
    }

private:
    void animateGeometry(const QRect &target)
    {
        if (m_geomAnimation) {
            m_geomAnimation->stop();
            m_geomAnimation->deleteLater();
            m_geomAnimation = nullptr;
        }

        const QRect from = geometry();
        if (from == target)
            return;

        auto *animation = new QVariantAnimation(this);
        animation->setStartValue(0.0);
        animation->setEndValue(1.0);
        animation->setDuration(120);
        animation->setEasingCurve(QEasingCurve::OutCubic);
        connect(animation, &QVariantAnimation::valueChanged, this,
                [this, from, target](const QVariant &value) {
                    setGeometry(interpolate(from, target, value.toDouble()));
                });
        connect(animation, &QVariantAnimation::finished, this, [this, animation] {
            if (m_geomAnimation == animation)
                m_geomAnimation = nullptr;
            animation->deleteLater();
        });
        m_geomAnimation = animation;
        animation->start();
    }

    void animateOpacity(qreal to, int duration, std::function<void()> finished = {})
    {
        if (m_opacityAnimation) {
            m_opacityAnimation->stop();
            m_opacityAnimation->deleteLater();
            m_opacityAnimation = nullptr;
        }

        auto *animation = new QVariantAnimation(this);
        animation->setStartValue(m_opacity);
        animation->setEndValue(to);
        animation->setDuration(duration);
        animation->setEasingCurve(QEasingCurve::OutCubic);
        connect(animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
            m_opacity = value.toDouble();
            update();
        });
        connect(animation, &QVariantAnimation::finished, this,
                [this, animation, finished] {
                    if (m_opacityAnimation == animation)
                        m_opacityAnimation = nullptr;
                    animation->deleteLater();
                    if (finished)
                        finished();
                });
        m_opacityAnimation = animation;
        animation->start();
    }

    QString m_label;
    bool m_center = false;
    qreal m_opacity = 0.0;
    int m_token = 0;
    QVariantAnimation *m_geomAnimation = nullptr;
    QVariantAnimation *m_opacityAnimation = nullptr;
};

WorkspaceView::WorkspaceView(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("Workspace"));
    setAcceptDrops(true);

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);

    m_overlay = new DropOverlay;

    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        for (QWidget *widget = now; widget; widget = widget->parentWidget()) {
            if (auto *pane = qobject_cast<Pane *>(widget)) {
                // Another WorkspaceView (e.g. a detached window) also listens
                // to focus changes. Never adopt a pane that belongs elsewhere.
                if (pane->workspace() == this)
                    setActivePane(pane);
                break;
            }
        }
    });

    auto addShortcut = [this](const QKeySequence &sequence, auto handler) {
        auto *shortcut = new QShortcut(sequence, this);
        connect(shortcut, &QShortcut::activated, this, [this, handler] {
            if (!isVisible())
                return;
            handler();
        });
    };

    addShortcut(QKeySequence(QStringLiteral("Ctrl+\\")), [this] {
        splitActive(Qt::Horizontal);
    });
    addShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+T")), [this] {
        const QString toolId = activeToolId();
        if (!toolId.isEmpty() && toolId != QStringLiteral("home"))
            openToolNewTab(toolId);
    });
    addShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+\\")), [this] {
        splitActive(Qt::Vertical);
    });
    addShortcut(QKeySequence::Close, [this] {
        closeTabInActivePane();
    });
    addShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+W")), [this] {
        closeActivePane();
    });
}

WorkspaceView::~WorkspaceView()
{
    delete m_overlay;
}

void WorkspaceView::paintEvent(QPaintEvent *event)
{
    QWidget::paintEvent(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QList<Pane *> panes = findChildren<Pane *>();
    for (Pane *pane : panes) {
        if (!pane || !pane->isVisible())
            continue;

        const QPoint topLeft = pane->mapTo(this, QPoint(0, 0));
        const QRectF card(topLeft, pane->size());
        if (!card.intersects(QRectF(rect())))
            continue;

        for (int i = 7; i >= 1; --i) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(0, 0, 0, 8 + (7 - i) * 3));
            painter.drawRoundedRect(card.adjusted(-i, -i, i, i),
                                   11.0 + i, 11.0 + i);
        }
    }

    if (!m_root) {
        QFont titleFont = font();
        titleFont.setPixelSize(15);
        titleFont.setWeight(QFont::DemiBold);
        painter.setFont(titleFont);
        painter.setPen(QColor(QStringLiteral("#8d9b95")));
        painter.drawText(rect().adjusted(0, -26, 0, -26), Qt::AlignCenter,
                         QStringLiteral("没有打开的窗口"));

        QFont hintFont = font();
        hintFont.setPixelSize(12);
        painter.setFont(hintFont);
        painter.setPen(QColor(QStringLiteral("#5f6b66")));
        painter.drawText(rect().adjusted(0, 26, 0, 26), Qt::AlignCenter,
                         QStringLiteral("点击左侧「全部工具」，或按 Ctrl+K"));
    }
}

Pane *WorkspaceView::createPane()
{
    auto *pane = new Pane(this, g_nextPaneId++);
    connect(pane, &Pane::requestClose, this, [this](Pane *target) {
        closePane(target);
        scheduleEmptyPaneCleanup();
    });
    connect(pane, &Pane::requestNewTab, this,
            [this](Pane *target, const QString &toolId) {
                openToolNewTabInPane(target, toolId);
            });
    connect(pane, &Pane::requestSplit, this,
            [this](Pane *target, Qt::Orientation orientation, const QString &toolId) {
                if (toolId == QStringLiteral("home"))
                    splitPaneWithHomeTab(target, orientation, false);
                else
                    splitPaneWithTool(target, orientation, false, toolId);
            });
    connect(pane, &Pane::becameEmpty, this, [this](Pane *emptyPane) {
        // No transition: an empty pane must disappear immediately and let the
        // surviving pane fill the freed space in the same frame.
        closePaneNow(emptyPane);
    });
    connect(pane, &Pane::activated, this, &WorkspaceView::setActivePane);
    connect(pane, &Pane::activeTabChanged, this, &WorkspaceView::activeToolChanged);
    return pane;
}

WorkspaceView::Node *WorkspaceView::makePaneNode(Pane *pane)
{
    auto *node = new Node;
    node->type = Node::PaneType;
    node->pane = pane;
    return node;
}

void WorkspaceView::openHome(QWidget *homeView)
{
    if (!homeView)
        return;

    const QList<Pane *> panes = findChildren<Pane *>();
    for (Pane *pane : panes) {
        if (pane->hasTool(QStringLiteral("home"))) {
            setActivePane(pane);
            pane->activateTool(QStringLiteral("home"));
            return;
        }
    }

    if (!m_root) {
        Pane *pane = createPane();
        m_root = makePaneNode(pane);
        m_layout->addWidget(pane);
    }

    Pane *pane = m_activePane.data() ? m_activePane.data() : findFirstPane(m_root);
    if (!pane)
        return;

    pane->addExistingTab(makeHomeTab(homeView));
    setActivePane(pane);
}

void WorkspaceView::openNewHomeTab(QWidget *homeView)
{
    if (!homeView)
        return;

    if (!m_root) {
        Pane *pane = createPane();
        m_root = makePaneNode(pane);
        m_layout->addWidget(pane);
    }

    Pane *pane = m_activePane.data() ? m_activePane.data() : findFirstPane(m_root);
    if (!pane)
        return;

    pane->addExistingTab(makeHomeTab(homeView));
    setActivePane(pane);
}

void WorkspaceView::adoptTabs(QVector<Pane::Tab> tabs, int activeIndex)
{
    if (tabs.isEmpty())
        return;

    if (!m_root) {
        Pane *pane = createPane();
        m_root = makePaneNode(pane);
        m_layout->addWidget(pane);
    }

    Pane *pane = m_activePane.data() ? m_activePane.data() : findFirstPane(m_root);
    if (!pane)
        return;

    for (Pane::Tab &tab : tabs)
        pane->addExistingTab(tab);

    pane->setActiveTab(activeIndex);
    setActivePane(pane);
    pane->focusCurrentView();
}

bool WorkspaceView::activateTool(const QString &toolId)
{
    // Prefer the active pane's copy of the tool, then fall back to any pane.
    if (m_activePane && m_activePane->hasTool(toolId)) {
        m_activePane->activateTool(toolId);
        return true;
    }

    const QList<Pane *> panes = findChildren<Pane *>();
    for (Pane *pane : panes) {
        if (pane != m_activePane.data() && pane->hasTool(toolId)) {
            setActivePane(pane);
            pane->activateTool(toolId);
            return true;
        }
    }
    return false;
}

bool WorkspaceView::activateHome()
{
    return activateTool(QStringLiteral("home"));
}

void WorkspaceView::openWidgetTool(const QString &id, const QString &title,
                                   const QString &icon, QWidget *view, bool scrollable)
{
    if (!view)
        return;

    if (activateTool(id)) {
        view->deleteLater();
        return;
    }

    if (!m_root) {
        Pane *pane = createPane();
        m_root = makePaneNode(pane);
        m_layout->addWidget(pane);
    }

    Pane *pane = m_activePane.data() ? m_activePane.data() : findFirstPane(m_root);
    if (!pane) {
        view->deleteLater();
        return;
    }

    pane->addTab(new ToolPage(id, title, icon, view, scrollable, false));
    setActivePane(pane);
    pane->focusCurrentView();
}

void WorkspaceView::setHomeFactory(std::function<QWidget *()> factory)
{
    m_homeFactory = std::move(factory);
}

bool WorkspaceView::isHomeActive() const
{
    return m_activePane && m_activePane->currentToolId() == QStringLiteral("home");
}

QString WorkspaceView::activeToolId() const
{
    return m_activePane ? m_activePane->currentToolId() : QString();
}

void WorkspaceView::openTool(const QString &toolId)
{
    if (!ToolRegistry::instance().find(toolId))
        return;

    if (!m_root) {
        Pane *pane = createPane();
        m_root = makePaneNode(pane);
        m_layout->addWidget(pane);
    }

    Pane *pane = m_activePane.data() ? m_activePane.data() : findFirstPane(m_root);
    if (!pane)
        return;

    if (pane->hasTool(toolId)) {
        pane->activateTool(toolId);
        setActivePane(pane);
        return;
    }

    addToolToPane(pane, toolId);
}

void WorkspaceView::addToolToPane(Pane *pane, const QString &toolId)
{
    if (!pane)
        return;

    const ToolInfo *info = ToolRegistry::instance().find(toolId);
    if (!info)
        return;

    if (pane->hasTool(toolId)) {
        pane->activateTool(toolId);
        setActivePane(pane);
        return;
    }

    QWidget *view = info->create(nullptr);
    if (!view)
        return;

    pane->addTab(new ToolPage(*info, view));
    setActivePane(pane);
    pane->focusCurrentView();
}

QWidget *WorkspaceView::openToolNewTab(const QString &toolId,
                                      const std::function<void(QWidget *)> &initialize)
{
    if (!ToolRegistry::instance().find(toolId))
        return nullptr;

    if (!m_root) {
        Pane *pane = createPane();
        m_root = makePaneNode(pane);
        m_layout->addWidget(pane);
    }

    Pane *pane = m_activePane.data() ? m_activePane.data() : findFirstPane(m_root);
    return openToolNewTabInPane(pane, toolId, initialize);
}

QWidget *WorkspaceView::openToolNewTabInPane(
    Pane *pane, const QString &toolId,
    const std::function<void(QWidget *)> &initialize)
{
    if (!pane || toolId == QStringLiteral("home"))
        return nullptr;

    const ToolInfo *info = ToolRegistry::instance().find(toolId);
    if (!info)
        return nullptr;

    QWidget *view = info->create(nullptr);
    if (!view)
        return nullptr;

    pane->addTab(new ToolPage(*info, view));
    setActivePane(pane);
    if (initialize)
        initialize(view);
    pane->focusCurrentView();
    return view;
}

void WorkspaceView::splitActive(Qt::Orientation orientation, bool newFirst)
{
    Pane *pane = m_activePane.data() ? m_activePane.data() : findFirstPane(m_root);
    if (!pane)
        return;

    const QString toolId = pane->currentToolId();
    if (toolId.isEmpty())
        return;

    if (toolId == QStringLiteral("home")) {
        splitPaneWithHomeTab(pane, orientation, newFirst);
        return;
    }

    splitPaneWithTool(pane, orientation, newFirst, toolId);
}

void WorkspaceView::splitPaneWithHomeTab(Pane *pane, Qt::Orientation orientation,
                                         bool newFirst)
{
    if (!pane || !canSplit(pane, orientation))
        return;
    if (pane->currentToolId() != QStringLiteral("home"))
        return;

    if (pane->count() <= 1) {
        if (!m_homeFactory)
            return;
        QWidget *homeView = m_homeFactory();
        if (!homeView)
            return;

        Pane *newPane = createPane();
        newPane->addTab(new ToolPage(QStringLiteral("home"), QStringLiteral("全部工具"),
                                     QStringLiteral("grid"), homeView, false, true));
        if (!splitPaneWidget(pane, orientation, newFirst, newPane)) {
            newPane->deleteLater();
            return;
        }
        setActivePane(newPane);
        newPane->focusCurrentView();
        return;
    }

    Pane::Tab tab = pane->takeTab(pane->currentIndex());
    if (!tab.page)
        return;

    Pane *newPane = createPane();
    newPane->addExistingTab(tab);
    if (!splitPaneWidget(pane, orientation, newFirst, newPane)) {
        Pane::Tab restore = newPane->takeTab(0);
        pane->addExistingTab(restore);
        newPane->deleteLater();
        return;
    }

    setActivePane(newPane);
    newPane->focusCurrentView();
}

void WorkspaceView::splitPaneWithTool(Pane *pane, Qt::Orientation orientation, bool newFirst,
                                      const QString &toolId)
{
    if (!pane || !canSplit(pane, orientation))
        return;

    const ToolInfo *info = ToolRegistry::instance().find(toolId);
    if (!info)
        return;

    Pane *newPane = createPane();
    QWidget *view = info->create(nullptr);
    if (!view) {
        newPane->deleteLater();
        return;
    }

    newPane->addTab(new ToolPage(*info, view));
    if (!splitPaneWidget(pane, orientation, newFirst, newPane)) {
        newPane->deleteLater();
        return;
    }

    setActivePane(newPane);
    newPane->focusCurrentView();
}

void WorkspaceView::splitPaneWithTab(Pane *pane, Qt::Orientation orientation, bool newFirst,
                                     Pane::Tab tab)
{
    if (!pane || !canSplit(pane, orientation) || !tab.page)
        return;

    Pane *newPane = createPane();
    newPane->addExistingTab(tab);
    if (!splitPaneWidget(pane, orientation, newFirst, newPane)) {
        newPane->deleteLater();
        return;
    }

    setActivePane(newPane);
    newPane->focusCurrentView();
}

bool WorkspaceView::canSplit(Pane *pane, Qt::Orientation orientation) const
{
    if (!pane)
        return false;

    int width = pane->width();
    int height = pane->height();
    if (width <= 0)
        width = this->width();
    if (height <= 0)
        height = this->height();

    if (orientation == Qt::Horizontal)
        return width >= 220 * 2 + 7;
    return height >= 140 * 2 + 7;
}

bool WorkspaceView::splitPaneWidget(Pane *target, Qt::Orientation orientation, bool newFirst,
                                    Pane *newPane)
{
    Node *node = findNode(target);
    if (!node || !newPane)
        return false;

    Node *newNode = makePaneNode(newPane);
    auto *splitNode = new Node;
    splitNode->type = Node::SplitType;
    splitNode->orientation = orientation;
    splitNode->first = newFirst ? newNode : node;
    splitNode->second = newFirst ? node : newNode;
    newNode->parent = splitNode;

    Node *oldParent = node->parent;
    splitNode->parent = oldParent;
    node->parent = splitNode;

    auto *splitter = new QSplitter(orientation);
    splitter->setObjectName(QStringLiteral("WorkspaceSplit"));
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(12);
    splitter->setOpaqueResize(true);
    splitNode->splitter = splitter;
    connect(splitter, &QSplitter::splitterMoved, this, [this] { update(); });

    QWidget *oldWidget = target;
    QWidget *newWidget = newPane;

    if (oldParent) {
        QSplitter *parentSplitter = oldParent->splitter;
        const int index = parentSplitter->indexOf(oldWidget);
        if (index < 0) {
            delete splitNode;
            delete newNode;
            delete splitter;
            return false;
        }
        parentSplitter->replaceWidget(index, splitter);
        replaceChild(oldParent, node, splitNode);
        parentSplitter->setStretchFactor(0, 1);
        parentSplitter->setStretchFactor(1, 1);
    } else {
        m_layout->removeWidget(oldWidget);
        m_root = splitNode;
    }

    if (newFirst) {
        splitter->addWidget(newWidget);
        splitter->addWidget(oldWidget);
    } else {
        splitter->addWidget(oldWidget);
        splitter->addWidget(newWidget);
    }
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);

    if (!oldParent)
        m_layout->addWidget(splitter);

    applySplitSizes(splitter);
    scheduleEmptyPaneCleanup();
    return true;
}

void WorkspaceView::applySplitSizes(QSplitter *splitter)
{
    if (!splitter)
        return;

    // Both panes already exist; assign the final 50/50 geometry in one pass.
    // QSplitter normalizes the sizes to the available space when it is laid
    // out, and equal stretch factors keep the split stable afterwards.
    splitter->setChildrenCollapsible(false);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);

    const Qt::Orientation orientation = splitter->orientation();
    int total = orientation == Qt::Horizontal ? splitter->width() : splitter->height();
    if (total <= 0)
        total = orientation == Qt::Horizontal ? width() : height();
    if (total <= 0)
        return;

    const int content = qMax(0, total - splitter->handleWidth());
    if (content <= 0)
        return;

    const int firstSize = content / 2;
    splitter->setSizes(QList<int>{firstSize, content - firstSize});
}

void WorkspaceView::setActivePane(Pane *pane)
{
    if (!pane || pane->workspace() != this || !findNode(pane))
        return;
    if (pane == m_activePane)
        return;

    if (m_activePane)
        m_activePane->setPaneActive(false);

    m_activePane = pane;
    m_activePane->setPaneActive(true);
    emit activeToolChanged(m_activePane->currentToolId());
}

void WorkspaceView::closeTabInActivePane()
{
    if (!m_activePane)
        return;
    m_activePane->closeTab(m_activePane->currentIndex());
    scheduleEmptyPaneCleanup();
}

void WorkspaceView::closeActivePane()
{
    if (m_activePane)
        closePane(m_activePane);
    scheduleEmptyPaneCleanup();
}

void WorkspaceView::closePane(Pane *pane)
{
    // Closing never animates: remove the pane from the split tree and let the
    // sibling take the whole area immediately.
    closePaneNow(pane);
}

void WorkspaceView::closePaneNow(Pane *pane)
{
    if (!pane)
        return;

    Node *node = findNode(pane);
    if (!node) {
        // A pane left outside the split tree cannot be reached by layout
        // cleanup; remove it so it cannot become an unusable empty window.
        if (m_activePane == pane) {
            m_activePane = findFirstPane(m_root);
            if (m_activePane) {
                m_activePane->setPaneActive(true);
                emit activeToolChanged(m_activePane->currentToolId());
                m_activePane->focusCurrentView();
            } else {
                emit activeToolChanged(QString());
            }
        }
        pane->detachKeepAliveTabs();
        pane->setParent(nullptr);
        pane->hide();
        pane->deleteLater();
        return;
    }

    pane->detachKeepAliveTabs();

    Node *parent = node->parent;
    if (!parent) {
        const bool wasActive = m_activePane == pane;
        if (wasActive)
            m_activePane = nullptr;

        m_layout->removeWidget(pane);
        pane->hide();
        pane->deleteLater();
        delete node;
        m_root = nullptr;
        m_previewPane = nullptr;
        update();
        if (wasActive)
            emit activeToolChanged(QString());
        emit empty();
        return;
    }

    Node *sibling = parent->first == node ? parent->second : parent->first;
    Node *grand = parent->parent;
    QWidget *siblingWidget = sibling->type == Node::PaneType
        ? static_cast<QWidget *>(sibling->pane)
        : static_cast<QWidget *>(sibling->splitter);
    QSplitter *parentSplitter = parent->splitter;

    siblingWidget->setParent(nullptr);

    if (grand && grand->splitter) {
        const int index = grand->splitter->indexOf(parentSplitter);
        if (index >= 0)
            grand->splitter->replaceWidget(index, siblingWidget);
        grand->splitter->setStretchFactor(0, 1);
        grand->splitter->setStretchFactor(1, 1);
        replaceChild(grand, parent, sibling);
        sibling->parent = grand;
    } else {
        m_layout->removeWidget(parentSplitter);
        m_root = sibling;
        sibling->parent = nullptr;
        m_layout->addWidget(siblingWidget);
    }

    if (m_activePane == pane) {
        m_activePane = findFirstPane(sibling);
        if (m_activePane) {
            m_activePane->setPaneActive(true);
            emit activeToolChanged(m_activePane->currentToolId());
            m_activePane->focusCurrentView();
        }
    }

    pane->setParent(nullptr);
    pane->hide();
    pane->deleteLater();

    parentSplitter->hide();
    parentSplitter->deleteLater();

    delete parent;
    delete node;
}

void WorkspaceView::scheduleEmptyPaneCleanup()
{
    // Remove unexpected empty panes immediately; keep a later fallback for
    // layout operations that bypass the normal empty-pane path.
    QTimer::singleShot(0, this, [this] { cleanupEmptyPanes(); });
    QTimer::singleShot(260, this, [this] { cleanupEmptyPanes(); });
}

void WorkspaceView::cleanupEmptyPanes()
{
    const QList<Pane *> panes = findChildren<Pane *>();
    for (Pane *pane : panes) {
        if (pane && pane->isEmpty())
            closePaneNow(pane);
    }
}

WorkspaceView::Node *WorkspaceView::findNode(Pane *pane) const
{
    return findNodeRec(m_root, pane);
}

WorkspaceView::Node *WorkspaceView::findNodeRec(Node *node, Pane *pane) const
{
    if (!node)
        return nullptr;
    if (node->type == Node::PaneType)
        return node->pane == pane ? node : nullptr;

    if (Node *found = findNodeRec(node->first, pane))
        return found;
    return findNodeRec(node->second, pane);
}

Pane *WorkspaceView::findFirstPane(Node *node) const
{
    if (!node)
        return nullptr;
    if (node->type == Node::PaneType)
        return node->pane;
    if (Pane *pane = findFirstPane(node->first))
        return pane;
    return findFirstPane(node->second);
}

Pane *WorkspaceView::findPaneById(quint64 id) const
{
    return findPaneByIdRec(m_root, id);
}

Pane *WorkspaceView::findPaneByIdRec(Node *node, quint64 id) const
{
    if (!node)
        return nullptr;
    if (node->type == Node::PaneType)
        return node->pane && node->pane->id() == id ? node->pane : nullptr;

    if (Pane *pane = findPaneByIdRec(node->first, id))
        return pane;
    return findPaneByIdRec(node->second, id);
}

void WorkspaceView::replaceChild(Node *parent, Node *oldChild, Node *newChild)
{
    if (!parent)
        return;
    if (parent->first == oldChild)
        parent->first = newChild;
    else if (parent->second == oldChild)
        parent->second = newChild;
    newChild->parent = parent;
}

QWidget *WorkspaceView::rootWidget() const
{
    if (!m_root)
        return nullptr;
    return m_root->type == Node::PaneType ? static_cast<QWidget *>(m_root->pane)
                                         : static_cast<QWidget *>(m_root->splitter);
}

WorkspaceView::Zone WorkspaceView::zoneAt(const QPoint &pos, const QSize &size)
{
    const int width = size.width();
    const int height = size.height();
    if (width <= 0 || height <= 0)
        return Zone::Center;

    const int marginX = qMax(24, width / 4);
    const int marginY = qMax(24, height / 4);
    if (pos.x() >= marginX && pos.x() <= width - marginX && pos.y() >= marginY
        && pos.y() <= height - marginY) {
        return Zone::Center;
    }

    const int left = pos.x();
    const int right = width - pos.x();
    const int top = pos.y();
    const int bottom = height - pos.y();
    const int minDistance = qMin(qMin(left, right), qMin(top, bottom));

    if (minDistance == left)
        return Zone::Left;
    if (minDistance == right)
        return Zone::Right;
    if (minDistance == top)
        return Zone::Top;
    return Zone::Bottom;
}

void WorkspaceView::showDropPreview(Pane *target, const QPoint &pos, const QMimeData *mime)
{
    if (!target)
        return;

    const Zone zone = zoneAt(pos, target->size());
    if (zone == Zone::None)
        return;

    const bool paneDrag = mime && mime->hasFormat(QString::fromLatin1(kPaneMimeType));
    const bool tabDrag = mime && mime->hasFormat(QString::fromLatin1(kTabMimeType));
    if (paneDrag || tabDrag) {
        quint64 sourceId = 0;
        if (paneDrag) {
            bool ok = false;
            sourceId = mime->data(QString::fromLatin1(kPaneMimeType)).toULongLong(&ok);
            if (!ok)
                sourceId = 0;
        } else {
            QByteArray payload = mime->data(QString::fromLatin1(kTabMimeType));
            QDataStream stream(&payload, QIODevice::ReadOnly);
            stream >> sourceId;
        }

        Pane *source = Pane::findById(sourceId);
        if (!source || (source == target && (paneDrag || zone == Zone::Center))) {
            // Dropping a pane on itself, or a tab on its own pane center, is a
            // no-op; do not promise a merge that cannot happen.
            if (m_previewPane == target)
                hideDropPreview(target);
            return;
        }
    }

    if (m_previewPane == target && m_previewZone == zone && m_overlay->isVisible())
        return;

    const int width = target->width();
    const int height = target->height();
    QRect local;
    QString label;

    switch (zone) {
    case Zone::Left:
        local = QRect(0, 0, width / 2, height);
        label = QStringLiteral("左侧分屏");
        break;
    case Zone::Right:
        local = QRect(width / 2, 0, width - width / 2, height);
        label = QStringLiteral("右侧分屏");
        break;
    case Zone::Top:
        local = QRect(0, 0, width, height / 2);
        label = QStringLiteral("上方分屏");
        break;
    case Zone::Bottom:
        local = QRect(0, height / 2, width, height - height / 2);
        label = QStringLiteral("下方分屏");
        break;
    default:
        local = QRect(0, 0, width, height);
        label = paneDrag ? QStringLiteral("合并窗格") : QStringLiteral("合并为标签");
        break;
    }

    m_previewPane = target;
    m_previewZone = zone;

    const QPoint globalTopLeft = target->mapToGlobal(local.topLeft());
    const QRect globalRect(globalTopLeft, local.size());
    m_overlay->showAt(globalRect.adjusted(-1, -1, 1, 1), label, zone == Zone::Center);
}

void WorkspaceView::hideDropPreview(Pane *target)
{
    if (target && m_previewPane && target != m_previewPane)
        return;
    if (m_overlay)
        m_overlay->fadeOut();
    m_previewPane = nullptr;
    m_previewZone = Zone::None;
}

void WorkspaceView::handleDrop(Pane *target, const QPoint &pos, const QMimeData *mime)
{
    if (!target || !mime)
        return;

    if (mime->hasFormat(QString::fromLatin1(kPaneMimeType))) {
        handlePaneDrop(target, pos, mime);
        return;
    }
    if (!mime->hasFormat(QString::fromLatin1(kTabMimeType)))
        return;

    QByteArray payload = mime->data(QString::fromLatin1(kTabMimeType));
    QDataStream stream(&payload, QIODevice::ReadOnly);
    quint64 sourceId = 0;
    qint32 index = -1;
    QString toolId;
    stream >> sourceId >> index >> toolId;

    Pane *source = Pane::findById(sourceId);
    if (!source || !target)
        return;

    const Zone zone = zoneAt(pos, target->size());
    if (zone == Zone::None)
        return;

    const bool samePane = source == target;
    if (samePane) {
        // Dropping onto the center of the same pane is a no-op.
        if (zone == Zone::Center)
            return;
    }

    const Qt::Orientation orientation =
        (zone == Zone::Left || zone == Zone::Right) ? Qt::Horizontal : Qt::Vertical;
    if (zone != Zone::Center && !canSplit(target, orientation))
        return;

    if (samePane && source->count() <= 1) {
        // Keep the sourced tab in place and open a second view of the same tool.
        // The home tab is duplicated through the home factory.
        if (zone == Zone::Center)
            return;
        if (toolId == QStringLiteral("home")) {
            splitPaneWithHomeTab(target, orientation,
                                 zone == Zone::Left || zone == Zone::Top);
            return;
        }
        if (toolId.isEmpty())
            return;
        splitPaneWithTool(target, orientation, zone == Zone::Left || zone == Zone::Top, toolId);
        return;
    }

    Pane::Tab tab = source->takeTab(index);
    if (!tab.page)
        return;

    if (zone == Zone::Center) {
        target->addExistingTab(tab);
        setActivePane(target);
        target->focusCurrentView();
    } else {
        Pane *newPane = createPane();
        newPane->addExistingTab(tab);
        if (!splitPaneWidget(target, orientation, zone == Zone::Left || zone == Zone::Top, newPane)) {
            Pane::Tab restore = newPane->takeTab(0);
            source->addExistingTab(restore);
            newPane->deleteLater();
        } else {
            setActivePane(newPane);
            newPane->focusCurrentView();
        }
    }

    if (!samePane && source->isEmpty()) {
        if (source->workspace() == this) {
            closePaneNow(source);
        } else if (WorkspaceView *sourceWorkspace = source->workspace()) {
            sourceWorkspace->closePaneIfEmpty(source);
        }
    } else {
        scheduleEmptyPaneCleanup();
    }
}

void WorkspaceView::handlePaneDrop(Pane *target, const QPoint &pos, const QMimeData *mime)
{
    if (!target || !mime)
        return;

    bool ok = false;
    const quint64 sourceId =
        mime->data(QString::fromLatin1(kPaneMimeType)).toULongLong(&ok);
    Pane *source = ok ? Pane::findById(sourceId) : nullptr;
    if (!source || source == target || source->count() == 0)
        return;

    const Zone zone = zoneAt(pos, target->size());
    if (zone == Zone::None)
        return;

    const Qt::Orientation orientation =
        (zone == Zone::Left || zone == Zone::Right) ? Qt::Horizontal : Qt::Vertical;
    if (zone != Zone::Center && !canSplit(target, orientation))
        return;

    const int activeIndex = source->currentIndex();
    QVector<Pane::Tab> tabs;
    tabs.reserve(source->count());
    while (source->count() > 0)
        tabs.append(source->takeTab(0));
    if (tabs.isEmpty())
        return;

    if (zone == Zone::Center) {
        const int firstNew = target->count();
        for (Pane::Tab &tab : tabs)
            target->addExistingTab(tab);
        target->setActiveTab(firstNew + qMax(0, activeIndex));
        setActivePane(target);
        target->focusCurrentView();
    } else {
        Pane *newPane = createPane();
        for (Pane::Tab &tab : tabs)
            newPane->addExistingTab(tab);
        newPane->setActiveTab(activeIndex);

        if (!splitPaneWidget(target, orientation,
                             zone == Zone::Left || zone == Zone::Top, newPane)) {
            QVector<Pane::Tab> restore;
            restore.reserve(newPane->count());
            while (newPane->count() > 0)
                restore.append(newPane->takeTab(0));
            for (Pane::Tab &tab : restore)
                source->addExistingTab(tab);
            if (source->count() > 0)
                source->setActiveTab(qMin(activeIndex, source->count() - 1));
            newPane->deleteLater();
            return;
        }

        setActivePane(newPane);
        newPane->focusCurrentView();
    }

    if (source->isEmpty()) {
        if (source->workspace() == this) {
            closePaneNow(source);
        } else if (WorkspaceView *sourceWorkspace = source->workspace()) {
            sourceWorkspace->closePaneIfEmpty(source);
        }
    }
}

void WorkspaceView::closePaneIfEmpty(Pane *pane)
{
    if (pane && pane->isEmpty())
        closePaneNow(pane);
}

bool WorkspaceView::shouldTearOffAt(const QPoint &globalPos) const
{
    QWidget *top = QApplication::topLevelAt(globalPos);
    if (!top)
        return true;
    QWidget *window = top->window();
    return !(window && window->property("mtoolsWindow").toBool());
}

void WorkspaceView::tearOffTab(Pane *source, int index, const QPoint &globalPos)
{
    if (!source || index < 0 || index >= source->count())
        return;

    const QSize sourceSize = source->size();
    Pane::Tab tab = source->takeTab(index);
    if (!tab.page)
        return;

    if (source->isEmpty())
        closePaneNow(source);

    auto *window = new DetachedWindow;
    window->showTabs(QVector<Pane::Tab>{tab}, 0, globalPos, sourceSize);
}

void WorkspaceView::tearOffPane(Pane *source, const QPoint &globalPos)
{
    if (!source || source->count() == 0)
        return;

    const QSize sourceSize = source->size();
    const int activeIndex = source->currentIndex();

    QVector<Pane::Tab> tabs;
    tabs.reserve(source->count());
    while (source->count() > 0)
        tabs.append(source->takeTab(0));

    if (tabs.isEmpty())
        return;

    closePaneNow(source);

    auto *window = new DetachedWindow;
    window->showTabs(tabs, activeIndex, globalPos, sourceSize);
}

bool WorkspaceView::canAcceptWorkspaceDrop(const QMimeData *mime) const
{
    if (m_root || !mime)
        return false;

    Pane *source = nullptr;
    if (mime->hasFormat(QString::fromLatin1(kPaneMimeType))) {
        bool ok = false;
        const quint64 sourceId =
            mime->data(QString::fromLatin1(kPaneMimeType)).toULongLong(&ok);
        source = ok ? Pane::findById(sourceId) : nullptr;
    } else if (mime->hasFormat(QString::fromLatin1(kTabMimeType))) {
        QByteArray payload = mime->data(QString::fromLatin1(kTabMimeType));
        QDataStream stream(&payload, QIODevice::ReadOnly);
        quint64 sourceId = 0;
        stream >> sourceId;
        source = Pane::findById(sourceId);
    }

    return source && source->count() > 0;
}

void WorkspaceView::showWorkspaceDropPreview()
{
    if (!m_overlay)
        return;
    const QRect global(mapToGlobal(QPoint(0, 0)), size());
    m_overlay->showAt(global.adjusted(6, 6, -6, -6), QStringLiteral("放回工作区"), true);
}

void WorkspaceView::clearWorkspaceDropPreview()
{
    if (m_overlay)
        m_overlay->fadeOut();
    m_previewPane = nullptr;
    m_previewZone = Zone::None;
}

void WorkspaceView::dragEnterEvent(QDragEnterEvent *event)
{
    if (!canAcceptWorkspaceDrop(event->mimeData())) {
        event->ignore();
        clearWorkspaceDropPreview();
        return;
    }
    event->setDropAction(Qt::MoveAction);
    event->accept();
    showWorkspaceDropPreview();
}

void WorkspaceView::dragMoveEvent(QDragMoveEvent *event)
{
    if (!canAcceptWorkspaceDrop(event->mimeData())) {
        event->ignore();
        clearWorkspaceDropPreview();
        return;
    }
    event->acceptProposedAction();
    showWorkspaceDropPreview();
}

void WorkspaceView::dragLeaveEvent(QDragLeaveEvent *event)
{
    Q_UNUSED(event);
    clearWorkspaceDropPreview();
}

void WorkspaceView::dropEvent(QDropEvent *event)
{
    if (!canAcceptWorkspaceDrop(event->mimeData())) {
        event->ignore();
        clearWorkspaceDropPreview();
        return;
    }

    const QMimeData *mime = event->mimeData();
    Pane *source = nullptr;
    QVector<Pane::Tab> tabs;
    int activeIndex = 0;

    if (mime->hasFormat(QString::fromLatin1(kPaneMimeType))) {
        bool ok = false;
        const quint64 sourceId =
            mime->data(QString::fromLatin1(kPaneMimeType)).toULongLong(&ok);
        source = ok ? Pane::findById(sourceId) : nullptr;
        if (!source)
            return;
        activeIndex = source->currentIndex();
        while (source->count() > 0)
            tabs.append(source->takeTab(0));
    } else {
        QByteArray payload = mime->data(QString::fromLatin1(kTabMimeType));
        QDataStream stream(&payload, QIODevice::ReadOnly);
        quint64 sourceId = 0;
        qint32 index = -1;
        QString toolId;
        stream >> sourceId >> index >> toolId;
        source = Pane::findById(sourceId);
        if (!source || index < 0 || index >= source->count())
            return;
        Pane::Tab tab = source->takeTab(index);
        if (!tab.page)
            return;
        tabs.append(tab);
    }

    if (tabs.isEmpty())
        return;

    clearWorkspaceDropPreview();

    Pane *pane = createPane();
    m_root = makePaneNode(pane);
    m_layout->addWidget(pane);
    for (Pane::Tab &tab : tabs)
        pane->addExistingTab(tab);
    pane->setActiveTab(activeIndex);
    setActivePane(pane);
    pane->focusCurrentView();
    update();

    if (source->isEmpty()) {
        if (source->workspace() == this) {
            closePaneNow(source);
        } else if (WorkspaceView *sourceWorkspace = source->workspace()) {
            sourceWorkspace->closePaneIfEmpty(source);
        }
    }

    event->acceptProposedAction();
}

void WorkspaceView::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
}
