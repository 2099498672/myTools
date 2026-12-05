#pragma once

#include <QDialog>
#include <QString>

class QFormLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class SvgButton;

namespace UiKit {

SvgButton *iconButton(const QString &icon, const QString &toolTip, QWidget *parent,
                      int buttonSize = 26, int iconSize = 14);

class FormDialog : public QDialog {
    Q_OBJECT
public:
    explicit FormDialog(const QString &title, QWidget *parent = nullptr);

    QFormLayout *form() const { return m_form; }
    void addRow(const QString &label, QWidget *field);
    void addWidget(QWidget *widget);
    void setPrimaryText(const QString &text);
    void setSecondaryText(const QString &text);
    QLineEdit *addLineEdit(const QString &label, const QString &value = QString());
    void setMessage(const QString &text);

    static QString promptText(QWidget *parent, const QString &title, const QString &label,
                              const QString &initial = QString(), bool *ok = nullptr);
    static bool confirm(QWidget *parent, const QString &title, const QString &message,
                        const QString &acceptText = QStringLiteral("确定"));

private:
    QLabel *m_titleLabel = nullptr;
    QLabel *m_message = nullptr;
    QFormLayout *m_form = nullptr;
    QPushButton *m_primary = nullptr;
    QPushButton *m_secondary = nullptr;
    SvgButton *m_close = nullptr;
    bool m_dragging = false;
    QPoint m_dragOffset;
};

QString promptText(QWidget *parent, const QString &title, const QString &label,
                   const QString &initial = QString(), bool *ok = nullptr);
bool confirm(QWidget *parent, const QString &title, const QString &message,
             const QString &acceptText = QStringLiteral("确定"));

} // namespace UiKit
