#include "ui/ActivityBar.h"

#include "ui/IconFactory.h"
#include "ui/Shortcuts.h"

#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>

namespace {

constexpr int kBarWidth = 52;
constexpr int kItemSize = 36;
constexpr int kItemGap = 4;
constexpr int kTopPadding = 8;
constexpr int kBottomPadding = 8;

} // namespace

ActivityBar::ActivityBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("ActivityBar"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedWidth(kBarWidth);
    setMouseTracking(true);
    setCursor(Qt::ArrowCursor);

    m_top.append({QStringLiteral("home"), QStringLiteral("grid"),
                  QStringLiteral("全部工具"), true, false, {}});
    m_top.append({QString(), QString(), QString(), false, true, {}});
    m_top.append({QStringLiteral("terminal"), QStringLiteral("terminal"),
                  QStringLiteral("终端 (%1)")
                      .arg(QString::fromLatin1(Shortcuts::kTerminalDefault)),
                  true, false, {}});
    m_top.append({QStringLiteral("ssh"), QStringLiteral("monitor"),
                  QStringLiteral("SSH 会话"), true, false, {}});
    m_top.append({QStringLiteral("serial"), QStringLiteral("usb"),
                  QStringLiteral("串口工具"), true, false, {}});
    m_top.append({QStringLiteral("clipboard"), QStringLiteral("clipboard"),
                  QStringLiteral("剪贴板"), true, false, {}});
    m_top.append({QStringLiteral("explorer"), QStringLiteral("folder"),
                  QStringLiteral("文件资源管理器"), true, false, {}});
    m_top.append({QStringLiteral("browser"), QStringLiteral("globe"),
                  QStringLiteral("浏览器"), true, false, {}});
    m_top.append({QStringLiteral("calc"), QStringLiteral("calculator"),
                  QStringLiteral("计算器"), true, false, {}});

    m_bottom.append({QStringLiteral("command"), QStringLiteral("command"),
                     QStringLiteral("命令面板"), false, false, {}});
    m_bottom.append({QStringLiteral("settings"), QStringLiteral("sliders"),
                     QStringLiteral("设置"), true, false, {}});

    relayout();
}

void ActivityBar::setActive(const QString &id)
{
    if (m_active == id)
        return;
    m_active = id;
    update();
}

void ActivityBar::setItemTip(const QString &id, const QString &tip)
{
    bool changed = false;
    for (Item &item : m_top) {
        if (item.id == id) {
            item.tip = tip;
            changed = true;
        }
    }
    for (Item &item : m_bottom) {
        if (item.id == id) {
            item.tip = tip;
            changed = true;
        }
    }

    if (!changed || m_hover < 0)
        return;

    const Item &hovered =
        m_hover < m_top.size() ? m_top[m_hover] : m_bottom[m_hover - m_top.size()];
    if (hovered.id == id)
        setToolTip(tip);
}

void ActivityBar::relayout()
{
    int y = kTopPadding;
    for (Item &item : m_top) {
        if (item.separator) {
            item.rect = QRect((kBarWidth - 24) / 2, y + 3, 24, 1);
            y += 1 + 6;
            continue;
        }
        item.rect = QRect((kBarWidth - kItemSize) / 2, y, kItemSize, kItemSize);
        y += kItemSize + kItemGap;
    }

    int bottom = height() - kBottomPadding;
    for (int i = m_bottom.size() - 1; i >= 0; --i) {
        Item &item = m_bottom[i];
        item.rect = QRect((kBarWidth - kItemSize) / 2, bottom - kItemSize,
                          kItemSize, kItemSize);
        bottom -= kItemSize + kItemGap;
    }
}

int ActivityBar::itemAt(const QPoint &pos) const
{
    for (int i = 0; i < m_top.size(); ++i) {
        if (!m_top[i].separator && m_top[i].rect.contains(pos))
            return i;
    }
    for (int i = 0; i < m_bottom.size(); ++i) {
        if (m_bottom[i].rect.contains(pos))
            return m_top.size() + i;
    }
    return -1;
}

void ActivityBar::paintItem(QPainter &painter, const Item &item, bool hover) const
{
    if (item.separator) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(255, 255, 255, 17));
        painter.drawRoundedRect(QRectF(item.rect), 1, 1);
        return;
    }

    const bool active = item.checkable && item.id == m_active;

    if (active) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(138, 180, 248, 26));
        painter.drawRoundedRect(QRectF(item.rect), 9, 9);
    } else if (hover) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(255, 255, 255, 14));
        painter.drawRoundedRect(QRectF(item.rect), 9, 9);
    }

    QColor color(QStringLiteral("#6f7975"));
    if (active)
        color = QColor(QStringLiteral("#8ab4f8"));
    else if (hover)
        color = QColor(QStringLiteral("#e8eef6"));

    const QPixmap pixmap = IconFactory::pixmap(item.icon, color, 18, devicePixelRatioF());
    const qreal ratio = pixmap.devicePixelRatio();
    const int width = qRound(pixmap.width() / ratio);
    const int height = qRound(pixmap.height() / ratio);
    painter.drawPixmap(item.rect.center().x() - width / 2,
                       item.rect.center().y() - height / 2, pixmap);
}

void ActivityBar::paintEvent(QPaintEvent *event)
{
    QWidget::paintEvent(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    for (int i = 0; i < m_top.size(); ++i)
        paintItem(painter, m_top[i], i == m_hover);
    for (int i = 0; i < m_bottom.size(); ++i)
        paintItem(painter, m_bottom[i], m_top.size() + i == m_hover);
}

void ActivityBar::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    relayout();
}

void ActivityBar::mouseMoveEvent(QMouseEvent *event)
{
    const int hover = itemAt(event->position().toPoint());
    if (hover != m_hover) {
        m_hover = hover;
        if (hover >= 0) {
            const Item &item = hover < m_top.size()
                ? m_top[hover] : m_bottom[hover - m_top.size()];
            setToolTip(item.tip);
            setCursor(Qt::PointingHandCursor);
        } else {
            setToolTip(QString());
            setCursor(Qt::ArrowCursor);
        }
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void ActivityBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        const int index = itemAt(event->position().toPoint());
        if (index >= 0) {
            const Item &item = index < m_top.size()
                ? m_top[index] : m_bottom[index - m_top.size()];
            emit actionTriggered(item.id);
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void ActivityBar::leaveEvent(QEvent *event)
{
    m_hover = -1;
    setToolTip(QString());
    setCursor(Qt::ArrowCursor);
    update();
    QWidget::leaveEvent(event);
}
