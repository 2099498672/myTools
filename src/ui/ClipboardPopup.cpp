#include "ui/ClipboardPopup.h"

#include "core/ClipboardStore.h"
#include "ui/IconFactory.h"

#include <QApplication>
#include <QCursor>
#include <QDateTime>
#include <QEvent>
#include <QFileInfo>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPixmap>
#include <QScreen>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

namespace {

QString entryPreview(const ClipboardEntry &entry)
{
    QString preview;
    switch (entry.type) {
    case ClipboardEntry::Type::Image:
        preview = QStringLiteral("图片 %1×%2").arg(entry.imageSize.width())
                      .arg(entry.imageSize.height());
        break;
    case ClipboardEntry::Type::Files: {
        QStringList names;
        const int count = qMin(3, entry.paths.size());
        for (int i = 0; i < count; ++i)
            names.append(QFileInfo(entry.paths[i]).fileName());
        if (entry.paths.size() > count)
            names.append(QStringLiteral("…"));
        preview = names.join(QStringLiteral("  "));
        if (preview.isEmpty())
            preview = QStringLiteral("文件");
        break;
    }
    case ClipboardEntry::Type::Text:
    default:
        preview = entry.text.simplified();
        if (preview.isEmpty())
            preview = QStringLiteral("空文本");
        break;
    }

    if (preview.size() > 180)
        preview = preview.left(180) + QStringLiteral("…");
    if (entry.pinned)
        preview.prepend(QStringLiteral("★ "));
    return preview;
}

QIcon entryIcon(const ClipboardEntry &entry)
{
    const QColor color(QStringLiteral("#8d9b95"));
    if (entry.type == ClipboardEntry::Type::Image) {
        QPixmap thumb(entry.imagePath);
        if (!thumb.isNull()) {
            thumb = thumb.scaled(26, 26, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            return QIcon(thumb);
        }
        return IconFactory::icon(QStringLiteral("image"), color, 16);
    }
    if (entry.type == ClipboardEntry::Type::Files)
        return IconFactory::icon(QStringLiteral("folder"), color, 16);
    return IconFactory::icon(QStringLiteral("file"), color, 16);
}

} // namespace

ClipboardPopup::ClipboardPopup(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint
                          | Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint)
{
    setObjectName(QStringLiteral("ClipboardPopup"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_DeleteOnClose, false);
    setFixedWidth(560);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto *panel = new QFrame(this);
    panel->setObjectName(QStringLiteral("ClipboardPopupPanel"));
    panel->setAttribute(Qt::WA_StyledBackground, true);
    outer->addWidget(panel);

    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(8);

    auto *header = new QHBoxLayout;
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(8);

    auto *icon = new QLabel(panel);
    icon->setObjectName(QStringLiteral("ClipboardPopupIcon"));
    icon->setPixmap(IconFactory::pixmap(QStringLiteral("clipboard"),
                                        QColor(QStringLiteral("#8ab4f8")), 15,
                                        panel->devicePixelRatioF()));
    icon->setFixedSize(16, 16);
    header->addWidget(icon);

    auto *title = new QLabel(QStringLiteral("剪贴板"), panel);
    title->setObjectName(QStringLiteral("ClipboardPopupTitle"));
    header->addWidget(title);
    header->addStretch(1);

    auto *hint = new QLabel(QStringLiteral("↑↓ 选择 · Enter 复制 · Esc 关闭"), panel);
    hint->setObjectName(QStringLiteral("ClipboardPopupHint"));
    header->addWidget(hint);
    layout->addLayout(header);

    m_list = new QListWidget(panel);
    m_list->setObjectName(QStringLiteral("ClipboardList"));
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setTextElideMode(Qt::ElideRight);
    m_list->setIconSize(QSize(26, 26));
    m_list->setSpacing(2);
    m_list->installEventFilter(this);
    layout->addWidget(m_list, 1);

    connect(m_list, &QListWidget::itemClicked, this, [this] { copyCurrent(); });
    connect(m_list, &QListWidget::itemActivated, this, [this] { copyCurrent(); });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this] { copyCurrent(); });
}

void ClipboardPopup::reload()
{
    m_list->clear();

    const QVector<ClipboardEntry> &entries = ClipboardStore::instance().entries();
    int shown = 0;
    for (const ClipboardEntry &entry : entries) {
        if (shown >= 150)
            break;
        auto *item = new QListWidgetItem(entryIcon(entry), entryPreview(entry), m_list);
        item->setData(Qt::UserRole, entry.id);
        item->setSizeHint(QSize(0, 40));
        item->setToolTip(entry.type == ClipboardEntry::Type::Text
                             ? entryPreview(entry)
                             : entry.paths.join(QLatin1Char('\n')));
        ++shown;
    }

    if (shown == 0) {
        auto *item = new QListWidgetItem(QStringLiteral("剪贴板历史为空"), m_list);
        item->setFlags(Qt::NoItemFlags);
    }
}

void ClipboardPopup::showNearCursor()
{
    reload();

    const int rows = qBound(1, m_list->count(), 9);
    resize(560, 58 + rows * 42);

    const QPoint cursor = QCursor::pos();
    QScreen *screen = QGuiApplication::screenAt(cursor);
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect available = screen ? screen->availableGeometry()
                                   : QRect(0, 0, 1280, 800);

    QPoint pos = cursor + QPoint(14, 14);
    if (pos.x() + width() > available.right())
        pos.setX(cursor.x() - width() - 14);
    if (pos.y() + height() > available.bottom())
        pos.setY(cursor.y() - height() - 14);
    pos.setX(qBound(available.left(), pos.x(),
                    qMax(available.left(), available.right() - width() + 1)));
    pos.setY(qBound(available.top(), pos.y(),
                    qMax(available.top(), available.bottom() - height() + 1)));
    move(pos);

    show();
    raise();
    activateWindow();
#ifdef Q_OS_WIN
    // Qt::Tool windows are not always kept above the frameless main window.
    SetWindowPos(reinterpret_cast<HWND>(winId()), HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
#endif
    m_list->setFocus(Qt::ActiveWindowFocusReason);
    if (m_list->count() > 0 && (m_list->item(0)->flags() & Qt::ItemIsSelectable))
        m_list->setCurrentRow(0);
}

void ClipboardPopup::copyCurrent()
{
    QListWidgetItem *item = m_list->currentItem();
    if (!item)
        return;

    const QString id = item->data(Qt::UserRole).toString();
    if (id.isEmpty())
        return;

    if (ClipboardStore::instance().restore(id))
        hide();
}

bool ClipboardPopup::event(QEvent *event)
{
    if (event->type() == QEvent::WindowDeactivate) {
        hide();
        return true;
    }
    return QWidget::event(event);
}

bool ClipboardPopup::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_list && event->type() == QEvent::KeyPress) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) {
            copyCurrent();
            return true;
        }
        if (keyEvent->key() == Qt::Key_Escape) {
            hide();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
