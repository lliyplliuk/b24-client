#include "app/single_instance.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>

namespace bx {
namespace {

QString lockPath()
{
    // IniFormat gives us the user's settings directory even on Windows, where
    // NativeFormat would return a registry key instead of a filesystem path.
    const QSettings settings(QSettings::IniFormat, QSettings::UserScope,
                             QStringLiteral("bitrix24-client"), QStringLiteral("bitrix24-client"));
    return QFileInfo(settings.fileName()).dir().filePath(QStringLiteral("client-instance.lock"));
}

} // namespace

SingleInstance::SingleInstance() : m_lock(lockPath())
{
    const QFileInfo file(m_lock.fileName());
    if (!file.dir().mkpath(QStringLiteral(".")))
        return;

    // QLockFile reads an existing file for its PID. Reading a FIFO could block startup.
    if (file.isSymLink() || (file.exists() && !file.isFile()))
        return;

    m_lock.setStaleLockTime(0);
    if (m_lock.tryLock(0))
        m_status = First;
    else if (m_lock.error() == QLockFile::LockFailedError && m_lock.getLockInfo(nullptr, nullptr, nullptr))
        m_status = AlreadyRunning;
}

} // namespace bx
