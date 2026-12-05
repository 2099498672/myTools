#include "ui/TabStrip.h"

#include "core/AnimProbe.h"
#include "ui/IconFactory.h"

#include <QApplication>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QVariantAnimation>

namespace {
constexpr int kStripHeight = 32;
constexpr int kTabHeight = 27;
constexpr int kTabTop = 3;
constexpr int kTabGap = 2;
constexpr int kMinTabWidth = 62;
constexpr int kMaxTabWidth = 210;
} // namespace

TabStrip::TabStrip(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(kStripHeight);
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

QSize TabStrip::sizeHint() const
{
    return QSize(240, kStripHeight);
}

QSize TabStrip::minimumSizeHint() const
{
    return QSize(80, kStripHeight);
}

void TabStrip::setTabs(const QStringList &titles, const QStringList &icons, int activeIndex)
{
    m_titles = titles;
    m_icons = icons;
    m_icons.resize(m_titles.size());
    if (m_titles.isEmpty()) {
        m_active = -1;
    } else if (activeIndex < 0 || activeIndex >= m_titles.size()) {
        m_active = 0;
    } else {
        m_active = activeIndex;
    }
    m_hover = -1;
    m_closeHover = -1;
    m_emptyDragCandidate = false;
    relayout();
    update();
}

void TabStrip::setActiveIndex(int index)
{
    if (index < -1 || index >= m_titles.size())
        return;
    m_active = index;
    if (index >= 0 && index < m_geometries.size())
        animateIndicatorTo(m_geometries[index].rect);
    else {
        m_indicatorWidth = 0.0;
        m_indicatorReady = false;
    }
    update();
}

void TabStrip::setPaneActive(bool active)
{
    if (m_paneActive == active)
        return;
    m_paneActive = active;
    update();
}

void TabStrip::endDrag()
{
    m_dragging = false;
    m_pressIndex = -1;
    update();
}

void TabStrip::relayout()
{
    m_geometries.clear();

    const int available = qMax(0, width() - 14);
    if (m_titles.isEmpty()) {
        m_indicatorLeft = 0.0;
        m_indicatorWidth = 0.0;
        m_indicatorReady = false;
        update();
        return;
    }

    QFont font = this->font();
    font.setPixelSize(12);
    const QFontMetrics metrics(font);

    QVector<int> widths;
    widths.reserve(m_titles.size());
    int total = 0;
    for (int i = 0; i < m_titles.size(); ++i) {
        int width = metrics.horizontalAdvance(m_titles[i]) + 46
            + (m_icons.value(i).isEmpty() ? 0 : 18);
        width = qBound(kMinTabWidth, width, kMaxTabWidth);
        widths.append(width);
        total += width;
    }

    const int gaps = kTabGap * qMax(0, m_titles.size() - 1);
    if (total + gaps > available && total > 0) {
        const int room = qMax(0, available - gaps);
        double scale = double(room) / double(total);
        total = 0;
        for (int i = 0; i < widths.size(); ++i) {
            widths[i] = qMax(kMinTabWidth, int(widths[i] * scale));
            total += widths[i];
        }
    }

    int x = 6;
    for (int i = 0; i < widths.size(); ++i) {
        QRect rect(x, kTabTop, widths[i], kTabHeight);
        QRect closeRect;
        if (rect.width() >= 76)
            closeRect = QRect(rect.right() - 17, rect.center().y() - 7, 14, 14);
        m_geometries.append({rect, closeRect});
        x += widths[i] + kTabGap;
    }

    if (m_active >= 0 && m_active < m_geometries.size()) {
        const QRect rect = m_geometries[m_active].rect;
        m_indicatorLeft = rect.left() + 10;
        m_indicatorWidth = qMax(0, rect.width() - 20);
        m_indicatorReady = true;
    } else {
        m_indicatorLeft = 0.0;
        m_indicatorWidth = 0.0;
        m_indicatorReady = false;
    }

    update();
}

int TabStrip::tabAt(const QPoint &pos) const
{
    for (int i = 0; i < m_geometries.size(); ++i) {
        if (m_geometries[i].rect.contains(pos))
            return i;
    }
    return -1;
}

void TabStrip::updateHover(const QPoint &pos)
{
    const int hover = tabAt(pos);
    int closeHover = -1;
    if (hover >= 0 && m_geometries[hover].closeRect.contains(pos))
        closeHover = hover;

    if (hover != m_hover || closeHover != m_closeHover) {
        m_hover = hover;
        m_closeHover = closeHover;
        update();
    }
}

void TabStrip::paintEvent(QPaintEvent *event)
{
    AnimProbe::mark("tabstrip-paint");
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QFont font = this->font();
    font.setPixelSize(12);
    painter.setFont(font);
    const QFontMetrics metrics(font);

    for (int i = 0; i < m_geometries.size(); ++i) {
        const QRect rect = m_geometries[i].rect;
        const bool active = i == m_active;
        const bool hover = i == m_hover;

        if (active) {
            painter.setPen(QPen(QColor(255, 255, 255, 14), 1));
            painter.setBrush(QColor(QStringLiteral("#1D2225")));
            painter.drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), 7, 7);
        } else if (hover) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(QStringLiteral("#181C1F")));
            painter.drawRoundedRect(rect, 7, 7);
        }

        const bool showClose = active || hover;
        const bool hasIcon = !m_icons.value(i).isEmpty();
        if (hasIcon) {
            const QColor iconColor = active ? QColor(QStringLiteral("#8AB4F8"))
                                            : QColor(QStringLiteral("#7C8782"));
            const QPixmap pixmap = IconFactory::pixmap(m_icons[i], iconColor, 14,
                                                       devicePixelRatioF());
            const qreal ratio = pixmap.devicePixelRatio();
            const int iconWidth = qRound(pixmap.width() / ratio);
            const int iconHeight = qRound(pixmap.height() / ratio);
            painter.drawPixmap(rect.left() + 10, rect.center().y() - iconHeight / 2, pixmap);
            Q_UNUSED(iconWidth);
        }

        const int textLeft = rect.left() + (hasIcon ? 30 : 11);
        const int textRight = rect.right() - (showClose ? 20 : 10);
        const QRect textRect(textLeft, rect.top(), textRight - textLeft, rect.height());
        painter.setPen(active ? QColor(QStringLiteral("#F1F6F3"))
                              : QColor(QStringLiteral("#8B948F")));
        painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
                         metrics.elidedText(m_titles[i], Qt::ElideRight, textRect.width()));

        if (showClose && !m_geometries[i].closeRect.isNull()) {
            const QRect closeRect = m_geometries[i].closeRect;
            if (i == m_closeHover) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(QStringLiteral("#2B3235")));
                painter.drawRoundedRect(closeRect, 5, 5);
            }
            painter.setPen(QPen(QColor(QStringLiteral("#7C8782")), 1.2));
            const QPoint center = closeRect.center();
            painter.drawLine(center + QPoint(-3, -3), center + QPoint(3, 3));
            painter.drawLine(center + QPoint(3, -3), center + QPoint(-3, 3));
        }
    }
}

