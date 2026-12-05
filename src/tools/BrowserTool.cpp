#include "tools/BrowserTool.h"

#include "core/ToolRegistry.h"
#include "ui/BookmarkBar.h"
#include "ui/DownloadsPanel.h"
#include "ui/IconFactory.h"
#include "ui/SvgButton.h"
#include "ui/ToolScaffold.h"
#include "ui/UiKit.h"
#include "ui/WebView2Host.h"

#include <QAction>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QScreen>
#include <QSet>
#include <QSettings>
#include <QShortcut>
#include <QStandardPaths>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>
#include <QVariantList>
#include <QVariantMap>

#include <QAbstractItemView>

#include <functional>
#include <optional>

namespace {

QString bookmarkUrlKey(const QUrl &url)
{
    QUrl normalized = url.adjusted(QUrl::NormalizePathSegments);
    normalized.setFragment(QString());
    return normalized.toString(QUrl::FullyEncoded);
}

int countUrlNodes(const QVector<BookmarkNode> &nodes)
{
    int count = 0;
    for (const BookmarkNode &node : nodes) {
        if (node.type == BookmarkNode::Type::Url)
            ++count;
        else
            count += countUrlNodes(node.children);
    }
    return count;
}

QVariantList bookmarkNodesToVariant(const QVector<BookmarkNode> &nodes)
{
    QVariantList list;
    for (const BookmarkNode &node : nodes) {
        QVariantMap map;
        map.insert(QStringLiteral("type"),
                   node.type == BookmarkNode::Type::Folder ? QStringLiteral("folder")
                                                           : QStringLiteral("url"));
        map.insert(QStringLiteral("name"), node.name);
        if (node.type == BookmarkNode::Type::Folder)
            map.insert(QStringLiteral("children"), bookmarkNodesToVariant(node.children));
        else
            map.insert(QStringLiteral("url"), node.url.toString());
        list.append(map);
    }
    return list;
}

QVector<BookmarkNode> bookmarkNodesFromVariant(const QVariantList &list)
{
    QVector<BookmarkNode> nodes;
    for (const QVariant &value : list) {
        const QVariantMap map = value.toMap();
        const QString type = map.value(QStringLiteral("type")).toString();
        const bool folder = type == QStringLiteral("folder")
            || (type.isEmpty() && map.contains(QStringLiteral("children")));
        BookmarkNode node;
        node.name = map.value(QStringLiteral("name")).toString().trimmed();
        if (folder) {
            node.type = BookmarkNode::Type::Folder;
            node.children = bookmarkNodesFromVariant(
                map.value(QStringLiteral("children")).toList());
            if (node.name.isEmpty())
                node.name = QStringLiteral("未命名文件夹");
            nodes.append(node);
        } else {
            const QUrl url(map.value(QStringLiteral("url")).toString());
            if (!url.isValid() || url.isEmpty())
                continue;
            node.type = BookmarkNode::Type::Url;
            node.url = url;
            if (node.name.isEmpty())
                node.name = url.host().isEmpty() ? url.toString() : url.host();
            nodes.append(node);
        }
    }
    return nodes;
}

void centerFormDialog(QDialog *dialog, QWidget *parent)
{
    if (!dialog || !parent)
        return;
    dialog->adjustSize();
    QWidget *window = parent->window();
    const QPoint center = window->mapToGlobal(
        QPoint((window->width() - dialog->width()) / 2,
               (window->height() - dialog->height()) / 2));
    dialog->move(center);
}

void applyBookmarkTreePalette(QTreeWidget *tree)
{
    if (!tree)
        return;
    QPalette palette = tree->palette();
    palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#3a3d3f")));
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#f2f5f4")));
    tree->setPalette(palette);
}

} // namespace

BrowserTool::BrowserTool(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_browserBar = createBrowserBar();
    layout->addWidget(m_browserBar);

    m_scaffold = new ToolScaffold(this);
    m_scaffold->setToolbarVisible(false);
    layout->addWidget(m_scaffold);
    if (auto *contentLayout = qobject_cast<QVBoxLayout *>(m_scaffold->content()->layout())) {
        contentLayout->setContentsMargins(0, 0, 0, 0);
        contentLayout->setSpacing(0);
    }

    m_findBar = new QWidget(this);
    m_findBar->setObjectName(QStringLiteral("FindBar"));
    m_findBar->setFixedHeight(34);
    auto *findLayout = new QHBoxLayout(m_findBar);
    findLayout->setContentsMargins(0, 4, 0, 4);
    findLayout->setSpacing(6);

    m_findEdit = new QLineEdit(m_findBar);
    m_findEdit->setObjectName(QStringLiteral("FindEdit"));
    m_findEdit->setPlaceholderText(QStringLiteral("页面内查找"));
    findLayout->addWidget(m_findEdit, 1);

    auto *previous = UiKit::iconButton(QStringLiteral("arrow-up"),
                                       QStringLiteral("上一个"), this, 24, 13);
    auto *next = UiKit::iconButton(QStringLiteral("arrow-down"),
                                   QStringLiteral("下一个"), this, 24, 13);
    auto *closeFind = UiKit::iconButton(QStringLiteral("close"),
                                        QStringLiteral("关闭查找"), this, 24, 13);
    findLayout->addWidget(previous);
    findLayout->addWidget(next);
    findLayout->addWidget(closeFind);

    connect(m_findEdit, &QLineEdit::returnPressed, this, [this] { findNext(true); });
    connect(previous, &SvgButton::clicked, this, [this] { findNext(false); });
    connect(next, &SvgButton::clicked, this, [this] { findNext(true); });
    connect(closeFind, &SvgButton::clicked, this, &BrowserTool::hideFindBar);
    m_findBar->hide();
    m_scaffold->content()->addWidget(m_findBar);

    m_bookmarksBar = new BookmarkBar(this);
    m_scaffold->content()->addWidget(m_bookmarksBar);
    qRegisterMetaType<QVector<int>>("QVector<int>");
    connect(m_bookmarksBar, &BookmarkBar::openRequested, this, &BrowserTool::openBookmark);
    connect(m_bookmarksBar, &BookmarkBar::editRequested, this,
            &BrowserTool::editBookmarkNode);
    connect(m_bookmarksBar, &BookmarkBar::removeRequested, this,
            &BrowserTool::removeBookmarkNode);
    connect(m_bookmarksBar, &BookmarkBar::newFolderRequested, this,
            &BrowserTool::createBookmarkFolder);

    loadBookmarks();

    m_view = new WebView2Host(this);
    m_scaffold->content()->addWidget(m_view, 1);

    m_downloadsPanel = new DownloadsPanel(this);
    m_downloadRefreshTimer = new QTimer(this);
    m_downloadRefreshTimer->setSingleShot(true);
    m_downloadRefreshTimer->setInterval(200);
    connect(m_downloadRefreshTimer, &QTimer::timeout, this, &BrowserTool::refreshDownloadsPanel);
    connect(m_downloadButton, &SvgButton::clicked, this, &BrowserTool::toggleDownloadsPanel);
    connect(m_downloadsPanel, &DownloadsPanel::cancelRequested, this, [this](int id) {
        m_view->cancelDownload(id);
    });
    connect(m_downloadsPanel, &DownloadsPanel::openRequested, this, [this](int id) {
        const DownloadItem *item = findDownload(id);
        if (!item || item->filePath.isEmpty())
            return;
        const QString path = item->filePath;
        m_downloadsPanel->hide();
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });
    connect(m_downloadsPanel, &DownloadsPanel::folderRequested, this, [this](int id) {
        const DownloadItem *item = findDownload(id);
        if (!item)
            return;
        const QString folder = item->filePath.isEmpty()
            ? QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)
            : QFileInfo(item->filePath).absolutePath();
        m_downloadsPanel->hide();
        QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    });
    connect(m_downloadsPanel, &DownloadsPanel::clearRequested, this, [this] {
        for (int i = m_downloads.size() - 1; i >= 0; --i) {
            if (m_downloads.at(i).state != DownloadItem::State::Downloading)
                m_downloads.removeAt(i);
        }
        m_downloadNotice.clear();
        refreshDownloadsPanel();
        saveDownloadHistory();
        updateFooter();
    });
    connect(m_downloadsPanel, &DownloadsPanel::openDownloadsFolderRequested, this, [this] {
        const QString folder =
            QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        m_downloadsPanel->hide();
        QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    });

    connect(m_view, &WebView2Host::ready, this, [this] {
        m_scaffold->setFooterText(QStringLiteral("WebView2 已就绪"));
        refreshBookmarkButton();
        m_address->setFocus();
    });
    connect(m_view, &WebView2Host::urlChanged, this, [this](const QUrl &url) {
        if (!m_address->hasFocus())
            m_address->setText(url.toString());
        refreshBookmarkButton();
        updateFooter();
    });
    connect(m_view, &WebView2Host::titleChanged, this, [this](const QString &) {
        updateFooter();
    });
    connect(m_view, &WebView2Host::loadingChanged, this, [this](bool) {
        updateFooter();
    });
    connect(m_view, &WebView2Host::errorOccurred, this, [this](const QString &message) {
        m_scaffold->setFooterText(message);
    });
    connect(m_view, &WebView2Host::newWindowRequested, this, [this](const QUrl &url) {
        m_view->navigate(url);
    });
    connect(m_view, &WebView2Host::findRequested, this, &BrowserTool::showFindBar);
    connect(m_view, &WebView2Host::bookmarkRequested, this,
            &BrowserTool::addCurrentBookmark);
    connect(m_view, &WebView2Host::zoomChanged, this, &BrowserTool::updateZoomLabel);
    connect(m_view, &WebView2Host::downloadStarted, this, &BrowserTool::onDownloadStarted);
    connect(m_view, &WebView2Host::downloadProgress, this, &BrowserTool::onDownloadProgress);
    connect(m_view, &WebView2Host::downloadFinished, this, &BrowserTool::onDownloadFinished);
    updateZoomLabel(m_view->zoomFactor());
    refreshBookmarkButton();

    auto *findShortcut = new QShortcut(QKeySequence::Find, this);
    connect(findShortcut, &QShortcut::activated, this, &BrowserTool::showFindBar);

    auto *zoomInShortcut = new QShortcut(QKeySequence::ZoomIn, this);
    connect(zoomInShortcut, &QShortcut::activated, this, [this] { m_view->zoomIn(); });
    auto *zoomOutShortcut = new QShortcut(QKeySequence::ZoomOut, this);
    connect(zoomOutShortcut, &QShortcut::activated, this, [this] { m_view->zoomOut(); });
    auto *zoomResetShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+0")), this);
    connect(zoomResetShortcut, &QShortcut::activated, this, [this] { m_view->resetZoom(); });
    auto *downloadsShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+J")), this);
    connect(downloadsShortcut, &QShortcut::activated, this, &BrowserTool::toggleDownloadsPanel);
    auto *bookmarkShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+D")), this);
    connect(bookmarkShortcut, &QShortcut::activated, this, &BrowserTool::addCurrentBookmark);
    auto *bookmarkManagerShortcut = new QShortcut(
        QKeySequence(QStringLiteral("Ctrl+Shift+O")), this);
    connect(bookmarkManagerShortcut, &QShortcut::activated, this,
            &BrowserTool::showBookmarkManager);

    loadDownloadHistory();
    refreshDownloadsPanel();

    QString startUrl = qEnvironmentVariable("MYTOOL_BROWSER_URL");
    if (startUrl.isEmpty())
        startUrl = QStringLiteral("https://www.bing.com");
    m_address->setText(startUrl);
    m_view->initialize(QUrl(startUrl));
    m_scaffold->setFooterText(QStringLiteral("正在初始化 WebView2…"));
}

