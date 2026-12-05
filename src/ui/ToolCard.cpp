#include "ui/ToolCard.h"

#include "core/AnimProbe.h"
#include "ui/IconFactory.h"

#include <QApplication>
#include <QDataStream>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEnterEvent>
#include <QFocusEvent>
#include <QFontMetrics>
#include <QIODevice>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QToolTip>
#include <QVariantAnimation>

bool ToolCard::s_dragActive = false;

namespace {

QColor toneForCategory(const QString &category)
{
    if (category == QStringLiteral("文本"))
        return QColor(QStringLiteral("#8ab4f8"));
    if (category == QStringLiteral("编码"))
        return QColor(QStringLiteral("#b49cff"));
    if (category == QStringLiteral("时间"))
        return QColor(QStringLiteral("#6fd3e8"));
    if (category == QStringLiteral("开发"))
        return QColor(QStringLiteral("#7f9cf5"));
    if (category == QStringLiteral("文件"))
        return QColor(QStringLiteral("#9aafc7"));
    if (category == QStringLiteral("效率"))
        return QColor(QStringLiteral("#e3a6c8"));
    if (category == QStringLiteral("硬件"))
        return QColor(QStringLiteral("#4cc2ff"));
    if (category == QStringLiteral("网络"))
        return QColor(QStringLiteral("#9ab8ff"));
    return QColor(QStringLiteral("#8ab4f8"));
}

QColor mixColor(const QColor &a, const QColor &b, qreal t)
{
    const qreal clamped = qBound(0.0, t, 1.0);
    return QColor(
        qRound(a.red() * (1.0 - clamped) + b.red() * clamped),
        qRound(a.green() * (1.0 - clamped) + b.green() * clamped),
        qRound(a.blue() * (1.0 - clamped) + b.blue() * clamped),
        qRound(a.alpha() * (1.0 - clamped) + b.alpha() * clamped));
}

} // namespace

ToolCard::ToolCard(const ToolInfo &info, QWidget *parent)
    : QWidget(parent)
    , m_info(info)
{
    setMinimumSize(CardWidth, CardHeight);
    setMaximumSize(QWIDGETSIZE_MAX, CardHeight);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAcceptDrops(true);
    setToolTip(m_info.description);

    m_anim = new QVariantAnimation(this);
    m_anim->setDuration(140);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        AnimProbe::mark("card-anim");
        m_hover = value.toDouble();
        update();
    });
}

