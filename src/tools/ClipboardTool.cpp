#include "tools/ClipboardTool.h"

#include "core/ClipboardStore.h"
#include "core/ToolRegistry.h"
#include "ui/IconFactory.h"
#include "ui/RoundedComboBox.h"
#include "ui/SmoothScrollArea.h"
#include "ui/SvgButton.h"
#include "ui/Theme.h"
#include "ui/ToolScaffold.h"
#include "ui/UiKit.h"

#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMediaPlayer>
#include <QMouseEvent>
#include <QAudioOutput>
#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QSet>
#include <QShortcut>
#include <QShowEvent>
#include <QSlider>
#include <QStyle>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QVideoWidget>

#include <climits>
#include <functional>

namespace {

constexpr int kVisibleLimit = 300;

enum class Kind {
    Text,
    Image,
    Video,
    Folder,
    File,
};

bool isVideoSuffix(const QString &suffix)
{
    static const QSet<QString> suffixes = {
        QStringLiteral("mp4"),  QStringLiteral("mkv"), QStringLiteral("avi"),
        QStringLiteral("mov"),  QStringLiteral("wmv"), QStringLiteral("flv"),
        QStringLiteral("webm"), QStringLiteral("m4v"), QStringLiteral("ts"),
        QStringLiteral("mpg"),  QStringLiteral("mpeg"), QStringLiteral("3gp"),
    };
    return suffixes.contains(suffix.toLower());
}

bool isImageSuffix(const QString &suffix)
{
    static const QSet<QString> suffixes = {
        QStringLiteral("png"),  QStringLiteral("jpg"),  QStringLiteral("jpeg"),
        QStringLiteral("gif"),  QStringLiteral("webp"), QStringLiteral("bmp"),
        QStringLiteral("tif"),  QStringLiteral("tiff"), QStringLiteral("ico"),
        QStringLiteral("svg"),  QStringLiteral("heic"), QStringLiteral("avif"),
    };
    return suffixes.contains(suffix.toLower());
}

Kind kindFor(const ClipboardEntry &entry)
{
    if (entry.type == ClipboardEntry::Type::Text)
        return Kind::Text;
    if (entry.type == ClipboardEntry::Type::Image)
        return Kind::Image;
    if (entry.paths.isEmpty())
        return Kind::File;

    bool allDirectories = true;
    bool allVideos = true;
    bool allImages = true;
    for (const QString &path : entry.paths) {
        const QFileInfo info(path);
        if (!info.isDir())
            allDirectories = false;
        const QString suffix = info.suffix();
        if (!isVideoSuffix(suffix))
            allVideos = false;
        if (!isImageSuffix(suffix))
            allImages = false;
    }

    if (allDirectories)
        return Kind::Folder;
    if (allVideos)
        return Kind::Video;
    if (allImages)
        return Kind::Image;
    return Kind::File;
}

QString kindLabel(Kind kind)
{
    switch (kind) {
    case Kind::Text:
        return QStringLiteral("文本");
    case Kind::Image:
        return QStringLiteral("图片");
    case Kind::Video:
        return QStringLiteral("视频");
    case Kind::Folder:
        return QStringLiteral("文件夹");
    case Kind::File:
        return QStringLiteral("文件");
    }
    return QStringLiteral("文件");
}

QString kindIcon(Kind kind)
{
    switch (kind) {
    case Kind::Text:
        return QStringLiteral("clipboard");
    case Kind::Image:
        return QStringLiteral("image");
    case Kind::Video:
        return QStringLiteral("video");
    case Kind::Folder:
        return QStringLiteral("folder");
    case Kind::File:
        return QStringLiteral("file");
    }
    return QStringLiteral("file");
}

QColor kindColor(Kind kind)
{
    switch (kind) {
    case Kind::Text:
        return Theme::Accent;
    case Kind::Image:
        return QColor(QStringLiteral("#6fd3e8"));
    case Kind::Video:
        return QColor(QStringLiteral("#b49cff"));
    case Kind::Folder:
        return QColor(QStringLiteral("#9ab8ff"));
    case Kind::File:
        return QColor(QStringLiteral("#9aafc7"));
    }
    return Theme::Muted;
}

QString relativeTime(const QDateTime &time)
{
    if (!time.isValid())
        return QString();
    const QDateTime now = QDateTime::currentDateTime();
    if (time.date() == now.date())
        return QStringLiteral("今天 %1").arg(time.toString(QStringLiteral("HH:mm")));
    if (time.date() == now.date().addDays(-1))
        return QStringLiteral("昨天 %1").arg(time.toString(QStringLiteral("HH:mm")));
    if (time.date().year() == now.date().year())
        return time.toString(QStringLiteral("MM-dd HH:mm"));
    return time.toString(QStringLiteral("yyyy-MM-dd"));
}

QString entryTitle(const ClipboardEntry &entry)
{
    if (entry.type == ClipboardEntry::Type::Text) {
        QString text = entry.text;
        text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
        const QStringList lines = text.split(QLatin1Char('\n'));
        for (const QString &line : lines) {
            const QString trimmed = line.trimmed();
            if (!trimmed.isEmpty())
                return trimmed;
        }
        return QStringLiteral("文本");
    }

    if (entry.type == ClipboardEntry::Type::Image)
        return QStringLiteral("图片");

    if (entry.paths.size() == 1) {
        const QFileInfo info(entry.paths.first());
        const QString name = info.fileName();
        return name.isEmpty() ? QDir::toNativeSeparators(entry.paths.first()) : name;
    }
    return QStringLiteral("%1 个项目").arg(entry.paths.size());
}

QString entryPreview(const ClipboardEntry &entry)
{
    const Kind kind = kindFor(entry);

    if (entry.type == ClipboardEntry::Type::Text) {
        QString preview = QStringLiteral("文本 · %1 字符").arg(entry.text.size());
        const int lines = entry.text.count(QLatin1Char('\n')) + 1;
        if (lines > 1)
            preview += QStringLiteral(" · %1 行").arg(lines);
        return preview;
    }

    if (entry.type == ClipboardEntry::Type::Image) {
        if (entry.imageSize.isValid() && !entry.imageSize.isEmpty()) {
            return QStringLiteral("图片 · %1 × %2")
                .arg(entry.imageSize.width())
                .arg(entry.imageSize.height());
        }
        return QStringLiteral("图片");
    }

    QString label = kindLabel(kind);
    if (kind == Kind::Image)
        label = QStringLiteral("图片文件");

    if (entry.paths.size() == 1) {
        const QString path = entry.paths.first();
        const QFileInfo info(path);
        const QString location =
            kind == Kind::Folder ? path : info.absolutePath();
        return QStringLiteral("%1 · %2").arg(label, QDir::toNativeSeparators(location));
    }

    QStringList names;
    for (int i = 0; i < entry.paths.size() && i < 3; ++i) {
        const QFileInfo info(entry.paths.at(i));
        names.append(info.fileName().isEmpty() ? entry.paths.at(i) : info.fileName());
    }
    if (entry.paths.size() > 3)
        names.append(QStringLiteral("…"));
    return QStringLiteral("%1 · %2").arg(label, names.join(QStringLiteral("、")));
}

QString entryToolTip(const ClipboardEntry &entry)
{
    QString tip;
    if (entry.type == ClipboardEntry::Type::Text) {
        tip = entry.text;
    } else if (entry.type == ClipboardEntry::Type::Files) {
        tip = entry.paths.join(QLatin1Char('\n'));
    } else {
        tip = entry.imagePath;
    }
    if (tip.size() > 1200)
        tip = tip.left(1200) + QStringLiteral("…");
    return tip;
}

bool matchesFilter(const ClipboardEntry &entry, ClipboardTool::Filter filter)
{
    switch (filter) {
    case ClipboardTool::Filter::All:
        return true;
    case ClipboardTool::Filter::Text:
        return entry.type == ClipboardEntry::Type::Text;
    case ClipboardTool::Filter::Image:
        return entry.type == ClipboardEntry::Type::Image || kindFor(entry) == Kind::Image;
    case ClipboardTool::Filter::Files:
        return entry.type == ClipboardEntry::Type::Files;
    }
    return true;
}

QString entryHaystack(const ClipboardEntry &entry)
{
    QString text = entry.text;
    for (const QString &path : entry.paths)
        text += QLatin1Char('\n') + path;
    if (entry.type == ClipboardEntry::Type::Image)
        text += QStringLiteral("\n图片 image");
    return text.toLower();
}

class ElidedLabel : public QLabel {
public:
    explicit ElidedLabel(QWidget *parent = nullptr)
        : QLabel(parent)
    {
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setMinimumWidth(0);
    }

