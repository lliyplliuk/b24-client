#include "app/incoming_call_presenter.h"

#include "app/desktop_notification.h"
#include "core/backend.h"
#include "core/origin_guard.h"
#include "ui/incoming_call_banner.h"
#include "ui/message_markup.h"

#include <QDesktopServices>
#include <QSystemTrayIcon>
#include <QUrlQuery>

namespace bx::desktop {

IncomingCallPresenter::IncomingCallPresenter(Backend &backend, QSystemTrayIcon &tray, QObject *parent)
    : QObject(parent), m_backend(backend), m_tray(tray)
{
    connect(&backend, &Backend::incomingCall, this, &IncomingCallPresenter::present);
    connect(&backend, &Backend::incomingCallEnded, this, &IncomingCallPresenter::finish);
    connect(&backend, &Backend::portalStatusLoaded, this, &IncomingCallPresenter::updateStatus);
    connect(&backend, &Backend::portalStatusUpdated, this, &IncomingCallPresenter::updateStatus);
}

IncomingCallPresenter::~IncomingCallPresenter()
{
    if (m_banner) {
        closeNotifications(*m_banner);
        delete m_banner.data();
    }
}

QUrl IncomingCallPresenter::browserUrl(const IncomingCall &call) const
{
    const OriginGuard guard(m_backend.portalOrigin());
    auto url = call.callUrl;
    if (url.isEmpty() && !call.dialogId.isEmpty()) {
        url = guard.resolve(QStringLiteral("/online/"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("IM_DIALOG"), call.dialogId);
        url.setQuery(query);
    }
    if (!guard.isSameOrigin(url) || !url.userInfo().isEmpty())
        return {};
    return workspace::messageWebLink(url.toString(QUrl::FullyEncoded));
}

IncomingCallPresenter::ActiveCall *IncomingCallPresenter::find(const QString &id)
{
    for (auto &active : m_calls) {
        if (active.call.id == id)
            return &active;
    }
    return nullptr;
}

void IncomingCallPresenter::present(const IncomingCall &call, bool silent)
{
    silent = silent || m_dnd;
    if (auto *known = find(call.id)) {
        known->silent = silent;
        if (m_banner && &m_calls.last() == known)
            m_banner->setSilent(silent);
        return;
    }
    m_calls.append({call, silent, browserUrl(call)});
    showLatest();
    Notification notice;
    notice.title = call.video ? QStringLiteral("Входящий видеозвонок") : QStringLiteral("Входящий аудиозвонок");
    notice.text = call.callerName.isEmpty() ? QStringLiteral("Неизвестный абонент") : call.callerName;
    showNotification(m_tray, notice, m_banner, NotificationKind::IncomingCall);
}

void IncomingCallPresenter::showLatest()
{
    if (!m_banner) {
        m_banner = new ui::IncomingCallBanner;
        m_banner->setAttribute(Qt::WA_QuitOnClose, false);
        connect(m_banner, &ui::IncomingCallBanner::ringingChanged, this, [this](bool ringing) {
            m_sound.setRinging(m_banner, ringing);
        });
        connect(m_banner, &ui::IncomingCallBanner::answerRequested, this, &IncomingCallPresenter::answer);
        connect(m_banner, &ui::IncomingCallBanner::declined, this, [this](const QString &id) {
            m_backend.dismissIncomingCall(id);
        });
    }
    const auto &latest = m_calls.last();
    m_banner->present(latest.call, latest.silent, !latest.browserUrl.isEmpty());
    m_banner->requestAvatar(m_backend);
}

void IncomingCallPresenter::answer(const QString &id)
{
    const auto *active = find(id);
    if (!active)
        return;
    if (QDesktopServices::openUrl(active->browserUrl))
        m_backend.dismissIncomingCall(id, true);
    else if (m_banner)
        m_banner->browserOpenFailed();
}

void IncomingCallPresenter::finish(const QString &id)
{
    const bool shown = !m_calls.isEmpty() && m_calls.last().call.id == id;
    const auto removed = m_calls.removeIf([&id](const ActiveCall &active) { return active.call.id == id; });
    if (!removed || !m_banner)
        return;
    if (!m_calls.isEmpty()) {
        if (shown)
            showLatest();
        return;
    }
    m_banner->finish(id);
    closeNotifications(*m_banner);
}

void IncomingCallPresenter::updateStatus(const QString &status)
{
    m_dnd = status == QLatin1String("dnd");
    for (auto &active : m_calls)
        active.silent = m_dnd;
    if (m_banner && !m_calls.isEmpty())
        m_banner->setSilent(m_dnd);
}

} // namespace bx::desktop
