#include "ui/calendar/calendar_section.h"

#include "core/backend.h"
#include "core/calendar/calendar_api.h"
#include "core/visible_areas.h"
#include "ui/calendar/calendar_panel.h"
#include "ui/calendar/calendar_sidebar.h"
#include "ui/section_registry.h"

#include <QHBoxLayout>

namespace bx::ui {

CalendarSection::CalendarSection(const SectionContext &context)
    : m_root(new QWidget(context.parent))
{
    auto *api = context.backend->domains().get<CalendarApi>();
    const auto culture = CalendarCulture::system();
    m_sidebar = new CalendarSidebar(api, culture, m_root);
    m_panel = new CalendarPanel(api, culture, m_root);
    auto *layout = new QHBoxLayout(m_root);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_sidebar);
    layout->addWidget(m_panel, 1);
    connect(m_panel, &CalendarPanel::calendarsUpdated, m_sidebar, &CalendarSidebar::setCalendars);
    connect(m_sidebar, &CalendarSidebar::calendarVisibilityChanged, m_panel, &CalendarPanel::setCalendarVisible);
    connect(m_sidebar, &CalendarSidebar::dateChosen, m_panel, &CalendarPanel::showDate);
    Backend *backend = context.backend;
    m_sidebar->setPeopleSearch([backend](const QString &id, const QString &query) { backend->searchPeople(id, query); });
    connect(backend, &Backend::peopleFound, m_sidebar, &CalendarSidebar::setPeopleResults);
}

QWidget *CalendarSection::widget() const
{
    return m_root;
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
