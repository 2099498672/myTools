#pragma once

#include <QColor>
#include <QWidget>
#include <QUrl>
#include <QString>
#include <QHash>
#include <QSet>

struct ICoreWebView2Environment;
struct ICoreWebView2Controller;
struct ICoreWebView2;
struct ICoreWebView2DownloadOperation;

class WebView2Host : public QWidget {
    Q_OBJECT
public:
    explicit WebView2Host(QWidget *parent = nullptr);
    ~WebView2Host() override;

    void initialize(const QUrl &initialUrl);
    void navigate(const QUrl &url);
    void executeScript(const QString &script);
    void setBackgroundColor(const QColor &color);
    void goBack();
    void goForward();
    void reload();
    void printToPdf(const QString &path);
    bool showPrintUi(QString *error);
    void reportPdfExport(bool success, const QString &path, const QString &error);
    void findText(const QString &text, bool forward);
    void zoomIn();
    void zoomOut();
    void resetZoom();
    void setZoom(double factor);
    double zoomFactor() const { return m_zoom; }
    void setInterceptShortcuts(bool intercept);
    bool interceptsShortcuts() const { return m_interceptShortcuts; }
    void setAllowExternalDrop(bool allow);
    void attachDownload(ICoreWebView2DownloadOperation *operation);
    void cancelDownload(int id);
    void reportDownloadProgress(int id, qint64 received, qint64 total);
    void reportDownloadFinished(int id, const QString &path, bool success);
    void refreshSource();
    void refreshTitle();
    void setLoading(bool loading);
    void handleWebMessage(const QString &json);

    void onEnvironmentCreated(long result, ICoreWebView2Environment *environment);
    void onControllerCreated(long result, ICoreWebView2Controller *controller);

    QString currentUrl() const { return m_source; }
    QString currentTitle() const { return m_title; }
    bool isLoading() const { return m_loading; }

signals:
    void ready();
    void urlChanged(const QUrl &url);
    void titleChanged(const QString &title);
    void loadingChanged(bool loading);
    void errorOccurred(const QString &message);
    void newWindowRequested(const QUrl &url);
    void webMessageReceived(const QString &json);
    void pdfExportFinished(bool success, const QString &path, const QString &error);
    void findRequested();
    void bookmarkRequested();
    void downloadStarted(int id, const QString &fileName, qint64 totalBytes);
    void downloadProgress(int id, qint64 receivedBytes, qint64 totalBytes);
    void downloadFinished(int id, const QString &filePath, bool success, bool cancelled);
    void zoomChanged(double factor);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void updateBounds();

    ICoreWebView2Controller *m_controller = nullptr;
    ICoreWebView2 *m_webview = nullptr;
    QUrl m_pendingUrl;
    bool m_initializing = false;
    bool m_loading = false;
    bool m_interceptShortcuts = true;
    bool m_allowExternalDrop = true;
    double m_zoom = 1.0;
    QHash<int, ICoreWebView2DownloadOperation *> m_downloads;
    QSet<int> m_cancelledDownloads;
    int m_nextDownloadId = 1;
    QString m_source;
    QString m_title;
    QColor m_backgroundColor;
    bool m_hasBackgroundColor = false;
};
