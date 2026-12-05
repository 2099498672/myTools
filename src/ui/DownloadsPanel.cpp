#include "ui/DownloadsPanel.h"

#include "ui/IconFactory.h"
#include "ui/SvgButton.h"
#include "ui/UiKit.h"

#include <algorithm>
#include <QFile>
#include <QFileInfo>
#include <QFontMetrics>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

DownloadsPanel::DownloadsPanel(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("DownloadsPanel"));
    setWindowFlags(Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedWidth(460);
    setMaximumHeight(580);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(14, 14, 14, 14);
    outer->setSpacing(0);

    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("DownloadsCard"));
    card->setAttribute(Qt::WA_StyledBackground, true);
    auto *shadow = new QGraphicsDropShadowEffect(card);
    shadow->setBlurRadius(28);
    shadow->setOffset(0, 8);
    shadow->setColor(QColor(0, 0, 0, 150));
    card->setGraphicsEffect(shadow);
    outer->addWidget(card);

    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(16, 14, 16, 14);
    cardLayout->setSpacing(10);

    auto *header = new QHBoxLayout;
    header->setSpacing(6);
    auto *title = new QLabel(QStringLiteral("下载"), card);
    title->setObjectName(QStringLiteral("DownloadTitle"));
    header->addWidget(title);
    header->addStretch(1);

    auto *folderButton = new QPushButton(QStringLiteral("打开文件夹"), card);
    folderButton->setObjectName(QStringLiteral("DownloadHeaderButton"));
    folderButton->setCursor(Qt::PointingHandCursor);
    header->addWidget(folderButton);

    m_clear = new QPushButton(QStringLiteral("清空"), card);
    m_clear->setObjectName(QStringLiteral("DownloadHeaderButton"));
    m_clear->setCursor(Qt::PointingHandCursor);
    m_clear->setEnabled(false);
    header->addWidget(m_clear);
    cardLayout->addLayout(header);

    auto *separator = new QFrame(card);
    separator->setObjectName(QStringLiteral("DownloadSeparator"));
    separator->setFixedHeight(1);
    cardLayout->addWidget(separator);

    m_scroll = new QScrollArea(card);
    m_scroll->setObjectName(QStringLiteral("DownloadsScroll"));
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_scroll->setFixedHeight(90);
    cardLayout->addWidget(m_scroll);

    auto *content = new QWidget(m_scroll);
    content->setObjectName(QStringLiteral("DownloadsList"));
    m_listLayout = new QVBoxLayout(content);
    m_listLayout->setContentsMargins(0, 0, 0, 0);
    m_listLayout->setSpacing(6);

    m_empty = new QLabel(QStringLiteral("暂无下载记录"), content);
    m_empty->setObjectName(QStringLiteral("DownloadEmpty"));
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setMinimumHeight(76);
    m_listLayout->addWidget(m_empty);
    m_listLayout->addStretch(1);

    m_scroll->setWidget(content);

    connect(m_clear, &QPushButton::clicked, this, &DownloadsPanel::clearRequested);
    connect(folderButton, &QPushButton::clicked, this,
            &DownloadsPanel::openDownloadsFolderRequested);
}

void DownloadsPanel::setItems(const QVector<DownloadItem> &items)
{
    const bool structureSame = sameStructure(items);
    m_items = items;
    if (structureSame)
        updateRows();
    else
        rebuild();
}

bool DownloadsPanel::sameStructure(const QVector<DownloadItem> &items) const
{
    if (items.size() != m_items.size())
        return false;
    for (int i = 0; i < items.size(); ++i) {
        if (items.at(i).id != m_items.at(i).id || items.at(i).state != m_items.at(i).state)
            return false;
    }
    return true;
}

