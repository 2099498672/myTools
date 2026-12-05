#include "ui/LogoWidget.h"

#include <QIcon>
#include <QPainter>

LogoWidget::LogoWidget(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(22, 22);
}

void LogoWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    static const QIcon icon(QStringLiteral(":/icon.png"));
    icon.paint(&painter, rect(), Qt::AlignCenter, QIcon::Normal, QIcon::Off);
}
