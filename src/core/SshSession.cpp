#include "core/SshSession.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMessageAuthenticationCode>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QThread>

#ifdef Q_OS_WIN
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif

#include <libssh2.h>

namespace {

#ifdef Q_OS_WIN
using SocketType = SOCKET;
constexpr SocketType kInvalidSocket = INVALID_SOCKET;
void closeSocket(SocketType socket) { closesocket(socket); }
#else
using SocketType = int;
constexpr SocketType kInvalidSocket = -1;
void closeSocket(SocketType socket) { ::close(socket); }
#endif

QString libssh2Error(LIBSSH2_SESSION *session)
{
    char *message = nullptr;
    int length = 0;
    const int code = libssh2_session_last_error(session, &message, &length, 0);
    const QString text = (message && length > 0) ? QString::fromUtf8(message, length)
                                                 : QStringLiteral("未知错误");
    return QStringLiteral("%1 (%2)").arg(text).arg(code);
}

QString hostKeyTypeName(int type)
{
    switch (type) {
    case LIBSSH2_HOSTKEY_TYPE_RSA:
        return QStringLiteral("ssh-rsa");
    case LIBSSH2_HOSTKEY_TYPE_DSS:
        return QStringLiteral("ssh-dss");
    case LIBSSH2_HOSTKEY_TYPE_ECDSA_256:
        return QStringLiteral("ecdsa-sha2-nistp256");
    case LIBSSH2_HOSTKEY_TYPE_ECDSA_384:
        return QStringLiteral("ecdsa-sha2-nistp384");
    case LIBSSH2_HOSTKEY_TYPE_ECDSA_521:
        return QStringLiteral("ecdsa-sha2-nistp521");
    case LIBSSH2_HOSTKEY_TYPE_ED25519:
        return QStringLiteral("ssh-ed25519");
    default:
        return QStringLiteral("unknown");
    }
}

QString sha256Fingerprint(const QByteArray &key)
{
    const QByteArray digest = QCryptographicHash::hash(key, QCryptographicHash::Sha256);
    return QStringLiteral("SHA256:")
        + QString::fromLatin1(digest.toBase64(QByteArray::OmitTrailingEquals));
}

QString connectionHostToken(const QString &host, quint16 port)
{
    if (port == 22)
        return host;
    return QStringLiteral("[%1]:%2").arg(host).arg(port);
}

bool knownHostPatternMatches(const QString &pattern, const QString &token)
{
    if (pattern.startsWith(QStringLiteral("|1|"))) {
        const QStringList parts = pattern.split(QLatin1Char('|'));
        if (parts.size() != 4)
            return false;
        const QByteArray salt = QByteArray::fromBase64(parts.at(2).toLatin1());
        const QByteArray expected = QByteArray::fromBase64(parts.at(3).toLatin1());
        if (salt.isEmpty() || expected.isEmpty())
            return false;
        const QByteArray actual = QMessageAuthenticationCode::hash(
            token.toUtf8(), salt, QCryptographicHash::Sha1);
        return actual == expected;
    }

    if (pattern.contains(QLatin1Char('*')) || pattern.contains(QLatin1Char('?'))) {
        const QRegularExpression expression(
            QRegularExpression::wildcardToRegularExpression(pattern),
            QRegularExpression::CaseInsensitiveOption);
        return expression.match(token).hasMatch();
    }

    return pattern.compare(token, Qt::CaseInsensitive) == 0;
}

QStringList knownHostsFiles()
{
    const QString override = qEnvironmentVariable("MYTOOL_SSH_KNOWN_HOSTS").trimmed();
    if (!override.isEmpty())
        return {QDir::toNativeSeparators(override)};

    const QString home = QDir::homePath();
    QStringList files{
        QDir(home).filePath(QStringLiteral(".ssh/known_hosts")),
        QDir(home).filePath(QStringLiteral(".ssh/known_hosts2")),
    };
#ifdef Q_OS_WIN
    const QString programData = qEnvironmentVariable("ProgramData");
    if (!programData.isEmpty())
        files.append(QDir(programData).filePath(QStringLiteral("ssh/ssh_known_hosts")));
#else
    files.append(QStringLiteral("/etc/ssh/ssh_known_hosts"));
#endif
    return files;
}

struct KnownHostLookup {
    enum class Status {
        Unknown,
        Trusted,
        Mismatch,
        Revoked,
    };