QWidget *BrowserTool::createBrowserBar()
{
    auto *bar = new QWidget(this);
    bar->setObjectName(QStringLiteral("BrowserBar"));
    bar->setFixedHeight(52);

    auto *layout = new QHBoxLayout(bar);
    layout->setContentsMargins(10, 8, 10, 8);
    layout->setSpacing(2);

    auto *back = UiKit::iconButton(QStringLiteral("arrow-left"), QStringLiteral("后退"),
                                    bar, 32, 16);
    auto *forward = UiKit::iconButton(QStringLiteral("arrow-right"), QStringLiteral("前进"),
                                       bar, 32, 16);
    auto *reload = UiKit::iconButton(QStringLiteral("refresh"), QStringLiteral("刷新"),
                                      bar, 32, 16);
    auto *home = UiKit::iconButton(QStringLiteral("home"), QStringLiteral("主页"),
                                    bar, 32, 16);
    layout->addWidget(back);
    layout->addWidget(forward);
    layout->addWidget(reload);
    layout->addWidget(home);
    layout->addSpacing(8);

    m_address = new QLineEdit(bar);
    m_address->setObjectName(QStringLiteral("BrowserAddress"));
    m_address->setPlaceholderText(QStringLiteral("搜索或输入网址"));
    m_address->setClearButtonEnabled(false);
    m_address->setFixedHeight(34);
    m_address->addAction(IconFactory::icon(QStringLiteral("search"),
                                            QColor(QStringLiteral("#8f9a95")), 14),
                         QLineEdit::LeadingPosition);
    QAction *clearAddressAction = nullptr;
    m_bookmarkAction = m_address->addAction(
        IconFactory::icon(QStringLiteral("star"),
                          QColor(QStringLiteral("#8f9a95")), 16),
        QLineEdit::TrailingPosition);
    m_bookmarkAction->setToolTip(QStringLiteral("收藏当前页 (Ctrl+D)"));
    clearAddressAction = m_address->addAction(
        IconFactory::icon(QStringLiteral("close"),
                          QColor(QStringLiteral("#8f9a95")), 13),
        QLineEdit::TrailingPosition);
    clearAddressAction->setToolTip(QStringLiteral("清除"));
    clearAddressAction->setVisible(false);
    layout->addWidget(m_address, 1);
    layout->addSpacing(8);

    m_bookmarksButton = UiKit::iconButton(QStringLiteral("favorites"),
                                           QStringLiteral("收藏夹 (Ctrl+Shift+O)"),
                                           bar, 32, 18);
    m_downloadButton = UiKit::iconButton(QStringLiteral("download"),
                                          QStringLiteral("下载 (Ctrl+J)"),
                                          bar, 32, 16);
    auto *more = UiKit::iconButton(QStringLiteral("more"), QStringLiteral("更多"),
                                    bar, 32, 16);
    layout->addWidget(m_bookmarksButton);
    layout->addWidget(m_downloadButton);
    layout->addWidget(more);

    connect(back, &SvgButton::clicked, this, &BrowserTool::goBack);
    connect(forward, &SvgButton::clicked, this, &BrowserTool::goForward);
    connect(reload, &SvgButton::clicked, this, &BrowserTool::reloadPage);
    connect(home, &SvgButton::clicked, this, &BrowserTool::goHome);
    connect(m_address, &QLineEdit::returnPressed, this, &BrowserTool::navigate);
    connect(clearAddressAction, &QAction::triggered, m_address, &QLineEdit::clear);
    connect(m_address, &QLineEdit::textChanged, this,
            [clearAddressAction](const QString &text) {
                clearAddressAction->setVisible(!text.isEmpty());
            });
    connect(m_bookmarkAction, &QAction::triggered, this, &BrowserTool::addCurrentBookmark);
    connect(m_bookmarksButton, &SvgButton::clicked, this,
            &BrowserTool::showBookmarkManager);

    auto *menu = new QMenu(bar);
    QAction *findAction = menu->addAction(QStringLiteral("页面内查找"));
    QAction *bookmarkAction = menu->addAction(QStringLiteral("收藏当前页"));
    QAction *favoritesAction = menu->addAction(QStringLiteral("收藏夹管理"));
    QAction *downloadsAction = menu->addAction(QStringLiteral("下载"));
    menu->addSeparator();
    QAction *zoomInAction = menu->addAction(QStringLiteral("放大"));
    QAction *zoomOutAction = menu->addAction(QStringLiteral("缩小"));
    m_zoomResetAction = menu->addAction(QStringLiteral("重置缩放（当前 100%）"));
    menu->addSeparator();
    QAction *reloadAction = menu->addAction(QStringLiteral("刷新"));
    QAction *homeAction = menu->addAction(QStringLiteral("主页"));

    connect(findAction, &QAction::triggered, this, &BrowserTool::showFindBar);
    connect(bookmarkAction, &QAction::triggered, this, &BrowserTool::addCurrentBookmark);
    connect(favoritesAction, &QAction::triggered, this, &BrowserTool::showBookmarkManager);
    connect(downloadsAction, &QAction::triggered, this,
            &BrowserTool::toggleDownloadsPanel);
    connect(zoomInAction, &QAction::triggered, this, [this] { m_view->zoomIn(); });
    connect(zoomOutAction, &QAction::triggered, this, [this] { m_view->zoomOut(); });
    connect(m_zoomResetAction, &QAction::triggered, this, [this] { m_view->resetZoom(); });
    connect(reloadAction, &QAction::triggered, this, &BrowserTool::reloadPage);
    connect(homeAction, &QAction::triggered, this, &BrowserTool::goHome);
    connect(more, &SvgButton::clicked, this, [more, menu] {
        const int x = qMax(0, more->width() - menu->sizeHint().width());
        menu->popup(more->mapToGlobal(QPoint(x, more->height() + 4)));
    });

    return bar;
}

