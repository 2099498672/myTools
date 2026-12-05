#include "ui/Pane.h"

#include "core/ToolRegistry.h"
#include "ui/SvgButton.h"
#include "ui/TabStrip.h"
#include "ui/SmoothScrollArea.h"
#include "ui/WorkspaceView.h"

#include <QCursor>
#include <QDataStream>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QHash>
#include <QHBoxLayout>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStyle>
#include <QVBoxLayout>

namespace {

QHash<quint64, Pane *> g_panes;

bool hasToolDragMime(const QMimeData *mime)
{
    return mime
        && (mime->hasFormat(QString::fromLatin1(kTabMimeType))
            || mime->hasFormat(QString::fromLatin1(kPaneMimeType)));
}

bool isSelfPaneDrag(const QMimeData *mime, const Pane *pane)
{
    if (!mime || !pane || !mime->hasFormat(QString::fromLatin1(kPaneMimeType)))
        return false;
    bool ok = false;
    const quint64 id = mime->data(QString::fromLatin1(kPaneMimeType)).toULongLong(&ok);
    return ok && Pane::findById(id) == pane;
}

QPixmap tearOffCursor()
{
    QPixmap pixmap(28, 28);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(138, 180, 248, 220), 1.5));
    painter.setBrush(QColor(22, 28, 32, 242));
    painter.drawRoundedRect(QRectF(1.5, 1.5, 25, 25), 7, 7);

    painter.setPen(QPen(QColor(232, 240, 250), 2.0, Qt::SolidLine,
                        Qt::RoundCap, Qt::RoundJoin));
    painter.drawLine(QPointF(9, 19), QPointF(19, 9));
    painter.drawLine(QPointF(12, 9), QPointF(19, 9));
    painter.drawLine(QPointF(19, 9), QPointF(19, 16));
    return pixmap;
}

class ToolScrollArea : public SmoothScrollArea {
public:
    explicit ToolScrollArea(QWidget *parent = nullptr)
        : SmoothScrollArea(parent)
    {
    }

    QSize minimumSizeHint() const override { return QSize(0, 0); }
};

} // namespace

