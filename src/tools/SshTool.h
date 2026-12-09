#pragma once

#include <QPointer>
#include <QString>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QFormLayout;
class QLineEdit;
class QMessageBox;
class QSpinBox;
class QPushButton;
class QLabel;
class QStackedWidget;
class SvgButton;
class ToolScaffold;
class TerminalWidget;
class SshSession;
class SessionRecorder;

struct ToolInfo;

class SshTool : public QWidget {
    Q_OBJECT
public:
    explicit SshTool(QWidget *parent = nullptr);
    ~SshTool() override;

private:
    struct SavedSession {
        QString host;
        int port = 22;
        QString user;
        QString auth = QStringLiteral("password");
        QString keyPath;
        QString secret;
        qint64 lastUsed = 0;
    };

    void connectSession();
    void disconnectSession();
    void showForm();
    void showTerminal();
    void setFormEnabled(bool enabled);
    void setRecording(bool enabled);
    void updateAuthRows();
    void promptHostKey(const QString &host, quint16 port, const QString &keyType,
                       const QString &fingerprint);

    void loadSavedSessions();
    void storeSavedSessions();
    void reloadSavedCombo(int selectIndex = -1);
    void loadSavedSessionAt(int comboIndex);
    void saveSuccessfulSession();
    void deleteSelectedSavedSession();
    void updateSavedSelectionState();
    int sessionIndexFor(const QString &host, int port, const QString &user) const;

    ToolScaffold *m_scaffold = nullptr;
    QStackedWidget *m_stack = nullptr;
    QWidget *m_formPage = nullptr;
    QWidget *m_terminalPage = nullptr;
    TerminalWidget *m_terminal = nullptr;
    SshSession *m_session = nullptr;
    SessionRecorder *m_recorder = nullptr;
    QCheckBox *m_recordCheck = nullptr;

    QFormLayout *m_formLayout = nullptr;
    QLineEdit *m_host = nullptr;
    QSpinBox *m_port = nullptr;
    QLineEdit *m_user = nullptr;
    QComboBox *m_auth = nullptr;
    QComboBox *m_savedConnections = nullptr;
    SvgButton *m_deleteSaved = nullptr;
    QLabel *m_savedHint = nullptr;
    QLineEdit *m_password = nullptr;
    QWidget *m_keyPathRow = nullptr;
    QLineEdit *m_keyPath = nullptr;
    QPushButton *m_browseKey = nullptr;
    QLineEdit *m_passphrase = nullptr;
    QCheckBox *m_rememberSecret = nullptr;
    QPushButton *m_connectButton = nullptr;
    QPushButton *m_disconnectButton = nullptr;
    QPointer<QMessageBox> m_hostKeyDialog;
    QVector<SavedSession> m_savedSessions;

    int m_passwordRow = -1;
    int m_keyPathRowIndex = -1;
    int m_passphraseRowIndex = -1;
    QString m_fingerprint;
};

ToolInfo makeSshTool();
