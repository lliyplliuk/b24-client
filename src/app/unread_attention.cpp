#include "app/unread_attention.h"

#include "app/desktop_notification.h"
#include "core/backend.h"
#include "ui/theme.h"

#include <QPainter>
#include <QPixmap>
#include <QSystemTrayIcon>
#include <QWidget>

#ifdef Q_OS_LINUX
#include <QDBusConnection>
#endif

#ifdef Q_OS_WIN
#include "ui/section_rail_painter.h"

#include <QImage>
#include <qt_windows.h>
#include <shobjidl.h>
#endif

namespace bx::desktop {

namespace {

const auto desktopEntry = QStringLiteral("bitrix24-client");

// Every size of the base icon gets the dot in its top right corner, a third of the icon wide.
QPixmap withDot(const QPixmap &source)
{
    QPixmap pixmap = source;
    const auto side = qMin(pixmap.width(), pixmap.height());
    if (side <= 0)
        return pixmap;
    const auto ratio = pixmap.devicePixelRatio();
    const qreal width = pixmap.width() / ratio;
    const qreal diameter = side / ratio / 3.0;
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(theme::palette().danger);
    painter.drawEllipse(QRectF(width - diameter, 0, diameter, diameter));
    return pixmap;
}

#ifdef Q_OS_WIN
ITaskbarList3 *taskbarList()
{
    static ITaskbarList3 *list = [] {
        ITaskbarList3 *created = nullptr;
        if (FAILED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_ITaskbarList3,
                                    reinterpret_cast<void **>(&created))))
            return static_cast<ITaskbarList3 *>(nullptr);
        if (FAILED(created->HrInit())) {
            created->Release();
            return static_cast<ITaskbarList3 *>(nullptr);
        }
        return created;
    }();
    return list;
}

// A small overlay badge with the same caption the "Чаты" rail badge shows.
HICON overlayIcon(qint64 unread)
{
    const auto side = GetSystemMetrics(SM_CXSMICON);
    QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(theme::palette().danger);
    painter.drawEllipse(QRectF(0, 0, side, side));
    painter.setPen(theme::palette().onDanger);
    auto font = painter.font();
    font.setBold(true);
    font.setPixelSize(side / 2);
    painter.setFont(font);
    painter.drawText(QRectF(0, 0, side, side), Qt::AlignCenter, ui::unreadBadgeText(unread));
    painter.end();
    return image.toHICON();
}
#endif

} // namespace

QIcon trayIcon(const QIcon &base, qint64 unread)
{
    if (unread <= 0)
        return base;
    QIcon marked;
    auto sizes = base.availableSizes();
    if (sizes.isEmpty())
        sizes.append(QSize(32, 32));
    for (const auto &size : std::as_const(sizes))
        marked.addPixmap(withDot(base.pixmap(size)));
    return marked;
}

#ifdef Q_OS_LINUX
QDBusMessage launcherEntryUpdate(qint64 unread)
{
    auto message = QDBusMessage::createSignal(QStringLiteral("/com/canonical/unity/launcherentry/bitrix24client"),
        QStringLiteral("com.canonical.Unity.LauncherEntry"), QStringLiteral("Update"));
    const QVariantMap properties{{QStringLiteral("count"), qint64(qMax<qint64>(unread, 0))},
                                 {QStringLiteral("count-visible"), unread > 0}};
    message.setArguments({QStringLiteral("application://%1.desktop").arg(desktopEntry), properties});
    return message;
}
#endif

UnreadAttention::UnreadAttention(Backend &backend, QSystemTrayIcon &tray, const QIcon &baseIcon, QObject *parent)
    : QObject(parent), m_backend(backend), m_tray(tray), m_baseIcon(baseIcon)
{
    connect(&backend, &Backend::unreadChatCountChanged, this, &UnreadAttention::update);
    update();
}

UnreadAttention::~UnreadAttention()
{
    // A dock keeps the last count after the process is gone unless it is cleared.
    if (m_unread > 0)
        apply(0);
}

void UnreadAttention::setWindow(QWidget *window)
{
    if (m_window)
        m_window->disconnect(this);
    m_window = window;
    m_windowUnread.reset();
    if (window) {
        connect(window, &QObject::destroyed, this, [this] {
            m_windowUnread.reset();
            update();
        });
    }
    update();
    applyTaskbar();
}

void UnreadAttention::setWindowUnread(qint64 unread)
{
    if (!m_window)
        return;
    m_windowUnread = unread;
    update();
}

void UnreadAttention::setPopupOwner(QObject *owner)
{
    m_popupOwner = owner;
}

void UnreadAttention::update()
{
    apply(m_windowUnread.value_or(m_backend.unreadChatCount().value_or(0)));
}

void UnreadAttention::apply(qint64 unread)
{
    unread = qMax<qint64>(unread, 0);
    if (unread == m_unread)
        return;
    const bool dotChanged = m_unread < 0 || (m_unread > 0) != (unread > 0);
    const bool allRead = m_unread > 0 && unread == 0;
    m_unread = unread;
    if (allRead && m_popupOwner)
        closeNotifications(*m_popupOwner);
    if (dotChanged)
        m_tray.setIcon(trayIcon(m_baseIcon, unread));
#ifdef Q_OS_LINUX
    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected())
        bus.send(launcherEntryUpdate(unread));
#endif
    applyTaskbar();
}

void UnreadAttention::applyTaskbar()
{
#ifdef Q_OS_WIN
    // Not built or tested on Windows yet: the overlay is the Windows counterpart of the dock count.
    if (!m_window || m_unread < 0)
        return;
    auto *list = taskbarList();
    if (!list)
        return;
    const auto hwnd = reinterpret_cast<HWND>(m_window->winId());
    if (m_unread == 0) {
        list->SetOverlayIcon(hwnd, nullptr, nullptr);
        return;
    }
    const auto icon = overlayIcon(m_unread);
    const auto description = QStringLiteral("Непрочитанных сообщений · %1").arg(m_unread).toStdWString();
    list->SetOverlayIcon(hwnd, icon, description.c_str());
    if (icon)
        DestroyIcon(icon);
#endif
}

} // namespace bx::desktop
