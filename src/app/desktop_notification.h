#pragma once

#include <QVariantMap>
#include <QtCore/Qt>

class QObject;
class QSystemTrayIcon;

namespace bx {
struct Notification;

namespace desktop {

// The application id: the .desktop file name without the extension. GNOME matches notifications, the dock
// count and windows to the launcher by it.
inline QString desktopEntryId()
{
    return QStringLiteral("bitrix24-client");
}

inline bool shouldShowNotification(Qt::ApplicationState applicationState, bool loggedOut)
{
    return !loggedOut && applicationState != Qt::ApplicationActive;
}

enum class NotificationKind { Message, IncomingCall };

// An incoming call rings by itself, so its popup is silent and shows the caller instead of the generic text.
void showNotification(QSystemTrayIcon &tray, const Notification &notification, QObject *lifetime = nullptr,
                      NotificationKind kind = NotificationKind::Message);
void closeNotifications(QObject &lifetime);
// Hints of the freedesktop Notify call: a message asks for the theme's message sound unless the portal
// sound is off; an incoming call rings by itself.
QVariantMap notificationHints(NotificationKind kind, bool silent);

} // namespace desktop
} // namespace bx