    void setFullText(const QString &text)
    {
        m_full = text;
        updateElide();
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        updateElide();
    }

private:
    void updateElide()
    {
        if (width() <= 0) {
            QLabel::setText(QString());
            return;
        }
        QLabel::setText(fontMetrics().elidedText(m_full, Qt::ElideRight, width()));
        QString tip = m_full;
        if (tip.size() > 600)
            tip = tip.left(600) + QStringLiteral("…");
        setToolTip(tip);
    }

    QString m_full;
};

class ClipboardThumb : public QWidget {
public:
    explicit ClipboardThumb(const QString &path, QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(110, 70);
        const QFileInfo info(path);
        const QString cacheKey = QStringLiteral("clipboard-thumb:%1:%2:%3")
                                     .arg(path)
                                     .arg(info.size())
                                     .arg(info.lastModified().toMSecsSinceEpoch());
        if (QPixmapCache::find(cacheKey, &m_pixmap))
            return;

        QImage image(path);
        if (!image.isNull()) {
            const qreal dpr = devicePixelRatioF();
            const QSize target(qRound(width() * dpr), qRound(height() * dpr));
            image = image.scaled(target, Qt::KeepAspectRatioByExpanding,
                                 Qt::SmoothTransformation);
            m_pixmap = QPixmap::fromImage(image);
            m_pixmap.setDevicePixelRatio(dpr);
            QPixmapCache::insert(cacheKey, m_pixmap);
        }
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QRectF rect = QRectF(this->rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath clip;
        clip.addRoundedRect(rect, 8, 8);
        painter.setClipPath(clip);
        painter.fillRect(this->rect(), QColor(QStringLiteral("#101416")));

        if (!m_pixmap.isNull()) {
            const qreal dpr = m_pixmap.devicePixelRatio();
            const QSizeF logical(m_pixmap.width() / dpr, m_pixmap.height() / dpr);
            painter.drawPixmap(QPointF((width() - logical.width()) / 2.0,
                                       (height() - logical.height()) / 2.0),
                               m_pixmap);
        } else {
            const QPixmap icon = IconFactory::pixmap(
                QStringLiteral("image"), QColor(QStringLiteral("#59645f")), 22,
                devicePixelRatioF());
            const qreal dpr = icon.devicePixelRatio();
            painter.drawPixmap((width() - icon.width() / dpr) / 2,
                               (height() - icon.height() / dpr) / 2, icon);
        }

        painter.setClipping(false);
        painter.setPen(QPen(QColor(255, 255, 255, 28), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(rect, 8, 8);
    }

private:
    QPixmap m_pixmap;
};

class ClipboardRow : public QFrame {
public:
    explicit ClipboardRow(QWidget *parent = nullptr)
        : QFrame(parent)
    {
        setCursor(Qt::PointingHandCursor);
    }

    std::function<void()> activated;

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_pressed = true;
            event->accept();
            return;
        }
        QFrame::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && m_pressed) {
            m_pressed = false;
            if (rect().contains(event->position().toPoint()) && activated)
                activated();
            event->accept();
            return;
        }
        m_pressed = false;
        QFrame::mouseReleaseEvent(event);
    }

private:
    bool m_pressed = false;
};

QString firstImagePathFor(const ClipboardEntry &entry)
{
    if (entry.type == ClipboardEntry::Type::Image)
        return entry.imagePath;
    if (entry.type != ClipboardEntry::Type::Files)
        return QString();

    for (const QString &path : entry.paths) {
        if (isImageSuffix(QFileInfo(path).suffix()) && QFileInfo::exists(path))
            return path;
    }
    return QString();
}

QString firstVideoPathFor(const ClipboardEntry &entry)
{
    if (entry.type != ClipboardEntry::Type::Files)
        return QString();

    for (const QString &path : entry.paths) {
        if (isVideoSuffix(QFileInfo(path).suffix()) && QFileInfo::exists(path))
            return path;
    }
    return QString();
}

QString previewText(const QString &text, int maxChars)
{
    QString value = text;
    value.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    value.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    value.replace(QLatin1Char('\t'), QStringLiteral("    "));
    value = value.trimmed();
    if (value.size() > maxChars)
        value = value.left(maxChars) + QStringLiteral("…");
    return value;
}

int textRowHeight(const QString &text)
{
    const QString value = previewText(text, 500);
    int lines = qMax(1, value.count(QLatin1Char('\n')) + 1);
    lines += value.size() / 80;
    lines = qBound(1, lines, 5);
    return 84 + (lines - 1) * 18;
}

QString clockText(qint64 milliseconds)
{
    const qint64 totalSeconds = qMax<qint64>(0, milliseconds) / 1000;
    const qint64 seconds = totalSeconds % 60;
    const qint64 minutes = (totalSeconds / 60) % 60;
    const qint64 hours = totalSeconds / 3600;
    if (hours > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours, 2, 10, QLatin1Char('0'))
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(seconds, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2")
        .arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(seconds, 2, 10, QLatin1Char('0'));
}

void showImagePreview(QWidget *parent, const QString &path)
{
    const QImage image(path);
    if (image.isNull())
        return;

    QDialog dialog(parent);
    dialog.setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    dialog.setAttribute(Qt::WA_TranslucentBackground, true);

    auto *outer = new QVBoxLayout(&dialog);
    outer->setContentsMargins(16, 16, 16, 16);
    auto *panel = new QFrame(&dialog);
    panel->setObjectName(QStringLiteral("DialogPanel"));
    panel->setAttribute(Qt::WA_StyledBackground, true);
    outer->addWidget(panel);

    auto *shadow = new QGraphicsDropShadowEffect(panel);
    shadow->setBlurRadius(44);
    shadow->setOffset(0, 14);
    shadow->setColor(QColor(0, 0, 0, 180));
    panel->setGraphicsEffect(shadow);

    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("图片预览"), panel);
    title->setObjectName(QStringLiteral("DialogTitle"));
    header->addWidget(title);
    header->addStretch(1);
    auto *close = UiKit::iconButton(QStringLiteral("close"), QStringLiteral("关闭"),
                                    panel, 24, 13);
    header->addWidget(close);
    layout->addLayout(header);
    QObject::connect(close, &SvgButton::clicked, &dialog, &QDialog::reject);

    const QScreen *screen = parent ? parent->screen() : QGuiApplication::primaryScreen();
    const QRect available = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);
    const QSize limit(qMax(360, available.width() * 3 / 5),
                      qMax(260, available.height() * 3 / 5));
    const qreal dpr = parent ? parent->devicePixelRatioF() : 1.0;
    QImage scaled = image.scaled(QSize(qRound(limit.width() * dpr),
                                       qRound(limit.height() * dpr)),
                                 Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QPixmap pixmap = QPixmap::fromImage(scaled);
    pixmap.setDevicePixelRatio(dpr);

    auto *view = new QLabel(panel);
    view->setAlignment(Qt::AlignCenter);
    view->setPixmap(pixmap);
    layout->addWidget(view, 1, Qt::AlignCenter);

    auto *meta = new QLabel(QStringLiteral("%1 × %2 px")
                                .arg(image.width())
                                .arg(image.height()),
                            panel);
    meta->setObjectName(QStringLiteral("ClipboardPreview"));
    meta->setAlignment(Qt::AlignCenter);
    layout->addWidget(meta);

    dialog.adjustSize();
    if (screen) {
        dialog.move(available.center() - dialog.rect().center());
    } else if (parent && parent->window()) {
        const QRect host = parent->window()->frameGeometry();
        dialog.move(host.center() - dialog.rect().center());
    }
    dialog.exec();
}

void showVideoPreview(QWidget *parent, const QString &path)
{
    QDialog dialog(parent);
    dialog.setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    dialog.setAttribute(Qt::WA_TranslucentBackground, true);

    auto *outer = new QVBoxLayout(&dialog);
    outer->setContentsMargins(16, 16, 16, 16);
    auto *panel = new QFrame(&dialog);
    panel->setObjectName(QStringLiteral("DialogPanel"));
    panel->setAttribute(Qt::WA_StyledBackground, true);
    outer->addWidget(panel);

    auto *shadow = new QGraphicsDropShadowEffect(panel);
    shadow->setBlurRadius(44);
    shadow->setOffset(0, 14);
    shadow->setColor(QColor(0, 0, 0, 180));
    panel->setGraphicsEffect(shadow);

    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(QFileInfo(path).fileName(), panel);
    title->setObjectName(QStringLiteral("DialogTitle"));
    header->addWidget(title);
    header->addStretch(1);
    auto *close = UiKit::iconButton(QStringLiteral("close"), QStringLiteral("关闭"),
                                    panel, 24, 13);
    header->addWidget(close);
    layout->addLayout(header);
    QObject::connect(close, &SvgButton::clicked, &dialog, &QDialog::reject);

    auto *video = new QVideoWidget(panel);
    video->setObjectName(QStringLiteral("ClipboardVideo"));
    video->setMinimumSize(640, 360);
    video->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    layout->addWidget(video, 1);

    auto *status = new QLabel(panel);
    status->setObjectName(QStringLiteral("ClipboardPreview"));
    status->setWordWrap(true);
    status->hide();
    layout->addWidget(status);

    auto *controls = new QHBoxLayout;
    controls->setSpacing(10);
    auto *play = new QPushButton(QStringLiteral("播放"), panel);
    play->setObjectName(QStringLiteral("ToolButton"));
    play->setCursor(Qt::PointingHandCursor);
    play->setFixedHeight(26);
    controls->addWidget(play);
    auto *slider = new QSlider(Qt::Horizontal, panel);
    slider->setRange(0, 0);
    controls->addWidget(slider, 1);
    auto *time = new QLabel(QStringLiteral("00:00 / 00:00"), panel);
    time->setObjectName(QStringLiteral("ClipboardPreview"));
    controls->addWidget(time);
    layout->addLayout(controls);

    auto *player = new QMediaPlayer(&dialog);
    auto *audio = new QAudioOutput(&dialog);
    audio->setVolume(0.85);
    player->setAudioOutput(audio);
    player->setVideoOutput(video);
    player->setSource(QUrl::fromLocalFile(path));

    QObject::connect(play, &QPushButton::clicked, player, [player, play] {
        if (player->playbackState() == QMediaPlayer::PlayingState)
            player->pause();
        else
            player->play();
    });
    QObject::connect(player, &QMediaPlayer::playbackStateChanged, play,
                     [play](QMediaPlayer::PlaybackState state) {
                         play->setText(state == QMediaPlayer::PlayingState
                                           ? QStringLiteral("暂停")
                                           : QStringLiteral("播放"));
                     });
    QObject::connect(player, &QMediaPlayer::durationChanged, slider,
                     [slider](qint64 duration) {
                         slider->setRange(0, int(qMin<qint64>(duration, INT_MAX)));
                     });
    QObject::connect(player, &QMediaPlayer::positionChanged, slider,
                     [player, slider, time](qint64 position) {
                         if (!slider->isSliderDown())
                             slider->setValue(int(position));
                         time->setText(QStringLiteral("%1 / %2")
                                           .arg(clockText(position), clockText(player->duration())));
                     });
    QObject::connect(slider, &QSlider::sliderMoved, player, &QMediaPlayer::setPosition);
    QObject::connect(player, &QMediaPlayer::errorOccurred, status,
                     [status](QMediaPlayer::Error, const QString &message) {
                         status->setText(message.isEmpty()
                                             ? QStringLiteral("无法播放该视频")
                                             : message);
                         status->show();
                     });

    dialog.resize(920, 640);
    if (parent && parent->window()) {
        const QRect host = parent->window()->frameGeometry();
        dialog.move(host.center() - dialog.rect().center());
    }
    player->play();
    dialog.exec();
    player->stop();
}

QWidget *makeEmptyState(QWidget *parent, bool noHistory)
{
    auto *empty = new QWidget(parent);
    empty->setObjectName(QStringLiteral("ClipboardEmpty"));
    auto *layout = new QVBoxLayout(empty);
    layout->setContentsMargins(0, 80, 0, 0);
    layout->setSpacing(9);
    layout->setAlignment(Qt::AlignHCenter | Qt::AlignTop);

    auto *icon = new QLabel(empty);
    icon->setAlignment(Qt::AlignCenter);
    icon->setPixmap(IconFactory::pixmap(QStringLiteral("clipboard"),
                                        QColor(QStringLiteral("#59645f")), 36,
                                        parent->devicePixelRatioF()));
    layout->addWidget(icon, 0, Qt::AlignHCenter);

    auto *title = new QLabel(noHistory ? QStringLiteral("还没有剪贴板记录")
                                       : QStringLiteral("没有匹配的记录"),
                             empty);
    title->setObjectName(QStringLiteral("ClipboardEmptyTitle"));
    title->setAlignment(Qt::AlignCenter);
    layout->addWidget(title);

    auto *hint = new QLabel(noHistory ? QStringLiteral("复制文本、图片或文件后，会自动记录在这里")
                                      : QStringLiteral("换个关键词或筛选条件试试"),
                            empty);
    hint->setObjectName(QStringLiteral("ClipboardEmptyHint"));
    hint->setAlignment(Qt::AlignCenter);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    return empty;
}

} // namespace

