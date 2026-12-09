#include "tools/FileExplorerTool.h"

#include "core/ToolRegistry.h"
#include "tools/TerminalTool.h"
#include "ui/IconFactory.h"
#include "ui/SvgButton.h"
#include "ui/Theme.h"
#include "ui/ToolScaffold.h"
#include "ui/UiKit.h"
#include "ui/WorkspaceView.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QProgressDialog>
#include <QSplitter>
#include <QStandardPaths>
#include <QTimer>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

#include <functional>
#include <memory>

namespace {

constexpr int kSidebarWidth = 176;

QString displayNameForPath(const QString &path)
{
    if (path == QDir::homePath())
        return QStringLiteral("主目录");
    return QDir::toNativeSeparators(path);
}

} // namespace

FileExplorerTool::FileExplorerTool(QWidget *parent, bool pickerMode,
                                   const QStringList &nameFilters)
    : QWidget(parent)
    , m_pickerMode(pickerMode)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_scaffold = new ToolScaffold(this);
    layout->addWidget(m_scaffold);

    auto *toolbar = m_scaffold->toolbar();

    m_back = UiKit::iconButton(QStringLiteral("arrow-left"), QStringLiteral("后退"), this);
    m_forward = UiKit::iconButton(QStringLiteral("arrow-right"), QStringLiteral("前进"), this);
    auto *up = UiKit::iconButton(QStringLiteral("arrow-up"), QStringLiteral("上一级"), this);
    auto *refresh = UiKit::iconButton(QStringLiteral("refresh"), QStringLiteral("刷新"), this);
    toolbar->addWidget(m_back);
    toolbar->addWidget(m_forward);
    toolbar->addWidget(up);
    toolbar->addWidget(refresh);

    m_address = new QLineEdit(this);
    m_address->setObjectName(QStringLiteral("PathEdit"));
    m_address->setPlaceholderText(QStringLiteral("输入路径后回车"));
    toolbar->addWidget(m_address, 1);

    auto *compress = UiKit::iconButton(QStringLiteral("archive"),
                                       QStringLiteral("压缩所选为 7z"), this);
    auto *extract = UiKit::iconButton(QStringLiteral("folder-open"),
                                      QStringLiteral("解压所选 7z"), this);
    toolbar->addWidget(compress);
    toolbar->addWidget(extract);
    if (m_pickerMode) {
        compress->hide();
        extract->hide();
    }

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setObjectName(QStringLiteral("ExplorerSplit"));
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(6);

    m_places = new QListWidget(splitter);
    m_places->setObjectName(QStringLiteral("ExplorerSidebar"));
    m_places->setFixedWidth(kSidebarWidth);
    m_places->setFrameShape(QFrame::NoFrame);
    m_places->setSpacing(2);
    m_places->setIconSize(QSize(14, 14));
    splitter->addWidget(m_places);

    m_view = new QTreeView(splitter);
    m_view->setObjectName(QStringLiteral("ExplorerView"));
    m_view->setFrameShape(QFrame::NoFrame);
    m_view->setRootIsDecorated(false);
    m_view->setItemsExpandable(false);
    m_view->setUniformRowHeights(true);
    m_view->setAlternatingRowColors(false);
    m_view->setSelectionMode(m_pickerMode ? QAbstractItemView::SingleSelection
                                          : QAbstractItemView::ExtendedSelection);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setAllColumnsShowFocus(true);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_view->setSortingEnabled(true);
    m_view->setDragEnabled(!m_pickerMode);
    m_view->setDragDropMode(m_pickerMode ? QAbstractItemView::NoDragDrop
                                         : QAbstractItemView::DragOnly);
    m_view->setDefaultDropAction(Qt::CopyAction);
    m_view->setContextMenuPolicy(m_pickerMode ? Qt::NoContextMenu
                                              : Qt::CustomContextMenu);
    splitter->addWidget(m_view);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({kSidebarWidth, 900});

    m_scaffold->content()->addWidget(splitter, 1);

    m_model = new QFileSystemModel(this);
    // Name filters only apply to files. Keep AllDirs so folders are always
    // visible and the user can navigate into them to reach matching files.
    m_model->setFilter(QDir::AllEntries | QDir::AllDirs | QDir::NoDotAndDotDot);
    m_model->setReadOnly(true);
    if (!nameFilters.isEmpty()) {
        m_model->setNameFilters(nameFilters);
        m_model->setNameFilterDisables(false);
    }
    m_view->setModel(m_model);

    // Configure sections after installing the model: assigning a model can
    // recreate the header sections and reset resize modes, which previously
    // left the Name column narrow with an empty header area on the right.
    QHeaderView *header = m_view->header();
    header->setStretchLastSection(false);
    header->setSectionsMovable(false);
    header->setHighlightSections(false);
    // The Name column is the stretched section; Qt would draw the sort arrow
    // at that section's far-right edge, next to "Size". Keep the header clean
    // and use the list order / clickable headers for sorting instead.
    header->setSortIndicatorShown(false);
    header->setSectionResizeMode(0, QHeaderView::Stretch);
    header->setSectionResizeMode(1, QHeaderView::Fixed);
    header->setSectionResizeMode(2, QHeaderView::Fixed);
    header->setSectionResizeMode(3, QHeaderView::Fixed);
    m_view->setColumnWidth(1, 90);
    m_view->setColumnWidth(2, 110);
    m_view->setColumnWidth(3, 160);
    m_view->sortByColumn(0, Qt::AscendingOrder);
    m_view->viewport()->installEventFilter(this);

    const QString home = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    addPlace(displayNameForPath(home), home, QStringLiteral("folder"));
    const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (!desktop.isEmpty())
        addPlace(QStringLiteral("桌面"), desktop, QStringLiteral("folder"));
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (!documents.isEmpty())
        addPlace(QStringLiteral("文档"), documents, QStringLiteral("folder"));
    const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (!downloads.isEmpty())
        addPlace(QStringLiteral("下载"), downloads, QStringLiteral("folder"));
    for (const QFileInfo &drive : QDir::drives())
        addPlace(drive.filePath(), drive.filePath(), QStringLiteral("monitor"));

    connect(m_places, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        navigateTo(item->data(Qt::UserRole).toString());
    });
    connect(m_address, &QLineEdit::returnPressed, this, [this] {
        navigateTo(m_address->text());
    });
    connect(m_back, &SvgButton::clicked, this, &FileExplorerTool::goBack);
    connect(m_forward, &SvgButton::clicked, this, &FileExplorerTool::goForward);
    connect(up, &SvgButton::clicked, this, &FileExplorerTool::goUp);
    connect(refresh, &SvgButton::clicked, this, &FileExplorerTool::refreshView);
    connect(compress, &SvgButton::clicked, this, &FileExplorerTool::compressSelection);
    connect(extract, &SvgButton::clicked, this, &FileExplorerTool::extractSelection);
    connect(m_view, &QTreeView::doubleClicked, this, &FileExplorerTool::openIndex);
    if (!m_pickerMode) {
        connect(m_view, &QTreeView::customContextMenuRequested, this,
                &FileExplorerTool::showContextMenu);
    }
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            [this] {
                updateFooter();
                emit selectionChanged();
            });
    connect(m_model, &QFileSystemModel::directoryLoaded, this, [this](const QString &path) {
        if (QDir::cleanPath(path) == QDir::cleanPath(m_currentPath))
            updateFooter();
    });

    navigateTo(home.isEmpty() ? QDir::rootPath() : home);
}

