#pragma once

#include <QWidget>

class QDragEnterEvent;
class QDropEvent;
class QEvent;
class QFrame;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QStackedWidget;
class QUrl;
class ToolScaffold;
class WebView2Host;
class WorkspaceView;

struct ToolInfo;

class PdfTool : public QWidget {
    Q_OBJECT
public:
    explicit PdfTool(QWidget *parent = nullptr);

    void openPdf(const QString &path);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void chooseFile();
    void openPdfInNewTabIfNeeded(const QString &path);
    WorkspaceView *findWorkspace() const;
    void ensureViewer(const QUrl &url);
    void setStatus(const QString &status);

    void showRecentPdfPopup();
    void refreshRecentPdfPopup();
    void activateRecentPdf(const QString &path, int mode);
    void showRecentPdfContextMenu(const QPoint &pos);

    ToolScaffold *m_scaffold = nullptr;
    QStackedWidget *m_stack = nullptr;
    QPushButton *m_emptyOpen = nullptr;
    WebView2Host *m_view = nullptr;
    QLineEdit *m_search = nullptr;
    QFrame *m_searchPopup = nullptr;
    QListWidget *m_searchList = nullptr;
};

ToolInfo makePdfTool();