Pane::Pane(WorkspaceView *workspace, quint64 id, QWidget *parent)
    : QWidget(parent)
    , m_workspace(workspace)
    , m_id(id)
{
    setObjectName(QStringLiteral("Pane"));
    setAttribute(Qt::WA_StyledBackground, true);
    setProperty("active", false);
    setMinimumSize(220, 140);
    setAcceptDrops(true);
    setFocusPolicy(Qt::StrongFocus);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto *header = new QWidget(this);
    header->setObjectName(QStringLiteral("PaneHeader"));
    header->setAttribute(Qt::WA_StyledBackground, true);
    header->setFixedHeight(38);

    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(6, 3, 6, 2);
    headerLayout->setSpacing(2);

    m_strip = new TabStrip(header);
    headerLayout->addWidget(m_strip, 1);

    m_splitButton = new SvgButton(QStringLiteral("split-h"), header);
    m_splitButton->setFixedSize(24, 24);
    m_splitButton->setIconSize(14);
    m_splitButton->setToolTip(QStringLiteral("向右分屏"));
    m_splitButton->hide();
    headerLayout->addWidget(m_splitButton);

    m_closeButton = new SvgButton(QStringLiteral("close"), header);
    m_closeButton->setFixedSize(24, 24);
    m_closeButton->setIconSize(14);
    m_closeButton->setToolTip(QStringLiteral("关闭窗格"));
    headerLayout->addWidget(m_closeButton);

    outer->addWidget(header);

    auto *body = new QWidget(this);
    body->setObjectName(QStringLiteral("PaneBody"));
    auto *bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(8, 8, 8, 8);
    bodyLayout->setSpacing(0);

    m_stack = new QStackedWidget(body);
    m_stack->setObjectName(QStringLiteral("PaneStack"));
    bodyLayout->addWidget(m_stack);
    outer->addWidget(body, 1);

    connect(m_strip, &TabStrip::tabActivated, this, &Pane::setActiveTab);
    connect(m_strip, &TabStrip::tabCloseRequested, this, &Pane::closeTab);
    connect(m_strip, &TabStrip::dragStarted, this, &Pane::startTabDrag);
    connect(m_strip, &TabStrip::emptyDragStarted, this, [this](const QPoint &) {
        if (!m_workspace || m_tabs.isEmpty())
            return;

        auto *drag = new QDrag(this);
        auto *mime = new QMimeData;
        mime->setData(QString::fromLatin1(kPaneMimeType), QByteArray::number(m_id));
        drag->setMimeData(mime);
        drag->setDragCursor(tearOffCursor(), Qt::IgnoreAction);

        QPixmap shot = grab();
        if (!shot.isNull()) {
            shot = shot.scaled(300, 190, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            drag->setPixmap(shot);
            drag->setHotSpot(QPoint(shot.width() / 2, 18));
        }

        const Qt::DropAction action = drag->exec(Qt::MoveAction);
        const QPoint dropPos = QCursor::pos();
        delete drag;
        m_strip->endDrag();
        m_workspace->hideDropPreview();

        if (action == Qt::IgnoreAction && m_workspace->shouldTearOffAt(dropPos))
            m_workspace->tearOffPane(this, dropPos);
    });
    connect(m_closeButton, &SvgButton::clicked, this, [this] { emit requestClose(this); });
    connect(m_splitButton, &SvgButton::clicked, this, [this] {
        const QString toolId = currentToolId();
        if (!toolId.isEmpty())
            emit requestSplit(this, Qt::Horizontal, toolId);
    });

    g_panes.insert(m_id, this);
}

Pane::~Pane()
{
    g_panes.remove(m_id);
}

Pane *Pane::findById(quint64 id)
{
    return g_panes.value(id, nullptr);
}

QSize Pane::minimumSizeHint() const
{
    return QSize(220, 140);
}

int Pane::currentIndex() const
{
    return m_stack ? m_stack->currentIndex() : -1;
}

QString Pane::currentToolId() const
{
    const int index = currentIndex();
    if (index < 0 || index >= m_tabs.size())
        return QString();
    return m_tabs[index].toolId;
}

QWidget *Pane::currentView() const
{
    const int index = currentIndex();
    if (index < 0 || index >= m_tabs.size())
        return nullptr;
    return m_tabs[index].view;
}

void Pane::addTab(const QString &toolId, const QString &title, const QString &iconName,
                  QWidget *view)
{
    Tab tab;
    tab.toolId = toolId;
    tab.title = title;
    tab.iconName = iconName;
    tab.view = view;
    addExistingTab(tab);
}

void Pane::addExistingTab(Tab tab)
{
    if (!tab.view)
        return;

    if (!tab.wrapped) {
        const ToolInfo *info = ToolRegistry::instance().find(tab.toolId);
        if (!info || info->scrollable) {
            auto *scroll = new ToolScrollArea(this);
            scroll->setObjectName(QStringLiteral("ToolScroll"));
            scroll->setWidgetResizable(true);
            scroll->setFrameShape(QFrame::NoFrame);
            scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
            scroll->setWidget(tab.view);
            scroll->setMinimumWidth(0);
            if (scroll->widget())
                scroll->widget()->setMinimumWidth(0);
            scroll->setSizeAdjustPolicy(QAbstractScrollArea::AdjustIgnored);
            tab.view = scroll;
            tab.wrapped = true;
        }
    }

    m_tabs.append(tab);
    tab.view->setParent(nullptr);
    m_stack->addWidget(tab.view);
    installDropFilters(tab.view);

    refreshStrip();
    setActiveTab(int(m_tabs.size()) - 1);
}

void Pane::refreshStrip()
{
    QStringList titles;
    QStringList icons;
    titles.reserve(m_tabs.size());
    icons.reserve(m_tabs.size());
    for (const Tab &tab : m_tabs) {
        titles.append(tab.title);
        icons.append(tab.iconName);
    }
    m_strip->setTabs(titles, icons, currentIndex());
}

void Pane::detachKeepAliveTabs()
{
    for (Tab &tab : m_tabs) {
        if (!tab.keepAlive || !tab.view)
            continue;
        m_stack->removeWidget(tab.view);
        tab.view->setParent(m_workspace);
        tab.view->hide();
        tab.view = nullptr;
    }
}

Pane::Tab Pane::takeTab(int index)
{
    if (index < 0 || index >= m_tabs.size())
        return {};

    Tab tab = m_tabs.takeAt(index);
    if (tab.view) {
        m_stack->removeWidget(tab.view);
        tab.view->setParent(nullptr);
    }

    refreshStrip();
    if (!m_tabs.isEmpty()) {
        setActiveTab(qMin(index, int(m_tabs.size()) - 1));
    } else {
        m_splitButton->hide();
        m_splitButton->setEnabled(false);
        emit activeTitleChanged(QString());
        emit activeTabChanged(QString());
    }

    return tab;
}

void Pane::closeTab(int index)
{
    if (index < 0 || index >= m_tabs.size())
        return;

    Tab tab = takeTab(index);
    if (tab.view) {
        if (tab.keepAlive) {
            tab.view->setParent(m_workspace);
            tab.view->hide();
        } else {
            tab.view->deleteLater();
        }
    }

    if (m_tabs.isEmpty())
        emit becameEmpty(this);
}

void Pane::setActiveTab(int index)
{
    if (m_tabs.isEmpty())
        return;

    index = qBound(0, index, int(m_tabs.size()) - 1);
    QWidget *view = m_tabs[index].view;
    if (!view)
        return;

    m_stack->setCurrentWidget(view);
    m_strip->setActiveIndex(index);
    const QString toolId = m_tabs[index].toolId;
    m_splitButton->setVisible(true);
    m_splitButton->setEnabled(true);
    emit activeTitleChanged(m_tabs[index].title);
    emit activeTabChanged(toolId);
    emit activated(this);
}

bool Pane::hasTool(const QString &toolId) const
{
    for (const Tab &tab : m_tabs) {
        if (tab.toolId == toolId)
            return true;
    }
    return false;
}

bool Pane::activateTool(const QString &toolId)
{
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i].toolId == toolId) {
            setActiveTab(i);
            return true;
        }
    }
    return false;
}