    Status status = Status::Unknown;
    QString knownFingerprint;
    QString source;
};

KnownHostLookup lookupKnownHost(const QString &host, quint16 port,
                                const QString &keyType, const QByteArray &key)
{
    KnownHostLookup result;
    const QString token = connectionHostToken(host, port);
    const QStringList files = knownHostsFiles();
    bool trusted = false;

    for (const QString &path : files) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;

        while (!file.atEnd()) {
            QString line = QString::fromUtf8(file.readLine()).trimmed();
            if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
                continue;

            QString marker;
            if (line.startsWith(QLatin1Char('@'))) {
                const int space = line.indexOf(QLatin1Char(' '));
                if (space <= 0)
                    continue;
                marker = line.left(space);
                line = line.mid(space + 1).trimmed();
                if (marker != QStringLiteral("@revoked"))
                    continue;
            }

            const QStringList fields = line.split(
                QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
            if (fields.size() < 3)
                continue;

            bool hostMatched = false;
            bool negatedMatch = false;
            const QStringList patterns = fields.at(0).split(QLatin1Char(','));
            for (const QString &rawPattern : patterns) {
                const bool negated = rawPattern.startsWith(QLatin1Char('!'));
                const QString pattern = negated ? rawPattern.mid(1) : rawPattern;
                if (!knownHostPatternMatches(pattern, token))
                    continue;
                if (negated)
                    negatedMatch = true;
                else
                    hostMatched = true;
            }
            if (!hostMatched || negatedMatch)
                continue;
            if (fields.at(1).compare(keyType, Qt::CaseInsensitive) != 0)
                continue;

            const QByteArray knownKey = QByteArray::fromBase64(fields.at(2).toLatin1());
            if (knownKey.isEmpty())
                continue;

            if (marker == QStringLiteral("@revoked")) {
                result.status = KnownHostLookup::Status::Revoked;
                result.knownFingerprint = sha256Fingerprint(knownKey);
                result.source = path;
                return result;
            }

            if (knownKey == key) {
                trusted = true;
                result.knownFingerprint = sha256Fingerprint(knownKey);
                result.source = path;
                continue;
            }

            if (!trusted && result.status == KnownHostLookup::Status::Unknown) {
                result.status = KnownHostLookup::Status::Mismatch;
                result.knownFingerprint = sha256Fingerprint(knownKey);
                result.source = path;
            }
        }
    }

    if (trusted)
        result.status = KnownHostLookup::Status::Trusted;
    return result;
}

bool appendKnownHost(const QString &host, quint16 port, const QString &keyType,
                     const QByteArray &key)
{
    QString path = qEnvironmentVariable("MYTOOL_SSH_KNOWN_HOSTS").trimmed();
    if (path.isEmpty())
        path = QDir(QDir::homePath()).filePath(QStringLiteral(".ssh/known_hosts"));
    path = QDir::toNativeSeparators(path);

    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath()))
        return false;

    QFile file(path);
    if (!file.open(QIODevice::Append | QIODevice::Text))
        return false;

    const QByteArray line = QStringLiteral("%1 %2 %3\n")
                                .arg(connectionHostToken(host, port),
                                     keyType,
                                     QString::fromLatin1(key.toBase64()))
                                .toUtf8();
    const bool ok = file.write(line) == line.size();
    file.close();
#ifndef Q_OS_WIN
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
    return ok;
}

QString privateKeyAuthHint(int code)
{
    switch (code) {
    case LIBSSH2_ERROR_AUTHENTICATION_FAILED:
        return QStringLiteral("服务器拒绝了该私钥，请确认公钥已加入服务器 authorized_keys");
    case LIBSSH2_ERROR_PUBLICKEY_UNVERIFIED:
        return QStringLiteral("私钥验证失败：口令错误、密钥格式不受支持，或公钥未授权");
    case LIBSSH2_ERROR_FILE:
        return QStringLiteral("无法读取私钥文件");
    case LIBSSH2_ERROR_KEYFILE_AUTH_FAILED:
        return QStringLiteral("无法解析私钥文件，或私钥口令错误");
    case LIBSSH2_ERROR_METHOD_NOT_SUPPORTED:
        return QStringLiteral("服务器不支持公钥认证");
    default:
        return QStringLiteral("请检查私钥、口令和服务器 authorized_keys");
    }
}

QString expandUserPath(const QString &path)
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


SshSession::SshSession(QObject *parent)
    : QObject(parent)
{
}

SshSession::~SshSession()
{
    disconnectFromHost();
}