ClipboardTool::ClipboardTool(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_scaffold = new ToolScaffold(this);
    if (m_scaffold->footer())
        m_scaffold->footer()->hide();
    layout->addWidget(m_scaffold);

    auto *toolbar = m_scaffold->toolbar();

    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("ClipboardSearch"));
    m_search->setPlaceholderText(QStringLiteral("搜索剪贴板历史…"));
    m_search->setClearButtonEnabled(true);
    m_search->setFixedWidth(250);
    m_search->setFixedHeight(26);
    toolbar->addWidget(m_search);

    m_filter = new RoundedComboBox(this);
    m_filter->setObjectName(QStringLiteral("ToolCombo"));
    m_filter->addItem(QStringLiteral("全部类型"), int(Filter::All));
    m_filter->addItem(QStringLiteral("文本"), int(Filter::Text));
    m_filter->addItem(QStringLiteral("图片"), int(Filter::Image));
    m_filter->addItem(QStringLiteral("文件"), int(Filter::Files));
    m_filter->setFixedWidth(102);
    m_filter->setFixedHeight(26);
    m_filter->setCurrentIndex(0);
    toolbar->addWidget(m_filter);

    m_feedback = new QLabel(this);
    m_feedback->setObjectName(QStringLiteral("ClipboardFeedback"));
    m_feedback->hide();
    toolbar->addWidget(m_feedback);

    auto *keyHint = new QLabel(QStringLiteral("↑↓ 选择 · Enter 复制"), this);
    keyHint->setObjectName(QStringLiteral("ClipboardKeyHint"));
    toolbar->addWidget(keyHint);
    toolbar->addStretch(1);

    m_pause = new QPushButton(QStringLiteral("暂停"), this);
    m_pause->setObjectName(QStringLiteral("ToolButton"));
    m_pause->setCursor(Qt::PointingHandCursor);
    m_pause->setFixedHeight(26);
    toolbar->addWidget(m_pause);

    m_clear = UiKit::iconButton(QStringLiteral("trash"),
                                QStringLiteral("清空未置顶记录"), this, 26, 14);
    toolbar->addWidget(m_clear);

    m_scroll = new SmoothScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("ClipboardScroll"));
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    m_list = new QWidget(m_scroll);
    m_list->setObjectName(QStringLiteral("ClipboardList"));
    m_listLayout = new QVBoxLayout(m_list);
    m_listLayout->setContentsMargins(0, 0, 4, 0);
    m_listLayout->setSpacing(7);
    m_scroll->setWidget(m_list);
    m_scaffold->content()->addWidget(m_scroll, 1);

    m_statusTimer = new QTimer(this);
    m_statusTimer->setSingleShot(true);
    m_statusTimer->setInterval(2000);

    ClipboardStore &store = ClipboardStore::instance();
    connect(&store, &ClipboardStore::changed, this, &ClipboardTool::refresh);
    connect(&store, &ClipboardStore::pausedChanged, this, [this] {
        syncPauseButton();
    });
    connect(m_search, &QLineEdit::textChanged, this, &ClipboardTool::refresh);
    connect(m_filter, &QComboBox::currentIndexChanged, this, &ClipboardTool::refresh);
    connect(m_pause, &QPushButton::clicked, this, &ClipboardTool::togglePause);
    connect(m_clear, &SvgButton::clicked, this, &ClipboardTool::clearHistory);
    connect(m_statusTimer, &QTimer::timeout, this, [this] {
        if (m_feedback) {
            m_feedback->clear();
            m_feedback->hide();
        }
    });

    setFocusPolicy(Qt::StrongFocus);

    auto addKey = [this](const QKeySequence &key, auto handler) {
        auto *shortcut = new QShortcut(key, this);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        shortcut->setAutoRepeat(true);
        connect(shortcut, &QShortcut::activated, this, handler);
    };
    addKey(QKeySequence(Qt::Key_Up), &ClipboardTool::selectPrevious);
    addKey(QKeySequence(Qt::Key_Down), &ClipboardTool::selectNext);
    addKey(QKeySequence(Qt::Key_Return), &ClipboardTool::copySelected);
    addKey(QKeySequence(Qt::Key_Enter), &ClipboardTool::copySelected);

    syncPauseButton();
    refresh();
}

