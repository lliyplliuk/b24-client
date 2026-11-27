#pragma once

#include <QtCore/Qt>

class QObject;
class QSystemTrayIcon;

namespace bx {
struct Notification;

namespace desktop {

inline bool shouldShowNotification(Qt::ApplicationState applicationState, bool loggedOut)
{
    return !loggedOut && applicationState != Qt::ApplicationActive;
}

enum class NotificationKind { Message, IncomingCall };

// An incoming call rings by itself, so its popup is silent and shows the caller instead of the generic text.
void showNotification(QSystemTrayIcon &tray, const Notification &notification, QObject *lifetime = nullptr,
                      NotificationKind kind = NotificationKind::Message);
void closeNotifications(QObject &lifetime);

} // namespace desktop
} // namespace bx
