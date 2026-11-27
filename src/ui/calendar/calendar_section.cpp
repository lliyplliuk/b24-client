#include "ui/calendar/calendar_section.h"

#include "core/backend.h"
#include "core/calendar/calendar_api.h"
#include "core/visible_areas.h"
#include "ui/calendar/calendar_panel.h"
#include "ui/section_registry.h"

namespace bx::ui {

CalendarSection::CalendarSection(const SectionContext &context)
    : m_panel(new CalendarPanel(context.backend->domains().get<CalendarApi>(), CalendarCulture::system(),
                                context.parent))
{
}

QWidget *CalendarSection::widget() const
{
    return m_panel;
}

void CalendarSection::activate()
{
    m_panel->setActive(true);
}

void CalendarSection::deactivate()
{
    m_panel->setActive(false);
}

void CalendarSection::refresh(SectionRefresh kind)
{
    m_panel->reload(kind == SectionRefresh::Full);
}

void CalendarSection::resetAccount(bool)
{
    m_panel->resetAccount();
}

bool CalendarSection::handleFailure(SectionFailure &)
{
    return false; // calendar reads report through CalendarApi::loadFailed, shown by the panel
}

void CalendarSection::windowStateChanged()
{
    m_panel->refreshClock();
}

void registerCalendarSection(SectionRegistry &registry)
{
    registry.add({QString(area::calendar), QStringLiteral("Календарь"), {}, Glyph::Calendar,
                  [](const SectionContext &context) { return new CalendarSection(context); },
                  {},
                  [](Backend &backend) { return backend.domains().get<CalendarApi>() != nullptr; }});
}

} // namespace bx::ui
