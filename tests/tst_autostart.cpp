#include "app/autostart.h"
#include "core/demo_backend.h"
#include "ui/main_window.h"
#include "workspace_sections.h"

#include <QCheckBox>
#include <QDialog>
#include <QPushButton>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QtTest>

#ifdef TEST_X11_TRAY
#include <QProcess>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#endif

using namespace bx::autostart;

class AutostartTest : public QObject {
    Q_OBJECT
private slots:
    void registration()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
#if defined(Q_OS_LINUX)
        const QString location = temp.filePath("autostart");
        const QByteArray previous = qgetenv("APPIMAGE");
        const auto restore = qScopeGuard([&] {
            if (previous.isNull())
                qunsetenv("APPIMAGE");
            else
                qputenv("APPIMAGE", previous);
        });
        qunsetenv("APPIMAGE");
        QFile entry(location + "/bitrix24-client.desktop");
        const auto contents = [&] {
            if (!entry.open(QIODevice::ReadOnly))
                return QByteArray{};
            const auto data = entry.readAll();
            entry.close();
            return data;
        };
        QVERIFY(!isEnabled(location));
        QVERIFY(setEnabled(true, location));
        QVERIFY(contents().split('\n').contains("Exec=\"" + QCoreApplication::applicationFilePath().toUtf8() + "\" --minimized"));
        QVERIFY(entry.remove());
        QVERIFY(!isEnabled(location));
        qputenv("APPIMAGE", R"(/opt/Битрикс 100% "$HOME`test`"\client.AppImage)");
        QVERIFY(setEnabled(true, location));
        const auto lines = contents().split('\n');
        QVERIFY(lines.contains(R"(Exec="/opt/Битрикс 100%% \\"\\$HOME\\`test\\`\\"\\\\client.AppImage" --minimized)"));
        QVERIFY(lines.contains("Terminal=false"));
        QVERIFY(lines.contains("Comment=Запуск клиента Битрикс24 при входе в систему"));
        QVERIFY(lines.contains("X-GNOME-Autostart-enabled=true"));
#elif defined(Q_OS_WIN)
        const QString location = "HKEY_CURRENT_USER\\Software\\bitrix24-client-tests\\" + QDir(temp.path()).dirName();
        QSettings run(location, QSettings::NativeFormat);
        const auto cleanup = qScopeGuard([&] { run.remove(""); });
        QVERIFY(!isEnabled(location));
        QVERIFY(setEnabled(true, location));
        QCOMPARE(run.value("bitrix24-client").toString(),
                 "\"" + QDir::toNativeSeparators(QCoreApplication::applicationFilePath()) + "\" --minimized");
        const auto current = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
        run.setValue("bitrix24-client", '"' + current.toUpper() + '"');
        run.sync();
        QVERIFY(isEnabled(location));
        run.setValue("bitrix24-client", '"' + current + ".old.exe\" --minimized");
        run.sync();
        QVERIFY(!isEnabled(location));
        QVERIFY(setEnabled(true, location));
        QCOMPARE(run.value("bitrix24-client").toString(), '"' + current + "\" --minimized");
        run.remove("bitrix24-client");
        run.sync();
        QVERIFY(!isEnabled(location));
        QVERIFY(setEnabled(true, location));
#else
        QSKIP("Login registration is unsupported on this platform");
        const QString location;
#endif
        QVERIFY(isEnabled(location));
        QVERIFY(setEnabled(false, location));
        QVERIFY(!isEnabled(location));
        QVERIFY(setEnabled(false, location));
    }

    void desktopEntryOverrides_data()
    {
        QTest::addColumn<QByteArray>("setting");
        QTest::newRow("hidden") << QByteArray("Hidden=true");
        QTest::newRow("gnome-disabled") << QByteArray("X-GNOME-Autostart-enabled=false");
    }

    void desktopEntryOverrides()
    {
#ifdef Q_OS_LINUX
        QFETCH(QByteArray, setting);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile entry(dir.filePath("bitrix24-client.desktop"));
        QVERIFY(entry.open(QIODevice::WriteOnly));
        const QByteArray disabled = "[Desktop Entry]\n" + setting + "\n";
        QCOMPARE(entry.write(disabled), disabled.size());
        entry.close();
        QVERIFY(!isEnabled(dir.path()));
        QVERIFY(setEnabled(true, dir.path()));
        QVERIFY(isEnabled(dir.path()));
        QVERIFY(entry.open(QIODevice::ReadOnly));
        const auto lines = entry.readAll().split('\n');
        QVERIFY(!lines.contains(setting));
        QVERIFY(lines.contains("X-GNOME-Autostart-enabled=true"));
        entry.close();
        QVERIFY(entry.open(QIODevice::Append));
        const QByteArray action = "[Desktop Action Example]\n" + setting + "\n";
        QCOMPARE(entry.write(action), action.size());
        entry.close();
        QVERIFY(isEnabled(dir.path()));
#else
        QSKIP("Desktop entries apply to Linux");
#endif
    }

    void profileSetting()
    {
#ifdef Q_OS_LINUX
        QTemporaryDir config;
        QVERIFY(config.isValid());
        const auto previous = qgetenv("XDG_CONFIG_HOME");
        const auto restore = qScopeGuard([&] {
            if (previous.isNull())
                qunsetenv("XDG_CONFIG_HOME");
            else
                qputenv("XDG_CONFIG_HOME", previous);
        });
        qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
        bx::DemoBackend backend;
        bx::MainWindow window(&backend, bx::test::workspaceSections());
        QPushButton *profile = nullptr;
        for (auto *button : window.findChildren<QPushButton *>()) {
            if (button->accessibleName() == QStringLiteral("Настройки профиля"))
                profile = button;
        }
        QVERIFY(profile);
        profile->click();
        QCheckBox *toggle = nullptr;
        for (auto *check : window.findChildren<QCheckBox *>()) {
            if (check->text() == QStringLiteral("Запускать при входе в систему"))
                toggle = check;
        }
        QVERIFY(toggle && !toggle->isChecked());
        toggle->click();
        const auto path = config.filePath("autostart/bitrix24-client.desktop");
        QVERIFY(QFile::exists(path));
        auto *dialog = qobject_cast<QDialog *>(toggle->window());
        QVERIFY(dialog);
        dialog->accept();
        QVERIFY(QFile::remove(path));
        profile->click();
        QVERIFY(!toggle->isChecked());
#else
        QSKIP("Uses an isolated XDG configuration directory");
#endif
    }

    void initialVisibility()
    {
        QVERIFY(startInTray(true, true));
        QVERIFY(!startInTray(true, false));
        QVERIFY(!startInTray(false, true));
        QVERIFY(!startInTray(false, false));
    }
