#include "core/ClipboardStore.h"

#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>
#include <QUrl>
#include <QVariant>

#include <algorithm>
#include <utility>

namespace {

constexpr int kMaxEntries = 1000;
constexpr int kMaxTextChars = 4 * 1024 * 1024;
constexpr int kMaxPaths = 500;
constexpr qint64 kMaxImageBytes = 32LL * 1024 * 1024;
constexpr qint64 kMaxImageStoreBytes = 1024LL * 1024 * 1024;
constexpr int kCaptureDelayMs = 120;

QString hashBytes(const QByteArray &data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha1)
                                   .toHex());
}

QString exportedImagePath(const ClipboardEntry &entry)
{
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::TempLocation)
        + QStringLiteral("/mTools/clipboard");
    if (!QDir().mkpath(dir))
        return QString();

    const QDateTime stamp = entry.createdAt.isValid()
        ? entry.createdAt
        : QDateTime::currentDateTime();
    return dir
        + QStringLiteral("/图片-%1-%2.png")
              .arg(stamp.toString(QStringLiteral("yyyyMMdd-HHmmss")),
                   entry.id.left(8));
}

QString typeName(ClipboardEntry::Type type)
{
    switch (type) {
    case ClipboardEntry::Type::Text:
        return QStringLiteral("text");
    case ClipboardEntry::Type::Image:
        return QStringLiteral("image");
    case ClipboardEntry::Type::Files:
        return QStringLiteral("files");
    }
    return QStringLiteral("text");
}

ClipboardEntry::Type typeFromName(const QString &name)
{
    if (name == QStringLiteral("image"))
        return ClipboardEntry::Type::Image;
    if (name == QStringLiteral("files"))
        return ClipboardEntry::Type::Files;
    return ClipboardEntry::Type::Text;
}

} // namespace

ClipboardStore &ClipboardStore::instance()
{
    static ClipboardStore store;
    return store;
}

ClipboardStore::ClipboardStore(QObject *parent)
    : QObject(parent)
{
    m_captureTimer = new QTimer(this);
    m_captureTimer->setSingleShot(true);
    m_captureTimer->setInterval(kCaptureDelayMs);
    connect(m_captureTimer, &QTimer::timeout, this, &ClipboardStore::captureClipboard);

    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(220);
    connect(m_saveTimer, &QTimer::timeout, this, [this] {
        if (m_dirty) {
            m_dirty = false;
            save();
        }
    });
}

ClipboardStore::~ClipboardStore()
{
    if (m_dirty)
        save();
}

void ClipboardStore::scheduleSave()
{
    m_dirty = true;
    if (m_started && m_saveTimer)
        m_saveTimer->start();
    else {
        m_dirty = false;
        save();
    }
}

void ClipboardStore::start()
{
    if (m_started)
        return;
    m_started = true;

    load();

    if (QCoreApplication *app = QCoreApplication::instance()) {
        connect(app, &QCoreApplication::aboutToQuit, this, [this] {
            if (m_dirty) {
                m_dirty = false;
                save();
            }
        });
    }

    if (QClipboard *clipboard = QApplication::clipboard()) {
        connect(clipboard, &QClipboard::dataChanged, this,
                &ClipboardStore::onClipboardChanged, Qt::UniqueConnection);
    }

    emit changed();

    // Capture whatever is currently on the clipboard once the event loop is up.
    if (!m_paused)
        QTimer::singleShot(250, this, &ClipboardStore::captureClipboard);
}

void ClipboardStore::setPaused(bool paused)
{
    if (m_paused == paused)
        return;

    m_paused = paused;
    if (m_paused) {
        if (m_captureTimer)
            m_captureTimer->stop();
    } else if (m_started) {
        m_captureTimer->start(40);
    }
    emit pausedChanged(m_paused);
}

void ClipboardStore::onClipboardChanged()
{
    if (!m_paused && m_captureTimer)
        m_captureTimer->start();
}