void Pane::setPaneActive(bool active)
{
    if (property("active").toBool() == active)
        return;
    setProperty("active", active);
    style()->unpolish(this);
    style()->polish(this);
    m_strip->setPaneActive(active);
    update();
}

void Pane::focusCurrentView()
{
    QWidget *view = m_stack->currentWidget();
    if (auto *scroll = qobject_cast<QScrollArea *>(view))
        view = scroll->widget();
    if (view)
        view->setFocus();
}

void Pane::mousePressEvent(QMouseEvent *event)
{
    emit activated(this);
    QWidget::mousePressEvent(event);
}

void Pane::startTabDrag(int index)
{
    if (index < 0 || index >= m_tabs.size())
        return;

    auto *drag = new QDrag(this);
    auto *mime = new QMimeData;

    QByteArray payload;
    QDataStream stream(&payload, QIODevice::WriteOnly);
    stream << m_id << qint32(index) << m_tabs[index].toolId;
    mime->setData(QString::fromLatin1(kTabMimeType), payload);
    drag->setMimeData(mime);
    drag->setDragCursor(tearOffCursor(), Qt::IgnoreAction);

    QPixmap pixmap(180, 28);
    pixmap.fill(Qt::transparent);
    {
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(QPen(QColor(52, 60, 62), 1));
        painter.setBrush(QColor(30, 35, 38, 235));
        painter.drawRoundedRect(QRectF(0.5, 0.5, 179, 27), 7, 7);
        QFont font = this->font();
        font.setPixelSize(12);
        painter.setFont(font);
        painter.setPen(QColor(QStringLiteral("#EDF3F0")));
        painter.drawText(QRect(10, 0, 160, 28), Qt::AlignLeft | Qt::AlignVCenter,
                         m_tabs[index].title);
    }
    drag->setPixmap(pixmap);
    drag->setHotSpot(QPoint(16, 14));
    const Qt::DropAction action = drag->exec(Qt::MoveAction);
    const QPoint dropPos = QCursor::pos();

    delete drag;
    m_strip->endDrag();
    m_workspace->hideDropPreview();

    if (action == Qt::IgnoreAction && m_workspace
        && m_workspace->shouldTearOffAt(dropPos)) {
        m_workspace->tearOffTab(this, index, dropPos);
    }
}

