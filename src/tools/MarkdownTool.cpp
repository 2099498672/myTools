#include "tools/MarkdownTool.h"

#include "core/ToolRegistry.h"
#include "ui/FilePickerDialog.h"
#include "ui/IconFactory.h"
#include "ui/SvgButton.h"
#include "ui/ToolPage.h"
#include "ui/ToolScaffold.h"
#include "ui/UiKit.h"
#include "ui/WebView2Host.h"

#include <QAction>
#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QScreen>
#include <QSettings>
#include <QShortcut>
#include <QSplitter>
#include <QStandardPaths>
#include <QTextCursor>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QVariantAnimation>

namespace {

// The preview is a native WebView2 child HWND, so a regular Qt child widget
// cannot cover it while the controller is resizing. A top-level overlay with a
// screen snapshot hides the native-surface gap during the layout switch.
class MarkdownTransitionOverlay : public QWidget {
public:
    explicit MarkdownTransitionOverlay(QWidget *owner)
        : QWidget(owner, Qt::Tool | Qt::FramelessWindowHint
                               | Qt::WindowStaysOnTopHint
                               | Qt::WindowTransparentForInput
                               | Qt::NoDropShadowWindowHint)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_ShowWithoutActivating);
    }

    void stop()
    {
        if (m_animation) {
            m_animation->stop();
            m_animation->deleteLater();
            m_animation = nullptr;
        }
        hide();
        setWindowOpacity(1.0);
        m_snapshot = QPixmap();
    }

    void start(const QPixmap &snapshot, const QRect &rect)
    {
        stop();
        m_snapshot = snapshot;
        setGeometry(rect);
        setWindowOpacity(1.0);
        show();
        raise();
        update();

        // Animate the top-level window opacity instead of the painter opacity:
        // layered windows keep stale pixels when only the painter alpha changes,
        // which made the snapshot linger and disappear in a single jump.
        m_animation = new QVariantAnimation(this);
        m_animation->setStartValue(1.0);
        m_animation->setEndValue(0.0);
        m_animation->setDuration(140);
        m_animation->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_animation, &QVariantAnimation::valueChanged, this,
                [this](const QVariant &value) {
                    setWindowOpacity(value.toDouble());
                });
        connect(m_animation, &QVariantAnimation::finished, this, [this] {
            hide();
            setWindowOpacity(1.0);
            m_snapshot = QPixmap();
        });
        m_animation->start();
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.drawPixmap(rect(), m_snapshot);
    }

private:
    QPixmap m_snapshot;
    QVariantAnimation *m_animation = nullptr;
};

QString markdownFromMime(const QMimeData *mime)
{
    if (!mime || !mime->hasUrls())
        return QString();
    for (const QUrl &url : mime->urls()) {
        if (!url.isLocalFile())
            continue;
        const QString path = url.toLocalFile();
        const QString suffix = QFileInfo(path).suffix().toLower();
        if (suffix == QStringLiteral("md") || suffix == QStringLiteral("markdown")
            || suffix == QStringLiteral("mdown") || suffix == QStringLiteral("mkd")) {
            return path;
        }
    }
    return QString();
}

QString escapeScript(const QString &js)
{
    QString escaped = js;
    escaped.replace(QStringLiteral("</script"), QStringLiteral("<\\/script"),
                    Qt::CaseInsensitive);
    return escaped;
}

} // namespace