void BrowserTool::showFindBar()
{
    m_findBar->show();
    m_findEdit->setFocus();
    m_findEdit->selectAll();
}

void BrowserTool::hideFindBar()
{
    m_findBar->hide();
    m_view->findText(QString(), true);
    m_view->setFocus();
}

void BrowserTool::findNext(bool forward)
{
    const QString text = m_findEdit->text();
    if (text.isEmpty())
        return;
    m_view->findText(text, forward);
}

void BrowserTool::navigate()
{
    const QString text = m_address->text().trimmed();
    if (text.isEmpty())
        return;
    QUrl url = QUrl::fromUserInput(text);
    if (url.scheme().isEmpty())
        url.setScheme(QStringLiteral("https"));
    m_downloadNotice.clear();
    m_view->navigate(url);
}

void BrowserTool::goBack()
{
    m_view->goBack();
}

void BrowserTool::goForward()
{
    m_view->goForward();
}

void BrowserTool::reloadPage()
{
    m_view->reload();
}

void BrowserTool::goHome()
{
    m_address->setText(QStringLiteral("https://www.bing.com"));
    navigate();
}

void BrowserTool::updateFooter()
{
    const DownloadItem *active = activeDownload();
    if (active) {
        if (active->total > 0) {
            m_scaffold->setFooterText(QStringLiteral("下载中 %1% · %2")
                                          .arg(int(active->received * 100 / active->total))
                                          .arg(active->fileName));
        } else {
            m_scaffold->setFooterText(QStringLiteral("下载中 · %1 · 已接收 %2")
                                          .arg(active->fileName,
                                               formatBytes(active->received)));
        }
        return;
    }

    if (!m_downloadNotice.isEmpty()) {
        m_scaffold->setFooterText(m_downloadNotice);
        return;
    }

    const QString title = m_view->currentTitle();
    const QString url = m_view->currentUrl();
    if (m_view->isLoading())
        m_scaffold->setFooterText(QStringLiteral("加载中… · %1").arg(url));
    else if (!title.isEmpty())
        m_scaffold->setFooterText(QStringLiteral("%1 · %2").arg(title, url));
    else if (!url.isEmpty())
        m_scaffold->setFooterText(url);
    else
        m_scaffold->setFooterText(QStringLiteral("空白页"));
}

void BrowserTool::updateZoomLabel(double factor)
{
    if (m_zoomResetAction) {
        m_zoomResetAction->setText(
            QStringLiteral("重置缩放（当前 %1%）").arg(qRound(factor * 100)));
    }
}

void BrowserTool::toggleDownloadsPanel()
{
    if (m_downloadsPanel->isVisible())
        m_downloadsPanel->hide();
    else
        showDownloadsPanel();
}

void BrowserTool::showDownloadsPanel()
{
    refreshDownloadsPanel();
    m_downloadsPanel->adjustSize();

    const QPoint buttonTop = m_downloadButton->mapToGlobal(QPoint(0, 0));
    const QPoint anchor = m_downloadButton->mapToGlobal(
        QPoint(m_downloadButton->width(), m_downloadButton->height() + 6));
    int x = anchor.x() - m_downloadsPanel->width();
    int y = anchor.y();

    QScreen *screen = QGuiApplication::screenAt(anchor);
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    if (screen) {
        const QRect area = screen->availableGeometry();
        x = qBound(area.left() + 8, x, area.right() - m_downloadsPanel->width() - 8);
        if (y + m_downloadsPanel->height() > area.bottom() - 8)
            y = buttonTop.y() - m_downloadsPanel->height() - 6;
        y = qMax(area.top() + 8, y);
    }

    m_downloadsPanel->move(x, y);
    m_downloadsPanel->show();
    m_downloadsPanel->raise();
}

void BrowserTool::refreshDownloadsPanel()
{
    int activeCount = 0;
    for (const DownloadItem &item : m_downloads) {
        if (item.state == DownloadItem::State::Downloading)
            ++activeCount;
    }
    m_downloadButton->setToolTip(
        activeCount > 0
            ? QStringLiteral("下载（%1 个进行中）(Ctrl+J)").arg(activeCount)
            : QStringLiteral("下载 (Ctrl+J)"));
    m_downloadsPanel->setItems(m_downloads);
}

void BrowserTool::loadDownloadHistory()
{
    QSettings settings;
    const QVariantList list = settings.value(QStringLiteral("browser/downloads")).toList();
    for (const QVariant &value : list) {
        if (m_downloads.size() >= 30)
            break;
        const QVariantMap map = value.toMap();
        const QString path = map.value(QStringLiteral("path")).toString();
        if (path.isEmpty())
            continue;
        DownloadItem item;
        item.id = m_nextHistoryId--;
        item.fileName = map.value(QStringLiteral("name"), QFileInfo(path).fileName()).toString();
        item.filePath = path;
        item.total = map.value(QStringLiteral("total"),
                               map.value(QStringLiteral("size")))
                         .toLongLong();
        item.received = map.value(QStringLiteral("size")).toLongLong();

        const QString state = map.value(QStringLiteral("state")).toString();
        if (state == QStringLiteral("completed"))
            item.state = DownloadItem::State::Completed;
        else if (state == QStringLiteral("cancelled"))
            item.state = DownloadItem::State::Cancelled;
        else if (state == QStringLiteral("interrupted"))
            item.state = DownloadItem::State::Interrupted;
        else
            item.state = map.value(QStringLiteral("ok"), true).toBool()
                ? DownloadItem::State::Completed
                : DownloadItem::State::Interrupted;

        if (item.state == DownloadItem::State::Completed) {
            if (item.total <= 0)
                item.total = item.received;
            item.received = item.total;
        }
        item.finishedAt = QDateTime::fromString(
            map.value(QStringLiteral("time")).toString(), Qt::ISODate);
        m_downloads.append(item);
    }
}

void BrowserTool::saveDownloadHistory()
{
    QVariantList list;
    for (const DownloadItem &item : m_downloads) {
        if (item.state == DownloadItem::State::Downloading)
            continue;
        QString state = QStringLiteral("interrupted");
        if (item.state == DownloadItem::State::Completed)
            state = QStringLiteral("completed");
        else if (item.state == DownloadItem::State::Cancelled)
            state = QStringLiteral("cancelled");

        QVariantMap map;
        map.insert(QStringLiteral("name"), item.fileName);
        map.insert(QStringLiteral("path"), item.filePath);
        map.insert(QStringLiteral("state"), state);
        map.insert(QStringLiteral("size"),
                   item.state == DownloadItem::State::Completed
                       ? (item.total > 0 ? item.total : item.received)
                       : item.received);
        map.insert(QStringLiteral("total"), item.total);
        map.insert(QStringLiteral("ok"), item.state == DownloadItem::State::Completed);
        map.insert(QStringLiteral("time"),
                   (item.finishedAt.isValid() ? item.finishedAt
                                              : QDateTime::currentDateTime())
                       .toString(Qt::ISODate));
        list.append(map);
        if (list.size() >= 30)
            break;
    }
    QSettings settings;
    settings.setValue(QStringLiteral("browser/downloads"), list);
}

