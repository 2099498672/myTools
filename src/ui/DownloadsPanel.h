#pragma once

#include <QDateTime>
#include <QFrame>
#include <QHash>
#include <QString>
#include <QVector>

class QLabel;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

struct DownloadItem {
    enum class State {
        Downloading,
        Completed,
        Interrupted,
        Cancelled,
    };

    int id = 0;
    QString fileName;
    QString filePath;
    qint64 received = 0;
    qint64 total = 0;
    State state = State::Downloading;
    QDateTime finishedAt;
};

class DownloadsPanel : public QFrame {
    Q_OBJECT
public:
    explicit DownloadsPanel(QWidget *parent = nullptr);

    void setItems(const QVector<DownloadItem> &items);

signals:
    void openRequested(int id);
    void folderRequested(int id);
    void cancelRequested(int id);
    void clearRequested();
    void openDownloadsFolderRequested();

private:
    struct Row {
        QLabel *meta = nullptr;
        QProgressBar *progress = nullptr;
    };

    void rebuild();
    void updateRows();
    bool sameStructure(const QVector<DownloadItem> &items) const;
    static QString statusText(const DownloadItem &item);
    static QString formatBytes(qint64 bytes);

    QVector<DownloadItem> m_items;
    QVBoxLayout *m_listLayout = nullptr;
    QLabel *m_empty = nullptr;
    QPushButton *m_clear = nullptr;
    QScrollArea *m_scroll = nullptr;
    QHash<int, Row> m_rows;
};