void TabStrip::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }

    const QPoint pos = event->position().toPoint();

    for (int i = 0; i < m_geometries.size(); ++i) {
        if (!m_geometries[i].closeRect.isNull() && m_geometries[i].closeRect.contains(pos)) {
            emit tabCloseRequested(i);
            return;
        }
    }

    const int index = tabAt(pos);
    if (index >= 0) {
        m_pressIndex = index;
        m_pressPos = pos;
        m_dragging = false;
        emit tabActivated(index);
        update();
        return;
    }

    // Empty header area: drag starts a whole-pane tear-off.
    m_emptyDragCandidate = true;
    m_emptyDragStart = pos;
}

void TabStrip::mouseMoveEvent(QMouseEvent *event)
{
    const QPoint pos = event->position().toPoint();
    updateHover(pos);

    if ((event->buttons() & Qt::LeftButton) && m_pressIndex >= 0 && !m_dragging) {
        if ((pos - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
            m_dragging = true;
            emit dragStarted(m_pressIndex);
        }
    }

    if ((event->buttons() & Qt::LeftButton) && m_emptyDragCandidate) {
        if ((pos - m_emptyDragStart).manhattanLength() >= QApplication::startDragDistance()) {
            m_emptyDragCandidate = false;
            emit emptyDragStarted(event->globalPosition().toPoint());
        }
    }

    QWidget::mouseMoveEvent(event);
}

void TabStrip::mouseReleaseEvent(QMouseEvent *event)
{
    Q_UNUSED(event);
    m_pressIndex = -1;
    m_dragging = false;
    m_emptyDragCandidate = false;
    update();
}

void TabStrip::leaveEvent(QEvent *event)
{
    m_hover = -1;
    m_closeHover = -1;
    m_emptyDragCandidate = false;
    update();
    QWidget::leaveEvent(event);
}

void TabStrip::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    relayout();
}

void TabStrip::animateIndicatorTo(const QRect &tabRect)
{
    if (tabRect.isNull()) {
        m_indicatorWidth = 0.0;
        update();
        return;
    }

    const qreal targetLeft = tabRect.left() + 10;
    const qreal targetWidth = qMax(0, tabRect.width() - 20);

    if (!m_indicatorReady) {
        m_indicatorLeft = targetLeft;
        m_indicatorWidth = targetWidth;
        m_indicatorReady = true;
        update();
        return;
    }

    if (qFuzzyCompare(targetLeft, m_indicatorLeft)
        && qFuzzyCompare(targetWidth, m_indicatorWidth)) {
        return;
    }

    if (m_indicatorAnimation) {
        m_indicatorAnimation->stop();
        m_indicatorAnimation->deleteLater();
        m_indicatorAnimation = nullptr;
    }

    const qreal startLeft = m_indicatorLeft;
    const qreal startWidth = m_indicatorWidth;

    auto *animation = new QVariantAnimation(this);
    animation->setStartValue(0.0);
    animation->setEndValue(1.0);
    animation->setDuration(160);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    connect(animation, &QVariantAnimation::valueChanged, this,
            [this, startLeft, startWidth, targetLeft, targetWidth](const QVariant &value) {
                AnimProbe::mark("tab-indicator");
                const qreal t = value.toDouble();
                m_indicatorLeft = startLeft + (targetLeft - startLeft) * t;
                m_indicatorWidth = startWidth + (targetWidth - startWidth) * t;
                update();
            });
    connect(animation, &QVariantAnimation::finished, this, [this, animation] {
        if (m_indicatorAnimation == animation)
            m_indicatorAnimation = nullptr;
        animation->deleteLater();
    });

    m_indicatorAnimation = animation;
    animation->start();
}
