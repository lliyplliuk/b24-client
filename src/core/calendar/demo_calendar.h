#pragma once

#include "core/calendar/calendar_api.h"
#include "core/models.h"

#include <functional>

namespace bx {

// Calendar without a portal: a few calendars and a week of events around `today`, kept in memory.
// Like the portal, it returns occurrences: recurring series are stored as ready instances (the demo
// seeds several weeks of them); a recurring event created here gets only its first occurrence.
// people.first() is the current user; the others organize and attend demo meetings.
class DemoCalendar : public CalendarApi {
    Q_OBJECT
public:
    explicit DemoCalendar(const QDate &today, const QVector<Person> &people, QObject *parent = nullptr);

    QString requestCalendars() override;
    QString requestEvents(const CalendarRange &range) override;
    QString respondToInvitation(const CalendarEvent &event, AttendeeStatus reply, RecurrenceScope scope) override;
    QString createEvent(const CalendarEvent &draft) override;
    QString updateEvent(const CalendarEvent &occurrence, const CalendarEvent &changed, RecurrenceScope scope) override;
    QString deleteEvent(const CalendarEvent &occurrence, RecurrenceScope scope) override;
    QString moveEvent(const CalendarEvent &occurrence, const QDateTime &start, const QDateTime &end,
                      RecurrenceScope scope) override;
    QString setCalendarVisible(const QString &calendarId, bool visible) override;
    QString trackUserCalendars(const QString &userId) override;
    QString untrackCalendar(const QString &calendarId) override;
    QString createCalendar(const QString &name, const QString &color) override;
    QString updateCalendar(const QString &calendarId, const QString &name, const QString &color) override;
    QString deleteCalendar(const QString &calendarId) override;
    void requestInvitationCount() override;
    int invitationCount() const override { return m_invitations; }
    // Busy time from the demo events (each person's meetings and own calendar, the room's bookings) and,
    // for a colleague, one hour of focus time a working day; the portal's default working day 9–19.
    QString requestBusy(const CalendarBusyQuery &query) override;
    // Every demo person is in every demo chat; the chat is linked by its id.
    QString prepareChatMeeting(const QString &dialogId) override;

    // Test hook: someone else's change arrives (a pull event of the portal): the event gets a new title,
    // eventsChanged follows without any action of the user. An unknown id changes nothing.
    void simulateIncomingChange(const QString &eventId, const QString &title);
    // Test hook: someone invites the user to a new meeting (a new "Pending" event), the count grows.
    void simulateIncomingInvitation(const QString &title, const QDateTime &start, const QDateTime &end);

private:
    // Counts the invitations again; signals when the count changed.
    void publishInvitations();
    int countInvitations() const;
    void seed(const QDate &today, const QVector<Person> &people);
    // Occurrences of occurrence's series that scope reaches, as indexes into m_events.
    QVector<int> reach(const CalendarEvent &occurrence, RecurrenceScope scope) const;
    QString applyUpdate(const CalendarEvent &occurrence, const CalendarEvent &changed, RecurrenceScope scope);
    // A meeting room holds one event at a time: whether another series has it at an overlapping time.
    bool roomBusy(const CalendarEvent &event, const QString &ownSeries) const;
    BusyRow personBusy(const QString &userId, const CalendarBusyQuery &query, const QString &ownSeries) const;
    BusyRow roomBusyRow(const QString &roomId, const CalendarBusyQuery &query, const QString &ownSeries) const;
    QString finish(CalendarAction action, const std::function<QString()> &apply);
    // withEvents: the action also changed events (a deleted calendar takes its events along).
    QString finishCalendars(CalendarAction action, const std::function<QString()> &apply, bool withEvents = false);
    QString nextEventId();

    QString m_me;
    QVector<Person> m_people;
    QVector<CalendarSection> m_calendars;
    QVector<CalendarEvent> m_events;
    QStringList m_removed; // identity keys deleted by the action being finished
    int m_lastEventId = 0;
    int m_invitations = 0;
    int m_lastCalendarId = 0;
};

} // namespace bx
