#include "app/desktop_notification.h"
#include "app/unread_attention.h"
#include "core/models.h"
#include "pilot_fixture.h"
#include "cloud_fixture.h"
#include "cloud/cloud_backend.h"
#include "core/visible_areas.h"
#include "ui/theme.h"

#include <QApplication>
#include <QImage>
#include <QPixmap>
#include <QSignalSpy>
#include <QSystemTrayIcon>
#include <QTest>
#include <QWidget>

#ifdef TEST_NOTIFICATION_BUS
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>

class NotificationReceiver final : public QDBusVirtualObject {
public:
    QList<QVariantMap> hints;
    QList<uint> closed;

    QString introspect(const QString &) const override { return {}; }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &bus) override
    {
        if (message.member() == QStringLiteral("CloseNotification")) {
            closed.append(message.arguments().first().toUInt());
            bus.send(message.createReply());
            return true;
        }
        if (message.member() != QStringLiteral("Notify"))
            return false;
        hints.append(qdbus_cast<QVariantMap>(message.arguments().at(6)));
        bus.send(message.createReply(QVariant::fromValue(uint(hints.size()))));
        return true;
    }
};

class LauncherListener final : public QObject {
    Q_OBJECT
public:
    QList<QDBusMessage> updates;
public slots:
    void update(const QDBusMessage &message) { updates.append(message); }
};
#endif

using namespace bx;
using namespace bx::test;

namespace {

QIcon plainIcon()
{
    QPixmap pixmap(32, 32);
    pixmap.fill(QColor(QStringLiteral("#2fc6f6")));
    return QIcon(pixmap);
}

bool hasDangerDot(const QIcon &icon)
{
    const auto image = icon.pixmap(QSize(32, 32)).toImage();
    const auto danger = theme::palette().danger;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.pixelColor(x, y).rgb() == danger.rgb())
                return true;
    return false;
}

} // namespace

class AppAttentionTest final : public QObject {
    Q_OBJECT

private slots:
    void trayIconCarriesDotOnlyWhileChatsAreUnread()
    {
        const auto base = plainIcon();
        QVERIFY(!hasDangerDot(desktop::trayIcon(base, 0)));
        QVERIFY(hasDangerDot(desktop::trayIcon(base, 1)));
        QVERIFY(hasDangerDot(desktop::trayIcon(base, 250)));
    }

    void trayFollowsTheChatUnreadCount()
    {
        FixtureBackend backend(nullptr, false);
        backend.railUnread = 4;
        QSystemTrayIcon tray(plainIcon());
        desktop::UnreadAttention attention(backend, tray, plainIcon());
        QVERIFY(hasDangerDot(tray.icon()));
        QCOMPARE(attention.unread(), 4);

        backend.railUnread = 0;
        emit backend.unreadChatCountChanged(0);
        QVERIFY(!hasDangerDot(tray.icon()));
        QCOMPARE(attention.unread(), 0);

        backend.railUnread = 2;
        emit backend.unreadChatCountChanged(2);
        QVERIFY(hasDangerDot(tray.icon()));
    }

    void windowRailCountWinsWhileTheWindowLives()
    {
        FixtureBackend backend(nullptr, false);
        backend.railUnread = 5;
        QSystemTrayIcon tray(plainIcon());
        desktop::UnreadAttention attention(backend, tray, plainIcon());
        QCOMPARE(attention.unread(), 5);
        auto *window = new QWidget;
        attention.setWindow(window);
        QCOMPARE(attention.unread(), 5);
        attention.setWindowUnread(0);
        QCOMPARE(attention.unread(), 0);
        QVERIFY(!hasDangerDot(tray.icon()));
        emit backend.unreadChatCountChanged(5);
        QCOMPARE(attention.unread(), 0);
        delete window;
        QCOMPARE(attention.unread(), 5);
        QVERIFY(hasDangerDot(tray.icon()));
    }

#ifdef Q_OS_LINUX
    void launcherEntryAnnouncesTheCountForTheDesktopFile()
    {
        const auto message = desktop::launcherEntryUpdate(7);
        QCOMPARE(message.type(), QDBusMessage::SignalMessage);
        QCOMPARE(message.interface(), QStringLiteral("com.canonical.Unity.LauncherEntry"));
        QCOMPARE(message.member(), QStringLiteral("Update"));
        const auto args = message.arguments();
        QCOMPARE(args.size(), 2);
        QCOMPARE(args.at(0).toString(), QStringLiteral("application://bitrix24-client.desktop"));
        const auto properties = args.at(1).toMap();
        QCOMPARE(properties.value(QStringLiteral("count")).toLongLong(), 7);
        QCOMPARE(properties.value(QStringLiteral("count-visible")).toBool(), true);
        QCOMPARE(desktop::launcherEntryUpdate(0).arguments().at(1).toMap()
                     .value(QStringLiteral("count-visible")).toBool(), false);
    }
#endif

    void messagePopupsAskForTheMessageSoundUnlessSilenced()
    {
        const auto message = desktop::notificationHints(desktop::NotificationKind::Message, false);
        QCOMPARE(message.value(QStringLiteral("sound-name")).toString(), QStringLiteral("message-new-instant"));
        QVERIFY(!message.value(QStringLiteral("suppress-sound")).toBool());
        const auto muted = desktop::notificationHints(desktop::NotificationKind::Message, true);
        QVERIFY(!muted.contains(QStringLiteral("sound-name")));
        QVERIFY(muted.value(QStringLiteral("suppress-sound")).toBool());
        const auto call = desktop::notificationHints(desktop::NotificationKind::IncomingCall, false);
        QVERIFY(!call.contains(QStringLiteral("sound-name")));
        QVERIFY(call.value(QStringLiteral("suppress-sound")).toBool());
        QCOMPARE(message.value(QStringLiteral("desktop-entry")).toString(), QStringLiteral("bitrix24-client"));
    }

