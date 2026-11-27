#include "ui/calendar/calendar_section.h"

#include "core/backend.h"
#include "core/calendar/calendar_api.h"
#include "core/visible_areas.h"
#include "ui/calendar/calendar_panel.h"
#include "ui/calendar/calendar_sidebar.h"
#include "ui/calendar/event_card.h"
#include "ui/section_host.h"
#include "ui/section_registry.h"
#include "ui/workspace_directory.h"

#include <QHBoxLayout>

namespace bx::ui {

namespace {

const QLatin1String kViewPreference("calendarView");

} // namespace

CalendarSection::CalendarSection(const SectionContext &context)
    : m_backend(context.backend)
    , m_host(context.host)
    , m_api(context.backend->domains().get<CalendarApi>())
    , m_root(new QWidget(context.parent))
{
    const auto culture = CalendarCulture::system();
    m_sidebar = new CalendarSidebar(m_api, culture, m_root);
    m_panel = new CalendarPanel(m_api, culture, m_root);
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
    restoreView();
    connect(m_panel, &CalendarPanel::viewModeChanged, this, &CalendarSection::saveView);
    connect(m_panel, &CalendarPanel::eventOpenRequested, this, &CalendarSection::openEvent);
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
    // Cards of the previous account go with it.
    for (const auto &card : std::as_const(m_cards))
        if (card)
            card->close();
    m_cards.clear();
    m_panel->resetAccount();
    restoreView();
}

bool CalendarSection::handleFailure(SectionFailure &)
{
    return false; // calendar reads report through CalendarApi::loadFailed, shown by the panel
}

void CalendarSection::windowStateChanged()
{
    m_panel->refreshClock();
}

void CalendarSection::openEvent(const CalendarEvent &event)
{
    const auto key = event.identityKey();
    // A closed card is on its way out (deleted on close): a new one replaces it.
    if (auto card = m_cards.value(key); card && card->isVisible()) {
        card->raise();
        card->activateWindow();
        return;
    }
    auto *card = new EventCard(event, *m_api, m_host ? m_host->navigator() : nullptr, m_backend, m_panel->window());
    card->setAttribute(Qt::WA_DeleteOnClose);
    m_cards.insert(key, card);
    card->show();
}

void CalendarSection::restoreView()
{
    const auto key = chatPreferenceKey(m_backend->settingsScope(), kViewPreference);
    const auto saved = key.isEmpty() ? std::nullopt : calendarViewMode(chatPreferences().value(key).toString());
    m_restoring = true;
    m_panel->setViewMode(saved.value_or(CalendarViewMode::Week));
    m_restoring = false;
}

void CalendarSection::saveView()
{
    if (m_restoring)
        return;
    const auto key = chatPreferenceKey(m_backend->settingsScope(), kViewPreference);
    if (!key.isEmpty())
        chatPreferences().setValue(key, calendarViewModeName(m_panel->period().mode()));
}

void registerCalendarSection(SectionRegistry &registry)
{
    registry.add({QString(area::calendar), QStringLiteral("Календарь"), {}, Glyph::Calendar,
                  [](const SectionContext &context) { return new CalendarSection(context); },
                  {},
                  [](Backend &backend) { return backend.domains().get<CalendarApi>() != nullptr; }});
}

} // namespace bx::ui
