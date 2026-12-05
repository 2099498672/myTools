#include "ui/SmoothScrollArea.h"

#include "core/AnimProbe.h"
#include <QApplication>
#include <QEasingCurve>
#include <QPropertyAnimation>
#include <QScrollBar>
#include <QWheelEvent>

SmoothScrollArea::SmoothScrollArea(QWidget *parent)
    : QScrollArea(parent)
{
    connect(verticalScrollBar(), &QScrollBar::sliderPressed, this,
            &SmoothScrollArea::stopWheelAnimation);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this,
            [] { AnimProbe::mark("smooth-scroll"); });
}

void SmoothScrollArea::wheelEvent(QWheelEvent *event)
{
    QScrollBar *bar = verticalScrollBar();
    if (!bar || bar->maximum() <= bar->minimum()
        || !event->pixelDelta().isNull()
        || event->angleDelta().x() != 0
        || event->modifiers().testFlag(Qt::ControlModifier)
        || event->modifiers().testFlag(Qt::ShiftModifier)) {
        QScrollArea::wheelEvent(event);
        return;
    }

    const int steps = event->angleDelta().y() / 120;
    if (steps == 0) {
        QScrollArea::wheelEvent(event);
        return;
    }

    const int distance = qMax(60, QApplication::wheelScrollLines() * 20);
    const int target = qBound(bar->minimum(), bar->value() - steps * distance,
                              bar->maximum());
    if (target == bar->value()) {
        event->accept();
        return;
    }

    stopWheelAnimation();

    auto *animation = new QPropertyAnimation(bar, "value", this);
    animation->setDuration(170);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    animation->setStartValue(bar->value());
    animation->setEndValue(target);
    connect(animation, &QPropertyAnimation::finished, this, [this, animation] {
        if (m_wheelAnimation == animation)
            m_wheelAnimation = nullptr;
        animation->deleteLater();
    });
    m_wheelAnimation = animation;
    animation->start();
    event->accept();
}

void SmoothScrollArea::stopWheelAnimation()
{
    if (!m_wheelAnimation)
        return;
    m_wheelAnimation->stop();
    m_wheelAnimation->deleteLater();
    m_wheelAnimation = nullptr;
}
