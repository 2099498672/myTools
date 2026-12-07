#pragma once

#include <QList>
#include <QWidget>

class QDragEnterEvent;
class QDropEvent;
class QLabel;
class QLineEdit;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QShowEvent;
class QSplitter;
class QTimer;
class SvgButton;
class ToolScaffold;
class WebView2Host;
class WorkspaceView;

struct ToolInfo;

class MarkdownTool : public QWidget {
    Q_OBJECT
public:
    explicit MarkdownTool(QWidget *parent = nullptr);

    void openFile(const QString &path);

protected:
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void ensurePageHooks();
    void ensurePreviewHost();
    void schedulePreview();
    void renderPreview();
    void updateTitle();
    void updateFooter();
    void newFile();
    void loadTutorial();
    void openTutorialInNewTab();
    WorkspaceView *findWorkspace() const;
    void openDialog();
    bool save();
    bool saveAs();
    bool maybeSave();
    void setDirty(bool dirty);
    void setReadMode(bool read);
    void applyReadMode(bool read, bool wasRead);
    bool coverSwitch();
    bool ensurePreviewAssets(QString *htmlPath);
    void updatePreviewBase();
    void handlePreviewMessage(const QString &json);
    void setTaskChecked(int line, bool checked);
    void openPreviewLink(const QString &href);
    void setupFindBar();
    void showFindBar(bool replaceMode);
    void hideFindBar();
    void findNext(bool backward);
    bool findNextMatch(bool backward);
    void replaceCurrent();
    void replaceAll();
    void updateFindHighlights();
    void clearFindHighlights();
    void onEditorScroll();
    void exportHtml();
    void exportPdf();
    void printPreview();
    bool writeHtmlExport(const QString &path, const QString &html);
    void updateRecentMenu();
    void addRecentFile(const QString &path);
    void saveSilently();
    void writeRecovery();
    void deleteRecovery();
    void checkRecovery();
    void applyPreviewSettings();
    static QString recoveryFilePath();
    QString initialDirectory() const;
    QString displayName() const;

    ToolScaffold *m_scaffold = nullptr;
    QPlainTextEdit *m_editor = nullptr;
    QSplitter *m_splitter = nullptr;
    QWidget *m_previewPane = nullptr;
    QLabel *m_previewPlaceholder = nullptr;
    WebView2Host *m_previewHost = nullptr;
    SvgButton *m_readButton = nullptr;
    QTimer *m_previewTimer = nullptr;
    QWidget *m_cover = nullptr;
    QWidget *m_findBar = nullptr;
    QWidget *m_replaceRow = nullptr;
    QLineEdit *m_findInput = nullptr;
    QLineEdit *m_replaceInput = nullptr;
    QLabel *m_findStatus = nullptr;
    QTimer *m_findHighlightTimer = nullptr;
    QTimer *m_autoSaveTimer = nullptr;
    QTimer *m_recoveryTimer = nullptr;
    QMenu *m_recentMenu = nullptr;
    bool m_syncScroll = true;
    bool m_scrollSyncGuard = false;
    bool m_autoSave = false;
    bool m_tutorial = false;
    bool m_lightPreview = false;
    qreal m_splitRatio = 0.5;
    int m_previewFontSize = 14;
    int m_previewWidth = 940;
    QString m_pendingHtmlExportPath;
    int m_coverHoldMs = 0;
    QList<int> m_editSizes;
    QString m_path;
    bool m_dirty = false;
    bool m_loading = false;
    bool m_pageHooks = false;
    bool m_previewReady = false;
    bool m_readMode = false;
};

ToolInfo makeMarkdownTool();