DownloadItem *BrowserTool::findDownload(int id)
{
    for (DownloadItem &item : m_downloads) {
        if (item.id == id)
            return &item;
    }
    return nullptr;
}

const DownloadItem *BrowserTool::activeDownload() const
{
    for (const DownloadItem &item : m_downloads) {
        if (item.state == DownloadItem::State::Downloading)
            return &item;
    }
    return nullptr;
}

void BrowserTool::onDownloadStarted(int id, const QString &fileName, qint64 totalBytes)
{
    DownloadItem item;
    item.id = id;
    item.fileName = fileName.isEmpty() ? QStringLiteral("文件") : fileName;
    item.total = totalBytes;
    item.state = DownloadItem::State::Downloading;
    m_downloads.prepend(item);
    m_downloadNotice.clear();
    refreshDownloadsPanel();
    updateFooter();
    QTimer::singleShot(350, this, [this] {
        if (m_downloadsPanel->isVisible() || !window()->isActiveWindow())
            return;
        showDownloadsPanel();
    });
}

void BrowserTool::onDownloadProgress(int id, qint64 receivedBytes, qint64 totalBytes)
{
    DownloadItem *item = findDownload(id);
    if (!item)
        return;
    if (totalBytes > 0)
        item->total = totalBytes;
    item->received = qMax(item->received, receivedBytes);
    if (!m_downloadRefreshTimer->isActive())
        m_downloadRefreshTimer->start();
    updateFooter();
}

void BrowserTool::onDownloadFinished(int id, const QString &filePath, bool success,
                                     bool cancelled)
{
    DownloadItem *item = findDownload(id);
    if (!item)
        return;
    if (!filePath.isEmpty()) {
        item->filePath = filePath;
        const QString actualName = QFileInfo(filePath).fileName();
        if (!actualName.isEmpty())
            item->fileName = actualName;
    }
    item->state = cancelled ? DownloadItem::State::Cancelled
                            : (success ? DownloadItem::State::Completed
                                       : DownloadItem::State::Interrupted);
    item->finishedAt = QDateTime::currentDateTime();
    m_downloadRefreshTimer->stop();
    refreshDownloadsPanel();
    saveDownloadHistory();

    if (cancelled)
        m_downloadNotice = QStringLiteral("已取消下载 · %1").arg(item->fileName);
    else if (success)
        m_downloadNotice = QStringLiteral("下载完成 · %1").arg(item->fileName);
    else
        m_downloadNotice = QStringLiteral("下载中断 · %1").arg(item->fileName);
    updateFooter();
}

QString BrowserTool::formatBytes(qint64 bytes)
{
    if (bytes >= 1024LL * 1024 * 1024)
        return QStringLiteral("%1 GB").arg(bytes / 1024.0 / 1024.0 / 1024.0, 0, 'f', 2);
    if (bytes >= 1024LL * 1024)
        return QStringLiteral("%1 MB").arg(bytes / 1024.0 / 1024.0, 0, 'f', 1);
    if (bytes >= 1024)
        return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 B").arg(bytes);
}

QString BrowserTool::bookmarkPathKey(const QVector<int> &path) const
{
    QStringList parts;
    parts.reserve(path.size());
    for (int index : path)
        parts.append(QString::number(index));
    return parts.join(QLatin1Char('/'));
}

QVector<int> BrowserTool::bookmarkPathFromKey(const QString &key) const
{
    QVector<int> path;
    if (key.isEmpty())
        return path;
    for (const QString &part : key.split(QLatin1Char('/'), Qt::SkipEmptyParts))
        path.append(part.toInt());
    return path;
}

BookmarkNode *BrowserTool::bookmarkNodeAt(const QVector<int> &path)
{
    QVector<BookmarkNode> *children = &m_bookmarks;
    BookmarkNode *node = nullptr;
    for (int index : path) {
        if (!children || index < 0 || index >= children->size())
            return nullptr;
        node = &(*children)[index];
        children = &node->children;
    }
    return node;
}

const BookmarkNode *BrowserTool::bookmarkNodeAt(const QVector<int> &path) const
{
    const QVector<BookmarkNode> *children = &m_bookmarks;
    const BookmarkNode *node = nullptr;
    for (int index : path) {
        if (!children || index < 0 || index >= children->size())
            return nullptr;
        node = &(*children)[index];
        children = &node->children;
    }
    return node;
}

QVector<BookmarkNode> *BrowserTool::bookmarkChildrenAt(const QVector<int> &parentPath)
{
    const QVector<int> effective = parentPath.isEmpty() ? QVector<int>{0} : parentPath;
    BookmarkNode *parent = bookmarkNodeAt(effective);
    if (!parent || parent->type != BookmarkNode::Type::Folder)
        return nullptr;
    return &parent->children;
}

QVector<int> BrowserTool::findBookmarkPathIn(const QVector<BookmarkNode> &nodes,
                                             const QUrl &url,
                                             QVector<int> prefix) const
{
    const QString key = bookmarkUrlKey(url);
    for (int i = 0; i < nodes.size(); ++i) {
        const BookmarkNode &node = nodes.at(i);
        if (node.type == BookmarkNode::Type::Url) {
            if (bookmarkUrlKey(node.url) == key) {
                prefix.append(i);
                return prefix;
            }
        } else {
            QVector<int> childPrefix = prefix;
            childPrefix.append(i);
            const QVector<int> found =
                findBookmarkPathIn(node.children, url, childPrefix);
            if (!found.isEmpty())
                return found;
        }
    }
    return {};
}

QVector<int> BrowserTool::findBookmarkPath(const QUrl &url) const
{
    if (!url.isValid() || url.isEmpty())
        return {};
    return findBookmarkPathIn(m_bookmarks, url, {});
}

void BrowserTool::refreshBookmarksBar()
{
    if (m_bookmarksBar)
        m_bookmarksBar->setRoots(m_bookmarks);
}

void BrowserTool::refreshBookmarkButton()
{
    if (!m_bookmarkAction)
        return;

    const QUrl url(m_view ? m_view->currentUrl() : QString());
    const bool valid = url.isValid() && !url.isEmpty();
    m_bookmarkAction->setEnabled(valid);
    const bool marked = valid && !findBookmarkPath(url).isEmpty();
    m_bookmarkAction->setIcon(
        IconFactory::icon(marked ? QStringLiteral("star-filled")
                                 : QStringLiteral("star"),
                          QColor(marked ? QStringLiteral("#4cc2ff")
                                        : QStringLiteral("#8f9a95")),
                          16));
    m_bookmarkAction->setToolTip(marked ? QStringLiteral("编辑收藏 (Ctrl+D)")
                                        : QStringLiteral("收藏当前页 (Ctrl+D)"));
}
QString BrowserTool::bookmarkFolderName(const QVector<int> &path) const
{
    const BookmarkNode *node = bookmarkNodeAt(path);
    if (node && node->type == BookmarkNode::Type::Folder && !node->name.isEmpty())
        return node->name;
    return QStringLiteral("收藏夹栏");
}

QString BrowserTool::bookmarkFolderPathLabel(const QVector<int> &path) const
{
    if (path.isEmpty())
        return QStringLiteral("收藏夹栏");
    QStringList parts;
    for (int i = 0; i < path.size(); ++i) {
        const BookmarkNode *node = bookmarkNodeAt(path.mid(0, i + 1));
        if (node && !node->name.isEmpty())
            parts.append(node->name);
    }
    return parts.isEmpty() ? QStringLiteral("收藏夹栏")
                           : parts.join(QStringLiteral(" / "));
}