void ClipboardStore::captureClipboard()
{
    if (m_paused || !m_started)
        return;

    QClipboard *clipboard = QApplication::clipboard();
    if (!clipboard)
        return;
    const QMimeData *mime = clipboard->mimeData();
    if (!mime)
        return;

    ClipboardEntry entry;
    entry.id = newId();
    entry.createdAt = QDateTime::currentDateTime();

    QStringList localPaths;
    if (mime->hasUrls()) {
        for (const QUrl &url : mime->urls()) {
            if (!url.isLocalFile())
                continue;
            const QString path = QDir::cleanPath(url.toLocalFile());
            if (!path.isEmpty() && !localPaths.contains(path))
                localPaths.append(path);
            if (localPaths.size() >= kMaxPaths)
                break;
        }
    }

    QByteArray imagePng;
    QImage image;
    if (!localPaths.isEmpty()) {
        entry.type = ClipboardEntry::Type::Files;
        entry.paths = localPaths;
        entry.fingerprint = fingerprintPaths(localPaths);
    } else if (mime->hasImage()) {
        image = clipboard->image();
        if (image.isNull())
            image = qvariant_cast<QImage>(mime->imageData());
        if (image.isNull())
            return;

        QBuffer buffer(&imagePng);
        if (!buffer.open(QIODevice::WriteOnly))
            return;
        if (!image.save(&buffer, "PNG"))
            return;
        if (imagePng.size() > kMaxImageBytes)
            return;

        entry.type = ClipboardEntry::Type::Image;
        entry.imageSize = image.size();
        entry.imageBytes = imagePng.size();
        entry.fingerprint = fingerprintImage(imagePng);
    } else if (mime->hasText()) {
        entry.type = ClipboardEntry::Type::Text;
        entry.text = mime->text();
        if (entry.text.trimmed().isEmpty() || entry.text.size() > kMaxTextChars)
            return;
        entry.fingerprint = fingerprintText(entry.text);
    } else {
        return;
    }

    if (entry.fingerprint.isEmpty())
        return;

    if (!m_suppressFingerprint.isEmpty()) {
        const bool suppressed = m_suppressFingerprint == entry.fingerprint;
        m_suppressFingerprint.clear();
        if (suppressed)
            return;
    }

    const int duplicate = indexOfFingerprint(entry.fingerprint);
    if (duplicate >= 0) {
        bumpEntry(duplicate);
        return;
    }

    if (entry.type == ClipboardEntry::Type::Image) {
        const QString dir = imageDir();
        if (!QDir().mkpath(dir))
            return;

        const QString fileName = entry.id + QStringLiteral(".png");
        const QString path = dir + QLatin1Char('/') + fileName;
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            return;
        if (file.write(imagePng) != imagePng.size() || !file.commit())
            return;

        entry.imagePath = path;
    }

    addEntry(std::move(entry));
}

void ClipboardStore::addEntry(ClipboardEntry entry)
{
    if (entry.id.isEmpty())
        entry.id = newId();
    if (entry.createdAt.isValid() == false)
        entry.createdAt = QDateTime::currentDateTime();

    const int duplicate = indexOfFingerprint(entry.fingerprint);
    if (duplicate >= 0) {
        if (!entry.imagePath.isEmpty())
            QFile::remove(entry.imagePath);
        bumpEntry(duplicate);
        return;
    }

    m_entries.prepend(std::move(entry));
    prune();
    scheduleSave();
    emit changed();
}

void ClipboardStore::bumpEntry(int index)
{
    if (index < 0 || index >= m_entries.size())
        return;

    ClipboardEntry entry = m_entries.takeAt(index);
    entry.createdAt = QDateTime::currentDateTime();
    m_entries.prepend(std::move(entry));
    scheduleSave();
    emit changed();
}

void ClipboardStore::remove(const QString &id)
{
    const int index = indexOf(id);
    if (index < 0)
        return;
    removeEntryAt(index, true);
    scheduleSave();
    emit changed();
}

void ClipboardStore::setPinned(const QString &id, bool pinned)
{
    const int index = indexOf(id);
    if (index < 0 || m_entries[index].pinned == pinned)
        return;

    m_entries[index].pinned = pinned;
    if (!pinned)
        prune();
    scheduleSave();
    emit changed();
}

void ClipboardStore::clearUnpinned()
{
    bool removed = false;
    for (int i = m_entries.size() - 1; i >= 0; --i) {
        if (!m_entries[i].pinned) {
            removeEntryAt(i, true);
            removed = true;
        }
    }
    if (!removed)
        return;
    scheduleSave();
    emit changed();
}

