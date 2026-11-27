#include "ui/notifications_section.h"

#include "ui/legacy_section_host.h"
#include "ui/notifications_panel.h"
#include "ui/section_registry.h"
#include "core/visible_areas.h"

namespace bx::ui {

NotificationsSection::NotificationsSection(const SectionContext &context)
    : m_panel(new NotificationsPanel(context.backend, context.readOnly,
                                     LegacySectionHost::of(context).notificationsWorkspace(), context.parent))
{
    connect(m_panel, &NotificationsPanel::refreshRequested, this, &Section::refreshRequested);
    connect(m_panel, &NotificationsPanel::statusChanged, this, &Section::statusChanged);
    connect(m_panel, &NotificationsPanel::unreadCountChanged, this, [this](qint64 count) {
        m_unread = count;
        emit railStateChanged();
    });
    connect(m_panel, &NotificationsPanel::previewsRequested, this, &Section::avatarsRequested);
    connect(m_panel, &NotificationsPanel::linkRequested, this, &Section::linkRequested);
}

QWidget *NotificationsSection::widget() const
{
    return m_panel;
}

void NotificationsSection::activate()
{
    m_panel->setSectionActive(true);
}

void NotificationsSection::deactivate()
{
    m_panel->setSectionActive(false);
}

void NotificationsSection::shown()
{
    m_panel->scrollToTop();
}

void NotificationsSection::refresh(SectionRefresh kind)
{
    if (kind == SectionRefresh::Full)
        m_panel->clearReadAndPageFailures();
    m_panel->refresh(kind == SectionRefresh::Full);
}

void NotificationsSection::resetAccount(bool)
{
    // The panel follows the backend's account change itself.
}

bool NotificationsSection::handleFailure(SectionFailure &failure)
{
    return m_panel->handleFailure(failure.operation, failure.kind, failure.ids, failure.reason);
}

SectionRailState NotificationsSection::railState() const
{
    SectionRailState state;
    state.unreadCount = m_unread;
    if (m_unread > 0)
        state.detail = QStringLiteral("Непрочитанных уведомлений · %1").arg(m_unread);
    return state;
}

void NotificationsSection::started()
{
    m_panel->ensureHistory();
}

void NotificationsSection::connectionChanged(bool, bool restored)
{
    if (restored)
        m_panel->connectionRestored();
}

void NotificationsSection::sessionRecoveryChanged(bool recovering, bool wasRecovering)
{
    if (!recovering && wasRecovering)
        m_panel->ensureHistory(true);
    m_panel->scheduleOlderNotifications();
}

void NotificationsSection::windowStateChanged()
{
    m_panel->scheduleOlderNotifications();
}

void registerNotificationsSection(SectionRegistry &registry)
{
    registry.add({QString(area::notifications), QStringLiteral("Уведомления"), QStringLiteral("События"),
                  Glyph::Notices, [](const SectionContext &context) { return new NotificationsSection(context); }});
}

} // namespace bx::ui
