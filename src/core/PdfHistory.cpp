#include "core/PdfHistory.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>

namespace {

constexpr int kDefaultLimit = 1000;
constexpr int kMaximumLimit = 10000;
constexpr char kFilesKey[] = "pdf/recentFiles";
constexpr char kLimitKey[] = "pdf/historyLimit";

QString normalizedPath(const QString &path)
{
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    return QDir::cleanPath(canonical.isEmpty() ? info.absoluteFilePath() : canonical);
}

bool samePath(const QString &a, const QString &b)
{
    return QDir::cleanPath(a).compare(QDir::cleanPath(b), Qt::CaseInsensitive) == 0;
}

void saveFiles(QStringList files, int limit)
{
    while (files.size() > limit)
        files.removeLast();
    QSettings().setValue(QString::fromLatin1(kFilesKey), files);
}

} // namespace

namespace PdfHistory {

QStringList files()
{
    return QSettings().value(QString::fromLatin1(kFilesKey)).toStringList();
}

void add(const QString &path)
{
    if (path.trimmed().isEmpty())
        return;

    const QString normalized = normalizedPath(path);
    if (normalized.isEmpty())
        return;

    QStringList recent = files();
    for (int i = recent.size() - 1; i >= 0; --i) {
        if (samePath(recent.at(i), normalized))
            recent.removeAt(i);
    }
    recent.prepend(normalized);
    saveFiles(recent, limit());
}

void remove(const QString &path)
{
    if (path.isEmpty())
        return;
    QStringList recent = files();
    bool changed = false;
    for (int i = recent.size() - 1; i >= 0; --i) {
        if (samePath(recent.at(i), path)) {
            recent.removeAt(i);
            changed = true;
        }
    }
    if (changed)
        saveFiles(recent, limit());
}

int limit()
{
    const int value = QSettings()
                          .value(QString::fromLatin1(kLimitKey), kDefaultLimit)
                          .toInt();
    return qBound(1, value, kMaximumLimit);
}

void setLimit(int limit)
{
    const int bounded = qBound(1, limit, kMaximumLimit);
    QSettings().setValue(QString::fromLatin1(kLimitKey), bounded);
    trim();
}

void trim()
{
    saveFiles(files(), limit());
}

} // namespace PdfHistory