bool FileExplorerTool::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view->viewport() && event->type() == QEvent::Resize)
        updateColumnsForWidth(m_view->viewport()->width());
    return QWidget::eventFilter(watched, event);
}

void FileExplorerTool::updateColumnsForWidth(int width)
{
    if (width <= 0)
        return;

    // Keep the Name column readable when the tool is split or resized. Hide
    // lower-priority metadata first instead of squeezing file names to "...".
    constexpr int kNameMinWidth = 220;
    constexpr int kSizeWidth = 120;
    constexpr int kTypeWidth = 140;
    constexpr int kDateWidth = 190;

    const bool showSize = width >= kNameMinWidth + kSizeWidth;
    const bool showType = width >= kNameMinWidth + kSizeWidth + kTypeWidth;
    const bool showDate =
        width >= kNameMinWidth + kSizeWidth + kTypeWidth + kDateWidth;

    if (m_view->isColumnHidden(1) != !showSize)
        m_view->setColumnHidden(1, !showSize);
    if (m_view->isColumnHidden(2) != !showType)
        m_view->setColumnHidden(2, !showType);
    if (m_view->isColumnHidden(3) != !showDate)
        m_view->setColumnHidden(3, !showDate);
}

void FileExplorerTool::setInitialDirectory(const QString &path)
{
    const QFileInfo info(path);
    if (info.isDir())
        navigateTo(info.absoluteFilePath());
    else if (info.exists())
        navigateTo(info.absolutePath());
}

