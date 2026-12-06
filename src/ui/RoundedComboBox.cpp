#include "ui/RoundedComboBox.h"

#include <QAbstractItemView>
#include <QFrame>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMetaObject>
#include <QMouseEvent>
#include <QScreen>
#include <QStyle>
#include <QStyleOptionComboBox>
#include <QTimer>
#include <QVBoxLayout>

namespace {

class ComboPopup : public QWidget {
public:
    explicit ComboPopup(RoundedComboBox *combo)
        : QWidget(combo, Qt::Popup | Qt::FramelessWindowHint
                              | Qt::NoDropShadowWindowHint)
        , m_combo(combo)
    {
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAttribute(Qt::WA_DeleteOnClose, true);
        setObjectName(QStringLiteral("ComboPopup"));

        auto *panel = new QFrame(this);
        panel->setObjectName(QStringLiteral("ComboPopupPanel"));
        panel->setAttribute(Qt::WA_StyledBackground, true);
        auto *panelLayout = new QVBoxLayout(panel);
        panelLayout->setContentsMargins(5, 5, 5, 5);
        panelLayout->setSpacing(0);

        m_list = new QListWidget(panel);
        m_list->setObjectName(QStringLiteral("ComboPopupList"));
        m_list->setFrameShape(QFrame::NoFrame);
        m_list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_list->setSelectionMode(QAbstractItemView::SingleSelection);
        m_list->setSelectionBehavior(QAbstractItemView::SelectRows);
        m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_list->setUniformItemSizes(true);
        m_list->setIconSize(QSize(16, 16));
        m_list->installEventFilter(this);
        m_list->viewport()->installEventFilter(this);
        panelLayout->addWidget(m_list);

        connect(m_list, &QListWidget::itemClicked, this,
                [this](QListWidgetItem *item) { acceptItem(item); });
        connect(m_list, &QListWidget::itemActivated, this,
                [this](QListWidgetItem *item) { acceptItem(item); });
    }

    void showFor(RoundedComboBox *combo)
    {
        m_combo = combo;
        for (int i = 0; i < combo->count(); ++i) {
            auto *item =
                new QListWidgetItem(combo->itemIcon(i), combo->itemText(i), m_list);
            item->setData(Qt::UserRole, i);
        }

        const int current = qBound(0, combo->currentIndex(), m_list->count() - 1);
        if (m_list->count() > 0)
            m_list->setCurrentRow(current);

        const int rowHeight =
            m_list->count() > 0 ? qMax(24, m_list->sizeHintForRow(0)) : 28;
        const int rows = qBound(1, m_list->count(), 10);
        const int contentWidth = qMax(80, m_list->sizeHintForColumn(0) + 6);
        const int popupWidth = qMax(combo->width(), contentWidth + 10);
        const int listWidth = popupWidth - 10;
        // A little extra vertical room avoids a 1-2px residual scroll range on
        // lists that already show every item.
        const int listHeight = rows * rowHeight + 6;
        m_list->setFixedSize(listWidth, listHeight);

        QWidget *panel = m_list->parentWidget();
        const int panelWidth = listWidth + 10;
        const int panelHeight = listHeight + 10;

        const QPoint comboTop = combo->mapToGlobal(QPoint(0, 0));
        const QRect comboRect(comboTop, combo->size());
        QScreen *screen = combo->screen();
        const QRect available =
            screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);

        const int maxX =
            qMax(available.left() + 4, available.right() - panelWidth - 3);
        const int x = qBound(available.left() + 4, comboTop.x(), maxX);
        int y = comboTop.y() + combo->height() + 2;
        if (y + panelHeight > available.bottom() - 4) {
            y = comboTop.y() - panelHeight - 2;
            if (y < available.top() + 4)
                y = qMax(available.top() + 4,
                         available.bottom() - panelHeight - 4);
        }

        const QRect panelRect(QPoint(x, y), QSize(panelWidth, panelHeight));
        // Include the field itself in the popup window so clicking the field
        // again stays inside the popup instead of closing it on mouse press.
        const QRect popupRect = comboRect.united(panelRect);
        setGeometry(popupRect);
        panel->setGeometry(panelRect.translated(-popupRect.topLeft()));

        show();
        raise();
        m_list->setFocus(Qt::PopupFocusReason);
        if (m_list->count() <= 10) {
            // All items fit: show the list from its first item. Centering the
            // current item would leave an empty black row below short lists.
            m_list->scrollToTop();
        } else if (QListWidgetItem *item = m_list->currentItem()) {
            m_list->scrollToItem(item, QAbstractItemView::EnsureVisible);
        }
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && m_combo) {
            const QRect comboRect(m_combo->mapToGlobal(QPoint(0, 0)),
                                  m_combo->size());
            if (comboRect.contains(event->globalPosition().toPoint())) {
                // The field is part of the popup window only to keep this click
                // from closing the popup. Do not toggle it again.
                event->accept();
                return;
            }
        }
        if (!childAt(event->position().toPoint())) {
            close();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if ((watched == m_list || watched == m_list->viewport())
            && event->type() == QEvent::Wheel && m_list->count() <= 10) {
            // Every item already fits; do not let the list drift a few pixels.
            event->accept();
            return true;
        }
        if (watched == m_list && event->type() == QEvent::KeyPress) {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            if (keyEvent->key() == Qt::Key_Return
                || keyEvent->key() == Qt::Key_Enter) {
                acceptItem(m_list->currentItem());
                return true;
            }
            if (keyEvent->key() == Qt::Key_Escape) {
                close();
                return true;
            }
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    void acceptItem(QListWidgetItem *item)
    {
        if (!item || !m_combo) {
            close();
            return;
        }

        const int index = item->data(Qt::UserRole).toInt();
        if (index < 0 || index >= m_combo->count()) {
            close();
            return;
        }

        m_combo->setCurrentIndex(index);
        QMetaObject::invokeMethod(m_combo, "activated", Qt::DirectConnection,
                                  Q_ARG(int, index));
        close();
    }

    RoundedComboBox *m_combo = nullptr;
    QListWidget *m_list = nullptr;
};

} // namespace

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
    // All arrow clicks (and every click on a fixed-value field) open our own
    // popup. Never let QComboBox create its native popup as well, otherwise the
    // arrow click can show, hide and re-show the list.
    if (event->button() == Qt::LeftButton) {
        QStyleOptionComboBox option;
        initStyleOption(&option);
        const QRect arrowRect = style()->subControlRect(
            QStyle::CC_ComboBox, &option, QStyle::SC_ComboBoxArrow, this);
        if (arrowRect.contains(event->position().toPoint()) || !m_editableInput) {
            showPopup();
            event->accept();
            return;
        }
    }
    QComboBox::mouseReleaseEvent(event);
}

void RoundedComboBox::showPopup()
{
    if (m_popup && m_popup->isVisible())
        return;
    if (m_popup)
        m_popup->close();
    if (count() == 0 || !isEnabled())
        return;

    auto *popup = new ComboPopup(this);
    m_popup = popup;
    popup->showFor(this);
}

void RoundedComboBox::hidePopup()
{
    if (m_popup)
        m_popup->close();
    QComboBox::hidePopup();
}
