#pragma once

#include <QDateTime>
#include <QObject>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>

class QTimer;

struct ClipboardEntry {
    enum class Type {
        Text,
        Image,
        Files,
    };

    QString id;
    Type type = Type::Text;
    QString text;
    QStringList paths;
    QString imagePath;
    QSize imageSize;
    qint64 imageBytes = 0;
    QDateTime createdAt;
    bool pinned = false;
    QString fingerprint;
};

class ClipboardStore : public QObject {
    Q_OBJECT
public:
    static constexpr int RetentionDays = 365;

    static ClipboardStore &instance();

    void start();

    const QVector<ClipboardEntry> &entries() const { return m_entries; }
    bool paused() const { return m_paused; }
    void setPaused(bool paused);

    bool restore(const QString &id);
    void remove(const QString &id);
    void setPinned(const QString &id, bool pinned);
    void clearUnpinned();

signals:
    void changed();
    void pausedChanged(bool paused);

private:
    explicit ClipboardStore(QObject *parent = nullptr);
    ~ClipboardStore() override;

    void onClipboardChanged();
    void captureClipboard();
    void addEntry(ClipboardEntry entry);
    bool prune();
    bool pruneImages();
    void load();
    void save() const;
    void scheduleSave();
    void bumpEntry(int index);
    void removeEntryAt(int index, bool deleteImage);
    int indexOf(const QString &id) const;
    int indexOfFingerprint(const QString &fingerprint) const;
    QString dataDir() const;
    QString imageDir() const;
    QString newId() const;
    static QString fingerprintText(const QString &text);
    static QString fingerprintPaths(const QStringList &paths);
    static QString fingerprintImage(const QByteArray &png);

    QVector<ClipboardEntry> m_entries;
    QTimer *m_captureTimer = nullptr;
    QTimer *m_saveTimer = nullptr;
    bool m_started = false;
    bool m_paused = false;
    bool m_dirty = false;
    QString m_suppressFingerprint;
};
