#pragma once

#include "ui/calendar/calendar_culture.h"
#include "ui/section.h"

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QPointer>

namespace bx {
class CalendarApi;
struct CalendarEvent;
}

namespace bx::ui {

class CalendarPanel;
class CalendarSidebar;
class EventCard;
class EventForm;
class SectionRegistry;

// Section «Календарь»: the calendars sidebar (collapsible) left of the day, week, month and list views
// over the calendar domain. It opens an event's card (one per event: opening it again raises the card)
// and remembers the view per portal. «Создать» and a double click in a grid open the event form for a
// new event at that time; «Изменить» in a card or in an event's menu opens it for that event.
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
    SectionRailState railState() const override;
    void started() override;

    CalendarPanel *panel() const { return m_panel; }
    CalendarSidebar *sidebar() const { return m_sidebar; }
    // The open event forms (closed ones are deleted).
    QList<EventForm *> forms() const;

private:
    void openEvent(const CalendarEvent &event);
    void createEvent(const QDateTime &start, bool allDay);
    void openForm(const CalendarEvent &event, bool editing);
    void restoreView();
    void saveView();

    Backend *m_backend;
    SectionHost *m_host;
    CalendarApi *m_api;
    QWidget *m_root;
    CalendarPanel *m_panel;
    CalendarSidebar *m_sidebar;
    QHash<QString, QPointer<EventCard>> m_cards; // by CalendarEvent::identityKey()
    QList<QPointer<EventForm>> m_forms;
    CalendarCulture m_culture;
    bool m_restoring = false;
    int m_invitations = 0; // invitations without an answer: the badge on the rail entry
};

// Offered only by a backend with the calendar domain (CalendarApi registered).
void registerCalendarSection(SectionRegistry &registry);

} // namespace bx::ui