void FileExplorerTool::setInitialFile(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        setInitialDirectory(info.absolutePath());
        return;
    }

    const QString target = info.absoluteFilePath();
    navigateTo(info.absolutePath());

    auto attempts = std::make_shared<int>(0);
    auto selectTarget = std::make_shared<std::function<void()>>();
    *selectTarget = [this, target, attempts, selectTarget] {
        const QModelIndex index = m_model->index(target);
        if (index.isValid()) {
            m_view->setCurrentIndex(index);
            if (m_view->selectionModel()) {
                m_view->selectionModel()->select(
                    index,
                    QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            }
            m_view->scrollTo(index, QAbstractItemView::PositionAtCenter);
            m_view->setFocus();
            return;
        }
        if (++(*attempts) < 12)
            QTimer::singleShot(80, this, *selectTarget);
    };
    (*selectTarget)();
}

QString FileExplorerTool::selectedPath() const
{
    return selectedPaths().value(0);
}

void FileExplorerTool::addPlace(const QString &title, const QString &path, const QString &icon)
{
    auto *item = new QListWidgetItem(IconFactory::icon(icon, Theme::Muted, 14), title, m_places);
    item->setData(Qt::UserRole, path);
    item->setToolTip(QDir::toNativeSeparators(path));
    item->setSizeHint(QSize(0, 30));
}

void FileExplorerTool::navigateTo(const QString &path, bool addHistory)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isDir()) {
        m_scaffold->setFooterText(QStringLiteral("路径不存在：%1").arg(path));
        m_address->setText(QDir::toNativeSeparators(m_currentPath));
        return;
    }

    const QString normalized = QDir::cleanPath(info.absoluteFilePath());
    m_currentPath = normalized;
    m_model->setRootPath(normalized);
    m_view->setRootIndex(m_model->index(normalized));
    m_view->setColumnWidth(1, 90);
    m_view->setColumnWidth(2, 110);
    m_view->setColumnWidth(3, 160);
    m_address->setText(QDir::toNativeSeparators(normalized));

    if (addHistory) {
        if (m_historyIndex < 0 || m_history.value(m_historyIndex) != normalized) {
            while (m_history.size() > m_historyIndex + 1)
                m_history.removeLast();
            m_history.append(normalized);
            m_historyIndex = m_history.size() - 1;
        }
    }

    m_back->setEnabled(m_historyIndex > 0);
    m_forward->setEnabled(m_historyIndex + 1 < m_history.size());

    QTimer::singleShot(0, this, [this, normalized] {
        const QModelIndex root = m_model->index(normalized);
        if (root.isValid())
            m_view->setRootIndex(root);
    });

    updateFooter();
}

void FileExplorerTool::goBack()
{
    if (m_historyIndex <= 0)
        return;
    --m_historyIndex;
    navigateTo(m_history.at(m_historyIndex), false);
}

void FileExplorerTool::goForward()
{
    if (m_historyIndex + 1 >= m_history.size())
        return;
    ++m_historyIndex;
    navigateTo(m_history.at(m_historyIndex), false);
}

void FileExplorerTool::goUp()
{
    QDir dir(m_currentPath);
    if (dir.cdUp())
        navigateTo(dir.absolutePath());
}

void FileExplorerTool::refreshView()
{
    m_model->setRootPath(m_currentPath);
    navigateTo(m_currentPath, false);
}

