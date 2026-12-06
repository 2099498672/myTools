#include "ui/RoundedComboBox.h"

#include <QAbstractItemView>
#include <QFrame>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainterPath>
#include <QPalette>
#include <QRegion>
#include <QScreen>
#include <QStyle>
#include <QStyleOptionComboBox>
#include <QTimer>
#include <QWidget>

RoundedComboBox::RoundedComboBox(QWidget *parent)
    : QComboBox(parent)
{
    // Render every selector through an editable-field line edit so fixed-value
    // dropdowns look exactly like the editable baud-rate dropdown. Callers can
    // opt back into text input with setEditableInput(true).
    setEditable(true);
    setEditableInput(false);

    connect(this, &QComboBox::currentTextChanged, this, [this](const QString &) {
        QLineEdit *edit = lineEdit();
        if (!edit || !edit->isReadOnly())
            return;
        QTimer::singleShot(0, edit, [edit] {
            edit->setCursorPosition(0);
            edit->deselect();
        });
    });
}

void RoundedComboBox::setEditableInput(bool editable)
{
    QLineEdit *edit = lineEdit();
    if (!edit)
        return;

    m_editableInput = editable;
    edit->setReadOnly(!editable);
    edit->setFocusPolicy(editable ? Qt::StrongFocus : Qt::NoFocus);
    edit->setAttribute(Qt::WA_TransparentForMouseEvents, !editable);
    if (!editable) {
        edit->setCursorPosition(0);
        edit->deselect();
    }
}

void RoundedComboBox::mouseReleaseEvent(QMouseEvent *event)
{
    // Fixed-value selectors behave like a menu button: clicking the field body
    // opens the list. The arrow must go through QComboBox's native path,
    // otherwise the arrow click shows the popup twice and looks like a flicker.
    if (!m_editableInput && event->button() == Qt::LeftButton) {
        QStyleOptionComboBox option;
        initStyleOption(&option);
        const QRect arrowRect = style()->subControlRect(
            QStyle::CC_ComboBox, &option, QStyle::SC_ComboBoxArrow, this);
        if (!arrowRect.contains(event->position().toPoint())) {
            showPopup();
            event->accept();
            return;
        }
    }
    QComboBox::mouseReleaseEvent(event);
}

void RoundedComboBox::showPopup()
{
    QComboBox::showPopup();
    // Apply geometry, mask and palette before the popup gets a chance to paint
    // at its native position. Deferring this to the event loop caused a visible
    // expand/retract/expand flicker.
    polishPopup();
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
    popup->setAttribute(Qt::WA_NoSystemBackground, true);
    popup->setAutoFillBackground(false);
    popup->setProperty("roundedPopup", true);
    popup->setStyleSheet(QStringLiteral(
        "QWidget[roundedPopup=\"true\"] {"
        " background-color: #171c1f;"
        " border: 1px solid rgba(255, 255, 255, 0.10);"
        "}"));
    itemView->setFrameShape(QFrame::NoFrame);
    itemView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    itemView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    itemView->setStyleSheet(QStringLiteral(
        "QAbstractItemView { background-color: #171c1f; border: none; }"));
    itemView->viewport()->setStyleSheet(
        QStringLiteral("background-color: #171c1f;"));

    // QComboBox's private popup container can still paint a 1px rectangular
    // frame around the rounded list, most visible when there is only one item.
    if (auto *popupFrame = qobject_cast<QFrame *>(popup)) {
        popupFrame->setFrameShape(QFrame::NoFrame);
        popupFrame->setLineWidth(0);
    }
    const QList<QFrame *> frames = popup->findChildren<QFrame *>();
    for (QFrame *frame : frames) {
        if (frame == itemView)
            continue;
        frame->setFrameShape(QFrame::NoFrame);
        frame->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
    }

    // QComboBox adds private top/bottom scroller widgets to its popup. Their
    // native triangle is very visible against the dark rounded list, so hide
    // them; wheel and scrollbar scrolling still work.
    const QList<QWidget *> popupChildren = popup->findChildren<QWidget *>();
    for (QWidget *child : popupChildren) {
        if (QByteArray(child->metaObject()->className()).contains("Scroller"))
            child->hide();
    }

    QPalette palette = itemView->palette();
    palette.setColor(QPalette::Base, QColor(QStringLiteral("#171c1f")));
    palette.setColor(QPalette::Window, QColor(QStringLiteral("#171c1f")));
    palette.setColor(QPalette::Text, QColor(QStringLiteral("#d6deda")));
    itemView->setPalette(palette);
    itemView->setAutoFillBackground(true);

    QPalette viewportPalette = itemView->viewport()->palette();
    viewportPalette.setColor(QPalette::Base, QColor(QStringLiteral("#171c1f")));
    viewportPalette.setColor(QPalette::Window, QColor(QStringLiteral("#171c1f")));
    viewportPalette.setColor(QPalette::Text, QColor(QStringLiteral("#d6deda")));
    itemView->viewport()->setPalette(viewportPalette);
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

    const QRect clip = popup->rect();
    if (clip.width() <= 0 || clip.height() <= 0)
        return;

    QPainterPath path;
    path.addRoundedRect(QRectF(clip), 8.0, 8.0);
    popup->setMask(QRegion(path.toFillPolygon().toPolygon()));
}
