#pragma once

#include <QWidget>

class QLineEdit;
class QLabel;
class QTimer;

class TimestampTool : public QWidget {
    Q_OBJECT
public:
    explicit TimestampTool(QWidget *parent = nullptr);

private:
    void updateNow();
    void timestampToDate();
    void dateToTimestamp();
    void copyText(const QString &text);

    QLabel *m_now = nullptr;
    QLineEdit *m_tsInput = nullptr;
    QLineEdit *m_localOut = nullptr;
    QLineEdit *m_utcOut = nullptr;
    QLineEdit *m_isoOut = nullptr;
    QLineEdit *m_dateInput = nullptr;
    QLineEdit *m_secOut = nullptr;
    QLineEdit *m_msOut = nullptr;
};

struct ToolInfo;
ToolInfo makeTimestampTool();
