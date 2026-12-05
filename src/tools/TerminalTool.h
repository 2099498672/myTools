#pragma once

#include <QWidget>

class ToolScaffold;
class TerminalWidget;
class ConPtySession;

struct ToolInfo;

class TerminalTool : public QWidget {
    Q_OBJECT
public:
    explicit TerminalTool(QWidget *parent = nullptr);
    ~TerminalTool() override;

private:
    void startSession();
    void updateFooter();

    ToolScaffold *m_scaffold = nullptr;
    TerminalWidget *m_terminal = nullptr;
    ConPtySession *m_session = nullptr;
    QString m_state = QStringLiteral("会话已结束");
};

ToolInfo makeTerminalTool();
