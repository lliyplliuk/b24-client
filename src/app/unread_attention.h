#pragma once

#include <QIcon>
#include <QObject>
#include <QPointer>

#ifdef Q_OS_LINUX
#include <QDBusMessage>
#endif

class QSystemTrayIcon;
class QWidget;

namespace bx {
class Backend;

namespace desktop {

// The tray icon with a red dot while any chat is unread, the plain icon otherwise.
QIcon trayIcon(const QIcon &base, qint64 unread);

#ifdef Q_OS_LINUX
// Ubuntu Dock and Dash to Dock show this count on the launcher of the matching .desktop file.
QDBusMessage launcherEntryUpdate(qint64 unread);
#endif

// The tray dot, Linux dock count and Windows taskbar overlay follow the backend's unread dialog count.
class UnreadAttention final : public QObject {
public:
    UnreadAttention(Backend &backend, QSystemTrayIcon &tray, const QIcon &baseIcon, QObject *parent = nullptr);
    ~UnreadAttention() override;
    qint64 unread() const { return m_unread; }
    // The Windows taskbar button belongs to the window; it is recreated together with the window.
    void setWindow(QWidget *window);
    // Message popups shown for this owner are closed once nothing is unread, so the desktop's
    // notification list (and Ubuntu Dock's green counter built from it) does not keep stale ones.
    void setPopupOwner(QObject *owner);

private:
    void apply(qint64 unread);
    void applyTaskbar();

    QSystemTrayIcon &m_tray;
    QIcon m_baseIcon;
    QPointer<QWidget> m_window;
    QPointer<QObject> m_popupOwner;
    qint64 m_unread = -1;
};

} // namespace desktop
} // namespace bx
