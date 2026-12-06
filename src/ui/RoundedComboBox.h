#pragma once

#include <QComboBox>

class QMouseEvent;

class RoundedComboBox : public QComboBox {
public:
    explicit RoundedComboBox(QWidget *parent = nullptr);

    void setEditableInput(bool editable);
    void showPopup() override;

protected:
    void mouseReleaseEvent(QMouseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void polishPopup();

    bool m_editableInput = false;
};
