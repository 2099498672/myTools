#include "core/AnimProbe.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>

namespace {

qint64 nowNs()
{
    static QElapsedTimer timer = [] {
        QElapsedTimer value;
        value.start();
        return value;
    }();
    return timer.nsecsElapsed();
}

} // namespace

static AnimProbe *g_probe = nullptr;

void AnimProbe::install()
{
    static AnimProbe probe;
    g_probe = &probe;
}

AnimProbe::AnimProbe()
{
    QString path = qEnvironmentVariable("MYTOOL_ANIM_LOG");
    if (path.isEmpty())
        path = QDir::tempPath() + QStringLiteral("/mtools-anim.log");

    m_file = new QFile(path, this);
    if (m_file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_file->write("# micros tag event value\n");
        m_startNs = nowNs();
    }

    QObject::connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { flush(); });
}

void AnimProbe::mark(const char *tag)
{
    if (!g_probe || !g_probe->m_file || !g_probe->m_file->isOpen())
        return;
    g_probe->log(QString::fromLatin1(tag), QStringLiteral("paint"));
}

void AnimProbe::log(const QString &tag, const QString &event, qint64 value)
{
    if (!m_file || !m_file->isOpen())
        return;
    const qint64 time = nowNs() - m_startNs;
    const QByteArray line = QByteArray::number(time) + ' ' + tag.toUtf8() + ' '
                            + event.toUtf8() + ' ' + QByteArray::number(value) + '\n';
    m_file->write(line);
}

void AnimProbe::flush()
{
    if (m_file && m_file->isOpen()) {
        m_file->flush();
        m_file->close();
    }
}
