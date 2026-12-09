#include "tools/PdfTool.h"

#include "core/PdfHistory.h"
#include "core/ToolRegistry.h"
#include "tools/FileExplorerTool.h"
#include "ui/FilePickerDialog.h"
#include "ui/IconFactory.h"
#include "ui/SvgButton.h"
#include "ui/ToolPage.h"
#include "ui/ToolScaffold.h"
#include "ui/UiKit.h"
#include "ui/WebView2Host.h"
#include "ui/WorkspaceView.h"

#include <QColor>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSignalBlocker>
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

    m_search = new QLineEdit(m_scaffold);
    m_search->setObjectName(QStringLiteral("PdfSearch"));
    m_search->setPlaceholderText(QStringLiteral("搜索最近打开的 PDF…"));
    m_search->setClearButtonEnabled(true);
    m_search->setFixedHeight(28);
    m_search->setMinimumWidth(190);
    m_search->setMaximumWidth(300);
    m_search->addAction(IconFactory::icon(QStringLiteral("search"),
                                         QColor(QStringLiteral("#6F7975")), 14),
                        QLineEdit::LeadingPosition);
    m_search->installEventFilter(this);
    bar->addWidget(m_search);
    bar->addStretch(1);

    auto *hint = new QLabel(QStringLiteral("WebView2 / PDFium · GPU 加速"), m_scaffold);
    hint->setObjectName(QStringLiteral("SettingsNote"));
    bar->addWidget(hint);

    m_searchPopup = new QFrame(this, Qt::Popup | Qt::FramelessWindowHint
                                         | Qt::NoDropShadowWindowHint);
    m_searchPopup->setObjectName(QStringLiteral("PdfSearchPopup"));
    m_searchPopup->setAttribute(Qt::WA_StyledBackground, true);
    m_searchPopup->setAttribute(Qt::WA_OpaquePaintEvent, true);
    m_searchPopup->setAutoFillBackground(true);
    m_searchPopup->setFocusPolicy(Qt::NoFocus);
    auto *searchPopupLayout = new QVBoxLayout(m_searchPopup);
    searchPopupLayout->setContentsMargins(6, 6, 6, 6);
    searchPopupLayout->setSpacing(4);

    auto *searchTitle = new QLabel(QStringLiteral("最近打开"), m_searchPopup);
    searchTitle->setObjectName(QStringLiteral("PdfSearchTitle"));
    searchPopupLayout->addWidget(searchTitle);

    m_searchList = new QListWidget(m_searchPopup);
    m_searchList->setObjectName(QStringLiteral("PdfSearchList"));
    m_searchList->setFocusPolicy(Qt::NoFocus);
    m_searchList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_searchList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_searchList->setContextMenuPolicy(Qt::CustomContextMenu);
    m_searchList->setMaximumHeight(300);
    searchPopupLayout->addWidget(m_searchList);

    auto *searchHint = new QLabel(
        QStringLiteral("单击在新标签页打开 · 右键选择打开方式"), m_searchPopup);
    searchHint->setObjectName(QStringLiteral("PdfSearchHint"));
    searchPopupLayout->addWidget(searchHint);
    m_searchPopup->hide();

    connect(m_search, &QLineEdit::textChanged, this, [this] {
        if (m_search->hasFocus())
            showRecentPdfPopup();
    });
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        if (!m_searchList || !m_searchList->currentItem())
            return;
        const QString path =
            m_searchList->currentItem()->data(Qt::UserRole).toString();
        if (!path.isEmpty())
            activateRecentPdf(path, 1);
    });
    connect(m_searchList, &QListWidget::itemClicked, this,
            [this](QListWidgetItem *item) {
                const QString path = item ? item->data(Qt::UserRole).toString() : QString();
                if (!path.isEmpty())
                    activateRecentPdf(path, 1);
            });
    connect(m_searchList, &QListWidget::customContextMenuRequested, this,
            &PdfTool::showRecentPdfContextMenu);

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

bool PdfTool::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_search) {
        if (event->type() == QEvent::MouseButtonPress
            && m_searchPopup && !m_searchPopup->isVisible()) {
            QTimer::singleShot(0, this, &PdfTool::showRecentPdfPopup);
        } else if (event->type() == QEvent::KeyPress) {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            if (keyEvent->key() == Qt::Key_Escape && m_searchPopup)
                m_searchPopup->hide();
        }
    }
    return QWidget::eventFilter(watched, event);
}