void SshSession::connectToHost(const SshConnectOptions &options)
{
    disconnectFromHost();

    m_host = options.host.trimmed();
    m_port = options.port;
    m_user = options.user.trimmed();
    m_password = options.password;
    m_privateKeyPath = expandUserPath(options.privateKeyPath);
    m_passphrase = options.passphrase;
    m_cols = qMax(20, options.cols);
    m_rows = qMax(5, options.rows);
    m_hostKeyDecision = 0;

    {
        QMutexLocker locker(&m_mutex);
        m_pendingWrites.clear();
        m_hasResize = false;
    }

    m_running = true;
    m_thread = QThread::create([this] { run(); });
    m_thread->start();
}

void SshSession::disconnectFromHost()
{
    m_running = false;
    m_hostKeyDecision = -1;
    if (m_thread) {
        m_thread->wait(2500);
        if (m_thread->isRunning()) {
            m_thread->terminate();
            m_thread->wait(500);
        }
        delete m_thread;
        m_thread = nullptr;
    }
    m_connected = false;
}

void SshSession::respondToHostKey(int decision)
{
    if (decision == -1 || decision == 1 || decision == 2)
        m_hostKeyDecision = decision;
}

int SshSession::waitForHostKeyDecision(int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (m_running.load() && timer.elapsed() < timeoutMs) {
        const int decision = m_hostKeyDecision.load();
        if (decision != 0)
            return decision;
        QThread::msleep(40);
    }
    return m_running.load() ? 0 : -1;
}

void SshSession::write(const QByteArray &data)
{
    if (data.isEmpty())
        return;
    QMutexLocker locker(&m_mutex);
    if (m_pendingWrites.size() < 1024 * 1024)
        m_pendingWrites.append(data);
}

void SshSession::resize(int cols, int rows)
{
    QMutexLocker locker(&m_mutex);
    m_resizeCols = qMax(20, cols);
    m_resizeRows = qMax(5, rows);
    m_hasResize = true;
}

