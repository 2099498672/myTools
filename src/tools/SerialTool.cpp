#include "tools/SerialTool.h"

#include "core/SerialPortWorker.h"
#include "core/SessionRecorder.h"
#include "core/ToolRegistry.h"
#include "tools/ToolUtils.h"
#include "ui/RoundedComboBox.h"
#include "ui/SvgButton.h"
#include "ui/TerminalWidget.h"
#include "ui/ToolScaffold.h"
#include "ui/UiKit.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QSettings>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStringList>
#include <QTextCharFormat>
#include <QTextCodec>
#include <QTextCursor>
#include <QTextDecoder>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

namespace {

QString bytesText(qint64 bytes)
{
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    return QStringLiteral("%1 KB").arg(QString::number(bytes / 1024.0, 'f', 1));
}

QTextCodec *serialCodec(const QString &name)
{
    QTextCodec *codec = QTextCodec::codecForName(name.toLatin1());
    if (!codec && name.compare(QStringLiteral("GBK"), Qt::CaseInsensitive) == 0)
        codec = QTextCodec::codecForName("GB18030");
    if (!codec)
        codec = QTextCodec::codecForName("UTF-8");
    return codec;
}

QString cleanSerialText(QString text)
{
    static const QRegularExpression csi(
        QStringLiteral("\x1B\\[[0-?]*[ -/]*[@-~]"));
    static const QRegularExpression osc(
        QStringLiteral("\x1B\\][^\x07]*(?:\x07|\x1B\\\\)"));
    static const QRegularExpression esc(QStringLiteral("\x1B[@-_]"));

    text.remove(csi);
    text.remove(osc);
    text.remove(esc);

    QString clean;
    clean.reserve(text.size());
    for (const QChar ch : text) {
        const ushort code = ch.unicode();
        if ((code < 0x20 && ch != QLatin1Char('\n') && ch != QLatin1Char('\t'))
            || code == 0x7f) {
            continue;
        }
        clean.append(ch);
    }
    return clean;
}

} // namespace