void ClipboardTool::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (isVisible())
        setFocus(Qt::OtherFocusReason);
}

void ClipboardTool::refresh()
{
    ClipboardStore &store = ClipboardStore::instance();
    const Filter filter = static_cast<Filter>(m_filter->currentData().toInt());
    const QString query = m_search->text().trimmed();

    QVector<const ClipboardEntry *> visible;
    visible.reserve(qMin(store.entries().size(), kVisibleLimit));
    for (int pass = 0; pass < 2 && visible.size() < kVisibleLimit; ++pass) {
        for (const ClipboardEntry &entry : store.entries()) {
            if (entry.pinned != (pass == 0))
                continue;
            if (!matchesFilter(entry, filter))
                continue;
            if (!query.isEmpty()
                && !entryHaystack(entry).contains(query, Qt::CaseInsensitive)) {
                continue;
            }
            visible.append(&entry);
            if (visible.size() >= kVisibleLimit)
                break;
        }
    }

    QString signature;
    signature.reserve(visible.size() * 48);
    for (const ClipboardEntry *entry : visible) {
        if (!entry)
            continue;
        signature += entry->id;
        signature += QLatin1Char('|');
        signature += entry->pinned ? QLatin1Char('1') : QLatin1Char('0');
        signature += QLatin1Char('|');
        signature += entry->createdAt.toString(Qt::ISODateWithMs);
        signature += QLatin1Char('\n');
    }

    if (!m_listBuilt || signature != m_renderedSignature) {
        const QString selectedId =
            (m_keyboardIndex >= 0 && m_keyboardIndex < m_visibleIds.size())
            ? m_visibleIds[m_keyboardIndex]
            : QString();
        m_listBuilt = true;
        m_renderedSignature = signature;
        rebuildList(visible);

        if (m_visibleIds.isEmpty()) {
            m_keyboardIndex = -1;
        } else {
            int index = selectedId.isEmpty() ? 0 : m_visibleIds.indexOf(selectedId);
            if (index < 0)
                index = 0;
            setKeyboardIndex(index);
        }
    }

    int unpinned = 0;
    for (const ClipboardEntry &entry : store.entries()) {
        if (!entry.pinned)
            ++unpinned;
    }
    if (m_clear)
        m_clear->setEnabled(unpinned > 0);
}