void DownloadsPanel::rebuild()
{
    while (QLayoutItem *entry = m_listLayout->takeAt(0)) {
        if (QWidget *widget = entry->widget()) {
            if (widget != m_empty) {
                widget->hide();
                widget->deleteLater();
            }
        }
        delete entry;
    }
    m_rows.clear();

    const bool empty = m_items.isEmpty();
    if (empty) {
        m_empty->show();
        m_listLayout->addWidget(m_empty);
    } else {
        m_empty->hide();
        for (const DownloadItem &item : m_items) {
            auto *row = new QFrame(m_scroll->widget());
            row->setObjectName(QStringLiteral("DownloadRow"));
            row->setAttribute(Qt::WA_StyledBackground, true);
            auto *rowLayout = new QHBoxLayout(row);
            rowLayout->setContentsMargins(10, 8, 8, 8);
            rowLayout->setSpacing(10);

            auto *icon = new QLabel(row);
            icon->setFixedSize(20, 20);
            icon->setAlignment(Qt::AlignCenter);
            icon->setPixmap(IconFactory::pixmap(QStringLiteral("file"),
                                                QColor(QStringLiteral("#8b948f")), 18,
                                                devicePixelRatioF()));
            rowLayout->addWidget(icon, 0, Qt::AlignTop);

            auto *textColumn = new QVBoxLayout;
            textColumn->setSpacing(2);

            auto *name = new QLabel(row);
            name->setObjectName(QStringLiteral("DownloadName"));
            const QString fullName = item.fileName.isEmpty() ? QStringLiteral("文件")
                                                             : item.fileName;
            name->setText(QFontMetrics(name->font()).elidedText(fullName, Qt::ElideMiddle, 250));
            name->setToolTip(item.filePath.isEmpty() ? fullName : item.filePath);
            textColumn->addWidget(name);

            auto *meta = new QLabel(statusText(item), row);
            meta->setObjectName(QStringLiteral("DownloadMeta"));
            textColumn->addWidget(meta);

            QProgressBar *progress = nullptr;
            if (item.state == DownloadItem::State::Downloading) {
                progress = new QProgressBar(row);
                progress->setObjectName(QStringLiteral("DownloadProgress"));
                progress->setTextVisible(false);
                progress->setFixedHeight(5);
                if (item.total > 0) {
                    progress->setRange(0, 100);
                    progress->setValue(int(item.received * 100 / item.total));
                } else {
                    progress->setRange(0, 0);
                }
                textColumn->addWidget(progress);
            }

            rowLayout->addLayout(textColumn, 1);

            if (item.state == DownloadItem::State::Downloading) {
                auto *cancel = UiKit::iconButton(QStringLiteral("close"),
                                                 QStringLiteral("取消下载"), row, 26, 13);
                connect(cancel, &SvgButton::clicked, this,
                        [this, id = item.id] { emit cancelRequested(id); });
                rowLayout->addWidget(cancel, 0, Qt::AlignVCenter);
            } else {
                if (item.state == DownloadItem::State::Completed
                    && !item.filePath.isEmpty() && QFile::exists(item.filePath)) {
                    auto *open = UiKit::iconButton(QStringLiteral("file"),
                                                   QStringLiteral("打开文件"), row, 26, 13);
                    connect(open, &SvgButton::clicked, this,
                            [this, id = item.id] { emit openRequested(id); });
                    rowLayout->addWidget(open, 0, Qt::AlignVCenter);
                }
                if (!item.filePath.isEmpty()) {
                    auto *folder = UiKit::iconButton(QStringLiteral("folder-open"),
                                                     QStringLiteral("打开所在文件夹"), row, 26, 13);
                    connect(folder, &SvgButton::clicked, this,
                            [this, id = item.id] { emit folderRequested(id); });
                    rowLayout->addWidget(folder, 0, Qt::AlignVCenter);
                }
            }

            m_listLayout->addWidget(row);
            m_rows.insert(item.id, Row{meta, progress});
        }
    }
    m_listLayout->addStretch(1);

    m_clear->setEnabled(std::any_of(m_items.cbegin(), m_items.cend(),
                                    [](const DownloadItem &item) {
                                        return item.state != DownloadItem::State::Downloading;
                                    }));
    m_scroll->setFixedHeight(qMin(380, qMax(90, m_items.size() * 74)));
    adjustSize();
}

void DownloadsPanel::updateRows()
{
    bool hasFinished = false;
    for (const DownloadItem &item : m_items) {
        if (item.state != DownloadItem::State::Downloading)
            hasFinished = true;
        const auto it = m_rows.constFind(item.id);
        if (it == m_rows.cend())
            continue;
        it->meta->setText(statusText(item));
        if (it->progress && item.total > 0)
            it->progress->setValue(int(item.received * 100 / item.total));
    }
    m_clear->setEnabled(hasFinished);
}

QString DownloadsPanel::statusText(const DownloadItem &item)
{
    switch (item.state) {
    case DownloadItem::State::Downloading:
        if (item.total > 0) {
            const int percent = int(item.received * 100 / item.total);
            return QStringLiteral("下载中 %1% · %2 / %3")
                .arg(percent)
                .arg(formatBytes(item.received), formatBytes(item.total));
        }
        return QStringLiteral("下载中 · 已接收 %1").arg(formatBytes(item.received));
    case DownloadItem::State::Completed:
        return QStringLiteral("已完成 · %1")
            .arg(formatBytes(item.total > 0 ? item.total : item.received));
    case DownloadItem::State::Interrupted:
        return QStringLiteral("已中断 · %1").arg(formatBytes(item.received));
    case DownloadItem::State::Cancelled:
        return QStringLiteral("已取消 · %1").arg(formatBytes(item.received));
    }
    return {};
}

QString DownloadsPanel::formatBytes(qint64 bytes)
{
    if (bytes >= 1024LL * 1024 * 1024)
        return QStringLiteral("%1 GB").arg(bytes / 1024.0 / 1024.0 / 1024.0, 0, 'f', 2);
    if (bytes >= 1024LL * 1024)
        return QStringLiteral("%1 MB").arg(bytes / 1024.0 / 1024.0, 0, 'f', 1);
    if (bytes >= 1024)
        return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 B").arg(bytes);
}