bool ClipboardStore::restore(const QString &id)
{
    const int index = indexOf(id);
    if (index < 0)
        return false;

    ClipboardEntry &entry = m_entries[index];
    QClipboard *clipboard = QApplication::clipboard();
    if (!clipboard)
        return false;

    if (entry.type == ClipboardEntry::Type::Image) {
        QImage image(entry.imagePath);
        if (image.isNull()) {
            removeEntryAt(index, true);
            scheduleSave();
            emit changed();
            return false;
        }

        // Keep the bitmap for image editors, but also expose it as a real PNG
        // file so Explorer/Desktop can paste it (CF_HDROP / text/uri-list).
        QString exportPath = exportedImagePath(entry);
        if (!exportPath.isEmpty()) {
            if (!QFileInfo::exists(exportPath)
                && !QFile::copy(entry.imagePath, exportPath)) {
                exportPath.clear();
            } else if (!QFileInfo::exists(exportPath)) {
                exportPath.clear();
            }
        }

        auto *mime = new QMimeData;
        mime->setImageData(QVariant::fromValue(image));
        if (!exportPath.isEmpty())
            mime->setUrls({QUrl::fromLocalFile(exportPath)});

        m_suppressFingerprint = exportPath.isEmpty()
            ? entry.fingerprint
            : fingerprintPaths({exportPath});
        clipboard->setMimeData(mime);
        return true;
    }

    if (entry.type == ClipboardEntry::Type::Files) {
        auto *mime = new QMimeData;
        QList<QUrl> urls;
        urls.reserve(entry.paths.size());
        for (const QString &path : entry.paths)
            urls.append(QUrl::fromLocalFile(path));
        mime->setUrls(urls);
        m_suppressFingerprint = entry.fingerprint;
        clipboard->setMimeData(mime);
        return true;
    }

    if (entry.text.isEmpty())
        return false;

    m_suppressFingerprint = entry.fingerprint;
    clipboard->setText(entry.text);
    return true;
}

bool ClipboardStore::prune()
{
    bool changed = false;
    const QDateTime cutoff = QDateTime::currentDateTime().addDays(-RetentionDays);

    for (int i = m_entries.size() - 1; i >= 0; --i) {
        if (!m_entries[i].pinned && m_entries[i].createdAt < cutoff) {
            removeEntryAt(i, true);
            changed = true;
        }
    }

    int unpinned = 0;
    for (const ClipboardEntry &entry : m_entries) {
        if (!entry.pinned)
            ++unpinned;
    }
    for (int i = m_entries.size() - 1; i >= 0 && unpinned > kMaxEntries; --i) {
        if (!m_entries[i].pinned) {
            removeEntryAt(i, true);
            --unpinned;
            changed = true;
        }
    }

    if (pruneImages())
        changed = true;
    return changed;
}

bool ClipboardStore::pruneImages()
{
    qint64 total = 0;
    for (const ClipboardEntry &entry : m_entries) {
        if (entry.type != ClipboardEntry::Type::Image)
            continue;
        total += entry.imageBytes > 0 ? entry.imageBytes : QFileInfo(entry.imagePath).size();
    }
    if (total <= kMaxImageStoreBytes)
        return false;

    bool changed = false;
    for (int i = m_entries.size() - 1;
         i >= 0 && total > kMaxImageStoreBytes; --i) {
        const ClipboardEntry &entry = m_entries[i];
        if (entry.type != ClipboardEntry::Type::Image || entry.pinned)
            continue;
        const qint64 bytes =
            entry.imageBytes > 0 ? entry.imageBytes : QFileInfo(entry.imagePath).size();
        removeEntryAt(i, true);
        total -= bytes;
        changed = true;
    }
    return changed;
}