void ClipboardTool::rebuildList(const QVector<const ClipboardEntry *> &entries)
{
    while (QLayoutItem *item = m_listLayout->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }

    m_rowWidgets.clear();
    m_visibleIds.clear();

    if (entries.isEmpty()) {
        m_listLayout->addWidget(
            makeEmptyState(m_list, ClipboardStore::instance().entries().isEmpty()));
        m_listLayout->addStretch(1);
        return;
    }

    for (const ClipboardEntry *entry : entries) {
        if (!entry)
            continue;
        QWidget *row = createRow(*entry);
        m_listLayout->addWidget(row);
        m_rowWidgets.append(row);
        m_visibleIds.append(entry->id);
    }
    m_listLayout->addStretch(1);
}

void ClipboardTool::setKeyboardIndex(int index)
{
    if (m_rowWidgets.isEmpty()) {
        m_keyboardIndex = -1;
        return;
    }

    m_keyboardIndex = qBound(0, index, int(m_rowWidgets.size()) - 1);
    updateRowSelection();
    if (m_scroll && m_rowWidgets[m_keyboardIndex])
        m_scroll->ensureWidgetVisible(m_rowWidgets[m_keyboardIndex]);
}

void ClipboardTool::updateRowSelection()
{
    for (int i = 0; i < m_rowWidgets.size(); ++i) {
        QWidget *row = m_rowWidgets[i];
        if (!row)
            continue;
        row->setProperty("keyboardSelected", i == m_keyboardIndex);
        row->style()->unpolish(row);
        row->style()->polish(row);
        row->update();
    }
}