MarkdownTool::MarkdownTool(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("MarkdownTool"));
    setAttribute(Qt::WA_StyledBackground, true);
    setAcceptDrops(true);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_scaffold = new ToolScaffold(this);
    layout->addWidget(m_scaffold);

    auto *bar = m_scaffold->toolbar();
    bar->setContentsMargins(8, 0, 8, 0);
    bar->setSpacing(2);

    auto *newButton = UiKit::iconButton(QStringLiteral("plus"),
                                        QStringLiteral("新建 (Ctrl+N)"), m_scaffold, 32,
                                        16);
    auto *openButton = UiKit::iconButton(QStringLiteral("folder-open"),
                                         QStringLiteral("打开 (Ctrl+O)"), m_scaffold, 32,
                                         16);
    auto *saveButton = UiKit::iconButton(QStringLiteral("save"),
                                         QStringLiteral("保存 (Ctrl+S)"), m_scaffold, 32,
                                         16);
    m_readButton = UiKit::iconButton(QStringLiteral("eye"),
                                     QStringLiteral("切换到阅读模式"), m_scaffold, 32,
                                     16);
    auto *moreButton = UiKit::iconButton(QStringLiteral("more"),
                                         QStringLiteral("更多"), m_scaffold, 32, 16);

    bar->addWidget(newButton);
    bar->addWidget(openButton);
    bar->addWidget(saveButton);
    bar->addWidget(m_readButton);
    bar->addWidget(moreButton);
    bar->addStretch(1);

    auto *hint = new QLabel(QStringLiteral("Markdown · 实时预览"), m_scaffold);
    hint->setObjectName(QStringLiteral("SettingsNote"));
    bar->addWidget(hint);

    m_editor = new QPlainTextEdit(this);
    m_editor->setObjectName(QStringLiteral("MarkdownEditor"));
    m_editor->setFrameShape(QFrame::NoFrame);
    m_editor->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    m_editor->setPlaceholderText(QStringLiteral("在这里输入 Markdown…"));
    QFont editorFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    editorFont.setPixelSize(13);
    m_editor->setFont(editorFont);
    m_editor->setTabStopDistance(QFontMetricsF(editorFont).horizontalAdvance(QLatin1Char(' '))
                                 * 4);

    m_previewPane = new QWidget(this);
    m_previewPane->setObjectName(QStringLiteral("MarkdownPreviewPane"));
    m_previewPane->setAttribute(Qt::WA_StyledBackground, true);
    auto *previewLayout = new QVBoxLayout(m_previewPane);
    previewLayout->setContentsMargins(0, 0, 0, 0);
    previewLayout->setSpacing(0);

    m_previewPlaceholder = new QLabel(QStringLiteral("开始输入以预览"), m_previewPane);
    m_previewPlaceholder->setObjectName(QStringLiteral("MarkdownPlaceholder"));
    m_previewPlaceholder->setAlignment(Qt::AlignCenter);
    m_previewPlaceholder->setWordWrap(true);
    previewLayout->addWidget(m_previewPlaceholder, 1);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setObjectName(QStringLiteral("MarkdownSplit"));
    m_splitter->setAttribute(Qt::WA_StyledBackground, true);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setHandleWidth(6);
    m_splitter->addWidget(m_editor);
    m_splitter->addWidget(m_previewPane);
    m_splitter->setStretchFactor(0, 1);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setSizes({640, 640});
    m_scaffold->content()->addWidget(m_splitter, 1);

    m_previewTimer = new QTimer(this);
    m_previewTimer->setSingleShot(true);
    m_previewTimer->setInterval(180);
    connect(m_previewTimer, &QTimer::timeout, this, &MarkdownTool::renderPreview);

    connect(newButton, &SvgButton::clicked, this, &MarkdownTool::newFile);
    connect(openButton, &SvgButton::clicked, this, &MarkdownTool::openDialog);
    connect(saveButton, &SvgButton::clicked, this, &MarkdownTool::save);
    connect(m_readButton, &SvgButton::clicked, this,
            [this] { setReadMode(!m_readMode); });

    auto *menu = new QMenu(m_scaffold);
    QAction *saveAsAction = menu->addAction(QStringLiteral("另存为…"));
    QAction *revealAction = menu->addAction(QStringLiteral("在文件管理器中显示"));
    connect(saveAsAction, &QAction::triggered, this, &MarkdownTool::saveAs);
    connect(revealAction, &QAction::triggered, this, [this] {
        if (m_path.isEmpty())
            return;
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_path).absolutePath()));
    });
    connect(moreButton, &SvgButton::clicked, this, [this, moreButton, menu] {
        const int x = qMax(0, moreButton->width() - menu->sizeHint().width());
        menu->popup(moreButton->mapToGlobal(QPoint(x, moreButton->height() + 4)));
    });

    auto addShortcut = [this](const QKeySequence &sequence, auto handler) {
        auto *shortcut = new QShortcut(sequence, this);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, this, handler);
    };
    addShortcut(QKeySequence::New, &MarkdownTool::newFile);
    addShortcut(QKeySequence::Open, &MarkdownTool::openDialog);
    addShortcut(QKeySequence::Save, [this] { save(); });
    addShortcut(QKeySequence::SaveAs, [this] { saveAs(); });
    addShortcut(QKeySequence(QStringLiteral("Ctrl+E")), [this] {
        setReadMode(!m_readMode);
    });

    connect(m_editor, &QPlainTextEdit::textChanged, this, [this] {
        if (m_loading)
            return;
        ensurePageHooks();
        setDirty(true);
        updateFooter();
        schedulePreview();
    });

    setDirty(false);
    updateFooter();
    QTimer::singleShot(0, this, [this] {
        ensurePageHooks();
        updateTitle();
        if (!m_editor->toPlainText().isEmpty())
            schedulePreview();
    });

    const QString initialPath = qEnvironmentVariable("MYTOOL_MARKDOWN_OPEN");
    if (!initialPath.isEmpty()) {
        QTimer::singleShot(0, this,
                           [this, initialPath] { openFile(initialPath); });
    }
}

