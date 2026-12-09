#pragma once

#include <QFile>
#include <QObject>
#include <QString>

class QTextDecoder;

class SessionRecorder : public QObject {
    Q_OBJECT
public:
    enum class Kind {
        Serial,
        Terminal,
        SSH,
    };

    explicit SessionRecorder(Kind kind, QObject *parent = nullptr);
    ~SessionRecorder() override;

    bool start(QString *errorMessage = nullptr);
    void stop();
    bool isRecording() const { return m_file.isOpen(); }
    QString filePath() const { return m_file.fileName(); }

    static QString prefix(Kind kind);
    static QString defaultDirectory(Kind kind);
    static QString directory(Kind kind);
    static QString settingKey(Kind kind);

public slots:
    void appendBytes(const QByteArray &data);
    void appendText(const QString &text);

private:
    Kind m_kind;
    QFile m_file;
    QTextDecoder *m_decoder = nullptr;
};