    // The owner minimizes the window with a chat open; a colleague writes. The popup, the unread count and
    // the tray dot must all arrive while the window stays minimized, without any HTTP refresh.
    void minimizedWorkspaceStillGetsPopupCountAndDot()
    {
        cloud_test::CloudFixture fixture;
        fixture.ordinaryRecentBadgeFixture = R"({"userId":11,
            "recentItems":[{"dialogId":"chat91","chatId":91,"counter":0}],
            "chats":[{"id":91,"dialogId":"chat91","type":"chat","name":"Team"}]})";
        QVERIFY(fixture.start());
        CloudBackend backend(fixture.session(), true);
        QSignalSpy online(&backend, &Backend::connectionChanged);
        QSignalSpy popups(&backend, &CloudBackend::notificationReceived);
        QSignalSpy history(&backend, &Backend::chatMessagesLoaded);
        // The window is shown and active, as main.cpp reports it.
        backend.setVisibleAreas({QString(area::chats)});
        backend.setWorkspaceVisible(true);
        backend.setForeground(true);
        backend.start();
        QTRY_COMPARE(online.size(), 1);
        backend.requestRecentChats();
        backend.requestChatMessages(QStringLiteral("chat91"));
        QTRY_VERIFY(!history.isEmpty());
        QSystemTrayIcon tray(plainIcon());
        desktop::UnreadAttention attention(backend, tray, plainIcon());

        // Minimized: main.cpp's updateWorkspaceActivity reports neither visible nor foreground.
        backend.setForeground(false);
        backend.setWorkspaceVisible(false);
        const auto http = fixture.requestsFor(QStringLiteral("im.v2.Recent.load")).size();
        fixture.pushIm(QStringLiteral("while-minimized"), QStringLiteral("messageChat"),
                       {{"chatId", 91}, {"dialogId", "chat91"}, {"notify", true}, {"counter", 1},
                        {"message", QJsonObject{{"id", 950}, {"authorId", 22}, {"text", "Ты тут?"}}}});
        QTRY_COMPARE(popups.size(), 1);
        QCOMPARE(popups.last().first().value<Notification>().id, QStringLiteral("message:950"));
        QTRY_COMPARE(backend.unreadChatCount().value_or(-1), 1);
        QTRY_COMPARE(attention.unread(), 1);
        QVERIFY(hasDangerDot(tray.icon()));
        QCOMPARE(fixture.requestsFor(QStringLiteral("im.v2.Recent.load")).size(), http);
        backend.stop();
    }

#ifdef TEST_NOTIFICATION_BUS
    void sessionBusCarriesPopupSoundAndLauncherCount()
    {
        NotificationReceiver receiver;
        auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("attention-receiver"));
        QVERIFY(bus.registerService(QStringLiteral("org.freedesktop.Notifications")));
        QVERIFY(bus.registerVirtualObject(QStringLiteral("/org/freedesktop/Notifications"), &receiver));
        LauncherListener listener;
        QVERIFY(bus.connect({}, {}, QStringLiteral("com.canonical.Unity.LauncherEntry"), QStringLiteral("Update"),
                            &listener, SLOT(update(QDBusMessage))));

        QSystemTrayIcon tray(plainIcon());
        Notification notice{QStringLiteral("message:1"), QStringLiteral("im"), QStringLiteral("Анна"),
                            QStringLiteral("Привет"), QDateTime::currentDateTime()};
        desktop::showNotification(tray, notice);
        QTRY_COMPARE(receiver.hints.size(), 1);
        QCOMPARE(receiver.hints.last().value(QStringLiteral("sound-name")).toString(),
                 QStringLiteral("message-new-instant"));
        notice.id = QStringLiteral("message:2");
        notice.silent = true;
        desktop::showNotification(tray, notice);
        QTRY_COMPARE(receiver.hints.size(), 2);
        QVERIFY(receiver.hints.last().value(QStringLiteral("suppress-sound")).toBool());

        // A popup about a chat that is now read must leave GNOME's list: Ubuntu Dock shows that list's
        // size as the green badge when the launcher count is hidden.
        QObject popupOwner;
        notice.id = QStringLiteral("message:3");
        desktop::showNotification(tray, notice, &popupOwner);
        QTRY_COMPARE(receiver.hints.size(), 3);

        FixtureBackend backend(nullptr, false);
        backend.railUnread = 3;
        desktop::UnreadAttention attention(backend, tray, plainIcon());
        attention.setPopupOwner(&popupOwner);
        QTRY_VERIFY(!listener.updates.isEmpty());
        auto properties = qdbus_cast<QVariantMap>(listener.updates.last().arguments().at(1));
        QCOMPARE(listener.updates.last().arguments().at(0).toString(),
                 QStringLiteral("application://bitrix24-client.desktop"));
        QCOMPARE(properties.value(QStringLiteral("count")).toLongLong(), 3);
        QVERIFY(properties.value(QStringLiteral("count-visible")).toBool());
        const auto before = listener.updates.size();
        backend.railUnread = 0;
        emit backend.unreadChatCountChanged(0);
        QTRY_COMPARE(listener.updates.size(), before + 1);
        properties = qdbus_cast<QVariantMap>(listener.updates.last().arguments().at(1));
        QVERIFY(!properties.value(QStringLiteral("count-visible")).toBool());
        QTRY_COMPARE(receiver.closed, QList<uint>{3});
    }
#endif
};

QTEST_MAIN(AppAttentionTest)
#include "tst_app_attention.moc"
