#pragma once

#include <QDate>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QTime>
#include <QTimeZone>
#include <QUrl>
#include <QVector>

#include <optional>

namespace bx {

// Whose calendar a section is, seen from the current user.
enum class CalendarOwnership {
    Own,     // the user's own calendar
    Foreign, // another person's calendar the user tracks
    Shared,  // a company or group calendar
    Room,    // a meeting room / location calendar (CAL_TYPE "location")
};

// A calendar ("секция" on the portal): getSectionList row.
struct CalendarSection {
    QString id;
    QString name;
    QString color;        // "#9dcf00", as the portal sends it
    QString calendarType; // CAL_TYPE: "user", "group", "company_calendar", "location"…
    QString ownerId;      // OWNER_ID: user or group id
    CalendarOwnership ownership = CalendarOwnership::Own;
    bool visible = true;  // shown in the views (the sidebar checkbox)
    bool canEdit = false; // may add or change events in it

    bool operator==(const CalendarSection &other) const;
};

// CalendarEvent::locationId of a meeting room: "calendar_<id of the room's calendar>", as editEntry
// sends `location`.
QString roomLocationId(const QString &roomCalendarId);

// MEETING_STATUS / ATTENDEE_LIST.status: Y, N, Q, H. Unknown — the portal sent something else.
enum class AttendeeStatus { Unknown, Accepted, Declined, Pending, Host };

AttendeeStatus attendeeStatusFromCode(const QString &code);
QString attendeeStatusCode(AttendeeStatus status);

struct CalendarAttendee {
    QString userId;
    QString name;
    AttendeeStatus status = AttendeeStatus::Unknown;

    bool operator==(const CalendarAttendee &other) const;
};

enum class RecurrenceFrequency { None, Daily, Weekly, Monthly, Yearly };

// One BYDAY token: "MO" (every Monday), "2MO" (second Monday), "-1FR" (last Friday).
struct WeekdayOccurrence {
    Qt::DayOfWeek day = Qt::Monday;
    int ordinal = 0; // 0 — every such weekday of the period; negative counts from the end

    bool operator==(const WeekdayOccurrence &other) const { return day == other.day && ordinal == other.ordinal; }
};

std::optional<WeekdayOccurrence> weekdayOccurrenceFromCode(const QString &code);
QString weekdayOccurrenceCode(const WeekdayOccurrence &occurrence);

// RRULE as data, for the editor and the card. The portal expands occurrences itself (loadEntries),
// so the core never turns a rule into instances. BYSETPOS is not modelled: the research found no
// sign the portal's RRULE uses it (editEntry sends FREQ, INTERVAL, BYDAY, COUNT, UNTIL).
struct RecurrenceRule {
    RecurrenceFrequency frequency = RecurrenceFrequency::None;
    int interval = 1;
    QVector<WeekdayOccurrence> byDay;
    QVector<int> byMonthDay; // 1…31, negative from the month end
    QVector<int> byMonth;    // 1…12
    int count = 0;           // COUNT; 0 — not limited by count
    QDateTime until;         // UNTIL; invalid — not limited by date

    bool isRecurring() const { return frequency != RecurrenceFrequency::None; }
    bool operator==(const RecurrenceRule &other) const;
};

// REMIND row: {type: min|hour|day, count}, {type: daybefore, time}, {type: date, value}.
struct CalendarReminder {
    enum class Kind { Minutes, Hours, Days, DayBefore, AtDate };
    Kind kind = Kind::Minutes;
    int count = 0;    // Minutes, Hours, Days
    QTime time;       // DayBefore: time of day on the previous day
    QDateTime moment; // AtDate

    bool operator==(const CalendarReminder &other) const;
};

enum class EventImportance { Normal, High, Low };

// ACCESSIBILITY: how the event shows in other people's free/busy.
enum class EventAccessibility { Busy, Free, Tentative, Absent };

// MEETING{NOTIFY, OPEN, HIDE_GUESTS, ALLOW_INVITE, REINVITE}.
struct MeetingOptions {
    bool notify = true;        // notify the organizer about answers
    bool open = false;         // anyone may join
    bool hideGuests = false;   // attendees do not see each other
    bool allowInvite = false;  // attendees may invite others
    bool reinvite = false;     // ask attendees again after a change

    bool operator==(const MeetingOptions &other) const;
};

struct CalendarAttachment {
    QString id;
    QString name;
    QUrl url;

