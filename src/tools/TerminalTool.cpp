#include "tools/TerminalTool.h"

#include "core/ConPtySession.h"
#include "core/ToolRegistry.h"
#include "ui/TerminalWidget.h"
#include "ui/ToolScaffold.h"

#include <QTimer>
#include <QVBoxLayout>

TerminalTool::TerminalTool(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_scaffold = new ToolScaffold(this);
    m_scaffold->setToolbarVisible(false);
    layout->addWidget(m_scaffold);

    m_terminal = new TerminalWidget(this);
    m_scaffold->content()->addWidget(m_terminal, 1);
    setFocusProxy(m_terminal);

    m_session = new ConPtySession(this);
    connect(m_terminal, &TerminalWidget::input, m_session, &ConPtySession::write);
    connect(m_session, &ConPtySession::dataReceived, m_terminal, &TerminalWidget::feed,
            Qt::QueuedConnection);
    connect(m_terminal, &TerminalWidget::gridResized, m_session, &ConPtySession::resize);
    connect(m_terminal, &TerminalWidget::gridResized, this,
            [this](int, int) { updateFooter(); });
    connect(m_session, &ConPtySession::exited, this, [this](int) {
        m_state = QStringLiteral("会话已结束");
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

void TerminalTool::updateFooter()
{
    m_scaffold->setFooterText(QStringLiteral("%1 · ConPTY · %2×%3")
                                  .arg(m_state)
                                  .arg(m_terminal ? m_terminal->columns() : 0)
                                  .arg(m_terminal ? m_terminal->rows() : 0));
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
