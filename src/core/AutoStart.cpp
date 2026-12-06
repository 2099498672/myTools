#include "core/AutoStart.h"

#include <QCoreApplication>
#include <QDir>
#include <QSettings>

#ifdef Q_OS_WIN

namespace {

constexpr char kRunKey[] =
    "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr char kValueName[] = "mTools";

QSettings runKeySettings()
{
    return QSettings(QString::fromLatin1(kRunKey), QSettings::NativeFormat);
}

QString launchCommand()
{
    return QLatin1Char('"')
        + QDir::toNativeSeparators(QCoreApplication::applicationFilePath())
        + QLatin1Char('"');
}

QString storedExecutablePath(const QString &command)
{
    QString path = command.trimmed();
    if (path.startsWith(QLatin1Char('"'))) {
        const int closing = path.indexOf(QLatin1Char('"'), 1);
        path = closing > 0 ? path.mid(1, closing - 1) : path.mid(1);
    }
    return QDir::fromNativeSeparators(path);
}

QString currentExecutablePath()
{
    return QDir::fromNativeSeparators(
        QDir::toNativeSeparators(QCoreApplication::applicationFilePath()));
}

bool isCurrentExecutable(const QString &command)
{
    return storedExecutablePath(command).compare(
               currentExecutablePath(), Qt::CaseInsensitive)
        == 0;
}

} // namespace

bool AutoStart::isSupported()
{
    return true;
}

bool AutoStart::isEnabled()
{
    QSettings settings = runKeySettings();
    if (!settings.contains(QString::fromLatin1(kValueName)))
        return false;
    return isCurrentExecutable(
        settings.value(QString::fromLatin1(kValueName)).toString());
}

bool AutoStart::setEnabled(bool enabled, QString *errorMessage)
{
    QSettings settings = runKeySettings();
    if (enabled)
        settings.setValue(QString::fromLatin1(kValueName), launchCommand());
    else
        settings.remove(QString::fromLatin1(kValueName));
    settings.sync();

    if (settings.status() != QSettings::NoError) {
        if (errorMessage)
            *errorMessage = QStringLiteral("无法写入当前用户的 Windows 启动项。");
        return false;
    }

    if (errorMessage)
        errorMessage->clear();
    return true;
}

void AutoStart::refresh()
{
    QSettings settings = runKeySettings();
    const QString valueName = QString::fromLatin1(kValueName);
    if (!settings.contains(valueName))
        return;

    // The executable may have been moved since auto-start was enabled. Keep
    // the entry usable instead of silently launching a stale path.
    if (!isCurrentExecutable(settings.value(valueName).toString())) {
        settings.setValue(valueName, launchCommand());
        settings.sync();
    }
}

#else

bool AutoStart::isSupported()
{
    return false;
}

bool AutoStart::isEnabled()
{
    return false;
}

bool AutoStart::setEnabled(bool enabled, QString *errorMessage)
{
    Q_UNUSED(enabled);
    if (errorMessage)
        *errorMessage = QStringLiteral("当前平台不支持开机自启。");
    return false;
}

void AutoStart::refresh()
{
}

#endif
