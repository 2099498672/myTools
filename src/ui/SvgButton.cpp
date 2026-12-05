#include "ui/SvgButton.h"

#include "ui/IconFactory.h"

#include <QEnterEvent>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>

SvgButton::SvgButton(const QString &iconName, QWidget *parent)
    : QAbstractButton(parent)
    , m_iconName(iconName)
    , m_normal(QColor(QStringLiteral("#6F7975")))
    , m_hover(QColor(QStringLiteral("#E6EBE8")))
    , m_checked(QColor(QStringLiteral("#8AB4F8")))
{
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void SvgButton::setIconName(const QString &name)
{
    m_iconName = name;
    update();
}

void SvgButton::setColors(const QColor &normal, const QColor &hover, const QColor &checked)
{
    m_normal = normal;
    m_hover = hover;
    if (checked.isValid())
        m_checked = checked;
    update();
}

void SvgButton::setDanger(bool danger)
{
    m_danger = danger;
    update();
}

void SvgButton::setSquare(bool square)
{
    m_square = square;
    update();
}

void SvgButton::setIconSize(int size)
{
    m_iconSize = size;
    update();
}

void SvgButton::setChromeStyle(bool chrome)
{
    m_chrome = chrome;
    update();
}

QSize SvgButton::sizeHint() const
{
    return QSize(m_iconSize + 16, m_iconSize + 16);
}

void SvgButton::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    if (m_chrome) {
        painter.fillRect(rect(), QColor(QStringLiteral("#000000")));
        painter.setPen(QColor(255, 255, 255, 17));
        painter.drawLine(0, height() - 1, width() - 1, height() - 1);

        if (m_hovered) {
            const QRectF hoverRect = QRectF(rect()).adjusted(4.0, 4.0, -4.0, -4.0);
            QPainterPath path;
            path.addRoundedRect(hoverRect, 7.0, 7.0);
            if (m_danger) {
                QLinearGradient gradient(hoverRect.topLeft(), hoverRect.bottomLeft());
                gradient.setColorAt(0.0, QColor(232, 78, 66, 58));
                gradient.setColorAt(1.0, QColor(176, 36, 26, 38));
                painter.fillPath(path, gradient);
                painter.setPen(QPen(QColor(255, 122, 110, 46), 1.0));
                painter.drawPath(path);
            } else {
                painter.fillPath(path, QColor(255, 255, 255, 16));
            }
        }
    } else {
        QColor background;
        if (isChecked()) {
            background = QColor(138, 180, 248, 26);
        } else if (m_hovered) {
            background = QColor(255, 255, 255, 14);
        }

        if (background.alpha() > 0) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(background);
            const qreal radius = m_square ? 0.0 : 7.0;
            painter.drawRoundedRect(rect(), radius, radius);
        }
    }

    QColor color = isChecked() ? m_checked : (m_hovered ? m_hover : m_normal);
    if (m_chrome && m_hovered)
        color = m_danger ? QColor(QStringLiteral("#FFB4AC")) : QColor(QStringLiteral("#E6EBE8"));
    if (!isEnabled())
        color.setAlpha(80);

    const QPixmap pixmap = IconFactory::pixmap(m_iconName, color, m_iconSize,
                                               devicePixelRatioF());
    if (pixmap.isNull())
        return;

    const qreal pixelRatio = pixmap.devicePixelRatio();
    const int width = qRound(pixmap.width() / pixelRatio);
    const int height = qRound(pixmap.height() / pixelRatio);
    painter.drawPixmap((this->width() - width) / 2, (this->height() - height) / 2, pixmap);
}

void SvgButton::enterEvent(QEnterEvent *event)
{
    m_hovered = true;
    update();
    emit hoverChanged(true);
    QAbstractButton::enterEvent(event);
}

void SvgButton::leaveEvent(QEvent *event)
{
    m_hovered = false;
    update();
    emit hoverChanged(false);
    QAbstractButton::leaveEvent(event);
}