SerialTool::SerialTool(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_scaffold = new ToolScaffold(this);
    layout->addWidget(m_scaffold);

    auto *toolbar = m_scaffold->toolbar();

    auto *modeSwitch = new QWidget(this);
    modeSwitch->setObjectName(QStringLiteral("SegmentedControl"));
    modeSwitch->setAttribute(Qt::WA_StyledBackground, true);
    modeSwitch->setFixedHeight(26);
    auto *modeLayout = new QHBoxLayout(modeSwitch);
    modeLayout->setContentsMargins(2, 2, 2, 2);
    modeLayout->setSpacing(0);

    m_logModeButton = new QPushButton(QStringLiteral("日志"), modeSwitch);
    m_logModeButton->setObjectName(QStringLiteral("SegmentButton"));
    m_logModeButton->setCheckable(true);
    m_logModeButton->setCursor(Qt::PointingHandCursor);
    m_logModeButton->setFixedSize(48, 22);
    m_terminalModeButton = new QPushButton(QStringLiteral("终端"), modeSwitch);
    m_terminalModeButton->setObjectName(QStringLiteral("SegmentButton"));
    m_terminalModeButton->setCheckable(true);
    m_terminalModeButton->setCursor(Qt::PointingHandCursor);
    m_terminalModeButton->setFixedSize(48, 22);
    m_logModeButton->setChecked(true);
    modeLayout->addWidget(m_logModeButton);
    modeLayout->addWidget(m_terminalModeButton);
    toolbar->addWidget(modeSwitch);

    m_portCombo = new RoundedComboBox(this);
    m_portCombo->setObjectName(QStringLiteral("ToolCombo"));
    m_portCombo->setMinimumWidth(150);
    toolbar->addWidget(m_portCombo);

    auto *refresh = UiKit::iconButton(QStringLiteral("refresh"), QStringLiteral("刷新串口"), this);
    toolbar->addWidget(refresh);

    m_baudCombo = new RoundedComboBox(this);
    m_baudCombo->setObjectName(QStringLiteral("ToolCombo"));
    m_baudCombo->setEditableInput(true);
    m_baudCombo->setFixedWidth(104);
    for (const QString &baud : {QStringLiteral("9600"), QStringLiteral("19200"),
                                QStringLiteral("38400"), QStringLiteral("57600"),
                                QStringLiteral("115200"), QStringLiteral("230400"),
                                QStringLiteral("460800"), QStringLiteral("921600"),
                                QStringLiteral("1500000")}) {
        m_baudCombo->addItem(baud);
    }
    m_baudCombo->setCurrentText(QStringLiteral("115200"));
    m_baudCombo->setMaxVisibleItems(m_baudCombo->count());
    connect(m_baudCombo, QOverload<int>::of(&QComboBox::activated), this,
            [this](int) {
                if (QLineEdit *edit = m_baudCombo->lineEdit()) {
                    QTimer::singleShot(0, edit, [edit] {
                        edit->setCursorPosition(0);
                        edit->deselect();
                    });
                }
            });
    connect(m_baudCombo->lineEdit(), &QLineEdit::editingFinished, this, [this] {
        if (QLineEdit *edit = m_baudCombo->lineEdit()) {
            edit->setCursorPosition(0);
            edit->deselect();
        }
    });
    toolbar->addWidget(m_baudCombo);

    m_encodingCombo = new RoundedComboBox(this);
    m_encodingCombo->setObjectName(QStringLiteral("ToolCombo"));
    m_encodingCombo->addItem(QStringLiteral("UTF-8"), QStringLiteral("UTF-8"));
    m_encodingCombo->addItem(QStringLiteral("GBK"), QStringLiteral("GBK"));
    m_encodingCombo->setFixedWidth(96);
    m_encodingCombo->setCurrentIndex(0);
    m_encodingCombo->setMaxVisibleItems(m_encodingCombo->count());
    toolbar->addWidget(m_encodingCombo);

    m_connectButton = new QPushButton(QStringLiteral("连接"), this);
    m_connectButton->setObjectName(QStringLiteral("ToolButton"));
    m_connectButton->setCursor(Qt::PointingHandCursor);
    m_connectButton->setFixedHeight(26);
    toolbar->addWidget(m_connectButton);

    auto *resetButton = UiKit::iconButton(QStringLiteral("zap"),
                                          QStringLiteral("DTR/RTS 复位"), this);
    toolbar->addWidget(resetButton);

    m_timestamp = new QCheckBox(QStringLiteral("时间戳"), this);
    m_timestamp->setChecked(
        QSettings().value(QStringLiteral("serial/timestamp"), true).toBool());
    toolbar->addWidget(m_timestamp);

    m_hex = new QCheckBox(QStringLiteral("HEX"), this);
    toolbar->addWidget(m_hex);

    m_recordCheck = new QCheckBox(QStringLiteral("记录到文件"), this);
    m_recordCheck->setToolTip(QStringLiteral("记录当前串口接收数据到文件"));
    toolbar->addWidget(m_recordCheck);

    toolbar->addStretch(1);

    m_pauseButton = UiKit::iconButton(QStringLiteral("pause"),
                                      QStringLiteral("暂停显示（后台继续接收）"), this);
    m_pauseButton->setCheckable(true);
    auto *clear = UiKit::iconButton(QStringLiteral("trash"), QStringLiteral("清空"), this);
    auto *save = UiKit::iconButton(QStringLiteral("save"), QStringLiteral("保存日志"), this);
    toolbar->addWidget(m_pauseButton);
    toolbar->addWidget(clear);
    toolbar->addWidget(save);

    m_views = new QStackedWidget(this);
    m_logPage = new QWidget(this);
    auto *logLayout = new QVBoxLayout(m_logPage);
    logLayout->setContentsMargins(0, 0, 0, 0);
    logLayout->setSpacing(6);

    m_log = new QPlainTextEdit(m_logPage);
    m_log->setObjectName(QStringLiteral("SerialLog"));
    m_log->setReadOnly(true);
    QFont serialFont = monoFont(13);
    serialFont.setFamilies(QStringList{QStringLiteral("Cascadia Mono"),
                                       QStringLiteral("Consolas"),
                                       QStringLiteral("Segoe UI Symbol"),
                                       QStringLiteral("Microsoft YaHei UI")});
    m_log->setFont(serialFont);
    m_log->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    m_log->setMaximumBlockCount(8000);
    m_log->setPlaceholderText(QStringLiteral("串口日志会显示在这里"));
    logLayout->addWidget(m_log, 1);

    m_sendRow = new QWidget(m_logPage);
    auto *sendRow = new QHBoxLayout(m_sendRow);
    sendRow->setContentsMargins(0, 0, 0, 0);
    sendRow->setSpacing(6);

    m_sendEdit = new QLineEdit(m_sendRow);
    m_sendEdit->setObjectName(QStringLiteral("SerialSend"));
    m_sendEdit->setPlaceholderText(QStringLiteral("发送数据…"));
    sendRow->addWidget(m_sendEdit, 1);

    m_lineEndingCombo = new RoundedComboBox(m_sendRow);
    m_lineEndingCombo->setObjectName(QStringLiteral("ToolCombo"));
    m_lineEndingCombo->addItem(QStringLiteral("CRLF"), QStringLiteral("\r\n"));
    m_lineEndingCombo->addItem(QStringLiteral("LF"), QStringLiteral("\n"));
    m_lineEndingCombo->addItem(QStringLiteral("CR"), QStringLiteral("\r"));
    m_lineEndingCombo->addItem(QStringLiteral("无"), QString());
    m_lineEndingCombo->setFixedWidth(90);
    m_lineEndingCombo->setCurrentIndex(0);
    sendRow->addWidget(m_lineEndingCombo);

    auto *sendButton = new QPushButton(QStringLiteral("发送"), m_sendRow);
    sendButton->setObjectName(QStringLiteral("Primary"));
    sendButton->setCursor(Qt::PointingHandCursor);
    sendButton->setFixedHeight(26);
    sendRow->addWidget(sendButton);

    logLayout->addWidget(m_sendRow);
    m_views->addWidget(m_logPage);

    m_terminal = new TerminalWidget(m_views);
    m_terminal->setQuoteStyle(TerminalWidget::QuoteStyle::Posix);
    m_terminal->setPathDropsEnabled(false);
    m_views->addWidget(m_terminal);

    m_scaffold->content()->addWidget(m_views, 1);

    m_portThread = new QThread(this);
    m_portWorker = new SerialPortWorker;
    m_portWorker->moveToThread(m_portThread);
    connect(m_portThread, &QThread::finished, m_portWorker, &QObject::deleteLater);
    connect(m_portWorker, &SerialPortWorker::opened, this,
            &SerialTool::handlePortOpened);
    connect(m_portWorker, &SerialPortWorker::openFailed, this,
            &SerialTool::handlePortOpenFailed);
    connect(m_portWorker, &SerialPortWorker::dataReceived, this,
            [this](const QByteArray &data) { processIncoming(data); },
            Qt::QueuedConnection);
    connect(m_portWorker, &SerialPortWorker::portError, this,
            &SerialTool::handlePortError);
    connect(m_portWorker, &SerialPortWorker::writeFailed, this,
            [this](const QString &reason) {
                appendLogLine(LogDirection::Error, reason);
                m_scaffold->setFooterText(reason);
            });
    connect(m_portWorker, &SerialPortWorker::closed, this,
            &SerialTool::handlePortClosed);
    m_portThread->start();

    connect(refresh, &SvgButton::clicked, this, &SerialTool::refreshPorts);
    connect(m_connectButton, &QPushButton::clicked, this, &SerialTool::toggleConnection);
    connect(resetButton, &SvgButton::clicked, this, &SerialTool::resetDevice);
    m_logFlushTimer = new QTimer(this);
    m_logFlushTimer->setSingleShot(true);
    m_logFlushTimer->setInterval(80);
    connect(m_logFlushTimer, &QTimer::timeout, this, &SerialTool::flushLogLine);

    m_recorder = new SessionRecorder(SessionRecorder::Kind::Serial, this);
    connect(m_recordCheck, &QCheckBox::toggled, this, [this](bool enabled) {
        if (!enabled) {
            m_recorder->stop();
            m_recordCheck->setToolTip(QStringLiteral("记录当前串口接收数据到文件"));
            updateStatus();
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
        updateStatus();
    });

    connect(m_pauseButton, &SvgButton::clicked, this, &SerialTool::togglePause);
    connect(clear, &SvgButton::clicked, this, &SerialTool::clearLog);
    connect(save, &SvgButton::clicked, this, &SerialTool::saveLog);
    connect(sendButton, &QPushButton::clicked, this, &SerialTool::sendData);
    connect(m_sendEdit, &QLineEdit::returnPressed, this, &SerialTool::sendData);
    connect(m_hex, &QCheckBox::toggled, this, [this] {
        clearLogBuffer();
        m_log->clear();
        resetDecoders();
    });
    connect(m_timestamp, &QCheckBox::toggled, this, [this](bool checked) {
        QSettings().setValue(QStringLiteral("serial/timestamp"), checked);
        clearLogBuffer();
        m_log->clear();
    });
    connect(m_encodingCombo, &QComboBox::currentIndexChanged, this, [this] {
        QSettings settings;
        settings.setValue(QStringLiteral("serial/encoding"),
                          m_encodingCombo->currentData().toString());
        clearLogBuffer();
        resetDecoders();
        updateStatus();
    });
    connect(m_logModeButton, &QPushButton::clicked, this, [this] {
        setTerminalMode(false);
    });
    connect(m_terminalModeButton, &QPushButton::clicked, this, [this] {
        setTerminalMode(true);
    });
    connect(m_terminal, &TerminalWidget::input, this, [this](const QByteArray &data) {
        if (!m_portOpen || m_connecting)
            return;
        m_txBytes += data.size();
        updateStatus();
        QMetaObject::invokeMethod(m_portWorker, "writeData", Qt::QueuedConnection,
                                  Q_ARG(QByteArray, data));
    });

    const bool startTerminal =
        qEnvironmentVariable("MYTOOL_SERIAL_MODE") == QStringLiteral("term");
    QTimer::singleShot(0, this, [this, startTerminal] {
        setTerminalMode(startTerminal);
    });

    QSettings settings;
    const int encodingIndex = m_encodingCombo->findData(
        settings.value(QStringLiteral("serial/encoding"), QStringLiteral("UTF-8")).toString());
    if (encodingIndex >= 0)
        m_encodingCombo->setCurrentIndex(encodingIndex);
    resetDecoders();

    refreshPorts();
    updateStatus();

    const QString testFeed = qEnvironmentVariable("MYTOOL_SERIAL_FEED_HEX");
    if (!testFeed.isEmpty()) {
        const QByteArray feed = QByteArray::fromHex(testFeed.toLatin1());
        const int splitAt = qEnvironmentVariableIntValue("MYTOOL_SERIAL_FEED_SPLIT");
        if (splitAt > 0 && splitAt < feed.size()) {
            QTimer::singleShot(350, this, [this, feed, splitAt] {
                processIncoming(feed.left(splitAt));
            });
            QTimer::singleShot(370, this, [this, feed, splitAt] {
                processIncoming(feed.mid(splitAt));
            });
        } else {
            QTimer::singleShot(350, this, [this, feed] { processIncoming(feed); });
        }
    }
}

SerialTool::~SerialTool()
{
    if (m_portWorker)
        QMetaObject::invokeMethod(m_portWorker, "shutdown", Qt::QueuedConnection);
    if (m_portThread) {
        m_portThread->quit();
        if (!m_portThread->wait(1500)) {
            m_portThread->terminate();
            m_portThread->wait(500);
        }
    }
    delete m_terminalDecoder;
    delete m_logDecoder;
    delete m_recordDecoder;
}

void SerialTool::refreshPorts()
{
    const QString current = m_portCombo->currentData().toString();
    m_portCombo->clear();

    for (const QSerialPortInfo &info : QSerialPortInfo::availablePorts()) {
        QString label = info.portName();
        if (!info.description().isEmpty())
            label += QStringLiteral(" · ") + info.description();
        m_portCombo->addItem(label, info.portName());
    }

    const QString testPort = qEnvironmentVariable("MYTOOL_SERIAL_TEST_PORT");
    if (!testPort.isEmpty())
        m_portCombo->addItem(QStringLiteral("%1 · 测试").arg(testPort), testPort);

    if (m_portCombo->count() == 0)
        m_portCombo->addItem(QStringLiteral("无可用串口"), QString());
    else if (!current.isEmpty()) {
        const int index = m_portCombo->findData(current);
        if (index >= 0)
            m_portCombo->setCurrentIndex(index);
    }
    if (m_portCombo->currentIndex() < 0 && m_portCombo->count() > 0)
        m_portCombo->setCurrentIndex(0);
    if (!testPort.isEmpty()) {
        const int testIndex = m_portCombo->findData(testPort);
        if (testIndex >= 0)
            m_portCombo->setCurrentIndex(testIndex);
    }

    m_connectButton->setEnabled(
        !m_connecting && m_portCombo->count() > 0
        && !m_portCombo->currentData().toString().isEmpty());
}

void SerialTool::toggleConnection()
{
    if (m_connecting)
        return;
    if (m_portOpen) {
        closePort();
        return;
    }

    const QString portName = m_portCombo->currentData().toString();
    if (portName.isEmpty()) {
        m_scaffold->setFooterText(QStringLiteral("没有选择串口"));
        return;
    }

    bool ok = false;
    const int baud = m_baudCombo->currentText().toInt(&ok);
    if (!ok || baud <= 0) {
        m_scaffold->setFooterText(QStringLiteral("波特率无效"));
        return;
    }

    m_connecting = true;
    m_currentPort = portName;
    m_currentBaud = baud;
    m_connectButton->setText(QStringLiteral("正在打开…"));
    m_connectButton->setEnabled(false);
    m_portCombo->setEnabled(false);
    m_baudCombo->setEnabled(false);
    appendLogLine(LogDirection::Info,
                  QStringLiteral("正在打开 %1 · %2 8-N-1…")
                      .arg(portName)
                      .arg(baud));
    updateStatus();

    QMetaObject::invokeMethod(m_portWorker, "openPort", Qt::QueuedConnection,
                              Q_ARG(QString, portName), Q_ARG(int, baud));
}

void SerialTool::closePort()
{
    if (!m_portOpen || m_connecting)
        return;

    m_connecting = true;
    m_connectButton->setText(QStringLiteral("正在断开…"));
    m_connectButton->setEnabled(false);
    updateStatus();
    QMetaObject::invokeMethod(m_portWorker, "closePort", Qt::QueuedConnection);
}

void SerialTool::handlePortOpened(const QString &portName, int baudRate)
{
    m_portOpen = true;
    m_connecting = false;
    m_currentPort = portName;
    m_currentBaud = baudRate;
    m_connectButton->setText(QStringLiteral("断开"));
    m_connectButton->setEnabled(true);
    m_portCombo->setEnabled(false);
    m_baudCombo->setEnabled(false);
    appendLogLine(LogDirection::Info,
                  QStringLiteral("已连接 %1 · %2 8-N-1")
                      .arg(portName)
                      .arg(baudRate));
    updateStatus();
}

void SerialTool::handlePortOpenFailed(const QString &portName,
                                      const QString &reason, int error)
{
    Q_UNUSED(reason);
    Q_UNUSED(error);
    m_portOpen = false;
    m_connecting = false;
    m_connectButton->setText(QStringLiteral("连接"));
    m_connectButton->setEnabled(true);
    m_portCombo->setEnabled(true);
    m_baudCombo->setEnabled(true);
    setTerminalMode(false);
    const QString message = QStringLiteral("打开 %1 失败").arg(portName);
    appendLogLine(LogDirection::Error, message);
    updateStatus();
    m_scaffold->setFooterText(message);
}

void SerialTool::handlePortError(const QString &reason, int error)
{
    Q_UNUSED(error);
    appendLogLine(LogDirection::Error, reason);
    m_scaffold->setFooterText(reason);
}

void SerialTool::handlePortClosed()
{
    const bool wasOpen = m_portOpen;
    m_portOpen = false;
    m_connecting = false;
    m_connectButton->setText(QStringLiteral("连接"));
    m_connectButton->setEnabled(true);
    m_portCombo->setEnabled(true);
    m_baudCombo->setEnabled(true);
    if (m_recordCheck && m_recordCheck->isChecked())
        m_recordCheck->setChecked(false);
    if (wasOpen)
        appendLogLine(LogDirection::Info, QStringLiteral("串口连接已关闭"));
    updateStatus();
}

void SerialTool::processIncoming(const QByteArray &data)
{
    if (data.isEmpty())
        return;

    m_rxBytes += data.size();

    if (m_recorder && m_recorder->isRecording()) {
        const QString recordText = m_recordDecoder
            ? m_recordDecoder->toUnicode(data)
            : QString::fromUtf8(data);
        m_recorder->appendText(recordText);
    }

    const QString encoding = m_encodingCombo
        ? m_encodingCombo->currentData().toString()
        : QStringLiteral("UTF-8");
    if (encoding == QStringLiteral("UTF-8")) {
        m_terminal->feed(data);
    } else if (m_terminalDecoder) {
        m_terminal->feed(m_terminalDecoder->toUnicode(data).toUtf8());
    } else {
        m_terminal->feed(data);
    }

    if (m_paused) {
        if (m_pending.size() < 1024 * 1024)
            m_pending.append(data);
    } else {
        appendIncoming(data);
    }
    updateStatus();
}

void SerialTool::appendIncoming(const QByteArray &data)
{
    if (data.isEmpty())
        return;

    const QDateTime receivedAt = QDateTime::currentDateTime();

    if (m_hex->isChecked()) {
        appendLogLine(LogDirection::Rx,
                      QString::fromLatin1(data.toHex(' ')).toUpper(), receivedAt);
        return;
    }

    QString text = m_logDecoder ? m_logDecoder->toUnicode(data)
                                : QString::fromUtf8(data);

    // CR and LF can arrive in separate readyRead chunks. If the previous chunk
    // ended with a bare CR, swallow the LF that completes that CRLF instead of
    // letting it produce an empty timestamped line.
    const bool endsWithCR = text.endsWith(QLatin1Char('\r'));
    if (m_logSkipLeadingLF && text.startsWith(QLatin1Char('\n')))
        text.remove(0, 1);
    m_logSkipLeadingLF = false;

    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    text = cleanSerialText(text);
    if (endsWithCR)
        m_logSkipLeadingLF = true;

    if (m_logLineBuffer.isEmpty())
        m_logLineStarted = receivedAt;
    m_logLineBuffer += text;

    int newline = -1;
    while ((newline = m_logLineBuffer.indexOf(QLatin1Char('\n'))) >= 0) {
        const QString line = m_logLineBuffer.left(newline);
        m_logLineBuffer.remove(0, newline + 1);
        appendLogLine(LogDirection::Rx, line, m_logLineStarted);
        m_logLineStarted = receivedAt;
    }

    if (m_logLineBuffer.isEmpty()) {
        m_logLineStarted = QDateTime();
        if (m_logFlushTimer)
            m_logFlushTimer->stop();
    } else if (m_logFlushTimer) {
        m_logFlushTimer->start();
    }
}

void SerialTool::flushLogLine()
{
    if (m_logLineBuffer.isEmpty())
        return;

    const QString line = m_logLineBuffer;
    const QDateTime timestamp = m_logLineStarted;
    m_logLineBuffer.clear();
    m_logLineStarted = QDateTime();
    appendLogLine(LogDirection::Rx, line, timestamp);
}

void SerialTool::clearLogBuffer()
{
    m_logLineBuffer.clear();
    m_logLineStarted = QDateTime();
    m_logSkipLeadingLF = false;
    if (m_logFlushTimer)
        m_logFlushTimer->stop();
}

void SerialTool::appendLogLine(LogDirection direction, const QString &text,
                               const QDateTime &timestamp)
{
    QScrollBar *scroll = m_log->verticalScrollBar();
    const int oldValue = scroll->value();
    const bool atBottom = oldValue >= scroll->maximum() - 4;

    QTextCursor cursor(m_log->document());
    cursor.movePosition(QTextCursor::End);
    if (!m_log->document()->isEmpty())
        cursor.insertBlock();

    if (direction == LogDirection::Info || direction == LogDirection::Error) {
        QTextCharFormat infoFormat;
        infoFormat.setForeground(QColor(
            direction == LogDirection::Error ? QStringLiteral("#ff7b86")
                                             : QStringLiteral("#6f7975")));
        if (direction == LogDirection::Error)
            cursor.insertText(QStringLiteral("! "), infoFormat);
        cursor.insertText(text, infoFormat);
    } else {
        QTextCharFormat dataFormat;
        if (direction == LogDirection::Tx)
            dataFormat.setForeground(QColor(QStringLiteral("#a8b3ae")));
        else
            dataFormat.setForeground(QColor(QStringLiteral("#d6dfdb")));

        if (m_timestamp->isChecked()) {
            QTextCharFormat timeFormat;
            timeFormat.setForeground(QColor(QStringLiteral("#5c6561")));
            const QDateTime stamp =
                timestamp.isValid() ? timestamp : QDateTime::currentDateTime();
            cursor.insertText(stamp.toString(QStringLiteral("HH:mm:ss.zzz ")),
                              timeFormat);

            QTextCharFormat arrowFormat;
            if (direction == LogDirection::Tx) {
                arrowFormat.setForeground(QColor(QStringLiteral("#7fb2f0")));
                cursor.insertText(QStringLiteral("← "), arrowFormat);
            } else {
                arrowFormat.setForeground(QColor(QStringLiteral("#7bd3ac")));
                cursor.insertText(QStringLiteral("→ "), arrowFormat);
            }
        }
        cursor.insertText(text, dataFormat);
    }

    if (atBottom)
        scroll->setValue(scroll->maximum());
    else
        scroll->setValue(oldValue);
}

void SerialTool::sendData()
{
    if (!m_portOpen || m_connecting) {
        m_scaffold->setFooterText(QStringLiteral("串口未连接"));
        return;
    }

    const QString text = m_sendEdit->text();
    if (text.isEmpty())
        return;

    const QString lineEnding = m_lineEndingCombo->currentData().toString();
    const QString encoding = m_encodingCombo
        ? m_encodingCombo->currentData().toString()
        : QStringLiteral("UTF-8");
    QTextCodec *codec = serialCodec(encoding);
    QByteArray payload = codec ? codec->fromUnicode(text) : text.toUtf8();
    payload += lineEnding.toUtf8();

    m_txBytes += payload.size();
    appendLogLine(LogDirection::Tx, text);
    updateStatus();
    QMetaObject::invokeMethod(m_portWorker, "writeData", Qt::QueuedConnection,
                              Q_ARG(QByteArray, payload));
}

void SerialTool::clearLog()
{
    clearLogBuffer();
    m_log->clear();
}

void SerialTool::saveLog()
{
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("保存串口日志"),
        QStringLiteral("serial-%1.log").arg(QDateTime::currentDateTime().toString(
            QStringLiteral("yyyyMMdd-HHmmss"))),
        QStringLiteral("日志文件 (*.log *.txt);;所有文件 (*.*)"));
    if (path.isEmpty())
        return;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, QStringLiteral("保存失败"), file.errorString());
        return;
    }
    file.write(m_log->toPlainText().toUtf8());
    m_scaffold->setFooterText(QStringLiteral("日志已保存到 %1").arg(path));
}