void MarkdownTool::ensurePageHooks()
{
    if (m_pageHooks)
        return;
    if (auto *page = ToolPage::of(this)) {
        page->setCloseGuard([this] { return maybeSave(); });
        m_pageHooks = true;
        updateTitle();
    }
}

void MarkdownTool::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    ensurePageHooks();
    if (m_readMode) {
        if (!m_editor->toPlainText().isEmpty()) {
            ensurePreviewHost();
            schedulePreview();
        }
    } else {
        m_editor->setFocus(Qt::OtherFocusReason);
    }
}

void MarkdownTool::ensurePreviewHost()
{
    if (m_previewHost)
        return;

    m_previewHost = new WebView2Host(m_previewPane);
    m_previewHost->setInterceptShortcuts(false);
    m_previewHost->setBackgroundColor(QColor(QStringLiteral("#10151c")));
    if (auto *layout = qobject_cast<QVBoxLayout *>(m_previewPane->layout()))
        layout->addWidget(m_previewHost, 1);
    m_previewPlaceholder->hide();

    connect(m_previewHost, &WebView2Host::ready, this,
            [this] { m_previewHost->setHtml(previewShell()); });
    connect(m_previewHost, &WebView2Host::loadingChanged, this, [this](bool loading) {
        if (loading)
            return;
        // The initial about:blank and the real preview shell both finish here.
        // Re-render on every completion so the shell load cannot be missed.
        m_previewReady = true;
        if (!m_editor->toPlainText().isEmpty())
            renderPreview();
    });
    connect(m_previewHost, &WebView2Host::errorOccurred, this,
            [this](const QString &message) {
                m_previewReady = false;
                m_previewHost->hide();
                m_previewPlaceholder->setText(
                    QStringLiteral("Markdown 预览不可用：%1").arg(message));
                m_previewPlaceholder->show();
            });
    connect(m_previewHost, &WebView2Host::newWindowRequested, this,
            [](const QUrl &url) { QDesktopServices::openUrl(url); });

    m_previewHost->initialize(QUrl(QStringLiteral("about:blank")));
}

void MarkdownTool::schedulePreview()
{
    if (m_editor->toPlainText().isEmpty() && !m_previewHost)
        return;
    m_previewTimer->start();
}

