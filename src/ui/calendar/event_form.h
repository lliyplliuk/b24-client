#pragma once

#include "core/calendar/calendar_api.h"
#include "core/models.h"

#include <QDateTime>
#include <QDialog>
#include <QVector>

#include <functional>

class QCheckBox;
class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTimeEdit;
class QShowEvent;
class QVBoxLayout;

namespace bx::ui {

class BusyPlanner;
class EntityPicker;
class RecurrenceEditor;
class RecurrenceScopeChoice;
class TaskDescriptionEditor;

// Form to create an event or change one: name, start and end or the whole day, the time zone (one, or
// separate zones of the start and the end), calendar, colour, attendees (the shared EntityPicker),
// place as text or a meeting room, reminders, importance, privacy, meeting options and the description
// (the task description editor). The recurrence rule is shown as text and changed in the editor under
// «Изменить повторение» (RecurrenceEditor). A change of a recurring event asks "это / это и следующие /
// все" inside the form (RecurrenceScopeChoice); a changed rule is not offered for "только это", and a
// series with days changed on their own warns that "все" resets them. A refusal of the
// portal (busy attendee, busy room…) is shown in the form, which stays open for another try; success
// closes it. The window goes into the shared dialog frame (DialogChrome), like the task card.
// The planner under the attendees (BusyPlanner) shows the busy times of the attendees and the chosen
// meeting room on the event's day with the meeting over them, warns «Участник занят» / «Переговорная
// занята» before the save, and «Первое свободное время» moves the event to the earliest time of its
// length when all are free (in the portal's working day when the portal names it). All-day events have
// no planner.
class EventForm final : public QDialog {
    Q_OBJECT
public:
    using PeopleSearch = std::function<void(const QString &requestId, const QString &query)>;
    using Clock = std::function<QDateTime()>;

    // event: a draft from newDraft() (editing false) or the occurrence being changed (editing true).
    // calendars: what the calendar panel knows; the form offers the ones the user may write to, and
    // the meeting rooms (CalendarOwnership::Room) for the place.
    EventForm(CalendarApi &api, const QVector<bx::CalendarSection> &calendars, const CalendarEvent &event,
              bool editing, QWidget *parent = nullptr);

    // A new event at start (a grid's slot or day): tunables::kNewEventSeconds long, or that one day; in zone (IANA id, the
    // user's zone); in the first own calendar the user may write to.
    static CalendarEvent newDraft(const QDateTime &start, bool allDay, const QVector<bx::CalendarSection> &calendars,
                                  const QString &zone);
    // A new meeting from a chat (CalendarApi::prepareChatMeeting): newDraft at start with the chat's people
    // as attendees, its description and the chat to link (chatId).
    static CalendarEvent chatMeetingDraft(const ChatMeetingDraft &meeting, const QDateTime &start,
                                          const QVector<bx::CalendarSection> &calendars, const QString &zone);
    // Calendars an event can be put into: writable, not meeting rooms.
    static QVector<bx::CalendarSection> writableCalendars(const QVector<bx::CalendarSection> &calendars);

    void setPeopleSearch(PeopleSearch search);
    // The events the calendar has loaded: an exception of the edited series among them makes «Все» warn.
    void setLoadedEvents(const QVector<CalendarEvent> &events);
    void setPeopleResults(const QString &requestId, const QVector<Person> &people);

