#include "ui/RoundedComboBox.h"

#include <QAbstractItemView>
#include <QFrame>
#include <QPainterPath>
#include <QPalette>
#include <QRegion>
#include <QScreen>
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

    QPalette palette = itemView->palette();
    palette.setColor(QPalette::Base, QColor(QStringLiteral("#171c1f")));
    palette.setColor(QPalette::Window, QColor(QStringLiteral("#171c1f")));
    palette.setColor(QPalette::Text, QColor(QStringLiteral("#d6deda")));
    itemView->setPalette(palette);
    itemView->setAutoFillBackground(true);
    itemView->viewport()->setAutoFillBackground(true);
    itemView->viewport()->setAttribute(Qt::WA_OpaquePaintEvent, true);

    // Keep the list below the field instead of letting the current item cover
    // the combo box itself (the default behavior for non-editable combos).
    const QPoint below = mapToGlobal(QPoint(0, height() + 2));
    const QRect available = screen() ? screen()->availableGeometry() : QRect();
    if (!available.isValid()
        || below.y() + popup->height() <= available.bottom() - 4) {
        int x = below.x();
        if (available.isValid())
            x = qBound(available.left() + 4, x,
                       available.right() - popup->width() - 4);
        popup->move(x, below.y());
    }

    // Clip the private popup frame: the QComboBox drop-down container draws a
    // 1 px rectangular outline around the rounded list on some styles.
    const QRect clip = popup->rect().adjusted(1, 1, -1, -1);
    if (clip.width() <= 0 || clip.height() <= 0)
        return;

    QPainterPath path;
    path.addRoundedRect(QRectF(clip), 8.0, 8.0);
    popup->setMask(QRegion(path.toFillPolygon().toPolygon()));
}