bool BrowserTool::selectBookmarkFolder(const QVector<int> &currentPath,
                                       const QVector<int> &excludeFolder,
                                       QVector<int> *result)
{
    if (!result)
        return false;

    QDialog dialog(this);
    dialog.setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    dialog.setAttribute(Qt::WA_TranslucentBackground);
    dialog.setModal(true);
    dialog.resize(430, 480);

    auto *outer = new QVBoxLayout(&dialog);
    outer->setContentsMargins(14, 14, 14, 14);
    outer->setSpacing(0);

    auto *panel = new QFrame(&dialog);
    panel->setObjectName(QStringLiteral("BookmarkManagerPanel"));
    panel->setAttribute(Qt::WA_StyledBackground, true);
    outer->addWidget(panel);

    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("选择文件夹"), panel);
    title->setObjectName(QStringLiteral("BookmarkManagerTitle"));
    layout->addWidget(title);

    auto *tree = new QTreeWidget(panel);
    tree->setObjectName(QStringLiteral("BookmarkTree"));
    tree->setHeaderHidden(true);
    tree->setIndentation(16);
    tree->setIconSize(QSize(15, 15));
    tree->setSelectionMode(QAbstractItemView::SingleSelection);
    tree->setUniformRowHeights(true);
    applyBookmarkTreePalette(tree);
    layout->addWidget(tree, 1);

    auto isUnder = [](const QVector<int> &path, const QVector<int> &parent) {
        if (parent.isEmpty() || path.size() < parent.size())
            return false;
        for (int i = 0; i < parent.size(); ++i) {
            if (path.at(i) != parent.at(i))
                return false;
        }
        return true;
    };

    std::function<void(QTreeWidgetItem *, const QVector<BookmarkNode> &, QVector<int>)>
        addFolders;
    addFolders = [&](QTreeWidgetItem *parentItem, const QVector<BookmarkNode> &nodes,
                     QVector<int> prefix) {
        for (int i = 0; i < nodes.size(); ++i) {
            const BookmarkNode &node = nodes.at(i);
            if (node.type != BookmarkNode::Type::Folder)
                continue;
            QVector<int> path = prefix;
            path.append(i);
            if (isUnder(path, excludeFolder))
                continue;

            auto *item = parentItem ? new QTreeWidgetItem(parentItem)
                                    : new QTreeWidgetItem(tree);
            item->setText(0, node.name);
            item->setData(0, Qt::UserRole, bookmarkPathKey(path));
            item->setIcon(0, IconFactory::icon(QStringLiteral("folder"),
                                               QColor(QStringLiteral("#8f9a95")), 14));
            item->setExpanded(true);
            addFolders(item, node.children, path);
        }
    };

    std::function<QTreeWidgetItem *(QVector<int>, bool)> addRoot =
        [&](QVector<int> path, bool starIcon) -> QTreeWidgetItem * {
        const BookmarkNode *node = bookmarkNodeAt(path);
        if (!node)
            return nullptr;
        auto *item = new QTreeWidgetItem(tree);
        item->setText(0, node->name.isEmpty() ? QStringLiteral("收藏夹栏") : node->name);
        item->setData(0, Qt::UserRole, bookmarkPathKey(path));
        item->setIcon(0, IconFactory::icon(starIcon ? QStringLiteral("star")
                                                    : QStringLiteral("folder"),
                                           QColor(QStringLiteral("#8f9a95")), 14));
        QFont font = item->font(0);
        font.setBold(true);
        item->setFont(0, font);
        item->setExpanded(true);
        addFolders(item, node->children, path);
        return item;
    };

    QTreeWidgetItem *barRoot = nullptr;
    if (m_bookmarks.size() > 0)
        barRoot = addRoot({0}, true);
    if (m_bookmarks.size() > 1)
        addRoot({1}, false);

    QTreeWidgetItem *currentItem = nullptr;
    for (QTreeWidgetItemIterator it(tree); *it; ++it) {
        if ((*it)->data(0, Qt::UserRole).toString() == bookmarkPathKey(currentPath)) {
            currentItem = *it;
            break;
        }
    }
    if (!currentItem)
        currentItem = barRoot;
    if (currentItem) {
        tree->setCurrentItem(currentItem);
        tree->scrollToItem(currentItem);
    }

    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    auto *cancel = new QPushButton(QStringLiteral("取消"), panel);
    cancel->setObjectName(QStringLiteral("ToolButton"));
    auto *choose = new QPushButton(QStringLiteral("选择"), panel);
    choose->setObjectName(QStringLiteral("Primary"));
    buttons->addWidget(cancel);
    buttons->addWidget(choose);
    layout->addLayout(buttons);

    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(choose, &QPushButton::clicked, &dialog, [&] {
        if (!tree->currentItem())
            return;
        *result = bookmarkPathFromKey(
            tree->currentItem()->data(0, Qt::UserRole).toString());
        dialog.accept();
    });
    connect(tree, &QTreeWidget::itemDoubleClicked, &dialog,
            [&](QTreeWidgetItem *item, int) {
                *result = bookmarkPathFromKey(
                    item->data(0, Qt::UserRole).toString());
                dialog.accept();
            });

    const QPoint center = window()->mapToGlobal(
        QPoint((window()->width() - dialog.width()) / 2,
               (window()->height() - dialog.height()) / 2));
    dialog.move(center);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    return true;
}

bool BrowserTool::showUrlBookmarkDialog(const QString &title, BookmarkNode *node,
                                        QVector<int> *parentPath, bool showUrlField)
{
    if (!node || !parentPath)
        return false;

    if (!node->url.isValid() || node->url.isEmpty())
        showUrlField = true;

    UiKit::FormDialog dialog(title, this);
    QLineEdit *nameEdit = dialog.addLineEdit(QStringLiteral("名称"), node->name);

    auto *folderButton = new QPushButton(&dialog);
    folderButton->setObjectName(QStringLiteral("BookmarkFolderField"));
    folderButton->setCursor(Qt::PointingHandCursor);
    folderButton->setIcon(IconFactory::icon(QStringLiteral("folder"),
                                             QColor(QStringLiteral("#8f9a95")), 14));
    folderButton->setIconSize(QSize(14, 14));
    auto updateFolderButton = [this, folderButton, parentPath] {
        folderButton->setText(bookmarkFolderName(*parentPath) + QStringLiteral("  ▾"));
        folderButton->setToolTip(bookmarkFolderPathLabel(*parentPath));
    };
    updateFolderButton();
    connect(folderButton, &QPushButton::clicked, &dialog, [&] {
        QVector<int> selected = *parentPath;
        if (selectBookmarkFolder(*parentPath, {}, &selected)) {
            *parentPath = selected;
            updateFolderButton();
        }
    });
    dialog.addRow(QStringLiteral("文件夹"), folderButton);

    int urlRow = dialog.form()->rowCount();
    QLineEdit *urlEdit = dialog.addLineEdit(QStringLiteral("网址"),
                                            node->url.toString());
    dialog.form()->setRowVisible(urlRow, showUrlField);

    dialog.setPrimaryText(QStringLiteral("完成"));
    dialog.setSecondaryText(QStringLiteral("取消"));
    centerFormDialog(&dialog, this);
    nameEdit->setFocus();
    nameEdit->selectAll();

    while (dialog.exec() == QDialog::Accepted) {
        QUrl url = node->url;
        if (showUrlField) {
            const QString text = urlEdit->text().trimmed();
            url = QUrl::fromUserInput(text);
            if (url.scheme().isEmpty() && !text.contains(QStringLiteral("://")))
                url.setScheme(QStringLiteral("https"));
            if (!url.isValid() || url.isEmpty() || url.scheme().isEmpty()) {
                dialog.setMessage(QStringLiteral("请输入有效网址"));
                urlEdit->setFocus();
                urlEdit->selectAll();
                continue;
            }
        }

        QString name = nameEdit->text().trimmed();
        if (name.isEmpty())
            name = url.host().isEmpty() ? url.toString() : url.host();
        node->type = BookmarkNode::Type::Url;
        node->name = name;
        node->url = url;
        return true;
    }
    return false;
}

