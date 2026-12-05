#include "ui/RoundedComboBox.h"

#include <QAbstractItemView>
#include <QFrame>
#include <QPainterPath>
#include <QRegion>
#include <QTimer>
#include <QWidget>

RoundedComboBox::RoundedComboBox(QWidget *parent)
    : QComboBox(parent)
{
}

void RoundedComboBox::showPopup()
{
    QComboBox::showPopup();
    QTimer::singleShot(0, this, &RoundedComboBox::polishPopup);
}

void RoundedComboBox::polishPopup()
{
    QAbstractItemView *itemView = view();
    if (!itemView)
        return;

    QWidget *popup = itemView->window();
    if (!popup || popup == this)
        return;

    popup->setAttribute(Qt::WA_TranslucentBackground, true);
    itemView->setFrameShape(QFrame::NoFrame);
    itemView->setAttribute(Qt::WA_TranslucentBackground, true);

    // Clip the private popup frame: the QComboBox drop-down container draws a
    // 1 px rectangular outline around the rounded list on some styles.
    const QRect clip = popup->rect().adjusted(1, 1, -1, -1);
    if (clip.width() <= 0 || clip.height() <= 0)
        return;

    QPainterPath path;
    path.addRoundedRect(QRectF(clip), 8.0, 8.0);
    popup->setMask(QRegion(path.toFillPolygon().toPolygon()));
}
