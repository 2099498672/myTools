#pragma once

#include <QWidget>

class QComboBox;
class QLabel;
class SvgButton;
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
    void restartSession();
    void updateFooter();

    ToolScaffold *m_scaffold = nullptr;
    TerminalWidget *m_terminal = nullptr;
    ConPtySession *m_session = nullptr;
    QComboBox *m_shellCombo = nullptr;
    QString m_state = QStringLiteral("会话已结束");
};

ToolInfo makeTerminalTool();
