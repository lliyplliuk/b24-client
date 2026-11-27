#include "app/incoming_call_presenter.h"
#include "app/incoming_call_sound.h"
#include "core/demo_backend.h"
#include "cloud_fixture.h"
#include "ui/incoming_call_banner.h"

#include <QApplication>
#include <QFile>
#include <QTimer>
#include <QProcess>
#include <QTemporaryDir>
#include <QDesktopServices>
#include <QSystemTrayIcon>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTest>

#ifdef TEST_NOTIFICATION_BUS
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusArgument>
#include <QDBusVirtualObject>

class DesktopReceiver final : public QDBusVirtualObject {
public:
    bool notified = false;
    bool silent = false;
    bool closed = false;

    QString introspect(const QString &) const override { return {}; }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &bus) override
    {
        if (message.member() == QStringLiteral("Notify")) {
            const auto args = message.arguments();
            notified = args.at(3).toString() == QStringLiteral("Входящий аудиозвонок");
            silent = qdbus_cast<QVariantMap>(args.at(6)).value(QStringLiteral("suppress-sound")).toBool();
            bus.send(message.createReply(QVariant::fromValue(uint(1))));
            return true;
        }
        if (message.member() == QStringLiteral("CloseNotification")) {
            closed = message.arguments().first().toUInt() == 1;
            bus.send(message.createReply());
            return true;
        }
        return false;
    }
};
#endif

using namespace bx;
using namespace cloud_test;

class BrowserRecorder final : public QObject {
    Q_OBJECT
public:
    QList<QUrl> opened;
public slots:
    void open(const QUrl &url) { opened.append(url); }
};

class TestIncomingCallWorkspace final : public QObject {
    Q_OBJECT
private slots:
#ifdef Q_OS_LINUX
    static QString writePlayer(QTemporaryDir &directory, const QString &name, const QByteArray &body)
    {
        QFile player(directory.filePath(name));
        if (!player.open(QIODevice::WriteOnly))
            return {};
        player.write("#!/bin/sh\ncd \"${0%/*}\" || exit 1\necho run >> \"${0##*/}.runs\"\n" + body);
        player.close();
        player.setPermissions(player.permissions() | QFileDevice::ExeOwner);
        return player.fileName();
    }

    static int runs(QTemporaryDir &directory, const QString &name)
    {
        QFile file(directory.filePath(name + QStringLiteral(".runs")));
        return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
    }

    void successfulPlayerIsNotRestartedAndStopKillsRunningOne()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto previousPath = qgetenv("PATH");
        const auto cleanup = qScopeGuard([&] { qputenv("PATH", previousPath); });
        QVERIFY(!writePlayer(directory, QStringLiteral("canberra-gtk-play"), "exit 0\n").isEmpty());
        qputenv("PATH", directory.path().toLocal8Bit());
        desktop::IncomingCallSound sound;
        QObject banner;
        sound.setRinging(&banner, false);
        QCOMPARE(runs(directory, QStringLiteral("canberra-gtk-play")), 0);
        sound.setRinging(&banner, true);
        QTRY_COMPARE(runs(directory, QStringLiteral("canberra-gtk-play")), 1);
        QTest::qWait(300);
        QCOMPARE(runs(directory, QStringLiteral("canberra-gtk-play")), 1);
        sound.setRinging(&banner, false);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        QVERIFY(!writePlayer(directory, QStringLiteral("canberra-gtk-play"), "read -r stop\n").isEmpty());
        sound.setRinging(&banner, true);
        QPointer<QProcess> process;
        QTRY_VERIFY((process = sound.findChild<QProcess *>()));
        QTRY_COMPARE(process->state(), QProcess::Running);
        sound.setRinging(&banner, false);
        QTRY_VERIFY(!process);
    }

    void longPlayerIsRepeatedUntilStop()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto previousPath = qgetenv("PATH");
        const auto cleanup = qScopeGuard([&] { qputenv("PATH", previousPath); });
        // The player lasts longer than the repeat threshold (real time, 0.6 s vs 500 ms).
        QVERIFY(!writePlayer(directory, QStringLiteral("canberra-gtk-play"), "/bin/sleep 0.6\n").isEmpty());
        qputenv("PATH", directory.path().toLocal8Bit());
        desktop::IncomingCallSound sound;
        QObject banner;
        sound.setRinging(&banner, true);
        QTRY_VERIFY_WITH_TIMEOUT(runs(directory, QStringLiteral("canberra-gtk-play")) >= 2, 5000);
        sound.setRinging(&banner, false);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        const auto stopped = runs(directory, QStringLiteral("canberra-gtk-play"));
        QTest::qWait(900);
        QCOMPARE(runs(directory, QStringLiteral("canberra-gtk-play")), stopped);
    }

    void failingPlayersFallBackInOrderThenSingleBell()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto oldPath = qgetenv("PATH");
        const auto oldData = qgetenv("XDG_DATA_DIRS");
        const auto restore = qScopeGuard([&] {
            qputenv("PATH", oldPath);
            qputenv("XDG_DATA_DIRS", oldData);
        });
        const auto sample = QStringLiteral("sounds/freedesktop/stereo/message-new-instant.oga");
        QVERIFY(QDir(directory.path()).mkpath(QFileInfo(sample).path()));
        QFile soundFile(directory.filePath(sample));
        QVERIFY(soundFile.open(QIODevice::WriteOnly));
        soundFile.close();
        for (const auto &name : {"canberra-gtk-play", "paplay", "pw-play"})
            QVERIFY(!writePlayer(directory, QLatin1String(name), "exit 1\n").isEmpty());
        qputenv("PATH", directory.path().toLocal8Bit());
        qputenv("XDG_DATA_DIRS", directory.path().toLocal8Bit());
        desktop::IncomingCallSound sound;
        QObject banner;
        sound.setRinging(&banner, true);
        QTRY_COMPARE(runs(directory, QStringLiteral("pw-play")), 1);
        QTest::qWait(300);
        for (const auto &name : {"canberra-gtk-play", "paplay", "pw-play"})
            QCOMPARE(runs(directory, QLatin1String(name)), 1);
        QVERIFY(sound.findChildren<QTimer *>().isEmpty());
        sound.setRinging(&banner, false);
    }
