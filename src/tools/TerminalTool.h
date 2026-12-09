#pragma once

#include <QString>
#include <QWidget>

class QCheckBox;
class ToolScaffold;
class TerminalWidget;
class ConPtySession;
class SessionRecorder;

struct ToolInfo;

class TerminalTool : public QWidget {
    Q_OBJECT
public:
    explicit TerminalTool(QWidget *parent = nullptr);
    ~TerminalTool() override;

    void setStartupDirectory(const QString &path) { m_startupDirectory = path; }

private:
    void startSession();
    void updateFooter();
    void setRecording(bool enabled);

    ToolScaffold *m_scaffold = nullptr;
    TerminalWidget *m_terminal = nullptr;
    ConPtySession *m_session = nullptr;
    SessionRecorder *m_recorder = nullptr;
    QCheckBox *m_recordCheck = nullptr;
    QString m_startupDirectory;
    QString m_state = QStringLiteral("会话已结束");
};

ToolInfo makeTerminalTool();
