#pragma once

#include <QObject>
#include <QSerialPort>

class SerialPortWorker : public QObject {
    Q_OBJECT
public:
    explicit SerialPortWorker(QObject *parent = nullptr);
    ~SerialPortWorker() override;

public slots:
    void openPort(const QString &portName, int baudRate);
    void closePort();
    void writeData(const QByteArray &data);
    void resetDevice();
    void shutdown();

signals:
    void opened(const QString &portName, int baudRate);
    void openFailed(const QString &portName, const QString &reason, int error);
    void dataReceived(const QByteArray &data);
    void written(qint64 bytes);
    void writeFailed(const QString &reason);
    void closed();
    void portError(const QString &reason, int error);

private:
    QString errorText(QSerialPort::SerialPortError error,
                      const QString &detail) const;
    void handleReadyRead();
    void handleError(QSerialPort::SerialPortError error);

    QSerialPort *m_port = nullptr;
    bool m_opening = false;
};