    bool isEditing() const { return m_editing; }
    EntityPicker *attendees() const { return m_attendees; }
    const CalendarEvent &original() const { return m_original; }
    // The event as the fields describe it now: what «Сохранить» sends.
    CalendarEvent collect() const;
    QString errorText() const;
    bool isChoosingScope() const;
    // While the scope is asked: the scopes offered, and the warning shown under them (empty — none).
    QVector<RecurrenceScope> offeredScopes() const;
    QString scopeWarning() const;
    RecurrenceEditor *recurrenceEditor() const { return m_ruleEditor; }
    bool isSaving() const { return !m_request.isEmpty(); }
    BusyPlanner *planner() const { return m_planner; }
    // The planner's read as last asked (invalid — no planner: all-day, or nobody and no room).
    const CalendarBusyQuery &busyQuery() const { return m_busyQuery; }
    bool isBusyLoaded() const { return m_busyReady; }
    // «Участник занят…» / «Переговорная занята…» for the fields' time; empty — none.
    QString busyWarningText() const;
    // The planner's notes: loading, failure, not every attendee shown, working day unknown, no free time.
    QString busyNoteText() const;
    // «Первое свободное время»: moves the start (the end follows) to firstFreeSlot from the start of the
    // shown day, or from now on today; nothing free — a note.
    void findFirstFree();
    // "Now" for «Первое свободное время» (tests fix it); default — the system clock.
    void setClock(Clock clock);
    // «Сохранить»: checks the fields, then creates, changes, or asks the scope of a recurring change.
    void save();

protected:
    // The form is never narrower than its fields need (it has no sideways scroll to reach what is cut).
    void showEvent(QShowEvent *event) override;

signals:
    // The domain took the event; the form closes right after.
    void saved(bx::CalendarAction action);

private:
    void buildUi();
    QWidget *field(const QString &caption, QWidget *value, const QString &name = {});
    QWidget *timeBlock();
    QWidget *zoneBlock();
    QWidget *placeBlock();
    QWidget *reminderBlock();
    QWidget *optionsBlock();
    QWidget *plannerBlock();
    CalendarBusyQuery currentBusyQuery() const;
    // Asks the planner again when the people, the room or the day changed; redraws it otherwise.
    void refreshBusy();
    void showBusy();
    void fillNamesFromBusy();
    void fill();
    void updateAllDay();
    void updateRoom();
    void shiftEnd();
    void updateRecurrenceText();
    void renderReminders();
    void addReminder();
    QString validate(const CalendarEvent &event) const;
    void send(RecurrenceScope scope);
    void showError(const QString &text);
    void showScope(bool shown);
    void setSaving(bool saving);
    QDateTime startMoment() const;
    QDateTime endMoment() const;

    CalendarApi &m_api;
    QVector<bx::CalendarSection> m_calendars;
    CalendarEvent m_original;
    const bool m_editing;
    QVector<CalendarReminder> m_reminders;
    QString m_request;
    QDateTime m_lastStart; // wall time of the start fields, for moving the end along with the start
    bool m_hasExceptions = false; // the edited series has days changed on their own
    Clock m_clock;
    QString m_busyRequest;
    CalendarBusyQuery m_busyQuery;
    CalendarBusy m_busy;
    bool m_busyReady = false;
    QString m_busyFailure;  // why the planner did not load
    QString m_freeSlotNote; // «Первое свободное время» found nothing

    QLineEdit *m_name = nullptr;
    QCheckBox *m_allDay = nullptr;
    QDateEdit *m_startDate = nullptr;
    QTimeEdit *m_startTime = nullptr;
    QDateEdit *m_endDate = nullptr;
    QTimeEdit *m_endTime = nullptr;
    QWidget *m_zoneBlock = nullptr;
    QComboBox *m_zone = nullptr;
    QPushButton *m_splitZones = nullptr;
    QWidget *m_endZoneBlock = nullptr;
    QComboBox *m_endZone = nullptr;
    QComboBox *m_calendar = nullptr;
    QComboBox *m_color = nullptr;
    EntityPicker *m_attendees = nullptr;
    QLineEdit *m_location = nullptr;
    QComboBox *m_room = nullptr;
    QWidget *m_plannerBlock = nullptr;
    BusyPlanner *m_planner = nullptr;
    QLabel *m_busyWarning = nullptr;
    QLabel *m_busyNote = nullptr;
    QPushButton *m_firstFree = nullptr;
    QWidget *m_reminderList = nullptr;
    QVBoxLayout *m_reminderRows = nullptr;
    QSpinBox *m_reminderCount = nullptr;
    QComboBox *m_reminderUnit = nullptr;
    QCheckBox *m_important = nullptr;
    QCheckBox *m_private = nullptr;
    QCheckBox *m_notify = nullptr;
    QCheckBox *m_open = nullptr;
    QCheckBox *m_hideGuests = nullptr;
    QCheckBox *m_allowInvite = nullptr;
    QCheckBox *m_reinvite = nullptr;
    QLabel *m_recurrence = nullptr;
    QPushButton *m_editRule = nullptr;
    RecurrenceEditor *m_ruleEditor = nullptr;
    TaskDescriptionEditor *m_description = nullptr;
    QLabel *m_error = nullptr;
    QLabel *m_status = nullptr;
    QWidget *m_scope = nullptr;
    QVBoxLayout *m_scopeLayout = nullptr;
    RecurrenceScopeChoice *m_scopeChoice = nullptr;
    QPushButton *m_save = nullptr;
    QPushButton *m_cancel = nullptr;
};

} // namespace bx::ui