void MarkdownTool::renderPreview()
{
    const QString text = m_editor->toPlainText();
    if (text.isEmpty()) {
        if (m_previewHost) {
            m_previewHost->hide();
            m_previewPlaceholder->setText(QStringLiteral("开始输入以预览"));
            m_previewPlaceholder->show();
        }
        return;
    }

    ensurePreviewHost();
    if (!m_previewReady)
        return;

    m_previewHost->show();
    m_previewPlaceholder->hide();

    QJsonArray array;
    array.append(text);
    const QByteArray json = QJsonDocument(array).toJson(QJsonDocument::Compact);
    const QString literal = QString::fromUtf8(json.mid(1, json.size() - 2));
    m_previewHost->executeScript(
        QStringLiteral("window.renderMarkdown(%1);").arg(literal));
}

QString MarkdownTool::previewShell()
{
    if (!m_previewShell.isEmpty())
        return m_previewShell;

    const QString markdownIt = readResource(QStringLiteral(":/markdown/markdown-it.min.js"));
    const QString taskLists =
        readResource(QStringLiteral(":/markdown/markdown-it-task-lists.min.js"));
    const QString highlightJs = readResource(QStringLiteral(":/markdown/highlight.min.js"));
    const QString highlightCss =
        readResource(QStringLiteral(":/markdown/github-dark.min.css"));
    const QString previewCss = readResource(QStringLiteral(":/markdown/preview.css"));

    m_previewShell = QStringLiteral(
        "<!doctype html><html><head><meta charset=\"utf-8\"><style>");
    m_previewShell += highlightCss;
    m_previewShell += previewCss;
    m_previewShell += QStringLiteral(
        "</style></head><body><div id=\"content\"></div><script>");
    m_previewShell += escapeScript(markdownIt);
    m_previewShell += QLatin1Char('\n');
    m_previewShell += escapeScript(taskLists);
    m_previewShell += QLatin1Char('\n');
    m_previewShell += escapeScript(highlightJs);
    m_previewShell += QStringLiteral(
        "</script><script>\n"
        "try {\n"
        "  const md = window.markdownit({html:false, linkify:true, breaks:false});\n"
        "  if (window.markdownitTaskLists) md.use(window.markdownitTaskLists, {enabled:false});\n"
        "  md.renderer.rules.link_open = function(tokens, idx, options, env, self) {\n"
        "    tokens[idx].attrSet('target', '_blank');\n"
        "    tokens[idx].attrSet('rel', 'noreferrer');\n"
        "    return self.renderToken(tokens, idx, options);\n"
        "  };\n"
        "  const content = document.getElementById('content');\n"
        "  window.renderMarkdown = function(text) {\n"
        "    try {\n"
        "      const y = window.scrollY;\n"
        "      content.innerHTML = md.render(text || '');\n"
        "      content.querySelectorAll('pre code').forEach(function(el) {\n"
        "        if (window.hljs) hljs.highlightElement(el);\n"
        "      });\n"
        "      window.scrollTo(0, y);\n"
        "    } catch (e) {\n"
        "      window.__mdError = String(e);\n"
        "      document.title = 'MDRENDER:' + e;\n"
        "    }\n"
        "  };\n"
        "  window.renderMarkdown('');\n"
        "} catch (e) {\n"
        "  window.__mdError = String(e);\n"
        "  document.title = 'MDINIT:' + e;\n"
        "}\n"
        "</script></body></html>");
    return m_previewShell;
}

void MarkdownTool::updateTitle()
{
    QString name = displayName();
    if (m_dirty)
        name += QStringLiteral(" *");
    if (auto *page = ToolPage::of(this))
        page->setTitle(name);
}

void MarkdownTool::updateFooter()
{
    const QString path = m_path.isEmpty()
        ? QStringLiteral("未命名")
        : QDir::toNativeSeparators(m_path);
    const QString dirty = m_dirty ? QStringLiteral(" · 未保存") : QString();
    m_scaffold->setFooterText(
        QStringLiteral("%1 字符 · %2 行 · %3%4")
            .arg(m_editor->toPlainText().size())
            .arg(m_editor->blockCount())
            .arg(path, dirty));
}

void MarkdownTool::setDirty(bool dirty)
{
    m_dirty = dirty;
    updateTitle();
    updateFooter();
}