void SerialTool::resetDevice()
{
    if (!m_portOpen || m_connecting)
        return;
    QMetaObject::invokeMethod(m_portWorker, "resetDevice", Qt::QueuedConnection);
    appendLogLine(LogDirection::Info, QStringLiteral("— DTR/RTS 复位脉冲 —"));
}

void SerialTool::togglePause()
{
    m_paused = !m_paused;
    m_pauseButton->setChecked(m_paused);
    if (!m_paused) {
        if (!m_pending.isEmpty()) {
            appendIncoming(m_pending);
            m_pending.clear();
        }
        if (!m_logLineBuffer.isEmpty() && m_logFlushTimer)
            m_logFlushTimer->start();
        appendLogLine(LogDirection::Info, QStringLiteral("— 已恢复接收 —"));
    } else {
        if (m_logFlushTimer)
            m_logFlushTimer->stop();
        appendLogLine(LogDirection::Info,
                      QStringLiteral("— 已暂停显示，后台继续接收 —"));
    }
}

void SerialTool::resetDecoders()
{
    delete m_terminalDecoder;
    m_terminalDecoder = nullptr;
    delete m_logDecoder;
    m_logDecoder = nullptr;
    delete m_recordDecoder;
    m_recordDecoder = nullptr;

    const QString encoding = m_encodingCombo
        ? m_encodingCombo->currentData().toString()
        : QStringLiteral("UTF-8");
    QTextCodec *codec = serialCodec(encoding);
    if (codec) {
        m_terminalDecoder = codec->makeDecoder();
        m_logDecoder = codec->makeDecoder();
        m_recordDecoder = codec->makeDecoder();
    }
}

