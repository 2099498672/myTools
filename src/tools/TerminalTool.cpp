#include "tools/TerminalTool.h"

#include "core/ConPtySession.h"
#include "core/SessionRecorder.h"
#include "core/ToolRegistry.h"
#include "ui/TerminalWidget.h"
#include "ui/ToolScaffold.h"

#include <QCheckBox>
#include <QFileInfo>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

TerminalTool::TerminalTool(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_scaffold = new ToolScaffold(this);
    m_scaffold->setToolbarVisible(true);
    layout->addWidget(m_scaffold);

    auto *toolbar = m_scaffold->toolbar();
    toolbar->addStretch(1);
    m_recordCheck = new QCheckBox(QStringLiteral("记录到文件"), this);
    m_recordCheck->setToolTip(QStringLiteral("记录当前终端输出到文件"));
    toolbar->addWidget(m_recordCheck);

    m_terminal = new TerminalWidget(this);
    m_scaffold->content()->addWidget(m_terminal, 1);
    setFocusProxy(m_terminal);

    m_session = new ConPtySession(this);
    m_recorder = new SessionRecorder(SessionRecorder::Kind::Terminal, this);
    connect(m_terminal, &TerminalWidget::input, m_session, &ConPtySession::write);
    connect(m_session, &ConPtySession::dataReceived, m_terminal, &TerminalWidget::feed,
            Qt::QueuedConnection);
    connect(m_session, &ConPtySession::dataReceived, m_recorder,
            &SessionRecorder::appendBytes, Qt::QueuedConnection);
    connect(m_recordCheck, &QCheckBox::toggled, this, &TerminalTool::setRecording);
    connect(m_terminal, &TerminalWidget::gridResized, m_session, &ConPtySession::resize);
    connect(m_terminal, &TerminalWidget::gridResized, this,
            [this](int, int) { updateFooter(); });
    connect(m_session, &ConPtySession::exited, this, [this](int) {
        m_state = QStringLiteral("会话已结束");
        if (m_recordCheck && m_recordCheck->isChecked())
            m_recordCheck->setChecked(false);
        updateFooter();
    });
    connect(m_terminal, &TerminalWidget::titleChanged, this, [this](const QString &) {
        updateFooter();
    });

    QTimer::singleShot(0, this, &TerminalTool::startSession);
}

TerminalTool::~TerminalTool()
{
    if (m_session)
        m_session->stop();
}

void TerminalTool::startSession()
{
    if (!m_terminal)
        return;

    m_state = QStringLiteral("正在启动…");
    updateFooter();

    QString startCommand = qEnvironmentVariable("MYTOOL_SHELL");
    if (startCommand.isEmpty())
        startCommand = QStringLiteral("powershell.exe -NoLogo");
    if (!m_session->start(m_terminal->columns(), m_terminal->rows(), startCommand,
                          m_startupDirectory)) {
        m_state = QStringLiteral("无法启动 ConPTY 会话");
        updateFooter();
        return;
    }

    m_state = QStringLiteral("PowerShell");
    updateFooter();
    m_terminal->setFocus();

    const QString initialCommand = qEnvironmentVariable("MYTOOL_TERMINAL_RUN");
    if (!initialCommand.isEmpty()) {
        QTimer::singleShot(700, this, [this, initialCommand] {
            if (m_session->isRunning())
                m_session->write(initialCommand.toUtf8() + "\r");
        });
    }
}

void TerminalTool::setRecording(bool enabled)
{
    if (!m_recorder)
        return;

    if (!enabled) {
        m_recorder->stop();
        if (m_recordCheck)
            m_recordCheck->setToolTip(QStringLiteral("记录当前终端输出到文件"));
        updateFooter();
        return;
    }

    QString error;
    if (!m_recorder->start(&error)) {
        const QSignalBlocker blocker(m_recordCheck);
        m_recordCheck->setChecked(false);
        m_scaffold->setFooterText(error);
        return;
    }
    m_recordCheck->setToolTip(m_recorder->filePath());
    updateFooter();
}

void TerminalTool::updateFooter()
{
    QString text = QStringLiteral("%1 · ConPTY · %2×%3")
                       .arg(m_state)
                       .arg(m_terminal ? m_terminal->columns() : 0)
                       .arg(m_terminal ? m_terminal->rows() : 0);
    if (m_recorder && m_recorder->isRecording())
        text += QStringLiteral(" · 记录 %1").arg(QFileInfo(m_recorder->filePath()).fileName());
    m_scaffold->setFooterText(text);
}

ToolInfo makeTerminalTool()
{
    ToolInfo info;
    info.id = QStringLiteral("terminal");
    info.name = QStringLiteral("终端");
    info.description = QStringLiteral("本地 PowerShell，完整 VT 终端与历史回滚");
    info.category = QStringLiteral("开发");
    info.badge = QStringLiteral(">_");
    info.icon = QStringLiteral("terminal");
    info.scrollable = false;
    info.create = [](QWidget *parent) -> QWidget * { return new TerminalTool(parent); };
    return info;
}