void MarkdownTool::newFile()
{
    if (!maybeSave())
        return;

    m_path.clear();
    m_loading = true;
    m_editor->clear();
    m_loading = false;
    m_editor->document()->setModified(false);
    if (m_previewHost) {
        m_previewHost->hide();
        m_previewPlaceholder->setText(QStringLiteral("开始输入以预览"));
        m_previewPlaceholder->show();
    }
    setDirty(false);
    updateTitle();
    m_editor->setFocus(Qt::OtherFocusReason);
}

void MarkdownTool::openDialog()
{
    if (!maybeSave())
        return;

    const QString path = FilePickerDialog::pickFile(
        this, QStringLiteral("打开 Markdown"),
        {QStringLiteral("*.md"), QStringLiteral("*.markdown"),
         QStringLiteral("*.mdown"), QStringLiteral("*.mkd")},
        initialDirectory());
    if (!path.isEmpty())
        openFile(path);
}

void MarkdownTool::openFile(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        QMessageBox::warning(this, QStringLiteral("打开 Markdown"),
                             QStringLiteral("文件不存在：%1").arg(path));
        return;
    }
    if (!maybeSave())
        return;

    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, QStringLiteral("打开 Markdown"), file.errorString());
        return;
    }

    QByteArray data = file.readAll();
    if (data.startsWith("\xEF\xBB\xBF"))
        data.remove(0, 3);
    QString text = QString::fromUtf8(data);
    if (text.contains(QChar::ReplacementCharacter)) {
        const QString local = QString::fromLocal8Bit(data);
        if (!local.contains(QChar::ReplacementCharacter))
            text = local;
    }

    m_path = info.absoluteFilePath();
    QSettings().setValue(QStringLiteral("markdown/lastDir"), info.absolutePath());

    m_loading = true;
    m_editor->setPlainText(text);
    m_loading = false;
    m_editor->document()->setModified(false);
    m_editor->moveCursor(QTextCursor::Start);
    setDirty(false);
    ensurePageHooks();
    updateTitle();
    updateFooter();
    schedulePreview();

    if (!m_readMode)
        m_editor->setFocus(Qt::OtherFocusReason);
}

bool MarkdownTool::save()
{
    if (m_path.isEmpty())
        return saveAs();

    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, QStringLiteral("保存 Markdown"), file.errorString());
        return false;
    }

    const QByteArray data = m_editor->toPlainText().toUtf8();
    if (file.write(data) != data.size() || !file.commit()) {
        QMessageBox::warning(this, QStringLiteral("保存 Markdown"), file.errorString());
        return false;
    }

    m_editor->document()->setModified(false);
    setDirty(false);
    return true;
}

bool MarkdownTool::saveAs()
{
    const QString previousPath = m_path;
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("另存为 Markdown"), initialDirectory(),
        QStringLiteral("Markdown 文件 (*.md *.markdown);;所有文件 (*.*)"));
    if (path.isEmpty())
        return false;
    if (QFileInfo(path).suffix().isEmpty())
        path += QStringLiteral(".md");

    m_path = QFileInfo(path).absoluteFilePath();
    QSettings().setValue(QStringLiteral("markdown/lastDir"),
                         QFileInfo(m_path).absolutePath());
    if (!save()) {
        m_path = previousPath;
        updateTitle();
        return false;
    }

    updateTitle();
    return true;
}

