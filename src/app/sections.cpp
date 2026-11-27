#include "app/sections.h"

#include "ui/calendar/calendar_section.h"
#include "ui/chat_section.h"
#include "ui/employees/employees_section.h"
#include "ui/notifications_section.h"
#include "ui/projects_section.h"
#include "ui/worktime_section.h"

namespace bx::app {

void registerSections(ui::SectionRegistry &registry)
{
    ui::registerChatSection(registry);
    ui::registerProjectsSection(registry);
    ui::registerNotificationsSection(registry);
    ui::registerWorktimeSection(registry);
    ui::registerCalendarSection(registry);
    ui::registerEmployeesSection(registry);
}

} // namespace bx::app
