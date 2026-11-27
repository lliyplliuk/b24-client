#include "ui/sections.h"

#include "ui/chat_section.h"
#include "ui/notifications_section.h"
#include "ui/projects_section.h"
#include "ui/worktime_section.h"

namespace bx::ui {

void registerSections(SectionRegistry &registry)
{
    // Chats and projects stay first and second: CloudBackend reads section indices until И2.
    registerChatSection(registry);
    registerProjectsSection(registry);
    registerNotificationsSection(registry);
    registerWorktimeSection(registry);
}

} // namespace bx::ui
