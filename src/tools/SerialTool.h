#pragma once

#include <QWidget>
#include <QByteArray>

class QComboBox;
class QCheckBox;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSerialPort;
class QLabel;
class QStackedWidget;
class QTextDecoder;
class SvgButton;
class ToolScaffold;
class TerminalWidget;

struct ToolInfo;

class SerialTool : public QWidget {
    Q_OBJECT
public:
    explicit SerialTool(QWidget *parent = nullptr);
    ~SerialTool() override;

private:
    void refreshPorts();
    void toggleConnection();
    void closePort();
    void readData();
    void processIncoming(const QByteArray &data);
    void sendData();
    void clearLog();
    void saveLog();
    void resetDevice();
    void updateStatus();
    void appendIncoming(const QByteArray &data);
    void togglePause();
    void appendLine(const QString &text);
    void resetDecoders();

    ToolScaffold *m_scaffold = nullptr;
    QSerialPort *m_port = nullptr;
    QComboBox *m_portCombo = nullptr;
    QComboBox *m_baudCombo = nullptr;
    QComboBox *m_encodingCombo = nullptr;
    QComboBox *m_lineEndingCombo = nullptr;
    QComboBox *m_modeCombo = nullptr;
    QStackedWidget *m_views = nullptr;
    TerminalWidget *m_terminal = nullptr;
    QWidget *m_logPage = nullptr;
    QWidget *m_sendRow = nullptr;
    QPushButton *m_connectButton = nullptr;
    QPlainTextEdit *m_log = nullptr;
    QLineEdit *m_sendEdit = nullptr;
    QCheckBox *m_timestamp = nullptr;
    QCheckBox *m_hex = nullptr;
    SvgButton *m_pauseButton = nullptr;

    qint64 m_rxBytes = 0;
    qint64 m_txBytes = 0;
    bool m_paused = false;
    QByteArray m_pending;
    QTextDecoder *m_terminalDecoder = nullptr;
    QTextDecoder *m_logDecoder = nullptr;
};

ToolInfo makeSerialTool();
