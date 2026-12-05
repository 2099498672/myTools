#include "ui/BookmarkBar.h"

#include "ui/IconFactory.h"

#include <QApplication>
#include <QClipboard>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>

#include <functional>

namespace {

QIcon menuIcon(const QString &name)
{
    return IconFactory::icon(name, QColor(QStringLiteral("#8f9a95")), 12);
}

} // namespace

BookmarkBar::BookmarkBar(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("BookmarkBar"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedHeight(38);

    m_layout = new QHBoxLayout(this);
    m_layout->setContentsMargins(8, 4, 8, 4);
    m_layout->setSpacing(6);

    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("BookmarksScroll"));
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_scroll->setFixedHeight(30);
    m_layout->addWidget(m_scroll, 1);

    auto *content = new QWidget(m_scroll);
    content->setObjectName(QStringLiteral("BookmarksList"));
    m_chipsLayout = new QHBoxLayout(content);
    m_chipsLayout->setContentsMargins(0, 0, 0, 0);
    m_chipsLayout->setSpacing(2);

    m_empty = new QLabel(QStringLiteral("暂无收藏 · 点击工具栏 ☆ 收藏当前页"), content);
    m_empty->setObjectName(QStringLiteral("BookmarkEmpty"));
    m_chipsLayout->addWidget(m_empty);
    m_chipsLayout->addStretch(1);
    m_scroll->setWidget(content);
}

void BookmarkBar::setRoots(const QVector<BookmarkNode> &roots)
{
    m_roots = roots;
    rebuild();
}

QMenu *BookmarkBar::buildFolderMenu(const QVector<BookmarkNode> &nodes)
{
    auto *menu = new QMenu(this);
    std::function<void(QMenu *, const QVector<BookmarkNode> &)> fill =
        [&](QMenu *target, const QVector<BookmarkNode> &children) {
            for (const BookmarkNode &node : children) {
                if (node.type == BookmarkNode::Type::Folder) {
                    QMenu *sub = target->addMenu(menuIcon(QStringLiteral("folder-open")),
                                                 node.name);
                    fill(sub, node.children);
                    if (node.children.isEmpty()) {
                        QAction *empty = sub->addAction(QStringLiteral("（空文件夹）"));
                        empty->setEnabled(false);
                    }
                } else {
                    QAction *action = target->addAction(menuIcon(QStringLiteral("globe")),
                                                         node.name);
                    action->setToolTip(node.url.toString());
                    connect(action, &QAction::triggered, this,
                            [this, url = node.url] { emit openRequested(url); });
                }
            }
        };
    fill(menu, nodes);
    if (menu->actions().isEmpty()) {
        QAction *empty = menu->addAction(QStringLiteral("（空文件夹）"));
        empty->setEnabled(false);
    }
    return menu;
}

void BookmarkBar::showFolderContextMenu(const QVector<int> &path,
                                        const QPoint &globalPos)
{
    QMenu menu(this);
    QAction *edit = menu.addAction(QStringLiteral("编辑文件夹"));
    QAction *newFolder = menu.addAction(QStringLiteral("新建子文件夹"));
    menu.addSeparator();
    QAction *remove = menu.addAction(QStringLiteral("删除文件夹"));
    QAction *chosen = menu.exec(globalPos);
    if (chosen == edit)
        emit editRequested(path);
    else if (chosen == newFolder)
        emit newFolderRequested(path);
    else if (chosen == remove)
        emit removeRequested(path);
}

