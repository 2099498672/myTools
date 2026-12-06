#pragma once

#include <QComboBox>
#include <QPointer>

class QMouseEvent;

class RoundedComboBox : public QComboBox {
public:
    explicit RoundedComboBox(QWidget *parent = nullptr);

    void setEditableInput(bool editable);
    void showPopup() override;
    void hidePopup() override;

protected:
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    bool m_editableInput = false;
    QPointer<QWidget> m_popup;
};