void ToolCard::setListMode(bool listMode)
{
    if (m_listMode == listMode)
        return;

    m_listMode = listMode;
    if (listMode) {
        setMinimumSize(0, ListHeight);
        setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        setFixedHeight(ListHeight);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    } else {
        setMinimumSize(CardWidth, CardHeight);
        setMaximumSize(QWIDGETSIZE_MAX, CardHeight);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    updateGeometry();
    update();
}

void ToolCard::setFavorite(bool favorite)
{
    if (m_favorite == favorite)
        return;
    m_favorite = favorite;
    update();
}

void ToolCard::setDragActive(bool active)
{
    m_dragActive = active;
    if (active) {
        m_focusRing = false;
        m_starHover = false;
        m_anim->stop();
        m_hover = 0.0;
        update();
    }
}

void ToolCard::animateTo(qreal target)
{
    m_anim->stop();
    m_anim->setStartValue(m_hover);
    m_anim->setEndValue(target);
    m_anim->start();
}

QRect ToolCard::starRect() const
{
    if (m_listMode)
        return QRect(width() - 36, (height() - 24) / 2, 24, 24);
    return QRect(width() - 38, 12, 24, 24);
}

QRect ToolCard::iconRect() const
{
    if (m_listMode)
        return QRect(12, (height() - 36) / 2, 36, 36);
    return QRect(14, 14, 44, 44);
}

void ToolCard::paintEvent(QPaintEvent *event)
{
    AnimProbe::mark("card-paint");
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QColor tone = toneForCategory(m_info.category);
    const qreal t = m_hover;
    const qreal radius = m_listMode ? 11.0 : 14.0;
    const QRectF outer = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const QColor baseTop(qRound(23 + 5 * t), qRound(30 + 5 * t), qRound(34 + 5 * t));
    const QColor baseBottom(qRound(16 + 4 * t), qRound(21 + 4 * t), qRound(24 + 4 * t));
    const QColor border = mixColor(QColor(255, 255, 255, 20 + int(18 * t)), tone, 0.28 * t);

    QLinearGradient background(outer.topLeft(), outer.bottomLeft());
    background.setColorAt(0.0, baseTop);
    background.setColorAt(1.0, baseBottom);
    painter.setPen(QPen(border, 1.0));
    painter.setBrush(background);
    painter.drawRoundedRect(outer, radius, radius);

    QPainterPath clip;
    clip.addRoundedRect(outer, radius, radius);
    painter.save();
    painter.setClipPath(clip);

    QRadialGradient glow(QPointF(width() - 28.0, 2.0), qMax(120, width()) * 0.72);
    glow.setColorAt(0.0, QColor(tone.red(), tone.green(), tone.blue(),
                                int(12 + 16 * t)));
    glow.setColorAt(0.55, QColor(tone.red(), tone.green(), tone.blue(), int(4 + 5 * t)));
    glow.setColorAt(1.0, QColor(tone.red(), tone.green(), tone.blue(), 0));
    painter.fillRect(rect(), glow);

    painter.setPen(QPen(QColor(255, 255, 255, 20), 1));
    painter.drawLine(QPointF(outer.left() + 14, outer.top() + 1),
                     QPointF(outer.right() - 14, outer.top() + 1));
    painter.restore();

    const QRect ir = iconRect();
    const QRectF iconShape(ir);
    painter.setPen(QPen(QColor(tone.red(), tone.green(), tone.blue(), 68), 1));
    painter.setBrush(QColor(tone.red(), tone.green(), tone.blue(), 22));
    painter.drawRoundedRect(iconShape, m_listMode ? 9 : 11, m_listMode ? 9 : 11);

    const QString iconName = m_info.icon.isEmpty() ? QStringLiteral("grid") : m_info.icon;
    const QPixmap toolIcon = IconFactory::pixmap(iconName, tone.lighter(112),
                                                 m_listMode ? 18 : 20,
                                                 devicePixelRatioF());
    if (!toolIcon.isNull()) {
        const qreal iconRatio = toolIcon.devicePixelRatio();
        const int iconW = qRound(toolIcon.width() / iconRatio);
        const int iconH = qRound(toolIcon.height() / iconRatio);
        painter.drawPixmap(ir.center().x() - iconW / 2, ir.center().y() - iconH / 2,
                           toolIcon);
    }

    const int starWidth = m_listMode ? 35 : 42;
    const int textLeft = m_listMode ? 58 : 70;
    const int textRight = width() - starWidth - 10;

    QFont titleFont = font();
    titleFont.setPixelSize(m_listMode ? 12.5 : 13.5);
    titleFont.setWeight(QFont::DemiBold);
    painter.setFont(titleFont);
    painter.setPen(QColor(QStringLiteral("#edf4f0")));
    const QFontMetrics titleMetrics(titleFont);
    const QRect titleRect(textLeft, m_listMode ? 13 : 16,
                          qMax(20, textRight - textLeft), 20);
    painter.drawText(titleRect, Qt::AlignLeft | Qt::AlignVCenter,
                     titleMetrics.elidedText(m_info.name, Qt::ElideRight, titleRect.width()));

    QFont descFont = font();
    descFont.setPixelSize(m_listMode ? 10.5 : 10.8);
    painter.setFont(descFont);
    painter.setPen(QColor(QStringLiteral("#7e8d86")));
    const QFontMetrics descMetrics(descFont);
    if (m_listMode) {
        const QRect descRect(textLeft, 35, qMax(20, textRight - textLeft), 17);
        painter.drawText(descRect, Qt::AlignLeft | Qt::AlignVCenter,
                         descMetrics.elidedText(m_info.description, Qt::ElideRight,
                                                descRect.width()));
    } else {
        const QRect descRect(textLeft, 39, qMax(20, width() - textLeft - 20), 34);
        painter.save();
        painter.setClipRect(descRect);
        painter.drawText(descRect, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop,
                         m_info.description);
        painter.restore();
    }

    QFont chipFont = font();
    chipFont.setPixelSize(9);
    painter.setFont(chipFont);
    const QFontMetrics chipMetrics(chipFont);
    const int chipWidth = chipMetrics.horizontalAdvance(m_info.category) + 14;
    const QRect chipRect(textLeft, m_listMode ? 53 : height() - 28, chipWidth, 17);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(tone.red(), tone.green(), tone.blue(), 18));
    painter.drawRoundedRect(chipRect, 5, 5);
    painter.setPen(tone.lighter(125));
    painter.drawText(chipRect, Qt::AlignCenter, m_info.category);

    if (!m_listMode && t > 0.15) {
        QFont hintFont = font();
        hintFont.setPixelSize(9.5);
        painter.setFont(hintFont);
        painter.setPen(QColor(tone.red(), tone.green(), tone.blue(), int(210 * t)));
        const QRect hintRect(width() - 68, height() - 28, 54, 17);
        painter.drawText(hintRect, Qt::AlignRight | Qt::AlignVCenter,
                         QStringLiteral("打开  →"));
    }

    const QRect sr = starRect();
    if (m_starHover) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(255, 255, 255, 16));
        painter.drawRoundedRect(sr, 6, 6);
    }
    const QColor starColor = m_favorite ? QColor(QStringLiteral("#e3c07b"))
                                        : (m_starHover ? QColor(QStringLiteral("#d5e1db"))
                                                       : QColor(QStringLiteral("#5d6964")));
    const QPixmap starPixmap = IconFactory::pixmap(
        m_favorite ? QStringLiteral("star-filled") : QStringLiteral("star"),
        starColor, 14, devicePixelRatioF());
    const qreal ratio = starPixmap.devicePixelRatio();
    const int starW = qRound(starPixmap.width() / ratio);
    const int starH = qRound(starPixmap.height() / ratio);
    painter.drawPixmap(sr.center().x() - starW / 2, sr.center().y() - starH / 2,
                       starPixmap);

    if (hasFocus() && m_focusRing) {
        painter.setPen(QPen(QColor(138, 180, 248, 130), 1.2));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(outer.adjusted(1.5, 1.5, -1.5, -1.5),
                                radius - 1, radius - 1);
    }
}