QPushButton *BookmarkBar::createFolderChip(const BookmarkNode &node,
                                           const QVector<int> &path, bool otherRoot)
{
    auto *chip = new QPushButton(m_scroll->widget());
    chip->setObjectName(QStringLiteral("BookmarkFolderChip"));
    chip->setCursor(Qt::PointingHandCursor);
    chip->setFixedHeight(24);
    chip->setMaximumWidth(200);
    chip->setIcon(menuIcon(QStringLiteral("folder")));
    chip->setIconSize(QSize(12, 12));
    chip->setText(QFontMetrics(chip->font()).elidedText(
        node.name.isEmpty() ? QStringLiteral("未命名") : node.name,
        Qt::ElideRight, 145));

    int itemCount = 0;
    std::function<void(const QVector<BookmarkNode> &)> count =
        [&](const QVector<BookmarkNode> &nodes) {
            for (const BookmarkNode &child : nodes) {
                if (child.type == BookmarkNode::Type::Url)
                    ++itemCount;
                else
                    count(child.children);
            }
        };
    count(node.children);
    chip->setToolTip(QStringLiteral("%1 · %2 个收藏").arg(node.name).arg(itemCount));

    QMenu *menu = buildFolderMenu(node.children);
    m_menus.append(menu);
    connect(chip, &QPushButton::clicked, this, [chip, menu] {
        menu->popup(chip->mapToGlobal(QPoint(0, chip->height())));
    });

    if (!otherRoot) {
        chip->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(chip, &QPushButton::customContextMenuRequested, this,
                [this, path, chip](const QPoint &pos) {
                    showFolderContextMenu(path, chip->mapToGlobal(pos));
                });
    }

    return chip;
}

void BookmarkBar::rebuild()
{
    for (QMenu *menu : m_menus) {
        menu->hide();
        menu->deleteLater();
    }
    m_menus.clear();

    while (QLayoutItem *entry = m_chipsLayout->takeAt(0)) {
        if (QWidget *widget = entry->widget()) {
            if (widget != m_empty) {
                widget->hide();
                widget->deleteLater();
            }
        }
        delete entry;
    }

    if (m_otherChip) {
        m_layout->removeWidget(m_otherChip);
        m_otherChip->hide();
        m_otherChip->deleteLater();
        m_otherChip = nullptr;
    }

    const QVector<BookmarkNode> barChildren =
        m_roots.isEmpty() ? QVector<BookmarkNode>() : m_roots.at(0).children;

    if (barChildren.isEmpty()) {
        m_empty->show();
        m_chipsLayout->addWidget(m_empty);
    } else {
        m_empty->hide();
        for (int i = 0; i < barChildren.size(); ++i) {
            const BookmarkNode &node = barChildren.at(i);
            const QVector<int> path{0, i};
            if (node.type == BookmarkNode::Type::Folder) {
                m_chipsLayout->addWidget(createFolderChip(node, path, false));
            } else {
                auto *chip = new QPushButton(m_scroll->widget());
                chip->setObjectName(QStringLiteral("BookmarkChip"));
                chip->setCursor(Qt::PointingHandCursor);
                chip->setFixedHeight(24);
                chip->setMaximumWidth(200);
                chip->setIcon(menuIcon(QStringLiteral("globe")));
                chip->setIconSize(QSize(12, 12));
                chip->setText(QFontMetrics(chip->font()).elidedText(
                    node.name, Qt::ElideRight, 145));
                chip->setToolTip(node.url.toString());
                chip->setContextMenuPolicy(Qt::CustomContextMenu);
                connect(chip, &QPushButton::clicked, this,
                        [this, url = node.url] { emit openRequested(url); });
                connect(chip, &QPushButton::customContextMenuRequested, this,
                        [this, path, chip, url = node.url](const QPoint &pos) {
                            QMenu menu(this);
                            QAction *open = menu.addAction(QStringLiteral("打开"));
                            QAction *edit = menu.addAction(QStringLiteral("编辑"));
                            QAction *remove = menu.addAction(QStringLiteral("删除"));
                            menu.addSeparator();
                            QAction *copy = menu.addAction(QStringLiteral("复制链接"));
                            QAction *chosen = menu.exec(chip->mapToGlobal(pos));
                            if (chosen == open)
                                emit openRequested(url);
                            else if (chosen == edit)
                                emit editRequested(path);
                            else if (chosen == remove)
                                emit removeRequested(path);
                            else if (chosen == copy)
                                QApplication::clipboard()->setText(url.toString());
                        });
                m_chipsLayout->addWidget(chip);
            }
        }
    }

    m_chipsLayout->addStretch(1);

    if (m_roots.size() > 1) {
        m_otherChip = createFolderChip(m_roots.at(1), {1}, true);
        m_layout->addWidget(m_otherChip, 0, Qt::AlignVCenter);
    }
}
