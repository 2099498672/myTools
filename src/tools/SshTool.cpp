#include "tools/SshTool.h"

#include "core/SshSession.h"
#include "core/ToolRegistry.h"
#include "ui/RoundedComboBox.h"
#include "ui/TerminalWidget.h"
#include "ui/ToolScaffold.h"
#include "ui/UiKit.h"

#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace {

QString expandSshPath(const QString &path)
{
    QString result = path.trimmed();
    if (result.size() >= 2 && result.startsWith(QLatin1Char('"'))
        && result.endsWith(QLatin1Char('"'))) {
        result = result.mid(1, result.size() - 2).trimmed();
    }
    if (result == QStringLiteral("~") || result.startsWith(QStringLiteral("~/")))
        result.replace(0, 1, QDir::homePath());
    return QDir::toNativeSeparators(result);
}

} // namespace

SshTool::SshTool(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_scaffold = new ToolScaffold(this);
    layout->addWidget(m_scaffold);

    auto *toolbar = m_scaffold->toolbar();
    auto *title = new QLabel(QStringLiteral("SSH 会话"), this);
    title->setObjectName(QStringLiteral("ToolTitle"));
    toolbar->addWidget(title);
    toolbar->addStretch(1);

    m_disconnectButton = new QPushButton(QStringLiteral("断开"), this);
    m_disconnectButton->setObjectName(QStringLiteral("ToolButton"));
    m_disconnectButton->setCursor(Qt::PointingHandCursor);
    m_disconnectButton->setFixedHeight(26);
    m_disconnectButton->hide();
    toolbar->addWidget(m_disconnectButton);

    m_stack = new QStackedWidget(this);
    m_scaffold->content()->addWidget(m_stack, 1);

    m_formPage = new QWidget(this);
    auto *formOuter = new QVBoxLayout(m_formPage);
    formOuter->setContentsMargins(0, 0, 0, 0);
    formOuter->addStretch(1);

    auto *card = new QFrame(m_formPage);
    card->setObjectName(QStringLiteral("FormCard"));
    card->setAttribute(Qt::WA_StyledBackground, true);
    card->setMaximumWidth(520);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(24, 22, 24, 22);
    cardLayout->setSpacing(12);

    auto *formTitle = new QLabel(QStringLiteral("新建 SSH 会话"), card);
    formTitle->setObjectName(QStringLiteral("FormTitle"));
    auto *formHint = new QLabel(
        QStringLiteral("密码或私钥认证 · 首次连接需要确认主机指纹，之后按 known_hosts 严格校验"),
        card);
    formHint->setObjectName(QStringLiteral("FormHint"));
    formHint->setWordWrap(true);
    cardLayout->addWidget(formTitle);
    cardLayout->addWidget(formHint);

    m_formLayout = new QFormLayout;
    m_formLayout->setSpacing(10);
    m_formLayout->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_formLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    m_host = new QLineEdit(card);
    m_host->setObjectName(QStringLiteral("DialogInput"));
    m_host->setPlaceholderText(QStringLiteral("192.168.1.100"));
    m_formLayout->addRow(QStringLiteral("主机"), m_host);

    m_port = new QSpinBox(card);
    m_port->setRange(1, 65535);
    m_port->setValue(22);
    m_formLayout->addRow(QStringLiteral("端口"), m_port);

    m_user = new QLineEdit(card);
    m_user->setObjectName(QStringLiteral("DialogInput"));
    m_user->setText(QStringLiteral("root"));
    m_formLayout->addRow(QStringLiteral("用户名"), m_user);

    m_auth = new RoundedComboBox(card);
    m_auth->setObjectName(QStringLiteral("AuthCombo"));
    m_auth->addItem(QStringLiteral("密码"), QStringLiteral("password"));
    m_auth->addItem(QStringLiteral("私钥"), QStringLiteral("key"));
    m_formLayout->addRow(QStringLiteral("认证方式"), m_auth);

    m_password = new QLineEdit(card);
    m_password->setObjectName(QStringLiteral("DialogInput"));
    m_password->setEchoMode(QLineEdit::Password);
    m_password->setPlaceholderText(QStringLiteral("密码"));
    m_passwordRow = m_formLayout->rowCount();
    m_formLayout->addRow(QStringLiteral("密码"), m_password);

    m_keyPathRow = new QWidget(card);
    auto *keyPathLayout = new QHBoxLayout(m_keyPathRow);
    keyPathLayout->setContentsMargins(0, 0, 0, 0);
    keyPathLayout->setSpacing(6);
    m_keyPath = new QLineEdit(m_keyPathRow);
    m_keyPath->setObjectName(QStringLiteral("DialogInput"));
    m_keyPath->setPlaceholderText(QStringLiteral("~/.ssh/id_ed25519"));
    m_browseKey = new QPushButton(QStringLiteral("浏览…"), m_keyPathRow);
    m_browseKey->setObjectName(QStringLiteral("ToolButton"));
    m_browseKey->setCursor(Qt::PointingHandCursor);
    keyPathLayout->addWidget(m_keyPath, 1);
    keyPathLayout->addWidget(m_browseKey);
    m_keyPathRowIndex = m_formLayout->rowCount();
    m_formLayout->addRow(QStringLiteral("私钥"), m_keyPathRow);

    m_passphrase = new QLineEdit(card);
    m_passphrase->setObjectName(QStringLiteral("DialogInput"));
    m_passphrase->setEchoMode(QLineEdit::Password);
    m_passphrase->setPlaceholderText(QStringLiteral("私钥口令（无则留空）"));
    m_passphraseRowIndex = m_formLayout->rowCount();
    m_formLayout->addRow(QStringLiteral("口令"), m_passphrase);

    cardLayout->addLayout(m_formLayout);

    m_connectButton = new QPushButton(QStringLiteral("连接"), card);
    m_connectButton->setObjectName(QStringLiteral("Primary"));
    m_connectButton->setCursor(Qt::PointingHandCursor);
    m_connectButton->setDefault(true);
    cardLayout->addWidget(m_connectButton, 0, Qt::AlignRight);

    formOuter->addWidget(card, 0, Qt::AlignHCenter);
    formOuter->addStretch(1);
    m_stack->addWidget(m_formPage);

    m_terminalPage = new QWidget(this);
    auto *terminalLayout = new QVBoxLayout(m_terminalPage);
    terminalLayout->setContentsMargins(0, 0, 0, 0);
    terminalLayout->setSpacing(0);
    m_terminal = new TerminalWidget(m_terminalPage);
    m_terminal->setQuoteStyle(TerminalWidget::QuoteStyle::Posix);
    m_terminal->setPathDropsEnabled(false);
    terminalLayout->addWidget(m_terminal, 1);
    m_stack->addWidget(m_terminalPage);

    QSettings settings;
    m_host->setText(settings.value(QStringLiteral("ssh/host")).toString());
    m_port->setValue(settings.value(QStringLiteral("ssh/port"), 22).toInt());
    m_user->setText(settings.value(QStringLiteral("ssh/user"), QStringLiteral("root")).toString());

    int authIndex = m_auth->findData(
        settings.value(QStringLiteral("ssh/auth"), QStringLiteral("password")).toString());
    if (authIndex >= 0)
        m_auth->setCurrentIndex(authIndex);

    QString keyPath = settings.value(QStringLiteral("ssh/keyPath")).toString();
    if (keyPath.isEmpty()) {
        const QStringList names{
            QStringLiteral("id_ed25519"),
            QStringLiteral("id_rsa"),
            QStringLiteral("id_ecdsa"),
        };
        for (const QString &name : names) {
            const QString candidate =
                QDir(QDir::homePath()).filePath(QStringLiteral(".ssh/") + name);
            if (QFile::exists(candidate)) {
                keyPath = candidate;
                break;
            }
        }
    }
    m_keyPath->setText(keyPath);
    m_keyPath->setCursorPosition(0);
    m_keyPath->setToolTip(keyPath);
    updateAuthRows();

    connect(m_connectButton, &QPushButton::clicked, this, &SshTool::connectSession);
    connect(m_password, &QLineEdit::returnPressed, this, &SshTool::connectSession);
    connect(m_keyPath, &QLineEdit::returnPressed, this, &SshTool::connectSession);
    connect(m_passphrase, &QLineEdit::returnPressed, this, &SshTool::connectSession);
    connect(m_disconnectButton, &QPushButton::clicked, this, &SshTool::disconnectSession);
    connect(m_auth, &QComboBox::currentIndexChanged, this, [this] { updateAuthRows(); });
    connect(m_browseKey, &QPushButton::clicked, this, [this] {
        QString start = expandSshPath(m_keyPath->text());
        if (start.isEmpty())
            start = QDir(QDir::homePath()).filePath(QStringLiteral(".ssh"));
        const QString file = QFileDialog::getOpenFileName(
            this, QStringLiteral("选择 SSH 私钥"), start,
            QStringLiteral("SSH 私钥 (*);;所有文件 (*)"));
        if (!file.isEmpty()) {
            const QString native = QDir::toNativeSeparators(file);
            m_keyPath->setText(native);
            m_keyPath->setCursorPosition(0);
            m_keyPath->setToolTip(native);
        }
    });
    connect(m_keyPath, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_keyPath->setToolTip(text);
    });

    m_session = new SshSession(this);
    connect(m_session, &SshSession::connected, this, [this](const QString &fingerprint) {
        m_fingerprint = fingerprint;
        showTerminal();
        setFormEnabled(true);
        m_scaffold->setFooterText(
            QStringLiteral("已连接 %1@%2 · %3")
                .arg(m_user->text(), m_host->text(), m_fingerprint));
        m_terminal->setFocus();

        const QString initialCommand = qEnvironmentVariable("MYTOOL_SSH_RUN");
        if (!initialCommand.isEmpty()) {
            QTimer::singleShot(400, this, [this, initialCommand] {
                if (m_session->isConnected())
                    m_session->write(initialCommand.toUtf8() + "\r");
            });
        }
    });
    connect(m_session, &SshSession::dataReceived, m_terminal, &TerminalWidget::feed,
            Qt::QueuedConnection);
    connect(m_session, &SshSession::hostKeyUnknown, this, &SshTool::promptHostKey);
    connect(m_session, &SshSession::hostKeyRejected, this, [this] {
        showForm();
        setFormEnabled(true);
        m_scaffold->setFooterText(QStringLiteral("已取消连接：未信任主机密钥"));
    });
    connect(m_session, &SshSession::errorOccurred, this, [this](const QString &message) {
        if (m_hostKeyDialog)
            m_hostKeyDialog->reject();
        QMessageBox::warning(this, QStringLiteral("SSH 连接失败"), message);
        m_scaffold->setFooterText(message);
        showForm();
        setFormEnabled(true);
    });
    connect(m_session, &SshSession::disconnected, this, [this] {
        if (m_stack->currentWidget() == m_terminalPage) {
            showForm();
            setFormEnabled(true);
            m_scaffold->setFooterText(QStringLiteral("SSH 连接已断开"));
        }
    });
    connect(m_terminal, &TerminalWidget::input, m_session, &SshSession::write);
    connect(m_terminal, &TerminalWidget::gridResized, m_session, &SshSession::resize);

    m_scaffold->setFooterText(QStringLiteral("尚未连接"));
}