bool BrowserTool::showFolderBookmarkDialog(const QString &title, BookmarkNode *node,
                                           QVector<int> *parentPath,
                                           const QVector<int> &excludeFolder)
{
    if (!node || !parentPath)
        return false;

    UiKit::FormDialog dialog(title, this);
    QLineEdit *nameEdit = dialog.addLineEdit(QStringLiteral("名称"), node->name);

    auto *folderButton = new QPushButton(&dialog);
    folderButton->setObjectName(QStringLiteral("BookmarkFolderField"));
    folderButton->setCursor(Qt::PointingHandCursor);
    folderButton->setIcon(IconFactory::icon(QStringLiteral("folder"),
                                             QColor(QStringLiteral("#8f9a95")), 14));
    folderButton->setIconSize(QSize(14, 14));
    auto updateFolderButton = [this, folderButton, parentPath] {
        folderButton->setText(bookmarkFolderName(*parentPath) + QStringLiteral("  ▾"));
        folderButton->setToolTip(bookmarkFolderPathLabel(*parentPath));
    };
    updateFolderButton();
    connect(folderButton, &QPushButton::clicked, &dialog, [&] {
        QVector<int> selected = *parentPath;
        if (selectBookmarkFolder(*parentPath, excludeFolder, &selected)) {
            *parentPath = selected;
            updateFolderButton();
        }
    });
    dialog.addRow(QStringLiteral("位置"), folderButton);

    dialog.setPrimaryText(QStringLiteral("完成"));
    dialog.setSecondaryText(QStringLiteral("取消"));
    centerFormDialog(&dialog, this);
    nameEdit->setFocus();
    nameEdit->selectAll();

    while (dialog.exec() == QDialog::Accepted) {
        const QString name = nameEdit->text().trimmed();
        if (name.isEmpty()) {
            dialog.setMessage(QStringLiteral("请输入文件夹名称"));
            nameEdit->setFocus();
            nameEdit->selectAll();
            continue;
        }
        node->type = BookmarkNode::Type::Folder;
        node->name = name;
        node->url = QUrl();
        return true;
    }
    return false;
}

void BrowserTool::addCurrentBookmark()
{
    if (!m_view)
        return;
    const QUrl url(m_view->currentUrl());
    if (!url.isValid() || url.isEmpty())
        return;

    const QVector<int> existing = findBookmarkPath(url);
    if (!existing.isEmpty()) {
        editBookmarkNode(existing);
        return;
    }
    addBookmarkInteractive({0});
}

void BrowserTool::addBookmarkInteractive(const QVector<int> &parentPath)
{
    BookmarkNode node;
    node.type = BookmarkNode::Type::Url;
    const QUrl current(m_view ? m_view->currentUrl() : QString());
    if (current.isValid() && !current.isEmpty()) {
        node.url = current;
        node.name = m_view->currentTitle().trimmed();
        if (node.name.isEmpty())
            node.name = current.host().isEmpty() ? current.toString() : current.host();
    }

    QVector<int> parent = parentPath;
    if (!bookmarkChildrenAt(parent))
        parent.clear();
    if (!showUrlBookmarkDialog(QStringLiteral("添加到收藏夹"), &node, &parent, false))
        return;

    QVector<BookmarkNode> *children = bookmarkChildrenAt(parent);
    if (!children)
        children = bookmarkChildrenAt({0});
    if (!children)
        return;
    children->append(node);
    saveBookmarks();
    refreshBookmarksBar();
    refreshBookmarkButton();
}

void BrowserTool::editBookmarkNode(const QVector<int> &path)
{
    if (path.size() <= 1)
        return;
    BookmarkNode *node = bookmarkNodeAt(path);
    if (!node || path.isEmpty())
        return;

    const BookmarkNode original = *node;
    QVector<int> oldParent = path;
    oldParent.removeLast();
    QVector<int> parent = oldParent;

    if (original.type == BookmarkNode::Type::Folder) {
        if (!showFolderBookmarkDialog(QStringLiteral("编辑文件夹"), node, &parent, path))
            return;
    } else {
        if (!showUrlBookmarkDialog(QStringLiteral("编辑收藏"), node, &parent, true))
            return;
    }

    QVector<BookmarkNode> *newChildren = bookmarkChildrenAt(parent);
    if (!newChildren)
        return;

    if (parent == oldParent) {
        QVector<BookmarkNode> *children = bookmarkChildrenAt(oldParent);
        if (children && path.last() >= 0 && path.last() < children->size())
            (*children)[path.last()] = *node;
    } else {
        QVector<BookmarkNode> *oldChildren = bookmarkChildrenAt(oldParent);
        if (!oldChildren || path.last() < 0 || path.last() >= oldChildren->size())
            return;
        const BookmarkNode moved = oldChildren->at(path.last());
        oldChildren->removeAt(path.last());
        newChildren = bookmarkChildrenAt(parent);
        if (!newChildren) {
            oldChildren->insert(path.last(), moved);
            return;
        }
        newChildren->append(moved);
    }

    saveBookmarks();
    refreshBookmarksBar();
    refreshBookmarkButton();
}

void BrowserTool::removeBookmarkNode(const QVector<int> &path)
{
    if (path.size() <= 1)
        return;
    BookmarkNode *node = bookmarkNodeAt(path);
    if (!node || path.isEmpty())
        return;

    if (node->type == BookmarkNode::Type::Folder && !node->children.isEmpty()) {
        if (!UiKit::confirm(
                this, QStringLiteral("删除文件夹"),
                QStringLiteral("将删除「%1」及其中所有收藏。").arg(node->name),
                QStringLiteral("删除"))) {
            return;
        }
    }

    QVector<int> parent = path;
    parent.removeLast();
    QVector<BookmarkNode> *children = bookmarkChildrenAt(parent);
    if (!children || path.last() < 0 || path.last() >= children->size())
        return;
    children->removeAt(path.last());
    saveBookmarks();
    refreshBookmarksBar();
    refreshBookmarkButton();
}

void BrowserTool::createBookmarkFolder(const QVector<int> &parentPath)
{
    BookmarkNode node;
    node.type = BookmarkNode::Type::Folder;
    node.name = QStringLiteral("新建文件夹");
    QVector<int> parent = parentPath;
    if (!bookmarkChildrenAt(parent))
        parent = {0};
    if (!showFolderBookmarkDialog(QStringLiteral("新建文件夹"), &node, &parent))
        return;

    QVector<BookmarkNode> *children = bookmarkChildrenAt(parent);
    if (!children)
        children = bookmarkChildrenAt({0});
    if (!children)
        return;
    children->append(node);
    saveBookmarks();
    refreshBookmarksBar();
}

void BrowserTool::openBookmark(const QUrl &url)
{
    if (!m_view || !url.isValid() || url.isEmpty())
        return;
    m_address->setText(url.toString());
    m_downloadNotice.clear();
    m_view->navigate(url);
}

QString BrowserTool::edgeBookmarksFile(QString *profileName) const
{
    if (profileName)
        profileName->clear();

    QString userData;
    const QString override = qEnvironmentVariable("MYTOOL_EDGE_BOOKMARKS").trimmed();
    if (!override.isEmpty()) {
        const QFileInfo info(override);
        if (info.isFile()) {
            if (profileName)
                *profileName = QStringLiteral("自定义");
            return QDir::toNativeSeparators(info.absoluteFilePath());
        }
        if (info.isDir())
            userData = info.absoluteFilePath();
    }

    if (userData.isEmpty())
        userData = qEnvironmentVariable("MYTOOL_EDGE_USER_DATA").trimmed();
    if (userData.isEmpty()) {
        const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
        if (!localAppData.isEmpty()) {
            userData = QDir(localAppData).filePath(
                QStringLiteral("Microsoft/Edge/User Data"));
        }
    }
    if (userData.isEmpty() || !QDir(userData).exists())
        return {};

    QString preferred = QStringLiteral("Default");
    QFile localState(QDir(userData).filePath(QStringLiteral("Local State")));
    if (localState.open(QIODevice::ReadOnly)) {
        const QJsonDocument document = QJsonDocument::fromJson(localState.readAll());
        if (document.isObject()) {
            const QString lastUsed = document.object()
                .value(QStringLiteral("profile")).toObject()
                .value(QStringLiteral("last_used")).toString();
            if (!lastUsed.isEmpty())
                preferred = lastUsed;
        }
    }

    QStringList candidates{preferred, QStringLiteral("Default")};
    const QFileInfoList directories =
        QDir(userData).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &directory : directories) {
        if (directory.fileName().startsWith(QStringLiteral("Profile "))
            && !candidates.contains(directory.fileName())) {
            candidates.append(directory.fileName());
        }
    }

    for (const QString &candidate : candidates) {
        const QString path =
            QDir(userData).filePath(candidate + QStringLiteral("/Bookmarks"));
        if (QFile::exists(path)) {
            if (profileName)
                *profileName = candidate;
            return path;
        }
    }
    return {};
}