void ClipboardStore::load()
{
    m_entries.clear();

    QFile file(dataDir() + QStringLiteral("/history.json"));
    if (!file.open(QIODevice::ReadOnly))
        return;

    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (document.isNull())
        return;

    const QJsonArray items = document.isObject()
        ? document.object().value(QStringLiteral("items")).toArray()
        : document.array();

    for (const QJsonValue &value : items) {
        if (!value.isObject())
            continue;
        const QJsonObject object = value.toObject();

        ClipboardEntry entry;
        entry.id = object.value(QStringLiteral("id")).toString();
        if (entry.id.isEmpty())
            entry.id = newId();
        entry.type = typeFromName(object.value(QStringLiteral("type")).toString());
        entry.text = object.value(QStringLiteral("text")).toString();
        entry.pinned = object.value(QStringLiteral("pinned")).toBool(false);
        entry.createdAt = QDateTime::fromString(
            object.value(QStringLiteral("createdAt")).toString(), Qt::ISODateWithMs);
        if (!entry.createdAt.isValid())
            entry.createdAt = QDateTime::currentDateTime();
        entry.fingerprint = object.value(QStringLiteral("fingerprint")).toString();

        const QJsonArray paths = object.value(QStringLiteral("paths")).toArray();
        for (const QJsonValue &path : paths) {
            if (path.isString() && !path.toString().isEmpty())
                entry.paths.append(path.toString());
        }

        if (entry.type == ClipboardEntry::Type::Text) {
            if (entry.text.isEmpty())
                continue;
            if (entry.fingerprint.isEmpty())
                entry.fingerprint = fingerprintText(entry.text);
        } else if (entry.type == ClipboardEntry::Type::Files) {
            if (entry.paths.isEmpty())
                continue;
            if (entry.fingerprint.isEmpty())
                entry.fingerprint = fingerprintPaths(entry.paths);
        } else {
            const QString fileName = object.value(QStringLiteral("image")).toString();
            if (fileName.isEmpty())
                continue;
            entry.imagePath = imageDir() + QLatin1Char('/') + fileName;
            if (!QFileInfo::exists(entry.imagePath))
                continue;
            entry.imageBytes =
                object.value(QStringLiteral("imageBytes")).toVariant().toLongLong();
            if (entry.imageBytes <= 0)
                entry.imageBytes = QFileInfo(entry.imagePath).size();
            entry.imageSize = QSize(object.value(QStringLiteral("imageWidth")).toInt(),
                                    object.value(QStringLiteral("imageHeight")).toInt());
            if (entry.fingerprint.isEmpty()) {
                QFile imageFile(entry.imagePath);
                if (!imageFile.open(QIODevice::ReadOnly))
                    continue;
                entry.fingerprint = fingerprintImage(imageFile.readAll());
            }
        }

        if (entry.fingerprint.isEmpty())
            continue;
        m_entries.append(std::move(entry));
    }

    std::sort(m_entries.begin(), m_entries.end(),
              [](const ClipboardEntry &a, const ClipboardEntry &b) {
                  return a.createdAt > b.createdAt;
              });

    if (prune())
        save();
}

void ClipboardStore::save() const
{
    if (!QDir().mkpath(dataDir()))
        return;

    QJsonArray items;
    for (const ClipboardEntry &entry : m_entries) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), entry.id);
        object.insert(QStringLiteral("type"), typeName(entry.type));
        object.insert(QStringLiteral("createdAt"),
                      entry.createdAt.toString(Qt::ISODateWithMs));
        object.insert(QStringLiteral("pinned"), entry.pinned);
        object.insert(QStringLiteral("fingerprint"), entry.fingerprint);

        if (entry.type == ClipboardEntry::Type::Text) {
            object.insert(QStringLiteral("text"), entry.text);
        } else if (entry.type == ClipboardEntry::Type::Files) {
            QJsonArray paths;
            for (const QString &path : entry.paths)
                paths.append(path);
            object.insert(QStringLiteral("paths"), paths);
        } else {
            object.insert(QStringLiteral("image"),
                          QFileInfo(entry.imagePath).fileName());
            object.insert(QStringLiteral("imageWidth"), entry.imageSize.width());
            object.insert(QStringLiteral("imageHeight"), entry.imageSize.height());
            object.insert(QStringLiteral("imageBytes"), entry.imageBytes);
        }
        items.append(object);
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("items"), items);

    QSaveFile file(dataDir() + QStringLiteral("/history.json"));
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    file.commit();
}

void ClipboardStore::removeEntryAt(int index, bool deleteImage)
{
    if (index < 0 || index >= m_entries.size())
        return;

    const ClipboardEntry entry = m_entries.takeAt(index);
    if (deleteImage && !entry.imagePath.isEmpty())
        QFile::remove(entry.imagePath);
}

int ClipboardStore::indexOf(const QString &id) const
{
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].id == id)
            return i;
    }
    return -1;
}

int ClipboardStore::indexOfFingerprint(const QString &fingerprint) const
{
    if (fingerprint.isEmpty())
        return -1;
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].fingerprint == fingerprint)
            return i;
    }
    return -1;
}

QString ClipboardStore::dataDir() const
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty())
        base = QDir::homePath() + QStringLiteral("/.mtools");
    return base + QStringLiteral("/clipboard");
}

QString ClipboardStore::imageDir() const
{
    return dataDir() + QStringLiteral("/images");
}

QString ClipboardStore::newId() const
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString ClipboardStore::fingerprintText(const QString &text)
{
    return QStringLiteral("t:") + hashBytes(text.toUtf8());
}

QString ClipboardStore::fingerprintPaths(const QStringList &paths)
{
    return QStringLiteral("f:") + hashBytes(paths.join(QLatin1Char('\n')).toUtf8());
}

QString ClipboardStore::fingerprintImage(const QByteArray &png)
{
    return QStringLiteral("i:") + hashBytes(png);
}
