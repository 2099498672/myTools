#pragma once

#include <QWidget>

class QPlainTextEdit;
class QLabel;

class JsonTool : public QWidget {
    Q_OBJECT
public:
    explicit JsonTool(QWidget *parent = nullptr);

private:
    void apply(bool pretty);

    QPlainTextEdit *m_input = nullptr;
    QPlainTextEdit *m_output = nullptr;
    QLabel *m_status = nullptr;
};

struct ToolInfo;
ToolInfo makeJsonTool();