QVector<BookmarkNode> BrowserTool::readEdgeBookmarks(const QString &path) const
{
    QVector<BookmarkNode> roots;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return roots;

    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return roots;

    QSet<QString> seen;
    std::function<std::optional<BookmarkNode>(const QJsonObject &)> parseNode;
    parseNode = [&](const QJsonObject &object) -> std::optional<BookmarkNode> {
        const QString type = object.value(QStringLiteral("type")).toString();
        const QJsonArray children = object.value(QStringLiteral("children")).toArray();
        const bool folder = type == QStringLiteral("folder") || !children.isEmpty();

        if (folder) {
            BookmarkNode node;
            node.type = BookmarkNode::Type::Folder;
            node.name = object.value(QStringLiteral("name")).toString().trimmed();
            if (node.name.isEmpty())
                node.name = QStringLiteral("未命名文件夹");
            for (const QJsonValue &child : children) {
                auto parsed = parseNode(child.toObject());
                if (parsed)
                    node.children.append(*parsed);
            }
            return node;
        }

        const QUrl url(object.value(QStringLiteral("url")).toString());
        const QString scheme = url.scheme().toLower();
        if (!url.isValid() || url.isEmpty()
            || (scheme != QStringLiteral("http") && scheme != QStringLiteral("https")
                && scheme != QStringLiteral("file"))) {
            return std::nullopt;
        }

        const QString key = bookmarkUrlKey(url);
        if (seen.contains(key))
            return std::nullopt;
        seen.insert(key);

        BookmarkNode node;
        node.type = BookmarkNode::Type::Url;
        node.url = url;
        node.name = object.value(QStringLiteral("name")).toString().trimmed();
        if (node.name.isEmpty())
            node.name = url.host().isEmpty() ? url.toString() : url.host();
        return node;
    };

    auto parseRoot = [&](const char *name) {
        QVector<BookmarkNode> children;
        const QJsonObject root = document.object()
            .value(QStringLiteral("roots")).toObject()
            .value(QString::fromLatin1(name)).toObject();
        for (const QJsonValue &child : root.value(QStringLiteral("children")).toArray()) {
            auto parsed = parseNode(child.toObject());
            if (parsed)
                children.append(*parsed);
        }
        return children;
    };

    BookmarkNode bar;
    bar.type = BookmarkNode::Type::Folder;
    bar.name = QStringLiteral("收藏夹栏");
    bar.children = parseRoot("bookmark_bar");

    BookmarkNode other;
    other.type = BookmarkNode::Type::Folder;
    other.name = QStringLiteral("其他收藏");
    other.children = parseRoot("other");
    const QVector<BookmarkNode> synced = parseRoot("synced");
    other.children += synced;

    roots.append(bar);
    roots.append(other);
    return roots;
}

void BrowserTool::syncEdgeBookmarks()
{
    QString profile;
    const QString path = edgeBookmarksFile(&profile);
    if (path.isEmpty()) {
        m_scaffold->setFooterText(
            QStringLiteral("未找到 Microsoft Edge 收藏文件，请确认 Edge 已使用过"));
        return;
    }

    QVector<BookmarkNode> edgeRoots = readEdgeBookmarks(path);
    if (edgeRoots.size() < 2) {
        m_scaffold->setFooterText(QStringLiteral("Edge 收藏格式无法读取"));
        return;
    }

    m_bookmarks = edgeRoots;
    ensureBookmarkRoots();

    const int total = countUrlNodes(m_bookmarks);
    saveBookmarks();
    refreshBookmarksBar();
    refreshBookmarkButton();

    if (total == 0) {
        m_scaffold->setFooterText(QStringLiteral("Edge 收藏为空，已清空同步目录"));
    } else {
        m_scaffold->setFooterText(
            QStringLiteral("已从 Edge（%1）同步 %2 个收藏，覆盖本地收藏")
                .arg(profile.isEmpty() ? QStringLiteral("默认配置") : profile)
                .arg(total));
    }
}

void BrowserTool::saveBookmarks()
{
    QVariantMap data;
    data.insert(QStringLiteral("version"), 3);
    data.insert(QStringLiteral("roots"), bookmarkNodesToVariant(m_bookmarks));

    QSettings settings;
    settings.setValue(QStringLiteral("browser/bookmarks"), data);
}

void BrowserTool::loadBookmarks()
{
    QSettings settings;
    const QVariant stored = settings.value(QStringLiteral("browser/bookmarks"));

    QVector<BookmarkNode> loaded;
    bool rootsFormat = false;
    auto looksLikeRoots = [](const QVector<BookmarkNode> &nodes) {
        return nodes.size() >= 2
            && nodes.at(0).type == BookmarkNode::Type::Folder
            && nodes.at(0).name == QStringLiteral("收藏夹栏")
            && nodes.at(1).type == BookmarkNode::Type::Folder
            && nodes.at(1).name == QStringLiteral("其他收藏");
    };

    if (stored.typeId() == QMetaType::QVariantMap) {
        const QVariantMap map = stored.toMap();
        if (map.contains(QStringLiteral("roots"))) {
            loaded = bookmarkNodesFromVariant(
                map.value(QStringLiteral("roots")).toList());
            rootsFormat = looksLikeRoots(loaded);
        } else if (map.contains(QStringLiteral("items"))) {
            loaded = bookmarkNodesFromVariant(
                map.value(QStringLiteral("items")).toList());
        }
    } else if (stored.typeId() == QMetaType::QVariantList) {
        loaded = bookmarkNodesFromVariant(stored.toList());
        rootsFormat = looksLikeRoots(loaded);
    }

    if (rootsFormat) {
        m_bookmarks = loaded;
    } else {
        BookmarkNode bar;
        bar.type = BookmarkNode::Type::Folder;
        bar.name = QStringLiteral("收藏夹栏");
        bar.children = loaded;
        BookmarkNode other;
        other.type = BookmarkNode::Type::Folder;
        other.name = QStringLiteral("其他收藏");
        m_bookmarks = {bar, other};
    }

    ensureBookmarkRoots();
    refreshBookmarksBar();
    refreshBookmarkButton();
}

void BrowserTool::ensureBookmarkRoots()
{
    if (m_bookmarks.size() >= 2
        && m_bookmarks.at(0).name == QStringLiteral("收藏夹栏")
        && m_bookmarks.at(1).name == QStringLiteral("其他收藏")) {
        m_bookmarks[0].type = BookmarkNode::Type::Folder;
        m_bookmarks[1].type = BookmarkNode::Type::Folder;
        return;
    }

    BookmarkNode bar;
    bar.type = BookmarkNode::Type::Folder;
    bar.name = QStringLiteral("收藏夹栏");
    bar.children = m_bookmarks;

    BookmarkNode other;
    other.type = BookmarkNode::Type::Folder;
    other.name = QStringLiteral("其他收藏");
    m_bookmarks = {bar, other};
}