#ifdef TEST_X11_TRAY
    void launchMinimized_data()
    {
        QTest::addColumn<bool>("trayAvailable");
        QTest::addColumn<bool>("demo");
        QTest::newRow("workspace-in-tray") << true << true;
        QTest::newRow("workspace-without-tray") << false << true;
        QTest::newRow("sign-in-in-tray") << true << false;
        QTest::newRow("sign-in-without-tray") << false << false;
    }

    void launchMinimized()
    {
        QFETCH(bool, trayAvailable);
        QFETCH(bool, demo);
        if (!qEnvironmentVariableIsSet("BX_AUTOSTART_XVFB"))
            QSKIP("Requires the isolated X server provided by CTest");

        auto *display = XOpenDisplay(nullptr);
        QVERIFY(display);
        const auto closeDisplay = qScopeGuard([&] { XCloseDisplay(display); });
        const auto root = DefaultRootWindow(display);
        const auto manager = XCreateSimpleWindow(display, root, 0, 0, 1, 1, 0, 0, 0);
        const auto selection = XInternAtom(display, "_NET_SYSTEM_TRAY_S0", False);
        QCOMPARE(XGetSelectionOwner(display, selection), Window(None));
        if (trayAvailable)
            XSetSelectionOwner(display, selection, manager, CurrentTime);
        XSync(display, False);

        QTemporaryDir config;
        QVERIFY(config.isValid());
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("XDG_CONFIG_HOME", config.path());
        env.insert("QT_QPA_PLATFORM", "xcb");
        env.insert("DBUS_SESSION_BUS_ADDRESS", "unix:path=" + config.filePath("no-bus"));
        QProcess client;
        client.setProcessEnvironment(env);
        QStringList args{"--minimized"};
        if (demo)
            args << "--demo";
        client.start(QCoreApplication::applicationDirPath() + "/bitrix24-client", args);
        QVERIFY(client.waitForStarted());
        const auto stopClient = qScopeGuard([&] {
            client.kill();
            client.waitForFinished();
        });

        Window icon = None;
        const auto hasVisibleWindow = [&] {
            Window base, parent, *children = nullptr;
            unsigned int count = 0;
            XQueryTree(display, root, &base, &parent, &children, &count);
            const auto freeChildren = qScopeGuard([&] { XFree(children); });
            for (unsigned int i = 0; i < count; ++i) {
                XWindowAttributes attributes{};
                if (children[i] != manager && children[i] != icon
                    && XGetWindowAttributes(display, children[i], &attributes)
                    && !attributes.override_redirect && attributes.map_state == IsViewable)
                    return true;
            }
            return false;
        };
        if (trayAvailable) {
            const auto opcode = XInternAtom(display, "_NET_SYSTEM_TRAY_OPCODE", False);
            const auto dockRequested = [&] {
                XEvent event;
                while (XCheckTypedWindowEvent(display, manager, ClientMessage, &event)) {
                    if (event.xclient.message_type == opcode && event.xclient.data.l[1] == 0)
                        icon = event.xclient.data.l[2];
                }
                return icon != None;
            };
            QTRY_VERIFY(dockRequested());
            QVERIFY(!hasVisibleWindow());

            // A tray click must still be able to open the hidden workspace or sign-in dialog.
            XEvent click{};
            click.xbutton.display = display;
            click.xbutton.window = icon;
            click.xbutton.root = root;
            click.xbutton.same_screen = True;
            click.xbutton.button = Button1;
            click.type = ButtonPress;
            XSendEvent(display, icon, False, ButtonPressMask, &click);
            click.type = ButtonRelease;
            XSendEvent(display, icon, False, ButtonReleaseMask, &click);
            XFlush(display);
        }
        QTRY_VERIFY(hasVisibleWindow());
    }
#endif

};

QTEST_MAIN(AutostartTest)
#include "tst_autostart.moc"