void ToolCard::enterEvent(QEnterEvent *event)
{
    QWidget::enterEvent(event);
    if (m_dragActive || s_dragActive) {
        m_anim->stop();
        m_hover = 0.0;
        update();
        return;
    }
    animateTo(1.0);
}

void ToolCard::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    m_starHover = false;
    animateTo(0.0);
}

void ToolCard::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_pressPos = event->position().toPoint();
        m_pressOnStar = starRect().contains(m_pressPos);
        m_suppressClick = false;
    }
    QWidget::mousePressEvent(event);
}

void ToolCard::mouseMoveEvent(QMouseEvent *event)
{
    const bool overStar = starRect().contains(event->position().toPoint());
    if (overStar != m_starHover) {
        m_starHover = overStar;
        update();
    }

    const QPoint pos = event->position().toPoint();
    if (m_reorderEnabled && (event->buttons() & Qt::LeftButton) && !m_pressOnStar
        && !m_dragging
        && (pos - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
        m_dragging = true;
        s_dragActive = true;
        QToolTip::hideText();

        m_hover = 0.0;
        m_starHover = false;
        m_focusRing = false;
        update();

        constexpr int shadowMargin = 18;
        const QPixmap cardShot = grab();
        const qreal dpr = cardShot.devicePixelRatio();
        QPixmap ghost((width() + shadowMargin * 2) * dpr,
                      (height() + shadowMargin * 2) * dpr);
        ghost.setDevicePixelRatio(dpr);
        ghost.fill(Qt::transparent);
        {
            QPainter painter(&ghost);
            painter.setRenderHint(QPainter::Antialiasing, true);

            // A layered, soft shadow under the floating card.
            for (int i = 10; i >= 1; --i) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(54, 122, 190, 3 + (10 - i) * 2));
                painter.drawRoundedRect(
                    QRectF(shadowMargin - i, shadowMargin - i + 8,
                           width() + i * 2, height() + i * 2),
                    13 + i, 13 + i);
            }

            painter.drawPixmap(shadowMargin, shadowMargin, cardShot);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(QColor(169, 206, 255, 55), 1.0));
            painter.drawRoundedRect(
                QRectF(shadowMargin + 0.5, shadowMargin + 0.5,
                       width() - 1.0, height() - 1.0),
                13, 13);
        }

        auto *drag = new QDrag(this);
        auto *mime = new QMimeData;
        QByteArray payload;
        QDataStream stream(&payload, QIODevice::WriteOnly);
        stream << m_info.id;
        mime->setData(QString::fromLatin1(kToolCardMimeType), payload);
        drag->setMimeData(mime);
        drag->setPixmap(ghost);
        drag->setHotSpot(m_pressPos + QPoint(shadowMargin, shadowMargin));
        emit dragStarted(this);
        const Qt::DropAction result = drag->exec(Qt::MoveAction);
        s_dragActive = false;
        delete drag;
        m_dragging = false;
        m_suppressClick = true;
        emit dragFinished(result == Qt::MoveAction);
        return;
    }

    QWidget::mouseMoveEvent(event);
}