void FileExplorerTool::openIndex(const QModelIndex &index)
{
    if (!index.isValid())
        return;
    const QString path = m_model->filePath(index);
    if (m_model->isDir(index)) {
        navigateTo(path);
        return;
    }
    if (m_pickerMode) {
        emit fileActivated(path);
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

QStringList FileExplorerTool::selectedPaths() const
{
    QStringList paths;
    if (!m_view->selectionModel())
        return paths;
    const QModelIndexList rows = m_view->selectionModel()->selectedRows(0);
    for (const QModelIndex &index : rows)
        paths.append(m_model->filePath(index));
    return paths;
}

void FileExplorerTool::updateFooter()
{
    const int count = m_view->rootIndex().isValid() ? m_model->rowCount(m_view->rootIndex()) : 0;
    const int selected = selectedPaths().size();
    QString text = QStringLiteral("%1 项").arg(count);
    if (selected > 0)
        text += QStringLiteral(" · 已选择 %1 项").arg(selected);
    text += QStringLiteral(" · ") + QDir::toNativeSeparators(m_currentPath);
    text += m_pickerMode ? QStringLiteral(" · 双击文件选择")
                         : QStringLiteral(" · 可拖到终端插入路径");
    m_scaffold->setFooterText(text);
}

void FileExplorerTool::showContextMenu(const QPoint &pos)
{
    if (m_pickerMode)
        return;

    const QModelIndex index = m_view->indexAt(pos);
    if (index.isValid()) {
        // Match Explorer: right-clicking an unselected item selects it first;
        // right-clicking a selected item keeps the existing multi-selection.
        if (!m_view->selectionModel()->isSelected(index)) {
            m_view->selectionModel()->select(
                index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            m_view->setCurrentIndex(index);
        }
    } else {
        // Empty space shows folder actions only, so clear the file selection.
        m_view->selectionModel()->clearSelection();
        m_view->setCurrentIndex(QModelIndex());
    }

    const QStringList paths = index.isValid() ? selectedPaths() : QStringList();
    const QString clickedPath = index.isValid() ? m_model->filePath(index) : m_currentPath;
    const QString terminalDirectory =
        QFileInfo(clickedPath).isDir() ? clickedPath : m_currentPath;

    QMenu menu(this);
    QAction *openAction = nullptr;
    if (!paths.isEmpty()) {
        openAction = menu.addAction(QStringLiteral("打开"));
        menu.addAction(QStringLiteral("在终端中打开"), this,
                       [this, terminalDirectory] { openInTerminal(terminalDirectory); });
        menu.addAction(QStringLiteral("复制文件地址"), this,
                       &FileExplorerTool::copySelectionPaths);
        QAction *renameAction = menu.addAction(QStringLiteral("重命名"), this,
                                               &FileExplorerTool::renameSelection);
        renameAction->setEnabled(paths.size() == 1);
        menu.addAction(QStringLiteral("删除"), this, &FileExplorerTool::deleteSelection);
        menu.addSeparator();

        menu.addAction(QStringLiteral("压缩为 7z…"), this,
                       &FileExplorerTool::compressSelection);
        QAction *extractAction = menu.addAction(QStringLiteral("解压到…"), this,
                                                &FileExplorerTool::extractSelection);
        bool has7z = false;
        for (const QString &path : paths) {
            if (QFileInfo(path).suffix().compare(QStringLiteral("7z"), Qt::CaseInsensitive) == 0)
                has7z = true;
        }
        extractAction->setEnabled(has7z);
    } else {
        menu.addAction(QStringLiteral("在终端中打开"), this,
                       [this] { openInTerminal(m_currentPath); });
        menu.addAction(QStringLiteral("新建文件夹"), this, &FileExplorerTool::createFolder);
        menu.addAction(QStringLiteral("刷新"), this, &FileExplorerTool::refreshView);
    }

    QAction *chosen = menu.exec(m_view->viewport()->mapToGlobal(pos));
    if (chosen && chosen == openAction && index.isValid())
        openIndex(index);
}

void FileExplorerTool::openInTerminal(const QString &directory)
{
    QFileInfo info(directory);
    const QString path = info.isDir() ? info.absoluteFilePath() : m_currentPath;
    if (!QFileInfo(path).isDir())
        return;

    for (QWidget *widget = parentWidget(); widget; widget = widget->parentWidget()) {
        if (auto *workspace = qobject_cast<WorkspaceView *>(widget)) {
            workspace->openToolNewTab(
                QStringLiteral("terminal"), [path](QWidget *view) {
                    if (auto *terminal = qobject_cast<TerminalTool *>(view))
                        terminal->setStartupDirectory(path);
                });
            return;
        }
    }
    m_scaffold->setFooterText(QStringLiteral("无法在当前工作区打开终端"));
}

void FileExplorerTool::copySelectionPaths()
{
    const QStringList paths = selectedPaths();
    if (paths.isEmpty())
        return;

    QStringList nativePaths;
    nativePaths.reserve(paths.size());
    for (const QString &path : paths)
        nativePaths.append(QDir::toNativeSeparators(path));

    QApplication::clipboard()->setText(nativePaths.join(QLatin1Char('\n')));
    m_scaffold->setFooterText(
        paths.size() == 1
            ? QStringLiteral("已复制文件地址")
            : QStringLiteral("已复制 %1 个地址").arg(paths.size()));
}

void FileExplorerTool::renameSelection()
{
    const QStringList paths = selectedPaths();
    if (paths.size() != 1)
        return;

    const QFileInfo info(paths.first());
    bool ok = false;
    const QString name = UiKit::promptText(this, QStringLiteral("重命名"),
                                           QStringLiteral("新名称"), info.fileName(), &ok);
    if (!ok || name == info.fileName())
        return;

    const QString target = QDir(info.absolutePath()).filePath(name);
    if (!QFile::rename(info.absoluteFilePath(), target)) {
        QMessageBox::warning(this, QStringLiteral("重命名失败"),
                             QStringLiteral("无法重命名为 %1").arg(name));
        return;
    }
    refreshView();
}

void FileExplorerTool::deleteSelection()
{
    const QStringList paths = selectedPaths();
    if (paths.isEmpty())
        return;
    if (!UiKit::confirm(this, QStringLiteral("删除"),
                        QStringLiteral("确定删除选中的 %1 项？此操作不可撤销。").arg(paths.size()),
                        QStringLiteral("删除"))) {
        return;
    }

    int failed = 0;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        const bool success = info.isDir() ? QDir(path).removeRecursively() : QFile::remove(path);
        if (!success)
            ++failed;
    }
    if (failed > 0)
        QMessageBox::warning(this, QStringLiteral("删除失败"),
                             QStringLiteral("有 %1 项未能删除").arg(failed));
    refreshView();
}

void FileExplorerTool::createFolder()
{
    bool ok = false;
    const QString name = UiKit::promptText(this, QStringLiteral("新建文件夹"),
                                           QStringLiteral("文件夹名称"),
                                           QStringLiteral("新建文件夹"), &ok);
    if (!ok)
        return;
    if (!QDir(m_currentPath).mkdir(name)) {
        QMessageBox::warning(this, QStringLiteral("创建失败"),
                             QStringLiteral("无法创建文件夹 %1").arg(name));
        return;
    }
    refreshView();
}

QString FileExplorerTool::sevenZipEngine() const
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList bundled = {
        appDir + QStringLiteral("/tools/7zr.exe"),
        appDir + QStringLiteral("/tools/7za.exe"),
        appDir + QStringLiteral("/tools/7z.exe"),
    };
    for (const QString &path : bundled) {
        if (QFileInfo::exists(path))
            return path;
    }
    for (const QString &name : {QStringLiteral("7zr"), QStringLiteral("7za"),
                                QStringLiteral("7z")}) {
        const QString path = QStandardPaths::findExecutable(name);
        if (!path.isEmpty())
            return path;
    }
    return {};
}

bool FileExplorerTool::runSevenZip(const QStringList &arguments, const QString &workingDir,
                                   const QString &title)
{
    const QString engine = sevenZipEngine();
    if (engine.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("缺少 7-Zip 引擎"),
                             QStringLiteral("未找到 7zr.exe。请确认 tools/7zr.exe 与程序放在一起。"));
        return false;
    }

    QProcess process;
    process.setWorkingDirectory(workingDir);
    process.setProgram(engine);
    process.setArguments(arguments);
    process.start();
    if (!process.waitForStarted(3000)) {
        QMessageBox::warning(this, QStringLiteral("7-Zip"), process.errorString());
        return false;
    }

    QProgressDialog dialog(title, QStringLiteral("取消"), 0, 0, this);
    dialog.setWindowTitle(QStringLiteral("7-Zip"));
    dialog.setWindowModality(Qt::WindowModal);
    dialog.setMinimumDuration(0);
    dialog.setAutoClose(false);
    dialog.setAutoReset(false);
    dialog.show();

    bool canceled = false;
    while (process.state() != QProcess::NotRunning) {
        process.waitForFinished(80);
        QApplication::processEvents(QEventLoop::AllEvents, 30);
        if (dialog.wasCanceled()) {
            canceled = true;
            process.kill();
            process.waitForFinished(1000);
            break;
        }
    }
    dialog.close();

    if (canceled) {
        m_scaffold->setFooterText(QStringLiteral("操作已取消"));
        return false;
    }

    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QString error = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
        QMessageBox::warning(this, QStringLiteral("7-Zip 失败"),
                             error.isEmpty() ? QStringLiteral("7-Zip 返回了错误。") : error);
        return false;
    }

    return true;
}