void SshSession::run()
{
#ifdef Q_OS_WIN
    static bool winsockInitialized = false;
    if (!winsockInitialized) {
        WSADATA data;
        WSAStartup(MAKEWORD(2, 2), &data);
        winsockInitialized = true;
    }
#endif

    SocketType socket = kInvalidSocket;
    LIBSSH2_SESSION *session = nullptr;
    LIBSSH2_CHANNEL *channel = nullptr;
    bool wasConnected = false;

    const auto cleanup = [&] {
        if (channel) {
            libssh2_channel_send_eof(channel);
            libssh2_channel_close(channel);
            libssh2_channel_free(channel);
            channel = nullptr;
        }
        if (session) {
            libssh2_session_disconnect(session, "disconnected");
            libssh2_session_free(session);
            session = nullptr;
        }
        if (socket != kInvalidSocket) {
            closeSocket(socket);
            socket = kInvalidSocket;
        }
        libssh2_exit();
        m_connected = false;
        if (wasConnected)
            emit disconnected();
    };

    addrinfo hints;
    ZeroMemory(&hints, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    addrinfo *addresses = nullptr;
    const QByteArray host = m_host.toUtf8();
    const QByteArray port = QByteArray::number(m_port);
#ifdef Q_OS_WIN
    if (getaddrinfo(host.constData(), port.constData(), &hints, &addresses) != 0) {
#else
    if (getaddrinfo(host.constData(), port.constData(), &hints, &addresses) != 0) {
#endif
        emit errorOccurred(QStringLiteral("无法解析主机 %1").arg(m_host));
        cleanup();
        return;
    }

    for (addrinfo *address = addresses; address; address = address->ai_next) {
        socket = ::socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (socket == kInvalidSocket)
            continue;

#ifdef Q_OS_WIN
        u_long nonBlocking = 1;
        ioctlsocket(socket, FIONBIO, &nonBlocking);
        if (::connect(socket, address->ai_addr, int(address->ai_addrlen)) == 0) {
            break;
        }
        if (WSAGetLastError() != WSAEWOULDBLOCK) {
            closeSocket(socket);
            socket = kInvalidSocket;
            continue;
        }
        fd_set writeSet;
        fd_set errorSet;
        FD_ZERO(&writeSet);
        FD_ZERO(&errorSet);
        FD_SET(socket, &writeSet);
        FD_SET(socket, &errorSet);
        timeval timeout{8, 0};
        const int selected = select(0, nullptr, &writeSet, &errorSet, &timeout);
        if (selected > 0 && FD_ISSET(socket, &writeSet)) {
            int socketError = 0;
            int length = sizeof(socketError);
            getsockopt(socket, SOL_SOCKET, SO_ERROR,
                       reinterpret_cast<char *>(&socketError), &length);
            if (socketError == 0)
                break;
        }
        closeSocket(socket);
        socket = kInvalidSocket;
#else
        if (::connect(socket, address->ai_addr, address->ai_addrlen) == 0)
            break;
        closeSocket(socket);
        socket = kInvalidSocket;
#endif
    }
    freeaddrinfo(addresses);

    if (socket == kInvalidSocket) {
        emit errorOccurred(QStringLiteral("无法连接到 %1:%2").arg(m_host).arg(m_port));
        cleanup();
        return;
    }

#ifdef Q_OS_WIN
    u_long blocking = 0;
    ioctlsocket(socket, FIONBIO, &blocking);
    DWORD timeoutMs = 12000;
    setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO,
               reinterpret_cast<const char *>(&timeoutMs), sizeof(timeoutMs));
    setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO,
               reinterpret_cast<const char *>(&timeoutMs), sizeof(timeoutMs));
#endif

    libssh2_init(0);
    session = libssh2_session_init();
    if (!session) {
        emit errorOccurred(QStringLiteral("无法创建 SSH 会话"));
        cleanup();
        return;
    }

    libssh2_session_set_blocking(session, 1);
    if (libssh2_session_handshake(session, static_cast<libssh2_socket_t>(socket)) != 0) {
        emit errorOccurred(QStringLiteral("SSH 握手失败：%1").arg(libssh2Error(session)));
        cleanup();
        return;
    }

    size_t hostKeyLength = 0;
    int hostKeyType = LIBSSH2_HOSTKEY_TYPE_UNKNOWN;
    const char *hostKey = libssh2_session_hostkey(session, &hostKeyLength, &hostKeyType);
    if (!hostKey || hostKeyLength == 0) {
        emit errorOccurred(QStringLiteral("无法获取服务器主机密钥"));
        cleanup();
        return;
    }

    const QByteArray hostKeyBytes(hostKey, int(hostKeyLength));
    const QString keyType = hostKeyTypeName(hostKeyType);
    const QString fingerprint = sha256Fingerprint(hostKeyBytes);
    const KnownHostLookup lookup =
        lookupKnownHost(m_host, m_port, keyType, hostKeyBytes);

    if (lookup.status == KnownHostLookup::Status::Revoked) {
        emit errorOccurred(
            QStringLiteral("主机密钥已被 known_hosts 标记为 @revoked：\n"
                           "%1:%2\n%3\n%4\n\n请勿连接该主机，除非你明确知道原因。")
                .arg(m_host)
                .arg(m_port)
                .arg(keyType, fingerprint));
        cleanup();
        return;
    }

    if (lookup.status == KnownHostLookup::Status::Mismatch) {
        emit errorOccurred(
            QStringLiteral("主机密钥校验失败：%1:%2\n"
                           "服务器密钥：%3\n"
                           "SHA256 指纹：%4\n\n"
                           "known_hosts 文件：%5\n"
                           "已记录指纹：%6\n\n"
                           "服务器密钥可能已更换，也可能存在中间人攻击。\n"
                           "确认安全后，请删除 known_hosts 中对应条目再重试。")
                .arg(m_host)
                .arg(m_port)
                .arg(keyType, fingerprint, lookup.source, lookup.knownFingerprint));
        cleanup();
        return;
    }

    if (lookup.status == KnownHostLookup::Status::Unknown) {
        m_hostKeyDecision = 0;
        emit hostKeyUnknown(m_host, m_port, keyType, fingerprint);

        const int decision = waitForHostKeyDecision(180000);
        if (!m_running.load()) {
            cleanup();
            return;
        }
        if (decision == 0) {
            emit errorOccurred(QStringLiteral("等待主机密钥确认超时，连接已取消"));
            cleanup();
            return;
        }
        if (decision < 0) {
            emit hostKeyRejected();
            cleanup();
            return;
        }
        if (decision == 2
            && !appendKnownHost(m_host, m_port, keyType, hostKeyBytes)) {
            qWarning() << "mTools: failed to write known_hosts entry";
        }
    }

    const QByteArray user = m_user.toUtf8();
    if (!m_privateKeyPath.isEmpty()) {
        const QByteArray privateKey = QDir::toNativeSeparators(m_privateKeyPath).toUtf8();
        const QString publicKeyPath = m_privateKeyPath + QStringLiteral(".pub");
        const QByteArray publicKey = QFile::exists(publicKeyPath)
            ? QDir::toNativeSeparators(publicKeyPath).toUtf8()
            : QByteArray();
        const QByteArray passphrase = m_passphrase.toUtf8();

        const int authResult = libssh2_userauth_publickey_fromfile(
            session, user.constData(),
            publicKey.isEmpty() ? nullptr : publicKey.constData(),
            privateKey.constData(),
            passphrase.isEmpty() ? nullptr : passphrase.constData());
        if (authResult != 0) {
            emit errorOccurred(
                QStringLiteral("SSH 私钥认证失败：%1\n%2\n私钥：%3")
                    .arg(libssh2Error(session),
                         privateKeyAuthHint(authResult),
                         QDir::toNativeSeparators(m_privateKeyPath)));
            cleanup();
            return;
        }
    } else {
        const QByteArray password = m_password.toUtf8();
        if (libssh2_userauth_password(session, user.constData(), password.constData()) != 0) {
            emit errorOccurred(
                QStringLiteral("SSH 密码认证失败：%1\n请检查用户名、密码，以及服务器是否允许密码认证。")
                    .arg(libssh2Error(session)));
            cleanup();
            return;
        }
    }

    channel = libssh2_channel_open_session(session);
    if (!channel) {
        emit errorOccurred(QStringLiteral("无法打开 SSH 通道：%1").arg(libssh2Error(session)));
        cleanup();
        return;
    }

    libssh2_channel_handle_extended_data2(channel, LIBSSH2_CHANNEL_EXTENDED_DATA_MERGE);
    if (libssh2_channel_request_pty(channel, "xterm-256color") != 0
        || libssh2_channel_request_pty_size(channel, m_cols, m_rows) != 0) {
        emit errorOccurred(QStringLiteral("无法申请 PTY：%1").arg(libssh2Error(session)));
        cleanup();
        return;
    }

    if (libssh2_channel_shell(channel) != 0) {
        emit errorOccurred(QStringLiteral("无法启动 shell：%1").arg(libssh2Error(session)));
        cleanup();
        return;
    }

    libssh2_session_set_blocking(session, 0);
    m_connected = true;
    wasConnected = true;
    emit connected(fingerprint);

    char buffer[8192];
    while (m_running.load()) {
        bool applyResize = false;
        int resizeCols = 0;
        int resizeRows = 0;
        {
            QMutexLocker locker(&m_mutex);
            if (m_hasResize) {
                applyResize = true;
                resizeCols = m_resizeCols;
                resizeRows = m_resizeRows;
                m_hasResize = false;
            }
        }
        if (applyResize) {
            if (libssh2_channel_request_pty_size(channel, resizeCols, resizeRows)
                == LIBSSH2_ERROR_EAGAIN) {
                QMutexLocker locker(&m_mutex);
                m_hasResize = true;
                m_resizeCols = resizeCols;
                m_resizeRows = resizeRows;
            }
        }

        const ssize_t read = libssh2_channel_read(channel, buffer, sizeof(buffer));
        if (read > 0) {
            emit dataReceived(QByteArray(buffer, int(read)));
        } else if (read < 0 && read != LIBSSH2_ERROR_EAGAIN) {
            emit errorOccurred(QStringLiteral("SSH 读取失败：%1").arg(libssh2Error(session)));
            break;
        }

        QByteArray chunk;
        {
            QMutexLocker locker(&m_mutex);
            if (!m_pendingWrites.isEmpty()) {
                chunk = m_pendingWrites;
                m_pendingWrites.clear();
            }
        }
        if (!chunk.isEmpty()) {
            int offset = 0;
            while (offset < chunk.size() && m_running.load()) {
                const ssize_t written = libssh2_channel_write(
                    channel, chunk.constData() + offset, size_t(chunk.size() - offset));
                if (written == LIBSSH2_ERROR_EAGAIN)
                    break;
                if (written < 0) {
                    emit errorOccurred(QStringLiteral("SSH 写入失败：%1").arg(libssh2Error(session)));
                    break;
                }
                offset += int(written);
            }
            if (offset < chunk.size()) {
                QMutexLocker locker(&m_mutex);
                m_pendingWrites.prepend(chunk.mid(offset));
            }
        }

        if (libssh2_channel_eof(channel))
            break;

#ifdef Q_OS_WIN
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(socket, &readSet);
        timeval wait{0, 30000};
        select(0, &readSet, nullptr, nullptr, &wait);
#else
        timeval wait{0, 30000};
        select(socket + 1, nullptr, nullptr, nullptr, &wait);
#endif
    }

    cleanup();
}