SshTool::~SshTool()
{
    if (m_session)
        m_session->disconnectFromHost();
}

void SshTool::updateAuthRows()
{
    if (!m_formLayout)
        return;
    const bool keyAuth = m_auth->currentData().toString() == QStringLiteral("key");
    m_formLayout->setRowVisible(m_passwordRow, !keyAuth);
    m_formLayout->setRowVisible(m_keyPathRowIndex, keyAuth);
    m_formLayout->setRowVisible(m_passphraseRowIndex, keyAuth);
}

void SshTool::connectSession()
{
    const QString host = m_host->text().trimmed();
    const QString user = m_user->text().trimmed();
    if (host.isEmpty() || user.isEmpty()) {
        m_scaffold->setFooterText(QStringLiteral("请填写主机和用户名"));
        return;
    }
    if (m_session->isConnected())
        return;

    const bool keyAuth = m_auth->currentData().toString() == QStringLiteral("key");
    const QString keyPath = expandSshPath(m_keyPath->text());

    if (keyAuth) {
        if (keyPath.isEmpty()) {
            m_scaffold->setFooterText(QStringLiteral("请选择私钥文件"));
            return;
        }
        if (keyPath.endsWith(QStringLiteral(".pub"), Qt::CaseInsensitive)) {
            m_scaffold->setFooterText(QStringLiteral("请选择私钥文件，而不是 .pub 公钥"));
            return;
        }
        const QFileInfo keyInfo(keyPath);
        if (!keyInfo.exists() || !keyInfo.isFile()) {
            m_scaffold->setFooterText(
                QStringLiteral("私钥文件不存在：%1").arg(QDir::toNativeSeparators(keyPath)));
            return;
        }
    }

    QSettings settings;
    settings.setValue(QStringLiteral("ssh/host"), host);
    settings.setValue(QStringLiteral("ssh/port"), m_port->value());
    settings.setValue(QStringLiteral("ssh/user"), user);
    settings.setValue(QStringLiteral("ssh/auth"),
                      keyAuth ? QStringLiteral("key") : QStringLiteral("password"));
    if (keyAuth)
        settings.setValue(QStringLiteral("ssh/keyPath"), keyPath);

    setFormEnabled(false);
    m_disconnectButton->hide();
    m_scaffold->setFooterText(
        QStringLiteral("正在连接 %1@%2:%3…")
            .arg(user, host)
            .arg(m_port->value()));

    SshConnectOptions options;
    options.host = host;
    options.port = quint16(m_port->value());
    options.user = user;
    options.cols = m_terminal->columns();
    options.rows = m_terminal->rows();
    if (keyAuth) {
        options.privateKeyPath = keyPath;
        options.passphrase = m_passphrase->text();
    } else {
        options.password = m_password->text();
    }

    m_session->connectToHost(options);
}

