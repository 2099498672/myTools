#pragma once

#include <QComboBox>

class RoundedComboBox : public QComboBox {
public:
    explicit RoundedComboBox(QWidget *parent = nullptr);

    void showPopup() override;

private:
    void polishPopup();
};
