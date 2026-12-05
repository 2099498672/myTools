#pragma once

#include <QWidget>

class QLabel;

class StatusBar : public QWidget {
    Q_OBJECT
public:
    explicit StatusBar(QWidget *parent = nullptr);

    void setPath(const QString &path);
    void showMessage(const QString &message);

private:
    QLabel *m_path = nullptr;
};