#endif

    static QList<ui::IncomingCallBanner *> visibleBanners()
    {
        QList<ui::IncomingCallBanner *> banners;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (auto *banner = qobject_cast<ui::IncomingCallBanner *>(widget); banner && banner->isVisible())
                banners.append(banner);
        }
        return banners;
    }

    void newestCallOwnsTheSingleBannerAndEarlierOneReturns()
    {
        DemoBackend backend;
        QSystemTrayIcon tray;
        desktop::IncomingCallPresenter presenter(backend, tray);
        IncomingCall first;
        first.id = QStringLiteral("1");
        first.callerName = QStringLiteral("Анна");
        IncomingCall second;
        second.id = QStringLiteral("2");
        second.callerName = QStringLiteral("Борис");
        emit backend.incomingCall(first, true);
        emit backend.incomingCall(second, true);
        QCOMPARE(visibleBanners().size(), 1);
        auto caller = [&] { return visibleBanners().first()->findChild<QLabel *>(QStringLiteral("callCaller"))->text(); };
        QCOMPARE(caller(), QStringLiteral("Борис"));
        QCOMPARE(visibleBanners().first()->findChildren<QPushButton *>(QStringLiteral("answerCall")).size(), 1);
        emit backend.incomingCallEnded(QStringLiteral("2"));
        QCOMPARE(visibleBanners().size(), 1);
        QCOMPARE(caller(), QStringLiteral("Анна"));
        backend.dismissIncomingCall(QStringLiteral("1"));
        QVERIFY(visibleBanners().isEmpty());
    }

    void answerOpensPortalChat()
    {
#ifdef TEST_NOTIFICATION_BUS
        DesktopReceiver receiver;
        auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("test-receiver"));
        QVERIFY(bus.registerService(QStringLiteral("org.freedesktop.Notifications")));
        QVERIFY(bus.registerVirtualObject(QStringLiteral("/org/freedesktop/Notifications"), &receiver));
#endif
        CloudFixture fixture;
        fixture.portalStatusFixture = true;
        fixture.portalStatus = QStringLiteral("dnd");
        QVERIFY(fixture.start());
        CloudBackend backend(fixture.session(), true);
        QSystemTrayIcon tray;
        desktop::IncomingCallPresenter presenter(backend, tray);
        BrowserRecorder browser;
        QDesktopServices::setUrlHandler(QStringLiteral("http"), &browser, "open");
        const auto cleanup = qScopeGuard([] { QDesktopServices::unsetUrlHandler(QStringLiteral("http")); });
        QSignalSpy online(&backend, &Backend::connectionChanged);
        backend.start();
        QTRY_VERIFY(!online.isEmpty());

        fixture.pushIm("invite", "Call::incoming", {{"callId", 87}, {"senderId", 22}, {"chatId", 91},
                                                   {"callUrl", "https://other.invalid/call"}});
        const auto liveBanner = []() -> ui::IncomingCallBanner * {
            for (auto *widget : QApplication::topLevelWidgets()) {
                if (auto *banner = qobject_cast<ui::IncomingCallBanner *>(widget); banner && banner->isVisible())
                    return banner;
            }
            return nullptr;
        };
        QTRY_VERIFY(liveBanner());
#ifdef TEST_NOTIFICATION_BUS
        QTRY_VERIFY(receiver.notified);
        QVERIFY(receiver.silent);
#endif
        auto *answer = liveBanner()->findChild<QPushButton *>(QStringLiteral("answerCall"));
        QVERIFY(answer && answer->isEnabled());
        QDesktopServices::setUrlHandler(QStringLiteral("http"), &browser, "missingHandler");
        answer->click();
        QVERIFY(liveBanner());
        QVERIFY(browser.opened.isEmpty());
        QDesktopServices::setUrlHandler(QStringLiteral("http"), &browser, "open");
        answer->click();
        QVERIFY(!liveBanner());
        QCOMPARE(browser.opened.size(), 1);
        QCOMPARE(browser.opened.first(), fixture.session().origin.resolved(QUrl(QStringLiteral("/online/?IM_DIALOG=chat91"))));
        fixture.pushIm("finish", "Call::finish", {{"callId", 87}});
        QVERIFY(fixture.waitForPullDelivery());
        QVERIFY(!liveBanner());
#ifdef TEST_NOTIFICATION_BUS
        QTRY_VERIFY(receiver.closed);
#endif
        backend.stop();
    }
};

QTEST_MAIN(TestIncomingCallWorkspace)
#include "tst_ui_incoming_call.moc"
