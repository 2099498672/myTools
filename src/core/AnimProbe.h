#pragma once

#include <QObject>

class QFile;

class AnimProbe : public QObject {
public:
    static void install();
    static void mark(const char *tag);

private:
    AnimProbe();

    void log(const QString &tag, const QString &event, qint64 value = 0);
    void flush();

    QFile *m_file = nullptr;
    qint64 m_startNs = 0;
};