bool MarkdownTool::maybeSave()
{
    if (!m_dirty)
        return true;

    const QMessageBox::StandardButton result = QMessageBox::question(
        this, QStringLiteral("Markdown"),
        QStringLiteral("文件已修改，是否保存？"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (result == QMessageBox::Cancel)
        return false;
    if (result == QMessageBox::Discard)
        return true;
    return save();
}

void MarkdownTool::fadeTransition()
{
    if (!m_splitter || !isVisible() || !m_splitter->isVisible()
        || m_splitter->size().isEmpty()) {
        return;
    }

    QScreen *screen = m_splitter->screen();
    if (!screen)
        return;

    if (auto *overlay = static_cast<MarkdownTransitionOverlay *>(m_transition))
        overlay->stop();

    const QPoint global = m_splitter->mapToGlobal(QPoint(0, 0));
    const QPixmap snapshot = screen->grabWindow(
        0, global.x(), global.y(), m_splitter->width(), m_splitter->height());
    if (snapshot.isNull())
        return;

    if (!m_transition)
        m_transition = new MarkdownTransitionOverlay(this);
    if (auto *overlay = static_cast<MarkdownTransitionOverlay *>(m_transition))
        overlay->start(snapshot, QRect(global, m_splitter->size()));
}

void MarkdownTool::setReadMode(bool read)
{
    const bool wasRead = m_readMode;
    fadeTransition();
    m_readMode = read;
    if (m_readButton) {
        m_readButton->setToolTip(read ? QStringLiteral("切换到编辑模式")
                                      : QStringLiteral("切换到阅读模式"));
    }

    if (read) {
        if (!wasRead) {
            const QList<int> sizes = m_splitter->sizes();
            if (sizes.size() == 2 && sizes.value(0) > 0 && sizes.value(1) > 0)
                m_editSizes = sizes;
        }
        // Expand the preview before hiding the editor. This gives the native
        // WebView2 surface its final geometry before the splitter hole exists.
        if (m_splitter->width() > 0)
            m_splitter->setSizes({0, m_splitter->width()});
        m_editor->hide();
        if (!m_editor->toPlainText().isEmpty()) {
            ensurePreviewHost();
            schedulePreview();
        }
        m_previewPane->update();
        if (m_previewHost) {
            m_previewHost->raise();
            m_previewHost->update();
            m_previewHost->setFocus(Qt::OtherFocusReason);
        }
    } else {
        m_editor->show();
        const int total = qMax(1, m_splitter->width());
        const int savedSum = m_editSizes.size() == 2
            ? m_editSizes.value(0) + m_editSizes.value(1)
            : 0;
        if (savedSum > 0 && m_editSizes.value(0) < total) {
            const int editorWidth = qBound(
                1, qRound(qreal(m_editSizes.value(0)) * total / savedSum),
                qMax(1, total - 1));
            m_splitter->setSizes({editorWidth, qMax(0, total - editorWidth)});
        } else {
            m_splitter->setSizes({total / 2, total - total / 2});
        }
        m_previewPane->update();
        if (m_previewHost)
            m_previewHost->update();
        m_editor->setFocus(Qt::OtherFocusReason);
    }
}

QString MarkdownTool::initialDirectory() const
{
    QSettings settings;
    return settings
        .value(QStringLiteral("markdown/lastDir"),
               QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
        .toString();
}

QString MarkdownTool::displayName() const
{
    return m_path.isEmpty() ? QStringLiteral("未命名.md")
                            : QFileInfo(m_path).fileName();
}

QString MarkdownTool::readResource(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(file.readAll());
}

void MarkdownTool::dragEnterEvent(QDragEnterEvent *event)
{
    if (!markdownFromMime(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        return;
    }
    QWidget::dragEnterEvent(event);
}

void MarkdownTool::dropEvent(QDropEvent *event)
{
    const QString path = markdownFromMime(event->mimeData());
    if (!path.isEmpty()) {
        event->acceptProposedAction();
        openFile(path);
        return;
    }
    QWidget::dropEvent(event);
}

ToolInfo makeMarkdownTool()
{
    ToolInfo info;
    info.id = QStringLiteral("markdown");
    info.name = QStringLiteral("Markdown 文档");
    info.description = QStringLiteral("Markdown 编辑与实时预览，支持代码高亮");
    info.category = QStringLiteral("文本");
    info.badge = QStringLiteral("MD");
    info.icon = QStringLiteral("markdown");
    info.scrollable = false;
    info.create = [](QWidget *parent) -> QWidget * { return new MarkdownTool(parent); };
    return info;
}