void FileExplorerTool::compressSelection()
{
    const QStringList paths = selectedPaths();
    if (paths.isEmpty()) {
        m_scaffold->setFooterText(QStringLiteral("请先选择文件或文件夹"));
        return;
    }
    if (sevenZipEngine().isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("缺少 7-Zip 引擎"),
                             QStringLiteral("未找到 7zr.exe。请确认 tools/7zr.exe 与程序放在一起。"));
        return;
    }

    QString baseName;
    if (paths.size() == 1)
        baseName = QFileInfo(paths.first()).completeBaseName();
    if (baseName.isEmpty())
        baseName = QFileInfo(m_currentPath).fileName();
    if (baseName.isEmpty())
        baseName = QStringLiteral("archive");

    bool ok = false;
    QString name = UiKit::promptText(this, QStringLiteral("压缩为 7z"),
                                     QStringLiteral("压缩包名称"),
                                     baseName + QStringLiteral(".7z"), &ok);
    if (!ok)
        return;
    name = QFileInfo(name).fileName();
    if (!name.endsWith(QStringLiteral(".7z"), Qt::CaseInsensitive))
        name += QStringLiteral(".7z");

    const QString archive = QDir(m_currentPath).filePath(name);
    if (QFileInfo::exists(archive)) {
        if (!UiKit::confirm(this, QStringLiteral("覆盖压缩包"),
                            QStringLiteral("%1 已存在，是否覆盖？").arg(name),
                            QStringLiteral("覆盖"))) {
            return;
        }
        QFile::remove(archive);
    }

    QStringList relative;
    int length = 0;
    for (const QString &path : paths) {
        const QString item = QFileInfo(path).fileName();
        relative.append(item);
        length += item.size() + 1;
    }
    if (length > 7000) {
        QMessageBox::information(this, QStringLiteral("选择过多"),
                                 QStringLiteral("一次选择的文件过多，请分批压缩。"));
        return;
    }

    QStringList arguments{QStringLiteral("a"), QStringLiteral("-t7z"),
                          QStringLiteral("-mx=5"), QStringLiteral("-y"), archive};
    for (const QString &item : relative)
        arguments.append(item);

    if (!runSevenZip(arguments, m_currentPath, QStringLiteral("正在压缩…")))
        return;

    m_scaffold->setFooterText(QStringLiteral("压缩完成：%1").arg(name));
    refreshView();
}

