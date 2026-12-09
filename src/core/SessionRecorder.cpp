#include "core/SessionRecorder.h"

#include <QDateTime>
#include <QDir>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTextCodec>
#include <QTextDecoder>

namespace {

QString cleanRecordingText(QString text)
{
    static const QRegularExpression csi(
        QStringLiteral("\x1B\\[[0-?]*[ -/]*[@-~]"));
    static const QRegularExpression osc(
        QStringLiteral("\x1B\\][^\x07]*(?:\x07|\x1B\\\\)"));
    static const QRegularExpression esc(QStringLiteral("\x1B[@-_]"));

    text.remove(csi);
    text.remove(osc);
    text.remove(esc);
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));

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

QString documentsDirectory()
{
    QString documents = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation);
    if (documents.isEmpty())
        documents = QDir(QDir::homePath()).filePath(QStringLiteral("Documents"));
    return documents;
}

} // namespace

SessionRecorder::SessionRecorder(Kind kind, QObject *parent)
    : QObject(parent)
    , m_kind(kind)
{
}

SessionRecorder::~SessionRecorder()
{
    stop();
}

QString SessionRecorder::prefix(Kind kind)
{
    switch (kind) {
    case Kind::Serial: return QStringLiteral("Serial");
    case Kind::Terminal: return QStringLiteral("Terminal");
    case Kind::SSH: return QStringLiteral("SSH");
    }
    return QStringLiteral("Session");
}

QString SessionRecorder::defaultDirectory(Kind kind)
{
    return QDir(documentsDirectory()).filePath(prefix(kind));
}

QString SessionRecorder::settingKey(Kind kind)
{
    switch (kind) {
    case Kind::Serial: return QStringLiteral("recordings/serialDir");
    case Kind::Terminal: return QStringLiteral("recordings/terminalDir");
    case Kind::SSH: return QStringLiteral("recordings/sshDir");
    }
    return QStringLiteral("recordings/sessionDir");
}

QString SessionRecorder::directory(Kind kind)
{
    QString path = QSettings().value(settingKey(kind)).toString().trimmed();
    if (path.isEmpty())
        path = defaultDirectory(kind);
    return QDir::cleanPath(path);
}

bool SessionRecorder::start(QString *errorMessage)
{
    stop();

    const QString baseDirectory = directory(m_kind);
    if (!QDir().mkpath(baseDirectory)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("无法创建记录目录：%1").arg(baseDirectory);
        return false;
    }

    const QString baseName =
        prefix(m_kind) + QLatin1Char('_')
        + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    QDir dir(baseDirectory);
    QString path = dir.filePath(baseName + QStringLiteral(".log"));
    int suffix = 2;
    while (QFile::exists(path)) {
        path = dir.filePath(baseName + QLatin1Char('_') + QString::number(suffix++)
                            + QStringLiteral(".log"));
    }

    m_file.setFileName(path);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorMessage) {
            *errorMessage =
                QStringLiteral("无法创建记录文件：%1\n%2").arg(path, m_file.errorString());
        }
        return false;
    }

    if (QTextCodec *codec = QTextCodec::codecForName("UTF-8"))
        m_decoder = codec->makeDecoder();
    return true;
}

void SessionRecorder::stop()
{
    delete m_decoder;
    m_decoder = nullptr;
    if (m_file.isOpen()) {
        m_file.flush();
        m_file.close();
    }
}

void SessionRecorder::appendBytes(const QByteArray &data)
{
    if (!isRecording() || data.isEmpty())
        return;
    const QString text = m_decoder ? m_decoder->toUnicode(data)
                                   : QString::fromUtf8(data);
    appendText(text);
}

void SessionRecorder::appendText(const QString &text)
{
    if (!isRecording() || text.isEmpty())
        return;
    const QString clean = cleanRecordingText(text);
    if (clean.isEmpty())
        return;
    m_file.write(clean.toUtf8());
}
