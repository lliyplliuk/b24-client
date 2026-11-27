#include "ui/chat_section.h"

#include "ui/chat_panel.h"
#include "ui/legacy_section_host.h"
#include "ui/section_registry.h"
#include "core/visible_areas.h"

namespace bx::ui {

ChatSection::ChatSection(const SectionContext &context)
    : m_panel(new ChatPanel(context.backend, context.readOnly, LegacySectionHost::of(context).chatWorkspace(),
                            context.parent))
{
    connect(m_panel, &ChatPanel::statusChanged, this, &Section::statusChanged);
    connect(m_panel, &ChatPanel::statusResolved, this, &Section::statusResolved);
    connect(m_panel, &ChatPanel::avatarsRequested, this, &Section::avatarsRequested);
    connect(m_panel, &ChatPanel::avatarRowsChanged, this, &Section::avatarRowsChanged);
    connect(m_panel, &ChatPanel::taskRequested, this, &Section::taskRequested);
    connect(m_panel, &ChatPanel::sectionRequested, this, [this] { emit showRequested(false); });
    connect(m_panel, &ChatPanel::refreshRequested, this, &Section::refreshRequested);
    connect(m_panel, &ChatPanel::linkRequested, this, [this](const QString &href) { emit linkRequested(href, nullptr); });
    connect(m_panel, &ChatPanel::unreadCountChanged, this, [this](qint64 count) {
        m_unread = count;
        emit railStateChanged();
    });
}

QWidget *ChatSection::widget() const
{
    return m_panel;
}

void ChatSection::activate()
{
    m_panel->setSectionActive(true);
}

void ChatSection::deactivate()
{
    m_panel->setSectionActive(false);
}

void ChatSection::refresh(SectionRefresh kind)
{
    m_panel->refresh(kind == SectionRefresh::Full);
}

void ChatSection::resetAccount(bool previousAccount)
{
    if (previousAccount) {
        m_panel->resetAccount();
        m_panel->updateChatUnreadBadges();
    }
    m_panel->clearPendingReactions();
}

bool ChatSection::handleFailure(SectionFailure &failure)
{
    return m_panel->handleFailure(failure.operation, failure.kind, failure.ids, failure.reason,
                                  failure.networkFailure, failure.footer, failure.statusPresented);
}

SectionRailState ChatSection::railState() const
{
    SectionRailState state;
    state.unreadCount = m_unread;
    if (m_unread > 0)
        state.detail = QStringLiteral("Непрочитанных сообщений · %1").arg(m_unread);
    return state;
}

void ChatSection::connectionChanged(bool, bool restored)
{
    if (restored)
        m_panel->scheduleVisibleChatRead();
}

void registerChatSection(SectionRegistry &registry)
{
    registry.add({QString(area::chats), QStringLiteral("Чаты"), {}, Glyph::Chat,
                  [](const SectionContext &context) { return new ChatSection(context); }});
}

} // namespace bx::ui