void FileExplorerTool::extractSelection()
{
    const QStringList paths = selectedPaths();
    QString archive;
    for (const QString &path : paths) {
        if (QFileInfo(path).suffix().compare(QStringLiteral("7z"), Qt::CaseInsensitive) == 0) {
            archive = path;
            break;
        }
    }
    if (archive.isEmpty()) {
        m_scaffold->setFooterText(QStringLiteral("请选择一个 .7z 压缩包"));
        return;
    }
    if (sevenZipEngine().isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("缺少 7-Zip 引擎"),
                             QStringLiteral("未找到 7zr.exe。请确认 tools/7zr.exe 与程序放在一起。"));
        return;
    }

    const QFileInfo info(archive);
    const QString defaultDir = QDir(m_currentPath).filePath(info.completeBaseName());
    const QString destination = QFileDialog::getExistingDirectory(
        this, QStringLiteral("解压到"), defaultDir, QFileDialog::ShowDirsOnly);
    if (destination.isEmpty())
        return;

    QDir().mkpath(destination);

    const QStringList arguments{
        QStringLiteral("x"), QStringLiteral("-y"),
        QStringLiteral("-o") + QDir::toNativeSeparators(destination), archive};

    if (!runSevenZip(arguments, m_currentPath, QStringLiteral("正在解压…")))
        return;

    m_scaffold->setFooterText(QStringLiteral("已解压到 %1")
                                  .arg(QDir::toNativeSeparators(destination)));
    if (QDir(destination).absolutePath().startsWith(QDir(m_currentPath).absolutePath()))
        refreshView();
}

ToolInfo makeFileExplorerTool()
{
    ToolInfo info;
    info.id = QStringLiteral("explorer");
    info.name = QStringLiteral("文件资源管理器");
    info.description = QStringLiteral("浏览文件、拖出路径、压缩与解压");
    info.category = QStringLiteral("文件");
    info.badge = QStringLiteral("FM");
    info.icon = QStringLiteral("folder");
    info.scrollable = false;
    info.create = [](QWidget *parent) -> QWidget * { return new FileExplorerTool(parent); };
    return info;
}
