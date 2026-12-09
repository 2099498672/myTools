#pragma once

#include <QObject>
#include <QByteArray>
#include <QMutex>
#include <atomic>

class QThread;

class ConPtySession : public QObject {
    Q_OBJECT
public:
    explicit ConPtySession(QObject *parent = nullptr);
    ~ConPtySession() override;

    bool start(int cols, int rows, const QString &command,
               const QString &workingDirectory = {});
    void stop();
    void write(const QByteArray &data);
    void resize(int cols, int rows);
    bool isRunning() const { return m_running.load(); }

signals:
    void dataReceived(const QByteArray &data);
    void exited(int code);

private:
    quintptr m_hpc = 0;
    quintptr m_inputWrite = 0;
    quintptr m_outputRead = 0;
    quintptr m_ptyInputRead = 0;
    quintptr m_ptyOutputWrite = 0;
    quintptr m_process = 0;
    QThread *m_reader = nullptr;
    QMutex m_writeMutex;
    std::atomic_bool m_running{false};
};