void SerialTool::setTerminalMode(bool terminal)
{
    m_terminalMode = terminal;
    if (m_logModeButton)
        m_logModeButton->setChecked(!terminal);
    if (m_terminalModeButton)
        m_terminalModeButton->setChecked(terminal);
    if (!m_views)
        return;
    m_views->setCurrentWidget(terminal ? static_cast<QWidget *>(m_terminal) : m_logPage);
    m_sendRow->setVisible(!terminal);
    m_timestamp->setEnabled(!terminal);
    m_hex->setEnabled(!terminal);
    if (terminal)
        m_terminal->setFocus();
    updateStatus();
}

void SerialTool::updateStatus()
{
    if (!m_scaffold)
        return;

    QString state;
    if (m_connecting)
        state = m_portOpen ? QStringLiteral("正在断开…") : QStringLiteral("正在打开…");
    else if (m_portOpen)
        state = QStringLiteral("已连接 %1 · %2 8-N-1")
                    .arg(m_currentPort)
                    .arg(m_currentBaud);
    else
        state = QStringLiteral("未连接");
    const QString mode = m_terminalMode ? QStringLiteral("终端") : QStringLiteral("日志");
    QString text = QStringLiteral("%1 · %2 · RX %3 · TX %4")
                       .arg(state, mode, bytesText(m_rxBytes), bytesText(m_txBytes));
    if (m_recorder && m_recorder->isRecording())
        text += QStringLiteral(" · 记录 %1").arg(QFileInfo(m_recorder->filePath()).fileName());
    m_scaffold->setFooterText(text);
}

ToolInfo makeSerialTool()
{
    ToolInfo info;
    info.id = QStringLiteral("serial");
    info.name = QStringLiteral("串口工具");
    info.description = QStringLiteral("串口日志、HEX、时间戳、UTF-8/GBK 与发送");
    info.category = QStringLiteral("硬件");
    info.badge = QStringLiteral("COM");
    info.icon = QStringLiteral("usb");
    info.scrollable = false;
    info.create = [](QWidget *parent) -> QWidget * { return new SerialTool(parent); };
    return info;
}
