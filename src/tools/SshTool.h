#pragma once

#include <QWidget>
#include <QPointer>

class QComboBox;
class QFormLayout;
class QLineEdit;
class QMessageBox;
class QSpinBox;
class QPushButton;
class QLabel;
class QStackedWidget;
class ToolScaffold;
class TerminalWidget;
class SshSession;

struct ToolInfo;

class SshTool : public QWidget {
    Q_OBJECT
public:
    explicit SshTool(QWidget *parent = nullptr);
    ~SshTool() override;

private:
    void connectSession();
    void disconnectSession();
    void showForm();
    void showTerminal();
    void setFormEnabled(bool enabled);
    void updateAuthRows();
    void promptHostKey(const QString &host, quint16 port, const QString &keyType,
                       const QString &fingerprint);

    ToolScaffold *m_scaffold = nullptr;
    QStackedWidget *m_stack = nullptr;
    QWidget *m_formPage = nullptr;
    QWidget *m_terminalPage = nullptr;
    TerminalWidget *m_terminal = nullptr;
    SshSession *m_session = nullptr;

    QFormLayout *m_formLayout = nullptr;
    QLineEdit *m_host = nullptr;
    QSpinBox *m_port = nullptr;
    QLineEdit *m_user = nullptr;
    QComboBox *m_auth = nullptr;
    QLineEdit *m_password = nullptr;
    QWidget *m_keyPathRow = nullptr;
    QLineEdit *m_keyPath = nullptr;
    QPushButton *m_browseKey = nullptr;
    QLineEdit *m_passphrase = nullptr;
    QPushButton *m_connectButton = nullptr;
    QPushButton *m_disconnectButton = nullptr;
    QPointer<QMessageBox> m_hostKeyDialog;

    int m_passwordRow = -1;
    int m_keyPathRowIndex = -1;
    int m_passphraseRowIndex = -1;
    QString m_fingerprint;
};

ToolInfo makeSshTool();
