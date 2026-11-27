#pragma once

#include "ui/section.h"

#include <QHash>
#include <QPointer>

namespace bx {
class CalendarApi;
struct CalendarEvent;
}

namespace bx::ui {

class CalendarPanel;
class CalendarSidebar;
class EventCard;
class SectionRegistry;

// Section «Календарь»: the calendars sidebar (collapsible) left of the day, week, month and list views
// over the calendar domain. It opens an event's card (one per event: opening it again raises the card)
// and remembers the view per portal.
class CalendarSection final : public Section {
    Q_OBJECT
public:
    explicit CalendarSection(const SectionContext &context);

    QWidget *widget() const override;
    void activate() override;
    void deactivate() override;
    void refresh(SectionRefresh kind) override;
    void resetAccount(bool previousAccount) override;
    bool handleFailure(SectionFailure &failure) override;
    void windowStateChanged() override;

    CalendarPanel *panel() const { return m_panel; }
    CalendarSidebar *sidebar() const { return m_sidebar; }

private:
    void openEvent(const CalendarEvent &event);
    void restoreView();
    void saveView();

    Backend *m_backend;
    SectionHost *m_host;
    CalendarApi *m_api;
    QWidget *m_root;
    CalendarPanel *m_panel;
    CalendarSidebar *m_sidebar;
    QHash<QString, QPointer<EventCard>> m_cards; // by CalendarEvent::identityKey()
    bool m_restoring = false;
};

// Offered only by a backend with the calendar domain (CalendarApi registered).
void registerCalendarSection(SectionRegistry &registry);

} // namespace bx::ui
