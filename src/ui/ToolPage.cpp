#include "ui/ToolPage.h"

#include "core/ToolRegistry.h"
#include "ui/SmoothScrollArea.h"

#include <QFrame>
#include <QScrollArea>
#include <QVBoxLayout>

#include <utility>

namespace {

class ToolScrollArea : public SmoothScrollArea {
public:
    explicit ToolScrollArea(QWidget *parent = nullptr)
        : SmoothScrollArea(parent)
    {
    }

    QSize minimumSizeHint() const override { return QSize(0, 0); }
};

} // namespace

ToolPage::ToolPage(QString toolId, QString title, QString iconName, QWidget *content,
                   bool scrollable, bool keepAlive, QWidget *parent)
    : QWidget(parent)
    , m_toolId(std::move(toolId))
    , m_title(std::move(title))
    , m_iconName(std::move(iconName))
    , m_content(content)
    , m_keepAlive(keepAlive)
{
    setObjectName(QStringLiteral("ToolPage"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    if (!content)
        return;

    if (scrollable) {
        auto *scroll = new ToolScrollArea(this);
        scroll->setObjectName(QStringLiteral("ToolScroll"));
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        scroll->setWidget(content);
        scroll->setMinimumWidth(0);
        if (scroll->widget())
            scroll->widget()->setMinimumWidth(0);
        scroll->setSizeAdjustPolicy(QAbstractScrollArea::AdjustIgnored);
        m_scroll = scroll;
        layout->addWidget(scroll);
    } else {
        layout->addWidget(content);
    }

    // A keep-alive page detaches its content with hide() before it is wrapped
    // again; make sure the reused content becomes visible with the new page.
    content->show();
}

ToolPage::ToolPage(const ToolInfo &info, QWidget *content, QWidget *parent)
    : ToolPage(info.id, info.name, info.icon, content, info.scrollable,
               info.keepAlive, parent)
{
}

void ToolPage::setTitle(const QString &title)
{
    if (m_title == title)
        return;
    m_title = title;
    emit titleChanged(m_title);
}

void ToolPage::setIconName(const QString &iconName)
{
    if (m_iconName == iconName)
        return;
    m_iconName = iconName;
    emit iconChanged(m_iconName);
}

void ToolPage::setFocusHandler(std::function<void()> handler)
{
    m_focusHandler = std::move(handler);
}

void ToolPage::setCloseGuard(std::function<bool()> guard)
{
    m_closeGuard = std::move(guard);
}

void ToolPage::setCloseHandler(std::function<void()> handler)
{
    m_closeHandler = std::move(handler);
}

void ToolPage::focusDefault()
{
    if (m_focusHandler) {
        m_focusHandler();
        return;
    }
    if (m_content)
        m_content->setFocus(Qt::OtherFocusReason);
}

bool ToolPage::canClose() const
{
    return !m_closeGuard || m_closeGuard();
}

void ToolPage::aboutToClose()
{
    if (m_closeHandler)
        m_closeHandler();
}

QWidget *ToolPage::takeContent()
{
    if (!m_content)
        return nullptr;

    QWidget *content = m_content;
    m_content = nullptr;
    if (m_scroll) {
        m_scroll->takeWidget();
        m_scroll = nullptr;
    } else {
        if (auto *layout = this->layout())
            layout->removeWidget(content);
        content->setParent(nullptr);
    }
    return content;
}

ToolPage *ToolPage::of(QWidget *content)
{
    for (QWidget *widget = content; widget; widget = widget->parentWidget()) {
        if (auto *page = qobject_cast<ToolPage *>(widget))
            return page;
    }
    return nullptr;
}
