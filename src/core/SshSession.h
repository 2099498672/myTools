#pragma once

#include <QObject>
#include <QByteArray>
#include <QMutex>
#include <QString>
#include <atomic>

class QThread;

struct SshConnectOptions {
    QString host;
    QString user;
    QString password;
    QString privateKeyPath;
    QString passphrase;
    quint16 port = 22;
    int cols = 80;
    int rows = 24;
};

class SshSession : public QObject {
    Q_OBJECT
public:
    explicit SshSession(QObject *parent = nullptr);
    ~SshSession() override;

    void connectToHost(const SshConnectOptions &options);
    void disconnectFromHost();
    void write(const QByteArray &data);
    void resize(int cols, int rows);
    void respondToHostKey(int decision);
    bool isConnected() const { return m_connected.load(); }

signals:
    void connected(const QString &hostKeyFingerprint);
    void disconnected();
    void errorOccurred(const QString &message);
    void dataReceived(const QByteArray &data);
    void hostKeyUnknown(const QString &host, quint16 port, const QString &keyType,
                        const QString &fingerprint);
    void hostKeyRejected();

private:
    void run();
    int waitForHostKeyDecision(int timeoutMs);

    QThread *m_thread = nullptr;
    QString m_host;
    QString m_user;
    QString m_password;
    QString m_privateKeyPath;
    QString m_passphrase;
    quint16 m_port = 22;
    int m_cols = 80;
    int m_rows = 24;

    QMutex m_mutex;
    QByteArray m_pendingWrites;
    bool m_hasResize = false;
    int m_resizeCols = 80;
    int m_resizeRows = 24;

    std::atomic_bool m_running{false};
    std::atomic_bool m_connected{false};
    std::atomic_int m_hostKeyDecision{0};
};
