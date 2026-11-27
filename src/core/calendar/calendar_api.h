#pragma once

#include "core/calendar/calendar_busy.h"
#include "core/calendar/calendar_models.h"
#include "core/domain_api.h"

namespace bx {

enum class CalendarAction {
    RespondToInvitation,
    Create,
    Update,
    Delete,
    Move,
    SetCalendarVisible,
    TrackUserCalendars,
    UntrackCalendar,
    CreateCalendar,
    UpdateCalendar,
    DeleteCalendar,
};

// Domain "Календарь": calendars, events of a range and the actions on them. Every call returns a
// request id at once; the answer comes later with that id: reads end in *Loaded or loadFailed,
// actions in actionFinished or actionFailed. A view keeps the id of its latest read and drops
// answers with any other id, so a slow answer for an old range never replaces a newer one.
class CalendarApi : public DomainApi {
    Q_OBJECT
public:
    static constexpr QLatin1String id{"calendar"};

    explicit CalendarApi(QObject *parent = nullptr);
    ~CalendarApi() override;

    QLatin1String domainId() const override { return id; }

    virtual QString requestCalendars() = 0;
    // Events of every tracked calendar; hiding a calendar is the view's filter (CalendarSection::visible).
    virtual QString requestEvents(const CalendarRange &range) = 0;

    // reply: Accepted, Declined or Pending ("возможно"). scope: This or All for a recurring event.
    virtual QString respondToInvitation(const CalendarEvent &event, AttendeeStatus reply, RecurrenceScope scope) = 0;
    // The draft's id is ignored; the portal assigns one.
    virtual QString createEvent(const CalendarEvent &draft) = 0;
    // occurrence: the instance being edited; changed: its new fields.
    virtual QString updateEvent(const CalendarEvent &occurrence, const CalendarEvent &changed, RecurrenceScope scope) = 0;
    virtual QString deleteEvent(const CalendarEvent &occurrence, RecurrenceScope scope) = 0;
    // Drag or resize in a grid: new start and end of the occurrence.
    virtual QString moveEvent(const CalendarEvent &occurrence, const QDateTime &start, const QDateTime &end,
                              RecurrenceScope scope) = 0;

    // The sidebar checkbox.
    virtual QString setCalendarVisible(const QString &calendarId, bool visible) = 0;
    // Another person's calendars (getTrackingSections / setTrackingSections).
    virtual QString trackUserCalendars(const QString &userId) = 0;
    virtual QString untrackCalendar(const QString &calendarId) = 0;

    // Own calendars (the sidebar). color: "#rrggbb". The base class answers actionFailed("not supported"),
    // so a domain without them still compiles; DemoCalendar implements all of them.
    virtual QString createCalendar(const QString &name, const QString &color);
    // Renames and recolors in one action: the sidebar editor changes both together.
    virtual QString updateCalendar(const QString &calendarId, const QString &name, const QString &color);
    // Deletes the calendar with its events: eventsRemoved and eventsChanged follow with calendarsChanged.
    virtual QString deleteCalendar(const QString &calendarId);

    // Invitations waiting for an answer (the badge of the rail entry). requestInvitationCount() answers
    // with invitationCountChanged when the count differs from invitationCount(); a domain without
    // invitations keeps 0 and never signals.
    virtual void requestInvitationCount();
    virtual int invitationCount() const { return 0; }
    // An invitation was answered outside the views (the buttons of a portal notification): the count
    // and the events are read again. The answer itself is the notification's business, not repeated here.
    virtual void invitationAnsweredElsewhere();

    // Free and busy time of people and a meeting room (the planner of the event form, updatePlanner).
    // The answer is busyLoaded or loadFailed with the returned id. The base class answers loadFailed
    // («не поддерживается»), so a domain without a planner still compiles.
    virtual QString requestBusy(const CalendarBusyQuery &query);
    // A meeting from a chat: the chat's people and the chat to link (im.chat.calendar.prepare).
    // dialogId is the chats section's id: "chat<N>" for a group chat, a user id for a private dialog.
    // The answer is chatMeetingPrepared or loadFailed with the returned id; the base class fails.
    virtual QString prepareChatMeeting(const QString &dialogId);

signals:
    // The count of invitations without an answer changed (also to 0 when the account changes).
    void invitationCountChanged(int count);
    void calendarsLoaded(const QString &requestId, const QVector<bx::CalendarSection> &calendars);
    void eventsLoaded(const QString &requestId, const bx::CalendarRange &range, const QVector<bx::CalendarEvent> &events);
    // A read failed; detail is for the user.
    void loadFailed(const QString &requestId, const QString &detail);
    void busyLoaded(const QString &requestId, const bx::CalendarBusy &busy);
    void chatMeetingPrepared(const QString &requestId, const bx::ChatMeetingDraft &meeting);
    // Calendars changed (visibility, tracking, someone else's edit): read them again.
    void calendarsChanged();
    // Events changed (an own action or someone else's): the visible range must be read again.
    void eventsChanged();
    // Occurrences that no longer exist (deleted here or by someone else), as CalendarEvent::identityKey().
    // The only way a card learns of a deletion; an event missing from a read may just have moved.
    void eventsRemoved(const QStringList &identityKeys);
    void actionFinished(const QString &requestId, bx::CalendarAction action);
    // detail is for the user; a refused Create or Update carries calendarRefusalText of the portal's code
    // (calendar_refusal.h), so "участник занят" and "переговорная занята" read the same from every domain.
    void actionFailed(const QString &requestId, bx::CalendarAction action, const QString &detail);

protected:
    QString nextRequestId();
    // Answers actionFailed(request, action, detail) on the next turn of the event loop; returns the request id.
    QString failLater(CalendarAction action, const QString &detail);
    // Answers loadFailed(request, detail) on the next turn of the event loop; returns the request id.
    QString failReadLater(const QString &detail);

private:
    quint64 m_lastRequest = 0;
};

} // namespace bx
