#include "app/autostart.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#ifdef Q_OS_WIN
#include <QProcess>
#endif

namespace bx::autostart {
namespace {
#if defined(Q_OS_LINUX)
QString entryPath(const QString &directory)
{
    const auto path = directory.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/autostart"
        : directory;
    return QDir(path).filePath("bitrix24-client.desktop");
}

QString desktopExecutable()
{
    QString path = qEnvironmentVariable("APPIMAGE");
    if (path.isEmpty())
        path = QCoreApplication::applicationFilePath();
    // Exec quoting is decoded after the desktop-entry string escapes.
    path.replace('\\', "\\\\");
    for (const auto character : QStringLiteral("\"`$"))
        path.replace(character, QStringLiteral("\\") + character);
    path.replace('%', "%%");
    path.replace('\\', "\\\\");
    path.replace('\n', "\\n").replace('\r', "\\r").replace('\t', "\\t");
    return '"' + path + '"';
}
#elif defined(Q_OS_WIN)
QSettings runKey(const QString &location)
{
    return QSettings(location.isEmpty()
        ? QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run")
        : location, QSettings::NativeFormat);
}
#endif
} // namespace

bool isEnabled(const QString &location)
{
#if defined(Q_OS_LINUX)
    QFile entry(entryPath(location));
    if (!QFileInfo(entry).isFile() || !entry.open(QIODevice::ReadOnly))
        return false;

    bool desktopGroup = false;
    while (!entry.atEnd()) {
        const auto line = entry.readLine().trimmed();
        if (line.startsWith('[')) {
            desktopGroup = line == "[Desktop Entry]";
        } else if (desktopGroup) {
            const auto separator = line.indexOf('=');
            if (separator < 0)
                continue;
            const auto key = line.first(separator).trimmed();
            const auto value = line.sliced(separator + 1).trimmed();
            if ((key == "Hidden" && value == "true")
                || (key == "X-GNOME-Autostart-enabled" && value == "false"))
                return false;
        }
    }
    return entry.error() == QFileDevice::NoError;
#elif defined(Q_OS_WIN)
    const auto command = runKey(location).value("bitrix24-client").toString();
    const auto arguments = QProcess::splitCommand(command);
    if (arguments.isEmpty() || !QDir::isAbsolutePath(arguments.first()))
        return false;
    return QFileInfo(arguments.first()) == QFileInfo(QCoreApplication::applicationFilePath());
#else
    Q_UNUSED(location);
    return false;
#endif
}

bool setEnabled(bool enabled, const QString &location)
{
#if defined(Q_OS_LINUX)
    const auto path = entryPath(location);
    if (!enabled)
        return !QFileInfo::exists(path) || QFile::remove(path);
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QSaveFile file(path);
    const auto entry = QStringLiteral("[Desktop Entry]\nType=Application\nName=Битрикс24\n"
                                      "Comment=Запуск клиента Битрикс24 при входе в систему\n"
                                      "Terminal=false\nX-GNOME-Autostart-enabled=true\nExec=%1 --minimized\n")
        .arg(desktopExecutable()).toUtf8();
    return file.open(QIODevice::WriteOnly) && file.write(entry) == entry.size() && file.commit();
#elif defined(Q_OS_WIN)
    auto settings = runKey(location);
    if (enabled) {
        const auto path = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
        settings.setValue("bitrix24-client", '"' + path + "\" --minimized");
    } else {
        settings.remove("bitrix24-client");
    }
    settings.sync();
    return settings.status() == QSettings::NoError;
#else
    Q_UNUSED(enabled);
    Q_UNUSED(location);
    return false;
#endif
}

bool startInTray(bool minimized, bool trayAvailable)
{
    return minimized && trayAvailable;
}

} // namespace bx::autostart
