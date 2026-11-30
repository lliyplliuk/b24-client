#include "app/desktop_notification.h"

#include "core/models.h"
#include "ui/message_markup.h"

#include <QPointer>
#include <QSet>
#include <QSystemTrayIcon>

#ifdef Q_OS_WIN
#include <QHash>
#include <QWidget>
#include <qt_windows.h>
#include <shellapi.h>
#include <iterator>
#endif

#ifdef Q_OS_LINUX
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QHash>
#include <QQueue>
#include <memory>
#endif

namespace bx::desktop {

void closeNotifications(QObject &lifetime);

namespace {

// One destroyed-connection per owner, however many calls it shows.
void closeWhenDestroyed(QObject &owner)
{
    static QSet<QObject *> watched;
    if (watched.contains(&owner))
        return;
    watched.insert(&owner);
    QObject::connect(&owner, &QObject::destroyed, [](QObject *object) {
        watched.remove(object);
        closeNotifications(*object);
    });
}

} // namespace

#ifdef Q_OS_WIN
namespace {

QHash<QObject *, HWND> callPopups;

// The ringing sound is already playing, so the balloon must not add a second one.
void showSilentCallPopup(QObject *owner, const QString &title, const QString &text)
{
    auto *banner = qobject_cast<QWidget *>(owner);
    if (!banner)
        return;
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = reinterpret_cast<HWND>(banner->winId());
    data.uFlags = NIF_ICON | NIF_INFO | NIF_REALTIME;
    data.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
    data.hIcon = LoadIcon(nullptr, IDI_INFORMATION);
    title.left(std::size(data.szInfoTitle) - 1).toWCharArray(data.szInfoTitle);
    text.left(std::size(data.szInfo) - 1).toWCharArray(data.szInfo);
    const bool known = callPopups.contains(owner);
    if (!Shell_NotifyIconW(known ? NIM_MODIFY : NIM_ADD, &data) || known)
        return;
    callPopups.insert(owner, data.hWnd);
    closeWhenDestroyed(*owner);
}

} // namespace
#endif

#ifdef Q_OS_LINUX
namespace {

const auto notificationService = QStringLiteral("org.freedesktop.Notifications");
const auto notificationPath = QStringLiteral("/org/freedesktop/Notifications");

struct ShownPopup {
    QString server;
    uint id;
};

void closePopup(const ShownPopup &popup)
{
    if (!popup.server.startsWith(QLatin1Char(':')) || popup.id == 0)
        return;
    auto request = QDBusMessage::createMethodCall(popup.server, notificationPath,
        notificationService, QStringLiteral("CloseNotification"));
    request.setArguments({popup.id});
    QDBusConnection::sessionBus().send(request);
}

struct PopupScope {
    bool active = true;
    QQueue<ShownPopup> popups;
};

QHash<QObject *, std::shared_ptr<PopupScope>> popupScopes;

std::shared_ptr<PopupScope> notificationScope(QObject &owner)
{
    auto &scope = popupScopes[&owner];
    if (!scope) {
        scope = std::make_shared<PopupScope>();
        closeWhenDestroyed(owner);
    }
    return scope;
}

} // namespace
#endif

void closeNotifications(QObject &lifetime)
{
#ifdef Q_OS_LINUX
    const auto scope = popupScopes.take(&lifetime);
    if (scope) {
        scope->active = false;
        for (const auto &popup : scope->popups)
            closePopup(popup);
        scope->popups.clear();
    }
#elif defined(Q_OS_WIN)
    if (const auto hwnd = callPopups.take(&lifetime)) {
        NOTIFYICONDATAW data{};
        data.cbSize = sizeof(data);
        data.hWnd = hwnd;
        Shell_NotifyIconW(NIM_DELETE, &data);
    }
#else
    Q_UNUSED(lifetime);
#endif
}

QVariantMap notificationHints(NotificationKind kind, bool silent)
{
    QVariantMap hints{{QStringLiteral("desktop-entry"), QStringLiteral("bitrix24-client")}};
    if (kind == NotificationKind::IncomingCall || silent)
        hints.insert(QStringLiteral("suppress-sound"), true);
    else // GNOME Shell plays a popup sound only when the sender names one; this is the freedesktop theme name.
        hints.insert(QStringLiteral("sound-name"), QStringLiteral("message-new-instant"));
    return hints;
}

void showNotification(QSystemTrayIcon &tray, const Notification &notification, QObject *lifetime,
                      NotificationKind kind)
{
    const bool call = kind == NotificationKind::IncomingCall;
    const auto title = workspace::markupPlainText(notification.title.left(256)).simplified().left(96);
    const auto text = workspace::markupPlainText(notification.text.left(2000)).simplified().left(320);
#ifdef Q_OS_WIN
    if (call && lifetime) {
        showSilentCallPopup(lifetime, title, text);
        return;
    }
#endif
    const auto showTrayMessage = [call, title, text, safeTray = QPointer<QSystemTrayIcon>(&tray)] {
        if (safeTray && safeTray->isVisible() && QSystemTrayIcon::isSystemTrayAvailable()
            && QSystemTrayIcon::supportsMessages()) {
            safeTray->showMessage(call ? title : QStringLiteral("Битрикс24"),
                                  call ? text : QStringLiteral("Новое уведомление"),
                                  QSystemTrayIcon::Information, 6000);
        }
    };

#ifdef Q_OS_LINUX
    const auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        const auto scope = notificationScope(lifetime ? *lifetime : tray);
        auto request = QDBusMessage::createMethodCall(notificationService, notificationPath, notificationService,
            QStringLiteral("Notify"));
        const auto hints = notificationHints(kind, notification.silent);
        request.setArguments({QStringLiteral("Битрикс24"), uint(0), QStringLiteral("bitrix24-client"),
                              title, text.toHtmlEscaped(), QStringList{}, hints, 6000});
        auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(request, 2500), QCoreApplication::instance());
        QObject::connect(watcher, &QDBusPendingCallWatcher::finished, watcher, [watcher, scope, showTrayMessage] {
            const auto type = watcher->error().type();
            if (type == QDBusError::NoError) {
                const QDBusPendingReply<uint> reply = *watcher;
                if (reply.isValid()) {
                    ShownPopup popup{watcher->reply().service(), reply.value()};
                    if (scope->active) {
                        if (scope->popups.size() >= 32)
                            closePopup(scope->popups.dequeue());
                        scope->popups.enqueue(std::move(popup));
                    } else {
                        closePopup(popup);
                    }
                }
            }
            // A timeout can mean the notification is already visible. Only fall back when it had no recipient.
            if (scope->active && (type == QDBusError::ServiceUnknown || type == QDBusError::NoServer || type == QDBusError::Disconnected))
                showTrayMessage();
            watcher->deleteLater();
        });
        return;
    }
#else
    Q_UNUSED(title);
    Q_UNUSED(text);
    Q_UNUSED(lifetime);
#endif
    showTrayMessage();
}

} // namespace bx::desktop