void ClipboardTool::selectPrevious()
{
    if (m_rowWidgets.isEmpty())
        return;
    if (m_keyboardIndex < 0)
        setKeyboardIndex(0);
    else
        setKeyboardIndex(m_keyboardIndex - 1);
}

void ClipboardTool::selectNext()
{
    if (m_rowWidgets.isEmpty())
        return;
    if (m_keyboardIndex < 0)
        setKeyboardIndex(0);
    else
        setKeyboardIndex(m_keyboardIndex + 1);
}

void ClipboardTool::copySelected()
{
    if (m_visibleIds.isEmpty())
        return;
    if (m_keyboardIndex < 0)
        setKeyboardIndex(0);
    if (m_keyboardIndex < 0 || m_keyboardIndex >= m_visibleIds.size())
        return;

    const QString id = m_visibleIds[m_keyboardIndex];
    if (ClipboardStore::instance().restore(id)) {
        showStatus(QStringLiteral("已复制到剪贴板"));
    } else {
        showStatus(QStringLiteral("原内容已不可用"));
        refresh();
    }
}

QWidget *ClipboardTool::createRow(const ClipboardEntry &entry)
{
    const Kind kind = kindFor(entry);
    const QColor tone = kindColor(kind);
    const bool isText = entry.type == ClipboardEntry::Type::Text;
    const int rowHeight = isText ? textRowHeight(entry.text)
                                 : (entry.type == ClipboardEntry::Type::Image ? 104 : 92);

    auto *row = new ClipboardRow(m_list);
    row->setObjectName(QStringLiteral("ClipboardRow"));
    row->setAttribute(Qt::WA_StyledBackground, true);
    row->setFixedHeight(rowHeight);
    row->setToolTip(entryToolTip(entry));

    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(12, 8, 10, 8);
    layout->setSpacing(12);

    if (entry.type == ClipboardEntry::Type::Image) {
        layout->addWidget(new ClipboardThumb(entry.imagePath, row), 0, Qt::AlignVCenter);
    } else {
        auto *iconBox = new QLabel(row);
        iconBox->setObjectName(QStringLiteral("ClipboardIcon"));
        iconBox->setAttribute(Qt::WA_StyledBackground, true);
        iconBox->setFixedSize(58, 58);
        iconBox->setAlignment(Qt::AlignCenter);
        iconBox->setPixmap(IconFactory::pixmap(kindIcon(kind), tone, 24,
                                               devicePixelRatioF()));
        iconBox->setStyleSheet(
            QStringLiteral("QLabel#ClipboardIcon { background: rgba(%1,%2,%3,26);"
                           " border-radius: 11px; }")
                .arg(tone.red())
                .arg(tone.green())
                .arg(tone.blue()));
        layout->addWidget(iconBox, 0, Qt::AlignVCenter);
    }

    auto *textColumn = new QVBoxLayout;
    textColumn->setSpacing(5);
    if (isText) {
        auto *text = new QLabel(row);
        text->setObjectName(QStringLiteral("ClipboardText"));
        text->setTextFormat(Qt::PlainText);
        text->setWordWrap(true);
        text->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        text->setText(previewText(entry.text, 600));
        text->setMaximumHeight(qMax(30, rowHeight - 58));
        textColumn->addWidget(text);
    } else {
        auto *title = new ElidedLabel(row);
        title->setObjectName(QStringLiteral("ClipboardTitle"));
        title->setFullText(entryTitle(entry));
        textColumn->addWidget(title);
    }
    auto *preview = new ElidedLabel(row);
    preview->setObjectName(QStringLiteral("ClipboardPreview"));
    preview->setFullText(entryPreview(entry));
    textColumn->addWidget(preview);
    layout->addLayout(textColumn, 1);

    auto *rightColumn = new QVBoxLayout;
    rightColumn->setSpacing(3);
    rightColumn->addStretch(1);
    auto *time = new QLabel(relativeTime(entry.createdAt), row);
    time->setObjectName(QStringLiteral("ClipboardTime"));
    time->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    rightColumn->addWidget(time, 0, Qt::AlignRight);

    auto *actions = new QHBoxLayout;
    actions->setSpacing(2);
    actions->setContentsMargins(0, 0, 0, 0);

    const QString imagePath = firstImagePathFor(entry);
    if (!imagePath.isEmpty()) {
        auto *previewButton = new SvgButton(QStringLiteral("zoom-in"), row);
        previewButton->setFixedSize(24, 24);
        previewButton->setIconSize(13);
        previewButton->setToolTip(QStringLiteral("预览图片"));
        connect(previewButton, &SvgButton::clicked, this, [this, imagePath] {
            showImagePreview(this, imagePath);
        });
        actions->addWidget(previewButton);
    }

    const QString videoPath = firstVideoPathFor(entry);
    if (!videoPath.isEmpty()) {
        auto *playButton = new SvgButton(QStringLiteral("play"), row);
        playButton->setFixedSize(24, 24);
        playButton->setIconSize(13);
        playButton->setToolTip(QStringLiteral("播放视频"));
        connect(playButton, &SvgButton::clicked, this, [this, videoPath] {
            showVideoPreview(this, videoPath);
        });
        actions->addWidget(playButton);
    }

    auto *pin = new SvgButton(entry.pinned ? QStringLiteral("star-filled")
                                           : QStringLiteral("star"),
                              row);
    pin->setFixedSize(24, 24);
    pin->setIconSize(13);
    pin->setToolTip(entry.pinned ? QStringLiteral("取消置顶") : QStringLiteral("置顶"));
    if (entry.pinned)
        pin->setColors(Theme::Blue, Theme::BlueSoft);
    auto *remove = new SvgButton(QStringLiteral("trash"), row);
    remove->setFixedSize(24, 24);
    remove->setIconSize(13);
    remove->setColors(Theme::Faint, Theme::Danger);
    remove->setToolTip(QStringLiteral("删除"));
    actions->addWidget(pin);
    actions->addWidget(remove);
    rightColumn->addLayout(actions);
    rightColumn->addStretch(1);
    layout->addLayout(rightColumn);

    const QString id = entry.id;
    const bool wasPinned = entry.pinned;
    row->activated = [this, id] {
        const int index = m_visibleIds.indexOf(id);
        if (index >= 0)
            setKeyboardIndex(index);
        if (ClipboardStore::instance().restore(id)) {
            showStatus(QStringLiteral("已复制到剪贴板"));
        } else {
            showStatus(QStringLiteral("原内容已不可用"));
            refresh();
        }
    };
    connect(pin, &SvgButton::clicked, this, [this, id, wasPinned] {
        ClipboardStore::instance().setPinned(id, !wasPinned);
        showStatus(wasPinned ? QStringLiteral("已取消置顶") : QStringLiteral("已置顶"));
    });
    connect(remove, &SvgButton::clicked, this, [this, id] {
        ClipboardStore::instance().remove(id);
        showStatus(QStringLiteral("已删除记录"));
    });

    return row;
}

