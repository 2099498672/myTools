#pragma once

#include <QWidget>
#include <QByteArray>
#include <QDateTime>

class QComboBox;
class QCheckBox;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QLabel;
class QStackedWidget;
class QTextDecoder;
class QThread;
class QTimer;
class SerialPortWorker;
class RoundedComboBox;
class SvgButton;
class ToolScaffold;
class TerminalWidget;
class SessionRecorder;

struct ToolInfo;

class SerialTool : public QWidget {
    Q_OBJECT
public:
    explicit SerialTool(QWidget *parent = nullptr);
    ~SerialTool() override;

private:
    enum class LogDirection {
        Rx,
        Tx,
        Info,
        Error,
    };

    void refreshPorts();
    void toggleConnection();
    void closePort();
    void processIncoming(const QByteArray &data);
    void handlePortOpened(const QString &portName, int baudRate);
    void handlePortOpenFailed(const QString &portName, const QString &reason,
                              int error);
    void handlePortError(const QString &reason, int error);
    void handlePortClosed();
    void sendData();
    void clearLog();
    void saveLog();
    void resetDevice();
    void updateStatus();
    void appendIncoming(const QByteArray &data);
    void togglePause();
    void appendLogLine(LogDirection direction, const QString &text,
                       const QDateTime &timestamp = {});
    void flushLogLine();
    void clearLogBuffer();
    void resetDecoders();
    void setTerminalMode(bool terminal);

    ToolScaffold *m_scaffold = nullptr;
    SerialPortWorker *m_portWorker = nullptr;
    QThread *m_portThread = nullptr;
    QComboBox *m_portCombo = nullptr;
    RoundedComboBox *m_baudCombo = nullptr;
    QComboBox *m_encodingCombo = nullptr;
    QComboBox *m_lineEndingCombo = nullptr;
    QPushButton *m_logModeButton = nullptr;
    QPushButton *m_terminalModeButton = nullptr;
    QStackedWidget *m_views = nullptr;
    TerminalWidget *m_terminal = nullptr;
    QWidget *m_logPage = nullptr;
    QWidget *m_sendRow = nullptr;
    QPushButton *m_connectButton = nullptr;
    QPlainTextEdit *m_log = nullptr;
    QLineEdit *m_sendEdit = nullptr;
    QCheckBox *m_timestamp = nullptr;
    QCheckBox *m_hex = nullptr;
    QCheckBox *m_recordCheck = nullptr;
    SessionRecorder *m_recorder = nullptr;
    SvgButton *m_pauseButton = nullptr;

    qint64 m_rxBytes = 0;
    qint64 m_txBytes = 0;
    bool m_portOpen = false;
    bool m_connecting = false;
    QString m_currentPort;
    int m_currentBaud = 0;
    bool m_paused = false;
    bool m_terminalMode = false;
    QByteArray m_pending;
    QString m_logLineBuffer;
    QDateTime m_logLineStarted;
    bool m_logSkipLeadingLF = false;
    QTimer *m_logFlushTimer = nullptr;
    QTextDecoder *m_terminalDecoder = nullptr;
    QTextDecoder *m_logDecoder = nullptr;
    QTextDecoder *m_recordDecoder = nullptr;
};

ToolInfo makeSerialTool();
