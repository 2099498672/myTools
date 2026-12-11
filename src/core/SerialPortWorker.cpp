#include "core/SerialPortWorker.h"

#include <QTimer>

SerialPortWorker::SerialPortWorker(QObject *parent)
    : QObject(parent)
    , m_port(new QSerialPort(this))
{
    connect(m_port, &QSerialPort::readyRead, this, &SerialPortWorker::handleReadyRead);
    connect(m_port, &QSerialPort::errorOccurred, this, &SerialPortWorker::handleError);
}

SerialPortWorker::~SerialPortWorker()
{
    if (m_port && m_port->isOpen())
        m_port->close();
}

QString SerialPortWorker::errorText(QSerialPort::SerialPortError error,
                                    const QString &detail) const
{
    const QString lower = detail.toLower();
    if (detail.contains(QStringLiteral("信号灯超时"))
        || lower.contains(QStringLiteral("semaphore timeout"))
        || error == QSerialPort::TimeoutError) {
        return QStringLiteral(
            "端口可能被其他程序占用、设备未响应或驱动异常。"
            "请检查设备连接，关闭占用该端口的程序后重试。");
    }

    switch (error) {
    case QSerialPort::PermissionError:
        return QStringLiteral("端口被占用或没有访问权限。"
                              "请关闭占用该端口的程序后重试。");
    case QSerialPort::DeviceNotFoundError:
        return QStringLiteral("设备不存在或已经被拔出。");
    case QSerialPort::ResourceError:
        return QStringLiteral("串口设备异常或已经被拔出，连接已中断。");
    case QSerialPort::UnsupportedOperationError:
        return QStringLiteral("当前串口不支持该操作。");
    case QSerialPort::NotOpenError:
        return QStringLiteral("串口尚未打开。");
    default:
        break;
    }

    if (detail.isEmpty())
        return QStringLiteral("设备未响应或驱动异常。");
    return QStringLiteral("请检查设备连接和驱动。系统信息：%1").arg(detail);
}

void SerialPortWorker::openPort(const QString &portName, int baudRate)
{
    if (m_port->isOpen())
        m_port->close();

    m_port->setPortName(portName);
    m_port->setBaudRate(baudRate);
    m_port->setDataBits(QSerialPort::Data8);
    m_port->setParity(QSerialPort::NoParity);
    m_port->setStopBits(QSerialPort::OneStop);
    m_port->setFlowControl(QSerialPort::NoFlowControl);

    m_opening = true;
    const bool openedOk = m_port->open(QIODevice::ReadWrite);
    m_opening = false;

    if (!openedOk) {
        emit openFailed(portName, errorText(m_port->error(), m_port->errorString()),
                        int(m_port->error()));
        return;
    }
    emit opened(portName, m_port->baudRate());
}

void SerialPortWorker::closePort()
{
    const bool wasOpen = m_port->isOpen();
    if (wasOpen)
        m_port->close();
    if (wasOpen)
        emit closed();
}

void SerialPortWorker::writeData(const QByteArray &data)
{
    if (!m_port->isOpen()) {
        emit writeFailed(QStringLiteral("串口未连接，无法发送数据。"));
        return;
    }
    const qint64 writtenBytes = m_port->write(data);
    if (writtenBytes < 0) {
        emit writeFailed(errorText(m_port->error(), m_port->errorString()));
        return;
    }
    emit written(writtenBytes);
}

void SerialPortWorker::resetDevice()
{
    if (!m_port->isOpen())
        return;
    m_port->setDataTerminalReady(false);
    m_port->setRequestToSend(false);
    QTimer::singleShot(80, this, [this] {
        if (!m_port->isOpen())
            return;
        m_port->setDataTerminalReady(true);
        m_port->setRequestToSend(true);
    });
}

void SerialPortWorker::shutdown()
{
    if (m_port->isOpen())
        m_port->close();
}

void SerialPortWorker::handleReadyRead()
{
    if (m_port->isOpen())
        emit dataReceived(m_port->readAll());
}

void SerialPortWorker::handleError(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError || m_opening)
        return;

    const QString reason = errorText(error, m_port->errorString());
    if (error == QSerialPort::ResourceError
        || error == QSerialPort::DeviceNotFoundError) {
        const bool wasOpen = m_port->isOpen();
        if (wasOpen)
            m_port->close();
        emit portError(reason, int(error));
        if (wasOpen)
            emit closed();
        return;
    }
    emit portError(reason, int(error));
}