    bool operator==(const CalendarAttachment &other) const;
};

// One occurrence of an event as the portal returns it. A recurring series comes as several rows with
// the same ID and different starts; an attendee's copy has its own ID and the organizer's PARENT_ID.
//
// Time convention:
// - timed event: start and end are moments; end is exclusive.
// - all-day event (DT_SKIP_TIME): only start.date() and end.date() matter and are read as stored,
//   never converted between zones ("floating" dates). end.date() is the LAST day, inclusive, as the
//   portal's DATE_TO: a one-day event has start.date() == end.date().
struct CalendarEvent {
    QString id;
    QString parentId;
    QString sectionId;
    QString name;
    QDateTime start; // occurrence start
    QDateTime end;
    // RECURRENCE_ID: where this occurrence of a recurring series started before it was moved to
    // another time; invalid — it was never moved (start is the original). Keeps its identity stable.
    QDateTime originalStart;
    // RECURRENCE_ID: the series whose occurrence this event replaces ("only this" edit of a series makes
    // such an exception: its own ID, ORIGINAL_DATE_FROM in originalStart, the date in the series' EXDATE).
    // Empty — not an exception.
    QString recurrenceId;
    bool allDay = false;
    QString timeZone;    // TZ_FROM, IANA id
    QString endTimeZone; // TZ_TO, IANA id; empty — the same as timeZone
    RecurrenceRule recurrence;
    // RINDEX: number of this occurrence in its series, 0 — the first; -1 — not known (not part of identity).
    int occurrenceIndex = -1;
    QVector<QDate> excludedDates; // EXDATE: occurrences removed from the series
    QString location;    // free text or a meeting room name
    QString locationId;  // meeting room id ("calendar_<id>"); empty — free text location
    QString description; // BBCode, as the portal stores it
    QString color;       // own colour of the event; empty — the calendar's colour
    EventAccessibility accessibility = EventAccessibility::Busy;
    bool isMeeting = false;
    QString organizerId; // MEETING_HOST
    MeetingOptions meeting;
    // ATTENDEES_CODES as the portal sends them: "U5" user, "DR12" department with subdepartments,
    // "SG3" workgroup, "UA" all employees. attendees lists the resolved people.
    QStringList attendeeCodes;
    QVector<CalendarAttendee> attendees;
    AttendeeStatus myStatus = AttendeeStatus::Unknown;
    QVector<CalendarReminder> reminders;
    EventImportance importance = EventImportance::Normal;
    bool isPrivate = false;
    QUrl videoCallUrl;
    QString chatId; // MEETING.CHAT_ID
    QVector<CalendarAttachment> attachments;
    bool canEdit = false;

    // PARENT_ID when set, otherwise ID: the same for every attendee's copy of the event.
    QString seriesId() const;
    // Identity that survives a move, for a card that follows its event: a non-recurring event is its
    // series id; an occurrence of a series is series id plus its original start (originalStart, else start).
    QString identityKey() const;
    // Identity of this occurrence: series id plus the occurrence start (the date for all-day events).
    QString instanceKey() const;
    // The last day the occurrence covers: end.date() for all-day; a timed event ending at midnight
    // does not cover that day.
    QDate lastDay() const;
    bool isInvitation() const { return isMeeting && myStatus == AttendeeStatus::Pending; }
    bool operator==(const CalendarEvent &other) const;
};

// Timed: "<series>@<UTC seconds>" — the same moment written in any zone gives the same key.
// All-day: "<series>@<yyyy-MM-dd>" — the floating start date, independent of the viewer's zone.
QString calendarInstanceKey(const QString &seriesId, const QDateTime &occurrenceStart);
QString calendarInstanceKey(const QString &seriesId, const QDate &allDayStart);

// Days [from, to) in the viewer's zone: what a view shows and asks the domain to load.
struct CalendarRange {
    QDate from;
    QDate to;       // exclusive
    QTimeZone zone; // day boundaries; invalid — the system local time

    bool isValid() const { return from.isValid() && to.isValid() && from < to; }
    QDateTime startMoment() const;
    QDateTime endMoment() const;
    // Whether the occurrence is visible in the range. All-day events compare their floating dates;
    // timed events compare moments against the zone's day boundaries (DST days are 23 or 25 hours).
    bool overlaps(const CalendarEvent &event) const;
    bool operator==(const CalendarRange &other) const;
    bool operator!=(const CalendarRange &other) const { return !(*this == other); }
};

// A meeting created from a chat (im.chat.calendar.prepare, calendar-research.md §1 #18–19): the chat's
// people for the attendees and the chat the new event is linked to (editEntry chat_id).
struct ChatMeetingDraft {
    QString chatId;                      // chat_id for editEntry (createChatId); empty — not linked
    QVector<CalendarAttendee> attendees; // names may be empty: the portal sends only ids
    QString description;                 // entryDescription, BBCode; empty — none

    bool operator==(const ChatMeetingDraft &other) const
    {
        return chatId == other.chatId && attendees == other.attendees && description == other.description;
    }
};

// How far a change of a recurring event reaches: rec_edit_mode / recursionMode this|next|all.
enum class RecurrenceScope { This, ThisAndFollowing, All };

// Whether occurrence's series has days changed on their own: dates in its EXDATE (here or on a loaded
// occurrence of the series), or a loaded exception (an event whose recurrenceId is the series). A change
// of the whole series overwrites them on the portal (calendar-live.md, «Повторы — проверено вживую»).
// false for an event that does not repeat.
bool seriesHasExceptions(const CalendarEvent &occurrence, const QVector<CalendarEvent> &loaded);

} // namespace bx