void PdfTool::refreshRecentPdfPopup()
{
    if (!m_searchList)
        return;

    m_searchList->clear();
    const QString query = m_search ? m_search->text().trimmed() : QString();
    const int maxShown = query.isEmpty() ? 12 : 100;
    int shown = 0;

    const auto addItem = [this](const QString &path) {
        const QFileInfo info(path);
        auto *item = new QListWidgetItem(m_searchList);
        item->setData(Qt::UserRole, path);
        item->setSizeHint(QSize(0, 46));
        item->setToolTip(QDir::toNativeSeparators(path));

        auto *row = new QWidget;
        row->setObjectName(QStringLiteral("PdfSearchRow"));
        row->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        auto *layout = new QVBoxLayout(row);
        layout->setContentsMargins(9, 5, 9, 5);
        layout->setSpacing(1);
        auto *name = new QLabel(info.fileName(), row);
        name->setObjectName(QStringLiteral("PdfSearchName"));
        auto *dir = new QLabel(QDir::toNativeSeparators(info.absolutePath()), row);
        dir->setObjectName(QStringLiteral("PdfSearchPath"));
        dir->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        dir->setToolTip(QDir::toNativeSeparators(info.absolutePath()));
        layout->addWidget(name);
        layout->addWidget(dir);
        m_searchList->setItemWidget(item, row);
    };

    for (const QString &path : PdfHistory::files()) {
        if (shown >= maxShown)
            break;
        const QString fileName = QFileInfo(path).fileName();
        if (!query.isEmpty()
            && !path.contains(query, Qt::CaseInsensitive)
            && !fileName.contains(query, Qt::CaseInsensitive)) {
            continue;
        }
        addItem(path);
        ++shown;
    }

    if (shown == 0) {
        auto *empty = new QListWidgetItem(
            query.isEmpty() ? QStringLiteral("暂无最近打开记录")
                            : QStringLiteral("没有匹配的最近文件"));
        empty->setFlags(Qt::NoItemFlags);
        empty->setSizeHint(QSize(0, 36));
        m_searchList->addItem(empty);
    }
    m_searchList->setCurrentRow(0);
}

void PdfTool::showRecentPdfPopup()
{
    if (!m_searchPopup || !m_search)
        return;

    refreshRecentPdfPopup();
    const int rows = qMax(1, qMin(8, m_searchList->count()));
    m_searchList->setFixedHeight(qMin(300, rows * 46 + 2));
    m_searchPopup->setFixedWidth(qMax(420, m_search->width()));
    m_searchPopup->adjustSize();

    QPoint position = m_search->mapToGlobal(QPoint(0, m_search->height() + 4));
    if (QScreen *screen = m_search->screen()) {
        const QRect available = screen->availableGeometry();
        if (position.x() + m_searchPopup->width() > available.right() + 1)
            position.setX(available.right() - m_searchPopup->width() + 1);
        if (position.y() + m_searchPopup->height() > available.bottom() + 1) {
            position.setY(
                m_search->mapToGlobal(QPoint(0, -m_searchPopup->height() - 4)).y());
        }
    }
    m_searchPopup->move(position);
    m_searchPopup->show();
    if (!m_search->hasFocus())
        m_search->setFocus(Qt::OtherFocusReason);
}

void PdfTool::activateRecentPdf(const QString &path, int mode)
{
    if (path.isEmpty())
        return;

    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        QMessageBox::warning(
            this, QStringLiteral("文件不存在"),
            QStringLiteral("文件已经不存在：\n%1\n\n已从最近打开记录中移除。")
                .arg(QDir::toNativeSeparators(path)));
        PdfHistory::remove(path);
        refreshRecentPdfPopup();
        return;
    }

    if (m_searchPopup)
        m_searchPopup->hide();
    if (m_search) {
        const QSignalBlocker blocker(m_search);
        m_search->clear();
    }

    if (mode == 2) {
        const QString directory = info.absolutePath();
        if (auto *workspace = findWorkspace()) {
            workspace->openToolNewTab(
                QStringLiteral("explorer"), [path](QWidget *view) {
                    if (auto *explorer = qobject_cast<FileExplorerTool *>(view))
                        explorer->setInitialFile(path);
                });
        } else {
            QDesktopServices::openUrl(QUrl::fromLocalFile(directory));
        }
        return;
    }

    if (mode == 1) {
        if (auto *workspace = findWorkspace()) {
            workspace->openToolNewTab(QStringLiteral("pdf"), [path](QWidget *view) {
                if (auto *pdf = qobject_cast<PdfTool *>(view))
                    pdf->openPdf(path);
            });
            return;
        }
    }
    openPdf(path);
}

void PdfTool::showRecentPdfContextMenu(const QPoint &pos)
{
    if (!m_searchList || !m_searchPopup)
        return;
    QListWidgetItem *item = m_searchList->itemAt(pos);
    if (!item)
        return;
    const QString path = item->data(Qt::UserRole).toString();
    if (path.isEmpty())
        return;

    const QPoint global = m_searchList->viewport()->mapToGlobal(pos);
    m_searchPopup->hide();

    QMenu menu(this);
    QAction *currentAction = menu.addAction(QStringLiteral("在当前标签页打开"));
    QAction *newTabAction = menu.addAction(QStringLiteral("在新标签页打开"));
    menu.addAction(QStringLiteral("在文件资源管理器中打开"));
    menu.addSeparator();
    QAction *removeAction = menu.addAction(QStringLiteral("从最近记录中移除"));
    QAction *chosen = menu.exec(global);
    if (!chosen)
        return;
    if (chosen == removeAction) {
        PdfHistory::remove(path);
        refreshRecentPdfPopup();
        return;
    }
    activateRecentPdf(path, chosen == currentAction ? 0
                          : chosen == newTabAction ? 1
                                                   : 2);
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

    PdfHistory::add(info.absoluteFilePath());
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
        // External drops are handled by PdfTool so a second PDF opens in a new
        // tab instead of navigating this viewer in place.
        m_view->setAllowExternalDrop(false);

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