void BrowserTool::showBookmarkManager()
{
    QDialog dialog(this);
    dialog.setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    dialog.setAttribute(Qt::WA_TranslucentBackground);
    dialog.setModal(true);
    dialog.resize(660, 540);

    auto *outer = new QVBoxLayout(&dialog);
    outer->setContentsMargins(14, 14, 14, 14);
    outer->setSpacing(0);

    auto *panel = new QFrame(&dialog);
    panel->setObjectName(QStringLiteral("BookmarkManagerPanel"));
    panel->setAttribute(Qt::WA_StyledBackground, true);
    outer->addWidget(panel);

    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(10);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("收藏夹"), panel);
    title->setObjectName(QStringLiteral("BookmarkManagerTitle"));
    header->addWidget(title);
    header->addStretch(1);
    auto *syncEdge = new QPushButton(QStringLiteral("同步 Edge"), panel);
    syncEdge->setObjectName(QStringLiteral("ToolButton"));
    syncEdge->setCursor(Qt::PointingHandCursor);
    header->addWidget(syncEdge);
    auto *close = UiKit::iconButton(QStringLiteral("close"), QStringLiteral("关闭"), panel,
                                    26, 13);
    header->addWidget(close);
    layout->addLayout(header);

    auto *search = new QLineEdit(panel);
    search->setObjectName(QStringLiteral("BookmarkSearch"));
    search->setPlaceholderText(QStringLiteral("搜索收藏"));
    search->setClearButtonEnabled(true);
    layout->addWidget(search);

    auto *tree = new QTreeWidget(panel);
    tree->setObjectName(QStringLiteral("BookmarkTree"));
    tree->setHeaderHidden(true);
    tree->setIndentation(16);
    tree->setIconSize(QSize(15, 15));
    tree->setSelectionMode(QAbstractItemView::SingleSelection);
    tree->setUniformRowHeights(true);
    tree->setAnimated(true);
    tree->setExpandsOnDoubleClick(false);
    applyBookmarkTreePalette(tree);
    layout->addWidget(tree, 1);

    auto *footer = new QHBoxLayout;
    footer->setSpacing(8);
    auto *add = new QPushButton(QStringLiteral("添加收藏"), panel);
    auto *newFolder = new QPushButton(QStringLiteral("新建文件夹"), panel);
    auto *edit = new QPushButton(QStringLiteral("编辑"), panel);
    auto *remove = new QPushButton(QStringLiteral("删除"), panel);
    auto *open = new QPushButton(QStringLiteral("打开"), panel);
    for (QPushButton *button : {add, newFolder, edit, remove, open}) {
        button->setObjectName(QStringLiteral("ToolButton"));
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        footer->addWidget(button);
    }
    footer->addStretch(1);
    layout->addLayout(footer);

    auto pathOfCurrent = [this, tree]() -> QVector<int> {
        QTreeWidgetItem *item = tree->currentItem();
        if (!item)
            return {};
        return bookmarkPathFromKey(item->data(0, Qt::UserRole).toString());
    };
    auto parentOfCurrent = [this, tree]() -> QVector<int> {
        QTreeWidgetItem *item = tree->currentItem();
        if (!item)
            return {};
        const QVector<int> path = bookmarkPathFromKey(
            item->data(0, Qt::UserRole).toString());
        if (path.isEmpty())
            return {};
        const BookmarkNode *node = bookmarkNodeAt(path);
        if (node && node->type == BookmarkNode::Type::Folder)
            return path;
        QVector<int> parent = path;
        parent.removeLast();
        return parent;
    };

    std::function<bool(QTreeWidgetItem *)> applyFilter = [&](QTreeWidgetItem *item) {
        const QString query = search->text().trimmed();
        if (query.isEmpty()) {
            item->setHidden(false);
            return true;
        }
        bool match = item->text(0).contains(query, Qt::CaseInsensitive)
            || item->toolTip(0).contains(query, Qt::CaseInsensitive);
        bool childVisible = false;
        for (int i = 0; i < item->childCount(); ++i)
            childVisible = applyFilter(item->child(i)) || childVisible;
        const bool visible = match || childVisible;
        item->setHidden(!visible);
        if (visible)
            item->setExpanded(true);
        return visible;
    };

    std::function<void(QTreeWidgetItem *, const QVector<BookmarkNode> &, QVector<int>)>
        addNodes;
    addNodes = [&](QTreeWidgetItem *parentItem, const QVector<BookmarkNode> &nodes,
                   QVector<int> prefix) {
        for (int i = 0; i < nodes.size(); ++i) {
            const BookmarkNode &node = nodes.at(i);
            QVector<int> path = prefix;
            path.append(i);
            auto *item = parentItem ? new QTreeWidgetItem(parentItem)
                                    : new QTreeWidgetItem(tree);
            item->setText(0, node.name);
            item->setData(0, Qt::UserRole, bookmarkPathKey(path));
            const bool root = path.size() == 1;
            if (root) {
                QFont font = item->font(0);
                font.setBold(true);
                item->setFont(0, font);
            }
            if (node.type == BookmarkNode::Type::Folder) {
                const QString iconName = root && path.at(0) == 0
                    ? QStringLiteral("star") : QStringLiteral("folder");
                item->setIcon(0, IconFactory::icon(iconName,
                                                   QColor(QStringLiteral("#8f9a95")), 14));
                item->setToolTip(0, QString());
                addNodes(item, node.children, path);
                if (root && path.at(0) == 0)
                    item->setExpanded(true);
            } else {
                item->setIcon(0, IconFactory::icon(QStringLiteral("globe"),
                                                   QColor(QStringLiteral("#8f9a95")), 14));
                item->setToolTip(0, node.url.toString());
            }
        }
    };

    std::function<void()> rebuild = [&] {
        tree->clear();
        if (m_bookmarks.isEmpty()) {
            auto *empty = new QTreeWidgetItem(tree);
            empty->setText(0, QStringLiteral("暂无收藏"));
            empty->setFlags(Qt::NoItemFlags);
            return;
        }
        addNodes(nullptr, m_bookmarks, {});
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            applyFilter(tree->topLevelItem(i));
    };

    connect(search, &QLineEdit::textChanged, this, [&, applyFilter](const QString &) {
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            applyFilter(tree->topLevelItem(i));
    });
    connect(close, &SvgButton::clicked, &dialog, &QDialog::reject);
    connect(add, &QPushButton::clicked, this, [&] {
        addBookmarkInteractive(parentOfCurrent());
        rebuild();
    });
    connect(newFolder, &QPushButton::clicked, this, [&] {
        createBookmarkFolder(parentOfCurrent());
        rebuild();
    });
    connect(edit, &QPushButton::clicked, this, [&] {
        const QVector<int> path = pathOfCurrent();
        if (path.size() <= 1)
            return;
        editBookmarkNode(path);
        rebuild();
    });
    connect(remove, &QPushButton::clicked, this, [&] {
        const QVector<int> path = pathOfCurrent();
        if (path.size() <= 1)
            return;
        removeBookmarkNode(path);
        rebuild();
    });
    connect(open, &QPushButton::clicked, this, [&] {
        const QVector<int> path = pathOfCurrent();
        const BookmarkNode *node = bookmarkNodeAt(path);
        if (node && node->type == BookmarkNode::Type::Url) {
            openBookmark(node->url);
            dialog.accept();
        } else if (node) {
            if (QTreeWidgetItem *item = tree->currentItem())
                item->setExpanded(!item->isExpanded());
        }
    });
    connect(tree, &QTreeWidget::itemDoubleClicked, this,
            [&](QTreeWidgetItem *item, int) {
                const QVector<int> path = bookmarkPathFromKey(
                    item->data(0, Qt::UserRole).toString());
                const BookmarkNode *node = bookmarkNodeAt(path);
                if (node && node->type == BookmarkNode::Type::Url) {
                    openBookmark(node->url);
                    dialog.accept();
                } else if (node) {
                    item->setExpanded(!item->isExpanded());
                }
            });
    connect(syncEdge, &QPushButton::clicked, this, [&] {
        syncEdgeBookmarks();
        rebuild();
    });

    rebuild();
    const QPoint center = window()->mapToGlobal(
        QPoint((window()->width() - dialog.width()) / 2,
               (window()->height() - dialog.height()) / 2));
    dialog.move(center);
    dialog.exec();
}
ToolInfo makeBrowserTool()
{
    ToolInfo info;
    info.id = QStringLiteral("browser");
    info.name = QStringLiteral("浏览器");
    info.description = QStringLiteral("WebView2 浏览器、收藏栏与下载管理");
    info.category = QStringLiteral("网络");
    info.badge = QStringLiteral("WEB");
    info.icon = QStringLiteral("globe");
    info.scrollable = false;
    info.create = [](QWidget *parent) -> QWidget * { return new BrowserTool(parent); };
    return info;
}