void Pane::installDropFilters(QWidget *root)
{
    if (!root)
        return;
    root->installEventFilter(this);
    const QList<QWidget *> children = root->findChildren<QWidget *>();
    for (QWidget *child : children)
        child->installEventFilter(this);
}

bool Pane::eventFilter(QObject *watched, QEvent *event)
{
    auto *widget = qobject_cast<QWidget *>(watched);
    if (!widget)
        return QWidget::eventFilter(watched, event);

    switch (event->type()) {
    case QEvent::DragEnter: {
        auto *dragEvent = static_cast<QDragEnterEvent *>(event);
        if (!hasToolDragMime(dragEvent->mimeData())
            || isSelfPaneDrag(dragEvent->mimeData(), this))
            return false;
        dragEvent->setDropAction(Qt::MoveAction);
        dragEvent->accept();
        m_workspace->showDropPreview(this, widget->mapTo(this, dragEvent->position().toPoint()),
                                     dragEvent->mimeData());
        return true;
    }
    case QEvent::DragMove: {
        auto *dragEvent = static_cast<QDragMoveEvent *>(event);
        if (!hasToolDragMime(dragEvent->mimeData())
            || isSelfPaneDrag(dragEvent->mimeData(), this))
            return false;
        dragEvent->acceptProposedAction();
        m_workspace->showDropPreview(this, widget->mapTo(this, dragEvent->position().toPoint()),
                                     dragEvent->mimeData());
        return true;
    }
    case QEvent::DragLeave:
        m_workspace->hideDropPreview(this);
        return true;
    case QEvent::Drop: {
        auto *dropEvent = static_cast<QDropEvent *>(event);
        if (!hasToolDragMime(dropEvent->mimeData())
            || isSelfPaneDrag(dropEvent->mimeData(), this))
            return false;
        m_workspace->hideDropPreview(this);
        m_workspace->handleDrop(this, widget->mapTo(this, dropEvent->position().toPoint()),
                               dropEvent->mimeData());
        dropEvent->acceptProposedAction();
        return true;
    }
    default:
        break;
    }

    return QWidget::eventFilter(watched, event);
}

void Pane::dragEnterEvent(QDragEnterEvent *event)
{
    if (!hasToolDragMime(event->mimeData())
        || isSelfPaneDrag(event->mimeData(), this)) {
        event->ignore();
        return;
    }
    event->setDropAction(Qt::MoveAction);
    event->accept();
    m_workspace->showDropPreview(this, event->position().toPoint(), event->mimeData());
}

void Pane::dragMoveEvent(QDragMoveEvent *event)
{
    if (!hasToolDragMime(event->mimeData())
        || isSelfPaneDrag(event->mimeData(), this)) {
        event->ignore();
        return;
    }
    event->acceptProposedAction();
    m_workspace->showDropPreview(this, event->position().toPoint(), event->mimeData());
}

void Pane::dragLeaveEvent(QDragLeaveEvent *event)
{
    Q_UNUSED(event);
    m_workspace->hideDropPreview(this);
}

void Pane::dropEvent(QDropEvent *event)
{
    if (!hasToolDragMime(event->mimeData())
        || isSelfPaneDrag(event->mimeData(), this)) {
        event->ignore();
        return;
    }
    m_workspace->hideDropPreview(this);
    m_workspace->handleDrop(this, event->position().toPoint(), event->mimeData());
    event->acceptProposedAction();
}
