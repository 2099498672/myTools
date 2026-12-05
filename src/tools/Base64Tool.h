#pragma once

#include <QWidget>

class QPlainTextEdit;
class QLabel;

class Base64Tool : public QWidget {
    Q_OBJECT
public:
    explicit Base64Tool(QWidget *parent = nullptr);

private:
    void encode();
    void decode();
    void swap();
    void report(bool ok, const QString &message);

    QPlainTextEdit *m_input = nullptr;
    QPlainTextEdit *m_output = nullptr;
    QLabel *m_status = nullptr;
};

struct ToolInfo;
ToolInfo makeBase64Tool();
