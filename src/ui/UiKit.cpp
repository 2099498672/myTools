#include "ui/UiKit.h"

#include "ui/SvgButton.h"
#include "ui/Theme.h"

#include <QFrame>
#include <QFormLayout>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace UiKit {

SvgButton *iconButton(const QString &icon, const QString &toolTip, QWidget *parent,
                      int buttonSize, int iconSize)
{
    auto *button = new SvgButton(icon, parent);
    button->setFixedSize(buttonSize, buttonSize);
    button->setIconSize(iconSize);
    button->setToolTip(toolTip);
    return button;
}

namespace {

void centerOnParent(QWidget *dialog, QWidget *parent)
{
    if (!parent)
        return;
    dialog->adjustSize();
    const QPoint center = parent->window()->mapToGlobal(
        QPoint((parent->window()->width() - dialog->width()) / 2,
               (parent->window()->height() - dialog->height()) / 2));
    dialog->move(center);
}

} // namespace

FormDialog::FormDialog(const QString &title, QWidget *parent)
    : QDialog(parent)
{
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setModal(true);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(14, 14, 14, 14);
    outer->setSpacing(0);

    auto *panel = new QFrame(this);
    panel->setObjectName(QStringLiteral("DialogPanel"));
    panel->setAttribute(Qt::WA_StyledBackground, true);
    outer->addWidget(panel);

    auto *shadow = new QGraphicsDropShadowEffect(panel);
    shadow->setBlurRadius(40);
    shadow->setOffset(0, 12);
    shadow->setColor(QColor(0, 0, 0, 170));
    panel->setGraphicsEffect(shadow);

    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(18, 16, 18, 16);
    layout->setSpacing(12);

    auto *header = new QHBoxLayout;
    header->setSpacing(8);
    m_titleLabel = new QLabel(title, panel);
    m_titleLabel->setObjectName(QStringLiteral("DialogTitle"));
    header->addWidget(m_titleLabel);
    header->addStretch(1);
    m_close = iconButton(QStringLiteral("close"), QStringLiteral("关闭"), panel, 24, 13);
    connect(m_close, &SvgButton::clicked, this, &QDialog::reject);
    header->addWidget(m_close);
    layout->addLayout(header);

    m_message = new QLabel(panel);
    m_message->setObjectName(QStringLiteral("DialogMessage"));
    m_message->setWordWrap(true);
    m_message->hide();
    layout->addWidget(m_message);

    m_form = new QFormLayout;
    m_form->setSpacing(10);
    m_form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    layout->addLayout(m_form);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    buttons->addStretch(1);
    m_secondary = new QPushButton(QStringLiteral("取消"), panel);
    m_secondary->setObjectName(QStringLiteral("ToolButton"));
    m_secondary->setCursor(Qt::PointingHandCursor);
    buttons->addWidget(m_secondary);
    m_primary = new QPushButton(QStringLiteral("确定"), panel);
    m_primary->setObjectName(QStringLiteral("Primary"));
    m_primary->setCursor(Qt::PointingHandCursor);
    m_primary->setDefault(true);
    buttons->addWidget(m_primary);
    layout->addLayout(buttons);

    connect(m_secondary, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_primary, &QPushButton::clicked, this, &QDialog::accept);

    setMinimumWidth(430);
}

void FormDialog::addRow(const QString &label, QWidget *field)
{
    m_form->addRow(label, field);
}

void FormDialog::addWidget(QWidget *widget)
{
    m_form->addRow(widget);
}

void FormDialog::setPrimaryText(const QString &text)
{
    m_primary->setText(text);
}

void FormDialog::setSecondaryText(const QString &text)
{
    m_secondary->setText(text);
}

QLineEdit *FormDialog::addLineEdit(const QString &label, const QString &value)
{
    auto *edit = new QLineEdit(this);
    edit->setText(value);
    edit->setObjectName(QStringLiteral("DialogInput"));
    m_form->addRow(label, edit);
    return edit;
}

void FormDialog::setMessage(const QString &text)
{
    m_message->setText(text);
    m_message->setVisible(!text.isEmpty());
}

QString FormDialog::promptText(QWidget *parent, const QString &title, const QString &label,
                               const QString &initial, bool *ok)
{
    FormDialog dialog(title, parent);
    QLineEdit *edit = dialog.addLineEdit(label, initial);
    dialog.setPrimaryText(QStringLiteral("确定"));
    dialog.setSecondaryText(QStringLiteral("取消"));
    centerOnParent(&dialog, parent);
    edit->selectAll();
    edit->setFocus();

    const bool accepted = dialog.exec() == QDialog::Accepted;
    const QString value = edit->text().trimmed();
    if (ok)
        *ok = accepted && !value.isEmpty();
    return accepted ? value : QString();
}

bool FormDialog::confirm(QWidget *parent, const QString &title, const QString &message,
                         const QString &acceptText)
{
    FormDialog dialog(title, parent);
    dialog.setMessage(message);
    dialog.setPrimaryText(acceptText);
    dialog.setSecondaryText(QStringLiteral("取消"));
    centerOnParent(&dialog, parent);
    dialog.m_primary->setFocus();
    return dialog.exec() == QDialog::Accepted;
}

QString promptText(QWidget *parent, const QString &title, const QString &label,
                   const QString &initial, bool *ok)
{
    return FormDialog::promptText(parent, title, label, initial, ok);
}

bool confirm(QWidget *parent, const QString &title, const QString &message,
             const QString &acceptText)
{
    return FormDialog::confirm(parent, title, message, acceptText);
}

} // namespace UiKit
