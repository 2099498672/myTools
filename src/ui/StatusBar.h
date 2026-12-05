#pragma once

#include <QWidget>

class QLabel;

class StatusBar : public QWidget {
    Q_OBJECT
public:
    explicit StatusBar(QWidget *parent = nullptr);

    void setBranch(const QString &branch);
    void setPath(const QString &path);
    void showMessage(const QString &message);

private:
    QLabel *m_branch = nullptr;
    QLabel *m_path = nullptr;
};
