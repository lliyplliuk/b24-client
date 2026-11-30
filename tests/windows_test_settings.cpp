#include <QDir>
#include <QSettings>
#include <qt_windows.h>

namespace {

void isolateSettings()
{
    const QString config = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (!QDir::isAbsolutePath(config) || !QDir(config).exists())
        qFatal("Run this test with CTest to provide an isolated settings directory");

    // QSettings(org, app) always uses NativeFormat. Keep even explicit HKCU paths in a
    // process-private registry hive, including the autostart test's Windows Run key.
    const std::wstring file = QDir::toNativeSeparators(config + "/hkcu.hiv").toStdWString();
    HKEY hive;
    LSTATUS result = RegLoadAppKeyW(file.c_str(), &hive, KEY_ALL_ACCESS, 0, 0);
    if (result != ERROR_SUCCESS)
        qFatal("Could not load the test registry hive (error %ld)", result);
    result = RegOverridePredefKey(HKEY_CURRENT_USER, hive);
    if (result != ERROR_SUCCESS)
        qFatal("Could not isolate HKEY_CURRENT_USER (error %ld)", result);
    // Keep the hive open until process exit, including during static destruction.

    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, config);
}

Q_CONSTRUCTOR_FUNCTION(isolateSettings)

} // namespace