void ToolCard::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_suppressClick) {
        m_suppressClick = false;
        return;
    }
    if (event->button() == Qt::LeftButton) {
        if (starRect().contains(event->position().toPoint())) {
            m_favorite = !m_favorite;
            update();
            emit favoriteToggled(m_info.id, m_favorite);
            return;
        }
        if (rect().contains(event->position().toPoint()))
            emit activated(m_info.id);
    }
    QWidget::mouseReleaseEvent(event);
}

void ToolCard::dragEnterEvent(QDragEnterEvent *event)
{
    if (!event->mimeData()->hasFormat(QString::fromLatin1(kToolCardMimeType))) {
        event->ignore();
        return;
    }
    event->setDropAction(Qt::MoveAction);
    event->accept();
}

void ToolCard::dragMoveEvent(QDragMoveEvent *event)
{
    if (!event->mimeData()->hasFormat(QString::fromLatin1(kToolCardMimeType))) {
        event->ignore();
        return;
    }
    event->acceptProposedAction();
}

void ToolCard::dropEvent(QDropEvent *event)
{
    if (!event->mimeData()->hasFormat(QString::fromLatin1(kToolCardMimeType))) {
        event->ignore();
        return;
    }
    event->acceptProposedAction();
}

void ToolCard::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter
        || event->key() == Qt::Key_Space) {
        emit activated(m_info.id);
        return;
    }
    QWidget::keyPressEvent(event);
}

void ToolCard::focusInEvent(QFocusEvent *event)
{
    m_focusRing = !s_dragActive
        && (event->reason() == Qt::TabFocusReason
            || event->reason() == Qt::BacktabFocusReason
            || event->reason() == Qt::ShortcutFocusReason);
    QWidget::focusInEvent(event);
    update();
}

void ToolCard::focusOutEvent(QFocusEvent *event)
{
    m_focusRing = false;
    QWidget::focusOutEvent(event);
    update();
}

