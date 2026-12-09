#include "tools/PdfTool.h"

#include "core/ToolRegistry.h"
#include "ui/FilePickerDialog.h"
#include "ui/IconFactory.h"
#include "ui/SvgButton.h"
#include "ui/ToolPage.h"
#include "ui/ToolScaffold.h"
#include "ui/UiKit.h"
#include "ui/WebView2Host.h"
#include "ui/WorkspaceView.h"

#include <QColor>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace {

bool g_initialPdfOpened = false;

QString initialDirectory()
{
    QSettings settings;
    return settings
        .value(QStringLiteral("pdf/lastDir"),
               QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
        .toString();
}

QString pdfFromMime(const QMimeData *mime)
{
    if (!mime || !mime->hasUrls())
        return QString();
    for (const QUrl &url : mime->urls()) {
        if (!url.isLocalFile())
            continue;
        const QString path = url.toLocalFile();
        if (path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
            return path;
    }
    return QString();
}

} // namespace

PdfTool::PdfTool(QWidget *parent)
    : QWidget(parent)
{
    setAcceptDrops(true);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_scaffold = new ToolScaffold(this);
    layout->addWidget(m_scaffold);

    auto *bar = m_scaffold->toolbar();
    bar->setContentsMargins(8, 0, 8, 0);
    bar->setSpacing(2);

    auto *open = UiKit::iconButton(QStringLiteral("folder-open"),
                                   QStringLiteral("打开 PDF 文件"), m_scaffold, 32, 16);
    auto *reload = UiKit::iconButton(QStringLiteral("refresh"), QStringLiteral("刷新"),
                                     m_scaffold, 32, 16);
    bar->addWidget(open);
    bar->addWidget(reload);
    bar->addStretch(1);

    auto *hint = new QLabel(QStringLiteral("WebView2 / PDFium · GPU 加速"), m_scaffold);
    hint->setObjectName(QStringLiteral("SettingsNote"));
    bar->addWidget(hint);

    auto *empty = new QWidget(this);
    auto *emptyLayout = new QVBoxLayout(empty);
    emptyLayout->setContentsMargins(32, 32, 32, 32);
    emptyLayout->setSpacing(12);
    emptyLayout->addStretch(1);

    auto *icon = new QLabel(empty);
    icon->setAlignment(Qt::AlignCenter);
    icon->setPixmap(IconFactory::pixmap(QStringLiteral("pdf"),
                                        QColor(QStringLiteral("#8AB4F8")), 56,
                                        devicePixelRatioF()));
    emptyLayout->addWidget(icon);

    auto *title = new QLabel(QStringLiteral("PDF 预览"), empty);
    title->setObjectName(QStringLiteral("PdfEmptyTitle"));
    title->setAlignment(Qt::AlignCenter);
    emptyLayout->addWidget(title);

    auto *description = new QLabel(
        QStringLiteral("打开本地 PDF 文件，使用 Chromium PDFium 渲染。\n"
                       "支持滚动、缩放、查找、页码跳转、打印和文本选择。"),
        empty);
    description->setObjectName(QStringLiteral("PdfEmptyHint"));
    description->setAlignment(Qt::AlignCenter);
    description->setWordWrap(true);
    emptyLayout->addWidget(description);

    m_emptyOpen = new QPushButton(QStringLiteral("选择 PDF 文件"), empty);
    m_emptyOpen->setObjectName(QStringLiteral("Primary"));
    m_emptyOpen->setCursor(Qt::PointingHandCursor);
    m_emptyOpen->setMinimumWidth(150);
    m_emptyOpen->setFixedHeight(34);
    emptyLayout->addWidget(m_emptyOpen, 0, Qt::AlignHCenter);
    emptyLayout->addStretch(2);

    m_stack = new QStackedWidget(this);
    m_stack->addWidget(empty);
    m_scaffold->content()->addWidget(m_stack, 1);

    connect(open, &SvgButton::clicked, this, &PdfTool::chooseFile);
    connect(m_emptyOpen, &QPushButton::clicked, this, &PdfTool::chooseFile);
    connect(reload, &SvgButton::clicked, this, [this] {
        if (m_view)
            m_view->reload();
    });

    setStatus(QStringLiteral("打开 PDF 文件开始预览"));

    const QString initialPath = qEnvironmentVariable("MYTOOL_PDF_OPEN");
    if (!initialPath.isEmpty() && !g_initialPdfOpened) {
        g_initialPdfOpened = true;
        QTimer::singleShot(0, this,
                           [this, initialPath] { openPdf(initialPath); });
    }
}

void PdfTool::chooseFile()
{
    const QString path = FilePickerDialog::pickFile(
        this, QStringLiteral("选择 PDF 文件"), {QStringLiteral("*.pdf")},
        initialDirectory());
    if (!path.isEmpty())
        openPdfInNewTabIfNeeded(path);
}

void PdfTool::openPdfInNewTabIfNeeded(const QString &path)
{
    if (!m_view) {
        openPdf(path);
        return;
    }

    if (auto *workspace = findWorkspace()) {
        workspace->openToolNewTab(QStringLiteral("pdf"), [path](QWidget *view) {
            if (auto *pdf = qobject_cast<PdfTool *>(view))
                pdf->openPdf(path);
        });
        return;
    }
    openPdf(path);
}

WorkspaceView *PdfTool::findWorkspace() const
{
    for (QWidget *widget = parentWidget(); widget; widget = widget->parentWidget()) {
        if (auto *workspace = qobject_cast<WorkspaceView *>(widget))
            return workspace;
    }
    return nullptr;
}

void PdfTool::openPdf(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        setStatus(QStringLiteral("文件不存在：%1").arg(path));
        return;
    }

    QSettings().setValue(QStringLiteral("pdf/lastDir"), info.absolutePath());
    if (auto *page = ToolPage::of(this))
        page->setTitle(info.fileName());

    setStatus(QStringLiteral("正在加载 %1…").arg(info.fileName()));
    ensureViewer(QUrl::fromLocalFile(info.absoluteFilePath()));
}