void SshTool::disconnectSession()
{
    if (m_session)
        m_session->disconnectFromHost();
    showForm();
    setFormEnabled(true);
    m_scaffold->setFooterText(QStringLiteral("SSH 连接已断开"));
}

void SshTool::showForm()
{
    m_stack->setCurrentWidget(m_formPage);
    m_disconnectButton->hide();
}

void SshTool::showTerminal()
{
    m_stack->setCurrentWidget(m_terminalPage);
    m_disconnectButton->show();
}

void SshTool::setFormEnabled(bool enabled)
{
    m_host->setEnabled(enabled);
    m_port->setEnabled(enabled);
    m_user->setEnabled(enabled);
    m_auth->setEnabled(enabled);
    m_password->setEnabled(enabled);
    m_keyPath->setEnabled(enabled);
    m_browseKey->setEnabled(enabled);
    m_passphrase->setEnabled(enabled);
    m_connectButton->setEnabled(enabled);
}

void SshTool::promptHostKey(const QString &host, quint16 port, const QString &keyType,
                            const QString &fingerprint)
{
    m_scaffold->setFooterText(QStringLiteral("等待确认主机密钥…"));

    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(QStringLiteral("确认主机密钥"));
    box.setText(QStringLiteral("首次连接 %1:%2").arg(host).arg(port));
    box.setInformativeText(
        QStringLiteral("无法确认服务器身份。\n\n"
                       "密钥类型：%1\n"
                       "SHA256 指纹：\n%2\n\n"
                       "请与服务器管理员核对指纹。选择“信任并保存”后，密钥会写入 "
                       "known_hosts，之后连接将严格校验。")
            .arg(keyType, fingerprint));

    QPushButton *saveButton =
        box.addButton(QStringLiteral("信任并保存"), QMessageBox::AcceptRole);
    QPushButton *onceButton =
        box.addButton(QStringLiteral("仅本次连接"), QMessageBox::YesRole);
    box.addButton(QStringLiteral("取消"), QMessageBox::RejectRole);
    box.setDefaultButton(onceButton);

    m_hostKeyDialog = &box;
    box.exec();
    m_hostKeyDialog = nullptr;

    auto *clicked = box.clickedButton();
    if (clicked == saveButton)
        m_session->respondToHostKey(2);
    else if (clicked == onceButton)
        m_session->respondToHostKey(1);
    else
        m_session->respondToHostKey(-1);
}

ToolInfo makeSshTool()
{
    ToolInfo info;
    info.id = QStringLiteral("ssh");
    info.name = QStringLiteral("SSH 会话");
    info.description = QStringLiteral("密码 / 私钥认证、known_hosts 校验与 PTY 终端");
    info.category = QStringLiteral("网络");
    info.badge = QStringLiteral("SSH");
    info.icon = QStringLiteral("monitor");
    info.scrollable = false;
    info.create = [](QWidget *parent) -> QWidget* { return new SshTool(parent); };
    return info;
}
