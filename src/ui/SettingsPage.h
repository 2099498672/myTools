#pragma once

#include <QWidget>

class RoundedComboBox;

class SettingsPage : public QWidget {
    Q_OBJECT
public:
    explicit SettingsPage(QWidget *parent = nullptr);

signals:
    void closeActionChanged(bool toTray);

private:
    RoundedComboBox *m_closeAction = nullptr;
};
