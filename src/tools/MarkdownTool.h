#pragma once

#include <QList>
#include <QWidget>

class QDragEnterEvent;
class QDropEvent;
class QLabel;
class QPlainTextEdit;
class QShowEvent;
class QSplitter;
class QTimer;
class SvgButton;
class ToolScaffold;
class WebView2Host;

struct ToolInfo;

class MarkdownTool : public QWidget {
    Q_OBJECT
public:
    explicit MarkdownTool(QWidget *parent = nullptr);

    void openFile(const QString &path);

protected:
    void showEvent(QShowEvent *event) override;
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