void PdfTool::ensureViewer(const QUrl &url)
{
    if (!m_view) {
        m_view = new WebView2Host(m_stack);
        // Let Chromium's PDF viewer handle Ctrl+F, zoom and page navigation.
        m_view->setInterceptShortcuts(false);

        connect(m_view, &WebView2Host::ready, this,
                [this] { setStatus(QStringLiteral("PDF 查看器已就绪")); });
        connect(m_view, &WebView2Host::loadingChanged, this, [this](bool loading) {
            setStatus(loading ? QStringLiteral("正在加载 PDF…")
                              : QStringLiteral("PDF 已加载"));
        });
        connect(m_view, &WebView2Host::urlChanged, this, [this](const QUrl &url) {
            if (!url.isLocalFile())
                return;
            const QFileInfo info(url.toLocalFile());
            if (!info.isFile()
                || info.suffix().compare(QStringLiteral("pdf"),
                                         Qt::CaseInsensitive)
                    != 0) {
                return;
            }
            if (auto *page = ToolPage::of(this))
                page->setTitle(info.fileName());
        });
        connect(m_view, &WebView2Host::errorOccurred, this,
                [this](const QString &message) {
                    setStatus(QStringLiteral("PDF 加载失败：%1").arg(message));
                });
        connect(m_view, &WebView2Host::newWindowRequested, this,
                [this](const QUrl &target) {
                    if (m_view)
                        m_view->navigate(target);
                });

        m_stack->addWidget(m_view);
        m_stack->setCurrentWidget(m_view);
        m_view->show();
        m_view->initialize(url);
        return;
    }

    m_stack->setCurrentWidget(m_view);
    m_view->navigate(url);
}

void PdfTool::setStatus(const QString &status)
{
    m_scaffold->setFooterText(status);
}

void PdfTool::dragEnterEvent(QDragEnterEvent *event)
{
    if (!pdfFromMime(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        return;
    }
    QWidget::dragEnterEvent(event);
}

void PdfTool::dropEvent(QDropEvent *event)
{
    const QString path = pdfFromMime(event->mimeData());
    if (!path.isEmpty()) {
        event->acceptProposedAction();
        openPdfInNewTabIfNeeded(path);
        return;
    }
    QWidget::dropEvent(event);
}

ToolInfo makePdfTool()
{
    ToolInfo info;
    info.id = QStringLiteral("pdf");
    info.name = QStringLiteral("PDF 预览");
    info.description = QStringLiteral("本地 PDF 快速预览，GPU 加速滚动与缩放");
    info.category = QStringLiteral("文件");
    info.badge = QStringLiteral("PDF");
    info.icon = QStringLiteral("pdf");
    info.scrollable = false;
    info.create = [](QWidget *parent) -> QWidget * { return new PdfTool(parent); };
    return info;
}
