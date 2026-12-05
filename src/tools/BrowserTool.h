#pragma once

#include <QDateTime>
#include <QPair>
#include <QWidget>
#include <QUrl>
#include <QVector>

#include "ui/BookmarkBar.h"
#include "ui/DownloadsPanel.h"

class QLabel;
class QLineEdit;
class QPushButton;
class QAction;
class QTimer;
class QWidget;
class SvgButton;
class ToolScaffold;
class WebView2Host;
class DownloadsPanel;

struct ToolInfo;

class BrowserTool : public QWidget {
    Q_OBJECT
public:
    explicit BrowserTool(QWidget *parent = nullptr);

private:
    QWidget *createBrowserBar();
    void navigate();
    void goBack();
    void goForward();
    void reloadPage();
    void goHome();
    void showFindBar();
    void hideFindBar();
    void findNext(bool forward);
    void updateFooter();
    void updateZoomLabel(double factor);
    void toggleDownloadsPanel();
    void showDownloadsPanel();
    void refreshDownloadsPanel();
    void loadDownloadHistory();
    void saveDownloadHistory();
    DownloadItem *findDownload(int id);
    const DownloadItem *activeDownload() const;
    void onDownloadStarted(int id, const QString &fileName, qint64 totalBytes);
    void onDownloadProgress(int id, qint64 receivedBytes, qint64 totalBytes);
    void onDownloadFinished(int id, const QString &filePath, bool success, bool cancelled);
    static QString formatBytes(qint64 bytes);

    void addCurrentBookmark();
    void addBookmarkInteractive(const QVector<int> &parentPath);
    void editBookmarkNode(const QVector<int> &path);
    void removeBookmarkNode(const QVector<int> &path);
    void createBookmarkFolder(const QVector<int> &parentPath);
    void openBookmark(const QUrl &url);
    void loadBookmarks();
    void saveBookmarks();
    void refreshBookmarksBar();
    void refreshBookmarkButton();
    void syncEdgeBookmarks();
    void showBookmarkManager();

    QVector<int> findBookmarkPath(const QUrl &url) const;
    QVector<int> findBookmarkPathIn(const QVector<BookmarkNode> &nodes, const QUrl &url,
                                    QVector<int> prefix) const;
    BookmarkNode *bookmarkNodeAt(const QVector<int> &path);
    const BookmarkNode *bookmarkNodeAt(const QVector<int> &path) const;
    QVector<BookmarkNode> *bookmarkChildrenAt(const QVector<int> &parentPath);

    bool showUrlBookmarkDialog(const QString &title, BookmarkNode *node,
                               QVector<int> *parentPath, bool showUrlField);
    bool showFolderBookmarkDialog(const QString &title, BookmarkNode *node,
                                  QVector<int> *parentPath,
                                  const QVector<int> &excludeFolder = {});
    bool selectBookmarkFolder(const QVector<int> &currentPath,
                              const QVector<int> &excludeFolder,
                              QVector<int> *result);
    QString bookmarkFolderName(const QVector<int> &path) const;
    QString bookmarkFolderPathLabel(const QVector<int> &path) const;
    QString bookmarkPathKey(const QVector<int> &path) const;
    QVector<int> bookmarkPathFromKey(const QString &key) const;

    QString edgeBookmarksFile(QString *profileName) const;
    QVector<BookmarkNode> readEdgeBookmarks(const QString &path) const;
    void ensureBookmarkRoots();

    ToolScaffold *m_scaffold = nullptr;
    WebView2Host *m_view = nullptr;
    QWidget *m_browserBar = nullptr;
    QLineEdit *m_address = nullptr;
    QWidget *m_findBar = nullptr;
    QLineEdit *m_findEdit = nullptr;
    QAction *m_zoomResetAction = nullptr;
    SvgButton *m_downloadButton = nullptr;
    QAction *m_bookmarkAction = nullptr;
    SvgButton *m_bookmarksButton = nullptr;
    DownloadsPanel *m_downloadsPanel = nullptr;
    BookmarkBar *m_bookmarksBar = nullptr;
    QTimer *m_downloadRefreshTimer = nullptr;
    QVector<DownloadItem> m_downloads;
    QVector<BookmarkNode> m_bookmarks;
    QString m_downloadNotice;
    int m_nextHistoryId = -1;
};

ToolInfo makeBrowserTool();
