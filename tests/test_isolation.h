#pragma once

#include <QDir>
#include <QString>

namespace test_isolation {

// Every test runs with its own HOME and XDG folders inside the build tree
// (bx_isolate_ctest_directory in the top-level CMakeLists.txt). A test binary started
// directly, outside CTest, would take the owner's own instance lock
// (~/.config/bitrix24-client/client-instance.lock) and the owner's settings, so refuse
// to run instead of touching them.
inline void requireIsolatedHome(const char *testName)
{
    const auto config = qEnvironmentVariable("XDG_CONFIG_HOME");
    const auto home = qEnvironmentVariable("HOME");
    const QString root = QStringLiteral(BX_BUILD_DIR "/test-home");
    const auto inside = [&root](const QString &path) {
        return QDir::isAbsolutePath(path)
            && (path == root || path.startsWith(root + QLatin1Char('/')));
    };
    if (!inside(config) || !inside(home))
        qFatal("%s must run through CTest: HOME and XDG_CONFIG_HOME must be inside %s "
               "(HOME=%s, XDG_CONFIG_HOME=%s)",
               testName, qPrintable(root), qPrintable(home), qPrintable(config));
}

} // namespace test_isolation
