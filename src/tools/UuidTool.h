#pragma once

#include <QWidget>

class QPlainTextEdit;
class QSpinBox;
class QCheckBox;

class UuidTool : public QWidget {
    Q_OBJECT
public:
    explicit UuidTool(QWidget *parent = nullptr);

private:
    void generate();

    QSpinBox *m_count = nullptr;
    QCheckBox *m_upper = nullptr;
    QCheckBox *m_noDash = nullptr;
    QPlainTextEdit *m_output = nullptr;
};

struct ToolInfo;
ToolInfo makeUuidTool();
