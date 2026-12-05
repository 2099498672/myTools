#pragma once

#include <QWidget>

class QLabel;
class QTimer;

class StatusBar : public QWidget {
    Q_OBJECT
public:
    explicit StatusBar(QWidget *parent = nullptr);

    void setBranch(const QString &branch);
    void setPath(const QString &path);
    void showMessage(const QString &message);

private:
    QWidget *makeItem(const QString &icon, QLabel **textLabel, const QString &text,
                      const QString &objectName = QStringLiteral("StatusText"));
    QWidget *makeChip(const QString &icon, const QString &text, const QString &objectName,
                      QLabel **textLabel);

    QLabel *m_branch = nullptr;
    QLabel *m_path = nullptr;
    QLabel *m_message = nullptr;
    QLabel *m_clock = nullptr;
    QTimer *m_clockTimer = nullptr;
    QTimer *m_messageTimer = nullptr;
    QString m_defaultLink;
};
