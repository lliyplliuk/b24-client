#include "test_isolation.h"

#include <QDir>
#include <QSettings>
#include <QStandardPaths>
#include <QtTest>

#ifdef Q_OS_WIN
#include <QScopeGuard>
#include <QUuid>
#include <qt_windows.h>
#endif

class TestIsolation : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // The test only makes sense inside the build tree: outside CTest it would check
        // the settings of the owner.
        test_isolation::requireIsolatedHome("tst_test_isolation");
    }

    void settingsStayInBuildTree()
    {
        const QDir home(QStringLiteral(BX_BUILD_DIR "/test-home/tst_test_isolation"));
        for (const char *name : {"HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_STATE_HOME"}) {
            const QString path = qEnvironmentVariable(name);
            QVERIFY2(QDir::isAbsolutePath(path) && QDir(path).exists(), name);
            QVERIFY2(path == home.path() || path.startsWith(home.path() + '/'), name);
        }
#ifdef Q_OS_WIN
        // Windows resolves standard paths through Known Folders. Check the actual settings backend.
        QCOMPARE(QSettings::defaultFormat(), QSettings::IniFormat);
        QCoreApplication::setOrganizationName(QStringLiteral("ctest"));
        const QSettings settings;
        QVERIFY2(settings.fileName().startsWith(home.path() + '/'), qPrintable(settings.fileName()));
#else
        for (auto location : {QStandardPaths::GenericConfigLocation, QStandardPaths::AppConfigLocation}) {
            const QString path = QStandardPaths::writableLocation(location);
            QVERIFY2(path.startsWith(home.path() + '/'), qPrintable(path));
        }
#endif
    }

#ifdef Q_OS_WIN
    void nativeSettingsReadFromPrivateHive()
    {
        const QDir config(qEnvironmentVariable("XDG_CONFIG_HOME"));
        const std::wstring file = QDir::toNativeSeparators(config.filePath("hkcu.hiv")).toStdWString();
        HKEY hive;
        QCOMPARE(RegLoadAppKeyW(file.c_str(), &hive, KEY_ALL_ACCESS, 0, 0), LSTATUS(ERROR_SUCCESS));
        const auto closeHive = qScopeGuard([&] { RegCloseKey(hive); });

        const QString marker = QUuid::createUuid().toString();
        const std::wstring value = marker.toStdWString();
        QCOMPARE(RegSetKeyValueW(hive, L"Software\\ctest\\isolation", L"probe", REG_SZ, value.c_str(),
                                 DWORD((value.size() + 1) * sizeof(wchar_t))), LSTATUS(ERROR_SUCCESS));
        const QSettings native(QStringLiteral("ctest"), QStringLiteral("isolation"));
        QCOMPARE(native.value("probe").toString(), marker);
    }
#endif
};

QTEST_GUILESS_MAIN(TestIsolation)
#include "tst_test_isolation.moc"