void ClipboardTool::showStatus(const QString &message)
{
    if (!m_feedback)
        return;
    m_feedback->setText(message);
    m_feedback->show();
    if (m_statusTimer)
        m_statusTimer->start();
}

void ClipboardTool::clearHistory()
{
    int unpinned = 0;
    for (const ClipboardEntry &entry : ClipboardStore::instance().entries()) {
        if (!entry.pinned)
            ++unpinned;
    }
    if (unpinned <= 0)
        return;

    if (!UiKit::confirm(this, QStringLiteral("清空剪贴板历史"),
                        QStringLiteral("将删除 %1 条未置顶记录，置顶项会保留。")
                            .arg(unpinned),
                        QStringLiteral("清空"))) {
        return;
    }

    ClipboardStore::instance().clearUnpinned();
    showStatus(QStringLiteral("已清空未置顶记录"));
}

void ClipboardTool::togglePause()
{
    ClipboardStore &store = ClipboardStore::instance();
    store.setPaused(!store.paused());
    syncPauseButton();
    showStatus(store.paused() ? QStringLiteral("已暂停记录新内容")
                              : QStringLiteral("已恢复记录"));
}

void ClipboardTool::syncPauseButton()
{
    if (!m_pause)
        return;
    const bool paused = ClipboardStore::instance().paused();
    m_pause->setText(paused ? QStringLiteral("继续") : QStringLiteral("暂停"));
    m_pause->setToolTip(paused ? QStringLiteral("继续记录剪贴板变化")
                               : QStringLiteral("暂停记录剪贴板变化"));
}

ToolInfo makeClipboardTool()
{
    ToolInfo info;
    info.id = QStringLiteral("clipboard");
    info.name = QStringLiteral("剪贴板");
    info.description = QStringLiteral("文本、图片、视频与文件夹的剪贴板历史");
    info.category = QStringLiteral("效率");
    info.badge = QStringLiteral("CB");
    info.icon = QStringLiteral("clipboard");
    info.scrollable = false;
    info.create = [](QWidget *parent) -> QWidget * { return new ClipboardTool(parent); };
    return info;
}
