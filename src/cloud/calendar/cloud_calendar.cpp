#include "cloud/calendar/cloud_calendar.h"

#include "cloud/cloud_module_host.h"
#include "cloud/pull_router.h"
#include "core/calendar/calendar_refusal.h"
#include "core/operation_catalog.h"
#include "core/origin_guard.h"
#include "signin/session_restore.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QTimeZone>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

namespace bx {
namespace {

// Operations of the module (architecture 3.1): reads repeat after transient failures, changes never.
constexpr QLatin1String kModule("calendar");
constexpr const char *kChangeHint = ". Проверьте календарь перед повтором";
constexpr OperationSpec kSectionsOp(QLatin1String("calendar-sections"), 0, RequestPolicy::Required,
                                    OperationAccess::Read, true, false, kModule, nullptr);
// id: "<yyyy-MM of month_from>/<yyyy-MM of month_to>".
constexpr OperationSpec kEventsOp(QLatin1String("calendar-events:"), 1, RequestPolicy::Required,
                                  OperationAccess::Read, true, false, kModule, nullptr);
// id: the user whose calendars getTrackingSections lists.
constexpr OperationSpec kTrackingOp(QLatin1String("calendar-tracking:"), 1, RequestPolicy::Required,
                                    OperationAccess::Read, true, false, kModule, nullptr);
constexpr OperationSpec kCountersOp(QLatin1String("calendar-counters"), 0, RequestPolicy::Optional,
                                    OperationAccess::Read, true, false, kModule, nullptr);
// id: the CalendarApi request id, so every change has its own key.
constexpr OperationSpec kChangeOp(QLatin1String("calendar-change:"), 1, RequestPolicy::AccountScoped,
                                  OperationAccess::Change, false, false, kModule, kChangeHint);

// TODO(проверить на портале): not checked on the portal yet (calendar-research.md §1 #10, #18): the
// planner, the calendar settings and the meeting from a chat. Optional: a failure is the form's note, not the footer.
// id: the CalendarApi request id, so every planner read is its own (the form keeps only its latest).
constexpr OperationSpec kPlannerOp(QLatin1String("calendar-planner:"), 1, RequestPolicy::Optional,
                                   OperationAccess::Read, true, false, kModule, nullptr);
constexpr OperationSpec kSettingsOp(QLatin1String("calendar-settings"), 0, RequestPolicy::Optional,
                                    OperationAccess::Read, true, false, kModule, nullptr);
// id: the CalendarApi request id.
constexpr OperationSpec kChatMeetingOp(QLatin1String("calendar-chat-meeting:"), 1, RequestPolicy::Optional,
                                       OperationAccess::Read, true, false, kModule, nullptr);

const QString kPlannerAction = u"calendar.api.calendarajax.updatePlanner"_s;
const QString kSettingsPath = u"/rest/calendar.settings.get.json"_s;
const QString kChatMeetingPath = u"/rest/im.chat.calendar.prepare.json"_s;
const QString kSectionListAction = u"calendar.api.calendarajax.getSectionList"_s;
const QString kLoadEntriesAction = u"calendar.api.calendarentryajax.loadEntries"_s;
const QString kEditEntryAction = u"calendar.api.calendarentryajax.editEntry"_s;
const QString kDeleteEntryAction = u"calendar.api.calendarajax.deleteCalendarEntry"_s;
const QString kExcludeDateAction = u"calendar.api.calendarajax.excludeRecursionDate"_s;
const QString kEntryUntilAction = u"calendar.api.calendarajax.changeRecurciveEntryUntil"_s;
const QString kMeetingStatusAction = u"calendar.api.calendarajax.setMeetingStatus"_s;
const QString kCountersAction = u"calendar.api.calendarajax.updateCounters"_s;
const QString kGetTrackingAction = u"calendar.api.calendarajax.getTrackingSections"_s;
const QString kSetTrackingAction = u"calendar.api.calendarajax.setTrackingSections"_s;
const QString kEditSectionAction = u"calendar.api.calendarajax.editCalendarSection"_s;
const QString kDeleteSectionAction = u"calendar.api.calendarajax.deleteCalendarSection"_s;

// The portal writes this date into RRULE.UNTIL of a series without an end (calendar-live.md 4).
const QDate kOpenEndedUntil(2038, 1, 1);

// Dates in the portal culture (ru, calendar-live.md 3): "29.11.2026", "29.11.2026 10:00:00".
// TODO(И9): take the date format from PortalCulture once it exists; until then the ru format is fixed
// here, as in CloudWorktime.
QString siteDateFormat()
{
    return u"dd.MM.yyyy"_s;
}

QString siteDate(const QDate &date)
{
    return date.toString(siteDateFormat());
}

QDate parseSiteDate(const QString &value)
{
    return QDate::fromString(value.trimmed().left(10), siteDateFormat());
}

QTime parseSiteTime(const QString &value)
{
    const auto rest = value.trimmed().mid(10).trimmed();
    if (rest.isEmpty())
        return {};
    auto time = QTime::fromString(rest, u"HH:mm:ss"_s);
    if (!time.isValid())
        time = QTime::fromString(rest, u"HH:mm"_s);
    return time;
}

QString text(const QJsonValue &value)
{
    if (value.isString())
        return value.toString().trimmed();
    if (value.isDouble())
        return QString::number(value.toInteger());
    if (value.isBool())
        return value.toBool() ? u"Y"_s : u"N"_s;
    return {};
}

bool flag(const QJsonValue &value)
{
    if (value.isBool())
        return value.toBool();
    if (value.isDouble())
        return value.toDouble() != 0;
    const auto code = value.toString().trimmed();
    return code.compare(u"Y"_s, Qt::CaseInsensitive) == 0 || code == u"1"_s
        || code.compare(u"true"_s, Qt::CaseInsensitive) == 0;
}

int number(const QJsonValue &value)
{
    return text(value).toInt();
}

QString yesNo(bool value)
{
    return value ? u"Y"_s : u"N"_s;
}

// TZ_FROM as an IANA zone; a zone the system does not know falls back to the offset the row carries.
// Invalid — no zone (all-day rows send TZ_FROM ""): the date is floating.
QTimeZone eventZone(const QString &zoneId, const QJsonValue &offset)
{
    if (zoneId.isEmpty())
        return {};
    const QTimeZone zone(zoneId.toUtf8());
    if (zone.isValid())
        return zone;
    bool ok = false;
    const int seconds = text(offset).toInt(&ok);
    return ok ? QTimeZone(seconds) : QTimeZone();
}

QDateTime moment(const QDate &date, const QTime &time, const QTimeZone &zone)
{
    if (!date.isValid())
        return {};
    const auto at = time.isValid() ? time : QTime(0, 0);
    return zone.isValid() ? QDateTime(date, at, zone) : QDateTime(date, at);
}

RecurrenceFrequency frequencyFromCode(const QString &code)
{
    const auto upper = code.trimmed().toUpper();
    if (upper == u"DAILY"_s)
        return RecurrenceFrequency::Daily;
    if (upper == u"WEEKLY"_s)
        return RecurrenceFrequency::Weekly;
    if (upper == u"MONTHLY"_s)
        return RecurrenceFrequency::Monthly;
    if (upper == u"YEARLY"_s)
        return RecurrenceFrequency::Yearly;
    return RecurrenceFrequency::None;
}

QString frequencyCode(RecurrenceFrequency frequency)
{
    switch (frequency) {
    case RecurrenceFrequency::Daily: return u"DAILY"_s;
    case RecurrenceFrequency::Weekly: return u"WEEKLY"_s;
    case RecurrenceFrequency::Monthly: return u"MONTHLY"_s;
    case RecurrenceFrequency::Yearly: return u"YEARLY"_s;
    case RecurrenceFrequency::None: break;
    }
    return u"NONE"_s;
}

// BYDAY did not occur on the live portal; accepted as {"MO":"MO"}, ["MO"] or "MO,FR".
void appendByDay(RecurrenceRule &rule, const QJsonValue &value)
{
    QStringList codes;
    if (value.isObject()) {
        const auto object = value.toObject();
        for (auto it = object.begin(); it != object.end(); ++it) {
            const auto code = text(it.value());
            codes.append(code.isEmpty() ? it.key() : code);
        }
    } else if (value.isArray()) {
        for (const auto &item : value.toArray())
            codes.append(text(item));
    } else {
        codes = text(value).split(u',', Qt::SkipEmptyParts);
    }
    for (const auto &code : std::as_const(codes)) {
        if (const auto day = weekdayOccurrenceFromCode(code))
            rule.byDay.append(*day);
    }
}

// RRULE: "" or an object {FREQ, INTERVAL, COUNT?, UNTIL, ~UNTIL, UNTIL_TS}; UNTIL is filled even with COUNT.
RecurrenceRule decodeRule(const QJsonValue &value, const QTimeZone &zone)
{
    RecurrenceRule rule;
    QJsonObject object;
    if (value.isObject()) {
        object = value.toObject();
    } else if (value.isString()) {
        // The string form "FREQ=WEEKLY;INTERVAL=1;BYDAY=MO,FR", in case a row carries it.
        const auto parts = value.toString().split(u';', Qt::SkipEmptyParts);
        for (const auto &part : parts) {
            const auto pair = part.split(u'=');
            if (pair.size() == 2)
                object.insert(pair.at(0).trimmed().toUpper(), pair.at(1).trimmed());
        }
    }
    rule.frequency = frequencyFromCode(text(object.value(u"FREQ")));
    if (!rule.isRecurring())
        return rule;
    rule.interval = qMax(1, number(object.value(u"INTERVAL")));
    appendByDay(rule, object.value(u"BYDAY"));
    rule.count = qMax(0, number(object.value(u"COUNT")));
    if (rule.count == 0) {
        const auto until = parseSiteDate(text(object.value(u"UNTIL")));
        if (until.isValid() && until < kOpenEndedUntil)
            rule.until = moment(until, QTime(23, 59, 59), zone);
    }
    return rule;
}

QVector<CalendarReminder> decodeReminders(const QJsonValue &value, const QTimeZone &zone)
{
    QVector<CalendarReminder> reminders;
    for (const auto &item : value.toArray()) {
        const auto row = item.toObject();
        const auto type = text(row.value(u"type")).toLower();
        CalendarReminder reminder;
        if (type == u"min"_s) {
            reminder.kind = CalendarReminder::Kind::Minutes;
            reminder.count = number(row.value(u"count"));
        } else if (type == u"hour"_s) {
            reminder.kind = CalendarReminder::Kind::Hours;
            reminder.count = number(row.value(u"count"));
        } else if (type == u"day"_s) {
            reminder.kind = CalendarReminder::Kind::Days;
            reminder.count = number(row.value(u"count"));
        } else if (type == u"daybefore"_s) {
            reminder.kind = CalendarReminder::Kind::DayBefore;
            reminder.time = QTime(0, 0).addSecs(60 * number(row.value(u"time")));
        } else if (type == u"date"_s) {
            const auto at = text(row.value(u"value"));
            reminder.kind = CalendarReminder::Kind::AtDate;
            reminder.moment = moment(parseSiteDate(at), parseSiteTime(at), zone);
            if (!reminder.moment.isValid())
                continue;
        } else {
            continue;
        }
        reminders.append(reminder);
    }
    return reminders;
}

EventAccessibility accessibilityFromCode(const QString &code)
{
    if (code == u"free"_s)
        return EventAccessibility::Free;
    if (code == u"quest"_s)
        return EventAccessibility::Tentative;
    if (code == u"absent"_s)
        return EventAccessibility::Absent;
    return EventAccessibility::Busy;
}

QString accessibilityCode(EventAccessibility accessibility)
{
    switch (accessibility) {
    case EventAccessibility::Free: return u"free"_s;
    case EventAccessibility::Tentative: return u"quest"_s;
    case EventAccessibility::Absent: return u"absent"_s;
    case EventAccessibility::Busy: break;
    }
    return u"busy"_s;
}

EventImportance importanceFromCode(const QString &code)
{
    if (code == u"high"_s)
        return EventImportance::High;
    if (code == u"low"_s)
        return EventImportance::Low;
    return EventImportance::Normal;
}

QString importanceCode(EventImportance importance)
{
    switch (importance) {
    case EventImportance::High: return u"high"_s;
    case EventImportance::Low: return u"low"_s;
    case EventImportance::Normal: break;
    }
    return u"normal"_s;
}

QString scopeCode(RecurrenceScope scope)
{
    switch (scope) {
    case RecurrenceScope::This: return u"this"_s;
    case RecurrenceScope::ThisAndFollowing: return u"next"_s;
    case RecurrenceScope::All: break;
    }
    return u"all"_s;
}

// One row of loadEntries.entries / editEntry.eventList / pull fields (calendar-live.md 2). The time of an
// occurrence is DATE_FROM in TZ_FROM: DATE_FROM_TS_UTC of a recurring row is the start of the series.
CalendarEvent decodeEvent(const QJsonObject &row, const QJsonObject &users, const QHash<QString, QString> &rooms)
{
    CalendarEvent event;
    event.id = text(row.value(u"ID"));
    event.parentId = text(row.value(u"PARENT_ID"));
    event.sectionId = text(row.value(u"SECTION_ID"));
    if (event.sectionId.isEmpty())
        event.sectionId = text(row.value(u"SECT_ID"));
    event.name = row.value(u"NAME").toString();
    event.description = row.value(u"DESCRIPTION").toString();
    event.allDay = flag(row.value(u"DT_SKIP_TIME"));
    event.timeZone = text(row.value(u"TZ_FROM"));
    event.endTimeZone = text(row.value(u"TZ_TO"));

    const auto fromText = text(row.value(u"DATE_FROM"));
    const auto toText = text(row.value(u"DATE_TO"));
    const auto startDate = parseSiteDate(fromText);
    const qint64 length = text(row.value(u"DT_LENGTH")).toLongLong();
    const auto zone = eventZone(event.timeZone, row.value(u"TZ_OFFSET_FROM"));
    if (event.allDay) {
        event.start = moment(startDate, {}, {});
        auto last = parseSiteDate(toText);
        if (!last.isValid() || last < startDate)
            last = startDate.addDays(qMax<qint64>(0, length / 86400 - 1));
        event.end = moment(last, {}, {});
    } else {
        const auto endZone = eventZone(event.endTimeZone.isEmpty() ? event.timeZone : event.endTimeZone,
                                       row.value(u"TZ_OFFSET_TO"));
        event.start = moment(startDate, parseSiteTime(fromText), zone);
        event.end = moment(parseSiteDate(toText), parseSiteTime(toText), endZone);
        if (!event.end.isValid() || event.end < event.start)
            event.end = event.start.addSecs(qMax<qint64>(0, length));
    }
    const auto recurrence = text(row.value(u"RECURRENCE_ID"));
    if (!recurrence.isEmpty() && recurrence != u"0"_s)
        event.recurrenceId = recurrence;
    const auto original = text(row.value(u"ORIGINAL_DATE_FROM"));
    if (!original.isEmpty())
        event.originalStart = event.allDay ? moment(parseSiteDate(original), {}, {})
                                           : moment(parseSiteDate(original), parseSiteTime(original), zone);

    event.recurrence = decodeRule(row.value(u"RRULE"), zone);
    if (const auto index = text(row.value(u"RINDEX")); !index.isEmpty())
        event.occurrenceIndex = index.toInt();
    const auto excluded = text(row.value(u"EXDATE")).split(u';', Qt::SkipEmptyParts);
    for (const auto &value : excluded) {
        const auto date = parseSiteDate(value);
        if (date.isValid())
            event.excludedDates.append(date);
    }

    // A meeting room is "calendar_<room calendar id>[_<booking id>]".
    const auto location = text(row.value(u"LOCATION"));
    const auto parts = location.split(u'_');
    if (location.startsWith(u"calendar_"_s) && parts.size() >= 2 && !parts.at(1).isEmpty()) {
        event.locationId = roomLocationId(parts.at(1));
        event.location = rooms.value(parts.at(1));
    } else {
        event.location = location;
    }
    event.color = text(row.value(u"COLOR"));
    event.accessibility = accessibilityFromCode(text(row.value(u"ACCESSIBILITY")));
    event.importance = importanceFromCode(text(row.value(u"IMPORTANCE")));
    event.isMeeting = flag(row.value(u"IS_MEETING"));
    event.organizerId = text(row.value(u"MEETING_HOST"));

    const auto meeting = row.value(u"MEETING").toObject();
    if (meeting.contains(u"NOTIFY"))
        event.meeting.notify = flag(meeting.value(u"NOTIFY"));
    event.meeting.open = flag(meeting.value(u"OPEN"));
    event.meeting.hideGuests = flag(meeting.value(u"HIDE_GUESTS"));
    event.meeting.allowInvite = flag(meeting.value(u"ALLOW_INVITE"));
    event.meeting.reinvite = flag(meeting.value(u"REINVITE"));
    // CHAT_ID: 0 or null — the meeting has no chat.
    const auto chat = text(meeting.value(u"CHAT_ID"));
    if (!chat.isEmpty() && chat != u"0"_s)
        event.chatId = chat;

    for (const auto &code : row.value(u"ATTENDEES_CODES").toArray()) {
        const auto value = text(code);
        if (!value.isEmpty())
            event.attendeeCodes.append(value);
    }
    for (const auto &item : row.value(u"ATTENDEE_LIST").toArray()) {
        const auto attendee = item.toObject();
        CalendarAttendee person;
        person.userId = text(attendee.value(u"id"));
        if (person.userId.isEmpty())
            continue;
        person.name = users.value(person.userId).toObject().value(u"DISPLAY_NAME").toString();
        person.status = attendeeStatusFromCode(text(attendee.value(u"status")));
        event.attendees.append(person);
    }
    event.myStatus = attendeeStatusFromCode(text(row.value(u"MEETING_STATUS")));
    event.reminders = decodeReminders(row.value(u"REMIND"), zone);
    event.isPrivate = flag(row.value(u"PRIVATE_EVENT"));
    event.canEdit = flag(row.value(u"permissions").toObject().value(u"edit"));
    // The event has no separate video call link (calendar-live.md 4b): videoCallUrl stays empty.
    return event;
}

// The occurrence date the portal expects in excludeDate / current_date_from / currentDateFrom:
// the original date of a moved occurrence, in the event's own zone.
QDate occurrenceDate(const CalendarEvent &event)
{
    const auto start = event.originalStart.isValid() ? event.originalStart : event.start;
    if (event.allDay)
        return start.date();
    const QTimeZone zone(event.timeZone.toUtf8());
    return zone.isValid() ? start.toTimeZone(zone).date() : start.date();
}

QString zoneOf(const QString &zoneId)
{
    return zoneId.isEmpty() ? QString::fromUtf8(QTimeZone::systemTimeZoneId()) : zoneId;
}

void appendReminders(PortalHttp::Fields &fields, const QVector<CalendarReminder> &reminders)
{
    // Without reminder[] the portal sets none (calendar-live.md 3–4). Array form: research 3.4.
    for (int i = 0; i < reminders.size(); ++i) {
        const auto &reminder = reminders.at(i);
        const auto prefix = u"reminder[%1]"_s.arg(i);
        switch (reminder.kind) {
        case CalendarReminder::Kind::Minutes:
        case CalendarReminder::Kind::Hours:
        case CalendarReminder::Kind::Days: {
            const auto type = reminder.kind == CalendarReminder::Kind::Minutes ? u"min"_s
                : reminder.kind == CalendarReminder::Kind::Hours ? u"hour"_s : u"day"_s;
            fields.append({prefix + u"[type]"_s, type});
            fields.append({prefix + u"[count]"_s, QString::number(reminder.count)});
            break;
        }
        case CalendarReminder::Kind::DayBefore:
            // Not checked on the portal: before=1 day, time in minutes from midnight.
            fields.append({prefix + u"[type]"_s, u"daybefore"_s});
            fields.append({prefix + u"[before]"_s, u"1"_s});
            fields.append({prefix + u"[time]"_s,
                           QString::number(QTime(0, 0).secsTo(reminder.time.isValid() ? reminder.time : QTime(0, 0)) / 60)});
            break;
        case CalendarReminder::Kind::AtDate:
            // Not checked on the portal: value in the site date-time format.
            fields.append({prefix + u"[type]"_s, u"date"_s});
            fields.append({prefix + u"[value]"_s, reminder.moment.toString(u"dd.MM.yyyy HH:mm"_s)});
            break;
        }
    }
}

void appendRule(PortalHttp::Fields &fields, const RecurrenceRule &rule, bool wasRecurring)
{
    if (!rule.isRecurring()) {
        // Not checked on the portal: FREQ=NONE turns a series into a single event.
        if (wasRecurring)
            fields.append({u"EVENT_RRULE[FREQ]"_s, u"NONE"_s});
        return;
    }
    // FREQ, INTERVAL, COUNT and rrule_endson=count are checked on the portal (calendar-live.md 3–4);
    // BYDAY[] and UNTIL follow the research and are not checked yet.
    fields.append({u"EVENT_RRULE[FREQ]"_s, frequencyCode(rule.frequency)});
    fields.append({u"EVENT_RRULE[INTERVAL]"_s, QString::number(qMax(1, rule.interval))});
    for (const auto &day : rule.byDay)
        fields.append({u"EVENT_RRULE[BYDAY][]"_s, weekdayOccurrenceCode(day)});
    if (rule.count > 0) {
        fields.append({u"EVENT_RRULE[COUNT]"_s, QString::number(rule.count)});
        fields.append({u"rrule_endson"_s, u"count"_s});
    } else if (rule.until.isValid()) {
        fields.append({u"EVENT_RRULE[UNTIL]"_s, siteDate(rule.until.date())});
        fields.append({u"rrule_endson"_s, u"until"_s});
    } else {
        fields.append({u"rrule_endson"_s, u"never"_s});
    }
}

// attendeesEntityList from ATTENDEES_CODES: U<id> user (checked), DR<id> department and UA all
// employees (research, not checked). Without attendees the event is the user's own.
void appendAttendees(PortalHttp::Fields &fields, const CalendarEvent &event, const QString &me)
{
    QList<QPair<QString, QString>> entities;
    const auto add = [&entities](const QString &entity, const QString &id) {
        const QPair<QString, QString> entry(entity, id);
        if (!id.isEmpty() && !entities.contains(entry))
            entities.append(entry);
    };
    for (const auto &code : event.attendeeCodes) {
        bool numeric = false;
        if (code == u"UA"_s)
            add(u"meta-user"_s, u"all-users"_s);
        else if (code.startsWith(u"DR"_s) && (code.mid(2).toLongLong(&numeric), numeric))
            add(u"department"_s, code.mid(2));
        else if (code.startsWith(u'U') && (code.mid(1).toLongLong(&numeric), numeric))
            add(u"user"_s, code.mid(1));
    }
    if (entities.isEmpty()) {
        for (const auto &person : event.attendees)
            add(u"user"_s, person.userId);
    }
    if (entities.isEmpty())
        add(u"user"_s, me);
    for (int i = 0; i < entities.size(); ++i) {
        fields.append({u"attendeesEntityList[%1][entityId]"_s.arg(i), entities.at(i).first});
        fields.append({u"attendeesEntityList[%1][id]"_s.arg(i), entities.at(i).second});
    }
}

// editEntry fields of an event (calendar-live.md 3–4: date_from/time_from in the site format, tz_from).
PortalHttp::Fields entryFields(const CalendarEvent &event, const QString &me)
{
    PortalHttp::Fields fields;
    fields.append({u"name"_s, event.name});
    fields.append({u"desc"_s, event.description});
    const auto zone = zoneOf(event.timeZone);
    const auto endZone = event.endTimeZone.isEmpty() ? zone : event.endTimeZone;
    if (event.allDay) {
        const auto last = event.end.date() < event.start.date() ? event.start.date() : event.end.date();
        fields.append({u"date_from"_s, siteDate(event.start.date())});
        fields.append({u"date_to"_s, siteDate(last)});
        fields.append({u"skip_time"_s, u"Y"_s});
    } else {
        const QTimeZone from(zone.toUtf8());
        const QTimeZone to(endZone.toUtf8());
        const auto start = from.isValid() ? event.start.toTimeZone(from) : event.start;
        const auto end = to.isValid() ? event.end.toTimeZone(to) : event.end;
        fields.append({u"date_from"_s, siteDate(start.date())});
        fields.append({u"date_to"_s, siteDate(end.date())});
        fields.append({u"time_from"_s, start.time().toString(u"HH:mm"_s)});
        fields.append({u"time_to"_s, end.time().toString(u"HH:mm"_s)});
        fields.append({u"skip_time"_s, u"N"_s});
    }
    fields.append({u"tz_from"_s, zone});
    fields.append({u"tz_to"_s, endZone});
    fields.append({u"accessibility"_s, accessibilityCode(event.accessibility)});
    fields.append({u"importance"_s, importanceCode(event.importance)});
    if (event.isPrivate)
        fields.append({u"private_event"_s, u"Y"_s});
    if (!event.color.isEmpty())
        fields.append({u"color"_s, event.color});
    const auto location = event.locationId.isEmpty() ? event.location : event.locationId;
    if (!location.isEmpty())
        fields.append({u"location"_s, location});
    appendReminders(fields, event.reminders);
    appendAttendees(fields, event, me);
    fields.append({u"meeting_host"_s, event.organizerId.isEmpty() ? me : event.organizerId});
    fields.append({u"meeting_notify"_s, yesNo(event.meeting.notify)});
    if (event.meeting.reinvite)
        fields.append({u"meeting_reinvite"_s, u"Y"_s});
    if (event.meeting.allowInvite)
        fields.append({u"allow_invite"_s, u"Y"_s});
    if (event.meeting.hideGuests)
        fields.append({u"hide_guests"_s, u"Y"_s});
    return fields;
}

QByteArray formEncode(const PortalHttp::Fields &fields)
{
    QByteArray result;
    for (const auto &[key, value] : fields) {
        if (!result.isEmpty())
            result += '&';
        result += QUrl::toPercentEncoding(key) + '=' + QUrl::toPercentEncoding(value);
    }
    return result;
}

// counters.invitation.value of setMeetingStatus / updateCounters / pull update_user_counters; -1 — absent.
int invitationValue(const QJsonValue &data)
{
    const auto invitation = data.toObject().value(u"counters").toObject().value(u"invitation");
    if (!invitation.isObject())
        return -1;
    const auto value = invitation.toObject().value(u"value");
    if (value.isUndefined() || value.isNull())
        return -1;
    return qMax(0, number(value));
}

// work_time_start / work_time_end of calendar.settings.get: whole hours (9, "9"), half hours written
// as "9.30" (CCalendar::GetSettings, web/calendar.php). Invalid — absent or not a time of day.
QTime workTime(const QJsonValue &value)
{
    int hours = -1;
    int minutes = 0;
    if (value.isDouble()) {
        const double raw = value.toDouble();
        hours = int(raw);
        minutes = qRound((raw - hours) * 100);
    } else {
        const auto parts = value.toString().trimmed().split(u'.');
        bool ok = false;
        hours = parts.value(0).toInt(&ok);
        if (!ok)
            return {};
        if (parts.size() > 1) {
            const auto fraction = parts.at(1).left(2).leftJustified(2, u'0');
            minutes = fraction.toInt(&ok);
            if (!ok)
                return {};
        }
    }
    if (hours < 0 || hours > 23 || minutes < 0 || minutes > 59)
        return {};
    return QTime(hours, minutes);
}

// A planner time (dateFrom / dateTo) in the site format, in the viewer's zone (calendar_planner.php
// formats them in the current user's zone). A full-day row names its last day, inclusive.
// TODO(проверить на портале): the format, the zone and the inclusive last day.
QDateTime plannerMoment(const QString &value, const QTimeZone &zone, bool fullDay, bool end)
{
    const auto date = parseSiteDate(value);
    if (!date.isValid())
        return {};
    if (fullDay)
        return moment(end ? date.addDays(1) : date, QTime(0, 0), zone);
    return moment(date, parseSiteTime(value), zone);
}

// isVacation is a leave; the accessibility of the event, when the row carries it, tells "under
// question" and "away" from busy (not seen in the mirror's planner rows: busy then).
BusyKind plannerKind(const QJsonObject &row)
{
    if (flag(row.value(u"isVacation")))
        return BusyKind::Absence;
    const auto code = text(row.value(u"accessibility")).toLower();
    if (code == u"quest"_s || code == u"tentative"_s)
        return BusyKind::Tentative;
    if (code == u"absent"_s)
        return BusyKind::Away;
    return BusyKind::Busy;
}

// updatePlanner data: entries [{type: user|room, id, name}], accessibility {<user id | room key>: [rows]}
// (PHP sends an empty accessibility as []), plannerLimitExceeded, maxPlannerUsers.
CalendarBusy decodePlanner(const QJsonObject &data, const CalendarBusyQuery &query)
{
    const QTimeZone zone(zoneOf(query.zone).toUtf8());
    CalendarBusy busy;
    busy.maxPlannerUsers = qMax(0, number(data.value(u"maxPlannerUsers")));
    busy.limitExceeded = flag(data.value(u"plannerLimitExceeded"));
    const auto accessibility = data.value(u"accessibility").toObject();
    const auto intervalsOf = [&accessibility, &zone](const QString &key) {
        QVector<BusyInterval> intervals;
        for (const auto &item : accessibility.value(key).toArray()) {
            const auto row = item.toObject();
            const bool fullDay = flag(row.value(u"isFullDay"));
            BusyInterval interval;
            interval.start = plannerMoment(text(row.value(u"dateFrom")), zone, fullDay, false);
            interval.end = plannerMoment(text(row.value(u"dateTo")), zone, fullDay, true);
            interval.kind = plannerKind(row);
            interval.title = row.value(u"name").toString();
            if (interval.start.isValid() && interval.end.isValid() && interval.start < interval.end)
                intervals.append(interval);
        }
        std::sort(intervals.begin(), intervals.end(),
                  [](const BusyInterval &a, const BusyInterval &b) { return a.start < b.start; });
        return intervals;
    };
    for (const auto &item : data.value(u"entries").toArray()) {
        const auto entry = item.toObject();
        const auto type = text(entry.value(u"type"));
        const auto id = text(entry.value(u"id"));
        if (id.isEmpty())
            continue;
        BusyRow row;
        row.name = entry.value(u"name").toString();
        if (type == u"user"_s) {
            row.owner = BusyOwner::Person;
            row.id = id;
        } else if (type == u"room"_s) {
            // The room's key is the portal's own ("room_<id>"); the line is the room the form chose.
            row.owner = BusyOwner::Room;
            row.id = query.roomId.isEmpty() ? id : query.roomId;
        } else {
            continue;
        }
        row.intervals = intervalsOf(id);
        busy.rows.append(row);
    }
    return busy;
}

// im.chat.calendar.prepare result: {params: {createChatId, participantsEntityList: [{id, entityId}],
// entryDescription}} (research §1 #18). Without createChatId the chat itself is linked.
// TODO(проверить на портале): the shape of the result.
ChatMeetingDraft decodeChatMeeting(const QJsonObject &result, const QString &chatNumber)
{
    const auto params = result.value(u"params").isObject() ? result.value(u"params").toObject() : result;
    ChatMeetingDraft meeting;
    meeting.chatId = text(params.value(u"createChatId"));
    if (meeting.chatId.isEmpty() || meeting.chatId == u"0"_s)
        meeting.chatId = chatNumber;
    QSet<QString> seen;
    for (const auto &item : params.value(u"participantsEntityList").toArray()) {
        const auto entity = item.toObject();
        const auto type = text(entity.value(u"entityId"));
        const auto id = text(entity.value(u"id"));
        if (id.isEmpty() || (!type.isEmpty() && type != u"user"_s) || seen.contains(id))
            continue;
        seen.insert(id);
        meeting.attendees.append({id, {}, AttendeeStatus::Pending});
    }
    meeting.description = params.value(u"entryDescription").toString();
    return meeting;
}

} // namespace

CloudCalendar::CloudCalendar(CloudModuleHost &host) : m_host(host) {}

CloudCalendar::~CloudCalendar()
{
    for (const auto &reply : std::as_const(m_rawReplies)) {
        if (reply)
            reply->abort();
    }
}

void CloudCalendar::registerOperations(OperationCatalog &catalog)
{
    for (const auto *spec : {&kSectionsOp, &kEventsOp, &kTrackingOp, &kCountersOp, &kChangeOp, &kPlannerOp,
                             &kSettingsOp, &kChatMeetingOp})
        catalog.add(*spec);
}

void CloudCalendar::registerPull(PullRouter &router)
{
    router.subscribe(kModule, [this](const PullEvent &event) { handlePull(event); });
}

void CloudCalendar::reset()
{
    ++m_revision;
    const auto replies = std::exchange(m_rawReplies, {});
    for (const auto &reply : replies) {
        if (reply)
            reply->abort();
    }
    m_me.clear();
    m_sections.clear();
    m_sectionsLoaded = false;
    m_superposed.clear();
    m_hidden.clear();
    m_ownRequests.clear();
    m_known.clear();
    m_workDayKnown = false;
    m_workDayStart = {};
    m_workDayEnd = {};
    m_workDayWaiters.clear(); // their reads belong to the old account
    // The badge of the old account clears at once.
    if (m_invitations != 0) {
        m_invitations = 0;
        emit invitationCountChanged(0);
    }
}

void CloudCalendar::withMe(const QString &operation, std::function<void(const QString &)> then,
                           std::function<void(const QString &)> failure)
{
    if (!m_me.isEmpty()) {
        then(m_me);
        return;
    }
    const auto revision = m_revision;
    m_host.context().withCurrentUser(operation, [this, revision, then = std::move(then),
                                                 failure = std::move(failure)](qint64 userId) {
        if (revision != m_revision)
            return;
        if (userId <= 0) {
            failure(u"Не удалось узнать текущего пользователя портала"_s);
            return;
        }
        m_me = QString::number(userId);
        then(m_me);
    });
}

const CalendarSection *CloudCalendar::section(const QString &calendarId) const
{
    const auto found = std::find_if(m_sections.cbegin(), m_sections.cend(),
                                    [&](const CalendarSection &s) { return s.id == calendarId; });
    return found == m_sections.cend() ? nullptr : &*found;
}

void CloudCalendar::fetchSections(std::function<void()> done, std::function<void(const QString &)> failure)
{
    const auto operation = OperationCatalog::key(kSectionsOp);
    const auto revision = m_revision;
    withMe(operation, [this, operation, revision, done, failure](const QString &me) {
        m_host.http().ajax(kSectionListAction, {{u"type"_s, u"user"_s}, {u"ownerId"_s, me}}, operation,
            PortalHttp::Handler([this, operation, revision, me, done, failure](const QJsonValue &data) {
                if (revision != m_revision)
                    return;
                const auto rows = data.toObject().value(u"sections");
                if (!rows.isArray()) {
                    m_host.context().failShape(operation);
                    failure(u"Портал вернул календари в другом формате"_s);
                    return;
                }
                QVector<CalendarSection> sections;
                QStringList superposed;
                for (const auto &item : rows.toArray()) {
                    const auto row = item.toObject();
                    CalendarSection section;
                    section.id = text(row.value(u"ID"));
                    const auto active = text(row.value(u"ACTIVE"));
                    if (section.id.isEmpty() || (!active.isEmpty() && active != u"Y"_s))
                        continue;
                    section.name = row.value(u"NAME").toString();
                    section.color = text(row.value(u"COLOR"));
                    section.calendarType = text(row.value(u"CAL_TYPE"));
                    section.ownerId = text(row.value(u"OWNER_ID"));
                    if (section.calendarType == u"location"_s)
                        section.ownership = CalendarOwnership::Room;
                    else if (section.calendarType == u"user"_s)
                        section.ownership = section.ownerId == me ? CalendarOwnership::Own : CalendarOwnership::Foreign;
                    else
                        section.ownership = CalendarOwnership::Shared;
                    const auto perm = row.value(u"PERM").toObject();
                    section.canEdit = flag(perm.value(u"add")) || flag(perm.value(u"edit"));
                    section.visible = !m_hidden.contains(section.id);
                    // Sections of other owners shown in the own calendar (company, tracked colleagues).
                    if (flag(row.value(u"SUPERPOSED")))
                        superposed.append(section.id);
                    sections.append(section);
                }
                m_sections = sections;
                m_superposed = superposed;
                m_sectionsLoaded = true;
                done();
            }, [this, revision, failure](const QString &detail) {
                if (revision == m_revision)
                    failure(detail);
            }));
    }, failure);
}

QString CloudCalendar::requestCalendars()
{
    const auto request = nextRequestId();
    fetchSections([this, request] { emit calendarsLoaded(request, m_sections); },
                  [this, request](const QString &detail) { failLoad(request, detail); });
    return request;
}

QString CloudCalendar::requestEvents(const CalendarRange &range)
{
    const auto request = nextRequestId();
    if (!range.isValid()) {
        failLoad(request, u"Неверный диапазон дат"_s);
        return request;
    }
    if (m_sectionsLoaded) {
        loadEntries(request, range);
        return request;
    }
    const auto revision = m_revision;
    fetchSections([this, request, range, revision] {
        if (revision == m_revision)
            loadEntries(request, range);
    }, [this, request](const QString &detail) { failLoad(request, detail); });
    return request;
}

void CloudCalendar::loadEntries(const QString &request, const CalendarRange &range)
{
    // loadEntries is monthly and month_to is exclusive (calendar-live.md 1a): ask up to the month after
    // the range's last day. The portal adds a margin around the months; the range filters it out.
    const QDate first(range.from.year(), range.from.month(), 1);
    const auto lastDay = range.to.addDays(-1);
    const auto after = QDate(lastDay.year(), lastDay.month(), 1).addMonths(1);
    const auto operation = OperationCatalog::key(
        kEventsOp, {first.toString(u"yyyy-MM"_s) + u'/' + after.toString(u"yyyy-MM"_s)});
    const auto revision = m_revision;
    withMe(operation, [this, request, range, first, after, operation, revision](const QString &me) {
        Fields fields{{u"type"_s, u"user"_s}, {u"ownerId"_s, me},
                      {u"month_from"_s, QString::number(first.month())}, {u"year_from"_s, QString::number(first.year())},
                      {u"month_to"_s, QString::number(after.month())}, {u"year_to"_s, QString::number(after.year())}};
        QStringList ids;
        QHash<QString, QString> rooms;
        for (const auto &section : std::as_const(m_sections)) {
            ids.append(section.id);
            fields.append({u"active_sect[]"_s, section.id});
            if (section.ownership == CalendarOwnership::Room)
                rooms.insert(section.id, section.name);
        }
        // Different calendar sets are different reads: one must not be dropped as a duplicate of the other.
        const QString key = operation + u'#' + ids.join(u',');
        m_host.http().ajax(kLoadEntriesAction, fields, operation,
            PortalHttp::Handler([this, request, range, operation, revision, rooms](const QJsonValue &data) {
                if (revision != m_revision)
                    return;
                const auto object = data.toObject();
                const auto rows = object.value(u"entries");
                if (!rows.isArray()) {
                    m_host.context().failShape(operation);
                    failLoad(request, u"Портал вернул события календаря в другом формате"_s);
                    return;
                }
                const auto users = object.value(u"userIndex").toObject();
                QVector<CalendarEvent> events;
                QSet<QString> seen;
                for (const auto &item : rows.toArray()) {
                    const auto event = decodeEvent(item.toObject(), users, rooms);
                    if (event.id.isEmpty() || !event.start.isValid() || !range.overlaps(event))
                        continue;
                    // The same copy can come from two requested calendars.
                    const QString unique = event.id + u'|' + event.instanceKey();
                    if (seen.contains(unique))
                        continue;
                    seen.insert(unique);
                    events.append(event);
                }
                std::stable_sort(events.begin(), events.end(),
                                 [](const CalendarEvent &a, const CalendarEvent &b) { return a.start < b.start; });
                remember(events);
                emit eventsLoaded(request, range, events);
            }, [this, request, revision](const QString &detail) {
                if (revision == m_revision)
                    failLoad(request, detail);
            }), key);
    }, [this, request](const QString &detail) { failLoad(request, detail); });
}

void CloudCalendar::remember(const QVector<CalendarEvent> &events)
{
    for (const auto &event : events) {
        auto &known = m_known[event.seriesId()];
        const auto key = event.identityKey();
        const auto same = std::find_if(known.begin(), known.end(),
                                       [&](const KnownOccurrence &o) { return o.identityKey == key; });
        if (same != known.end())
            *same = {key, event.start, event.sectionId};
        else
            known.append({key, event.start, event.sectionId});
    }
}

QStringList CloudCalendar::removalKeys(const CalendarEvent &occurrence, RecurrenceScope scope) const
{
    QStringList keys{occurrence.identityKey()};
    if (!occurrence.recurrence.isRecurring() || scope == RecurrenceScope::This)
        return keys;
    for (const auto &known : m_known.value(occurrence.seriesId())) {
        if (scope == RecurrenceScope::ThisAndFollowing && known.start < occurrence.start)
            continue;
        if (!keys.contains(known.identityKey))
            keys.append(known.identityKey);
    }
    return keys;
}

QStringList CloudCalendar::sectionKeys(const QString &sectionId) const
{
    QStringList keys;
    for (auto it = m_known.cbegin(); it != m_known.cend(); ++it) {
        for (const auto &known : it.value()) {
            if (known.sectionId == sectionId)
                keys.append(known.identityKey);
        }
    }
    return keys;
}

void CloudCalendar::forgetKeys(const QStringList &keys)
{
    for (auto it = m_known.begin(); it != m_known.end();) {
        auto &list = it.value();
        list.erase(std::remove_if(list.begin(), list.end(),
                                  [&](const KnownOccurrence &o) { return keys.contains(o.identityKey); }),
                   list.end());
        it = list.isEmpty() ? m_known.erase(it) : std::next(it);
    }
}

qint64 CloudCalendar::nextRequestUid()
{
    // requestUid comes back in the pull event of the change (research 3.1): own echoes are dropped.
    qint64 uid = 0;
    while (uid == 0 || m_ownRequests.contains(uid))
        uid = QRandomGenerator::global()->generate() & 0x7fffffff;
    m_ownRequests.insert(uid);
    return uid;
}

bool CloudCalendar::isOwnEcho(const QJsonObject &params) const
{
    const auto uid = text(params.value(u"requestUid")).toLongLong();
    return uid != 0 && m_ownRequests.contains(uid);
}

void CloudCalendar::failLoad(const QString &request, const QString &detail)
{
    // Next turn of the event loop: a failure found at once still reaches a view that keeps the request id.
    const auto revision = m_revision;
    QTimer::singleShot(0, this, [this, request, detail, revision] {
        if (revision == m_revision)
            emit loadFailed(request, detail);
    });
}

void CloudCalendar::failAction(const QString &request, CalendarAction action, const QString &detail)
{
    const auto revision = m_revision;
    QTimer::singleShot(0, this, [this, request, action, detail, revision] {
        if (revision == m_revision)
            emit actionFailed(request, action, detail);
    });
}

void CloudCalendar::finishEvents(const QString &request, CalendarAction action, const QStringList &removed)
{
    forgetKeys(removed);
    if (!removed.isEmpty())
        emit eventsRemoved(removed);
    emit eventsChanged();
    emit actionFinished(request, action);
}

void CloudCalendar::finishCalendars(const QString &request, CalendarAction action, bool withEvents)
{
    const auto revision = m_revision;
    const auto done = [this, request, action, withEvents, revision] {
        if (revision != m_revision)
            return;
        if (withEvents)
            emit eventsChanged();
        emit calendarsChanged();
        emit actionFinished(request, action);
    };
    // The calendars are read again so that the next loadEntries asks for the new set.
    fetchSections(done, [done](const QString &) { done(); });
}

void CloudCalendar::change(const QString &request, CalendarAction action, const QString &portalAction, Fields fields,
                           DataHandler done)
{
    const auto operation = OperationCatalog::key(kChangeOp, {request});
    const auto revision = m_revision;
    m_host.http().ajax(portalAction, std::move(fields), operation,
        PortalHttp::Handler([this, revision, done = std::move(done)](const QJsonValue &data) {
            if (revision == m_revision)
                done(data);
        }, [this, request, action, revision](const QString &detail) {
            if (revision == m_revision)
                failAction(request, action, detail);
        }));
}

void CloudCalendar::saveEntry(const QString &request, CalendarAction action, Fields fields)
{
    const auto operation = OperationCatalog::key(kChangeOp, {request});
    const auto revision = m_revision;
    const auto sessionRevision = m_host.sessionRevision();
    const auto url = m_host.http().actionUrl(kEditEntryAction);
    if (m_host.http().csrfToken().isEmpty()) {
        failAction(request, action, u"Для изменений календаря требуется новая веб-сессия"_s);
        return;
    }
    fields.prepend({u"sessid"_s, QString::fromLatin1(m_host.http().csrfToken())});
    const auto referer = OriginGuard(m_host.context().portalOrigin())
                             .resolve(u"/company/personal/user/%1/calendar/"_s.arg(m_me));
    auto *reply = m_host.http().rawRequest(url, formEncode(fields), PortalHttp::maxResponse, {referer, {}},
        [this, request, action, operation, revision, sessionRevision, url](const PortalHttp::RawResponse &response) {
        if (revision != m_revision)
            return;
        const auto hint = QString::fromUtf8(kChangeHint);
        const auto document = QJsonDocument::fromJson(response.body);
        const auto object = document.object();
        if (response.status == 401 || (response.status >= 300 && response.status < 400)
            || signin::isAuthorizationRejection(response.status, object, url, {})) {
            m_host.confirmSession(sessionRevision);
            failAction(request, action, u"Действие требует новой веб-сессии портала"_s + hint);
            return;
        }
        if (response.status == 0) {
            failAction(request, action, u"Ошибка сети или истекло время ожидания"_s + hint);
            return;
        }
        if (!document.isObject()) {
            failAction(request, action,
                       u"Портал отклонил действие или вернул другой формат (HTTP %1)"_s.arg(response.status) + hint);
            return;
        }
        const auto errors = object.value(u"errors").toArray();
        if (object.value(u"status").toString() != u"success"_s || !errors.isEmpty()) {
            // editEntry refuses with a code (edit_entry_user_busy, edit_entry_location_busy…).
            const auto error = errors.isEmpty() ? QJsonObject() : errors.first().toObject();
            failAction(request, action,
                       calendarRefusalText(text(error.value(u"code")), error.value(u"message").toString()));
            return;
        }
        // {reload, entryId, eventList, eventIdList}: entryId is the series (also for an exception made by
        // "only this"); ids in eventIdList come as numbers or strings. A save names at least one.
        const auto saved = object.value(u"data").toObject();
        QStringList ids{text(saved.value(u"entryId"))};
        for (const auto &id : saved.value(u"eventIdList").toArray())
            ids.append(text(id));
        ids.removeAll(QString());
        ids.removeAll(u"0"_s);
        if (!object.value(u"data").isObject() || ids.isEmpty()) {
            m_host.context().failShape(operation);
            failAction(request, action, u"Портал не подтвердил сохранение события"_s + hint);
            return;
        }
        // The answer does not name a series made by "this and following" (calendar-live.md, Повторы C), and
        // requestUid is not echoed (D): the views always read their range again.
        finishEvents(request, action);
    });
    if (!reply) {
        failAction(request, action, u"Дождитесь завершения текущих запросов или обновите подключение"_s);
        return;
    }
    m_rawReplies.removeAll(QPointer<QNetworkReply>());
    m_rawReplies.append(reply);
}

QString CloudCalendar::submitEntry(CalendarAction action, const CalendarEvent *occurrence, const CalendarEvent &changed,
                                   RecurrenceScope scope)
{
    const auto request = nextRequestId();
    const bool validTimes = changed.start.isValid() && changed.end.isValid()
        && (changed.allDay ? changed.end.date() >= changed.start.date() : changed.end >= changed.start);
    if (!validTimes) {
        failAction(request, action, u"Укажите корректные дату и время события"_s);
        return request;
    }
    const auto operation = OperationCatalog::key(kChangeOp, {request});
    const std::optional<CalendarEvent> edited = occurrence ? std::optional<CalendarEvent>(*occurrence) : std::nullopt;
    withMe(operation, [this, request, action, edited, changed, scope](const QString &me) {
        auto sectionId = changed.sectionId;
        if (sectionId.isEmpty() && edited)
            sectionId = edited->sectionId;
        if (sectionId.isEmpty()) {
            const auto own = std::find_if(m_sections.cbegin(), m_sections.cend(), [](const CalendarSection &s) {
                return s.ownership == CalendarOwnership::Own && s.canEdit;
            });
            if (own != m_sections.cend())
                sectionId = own->id;
        }
        Fields fields{{u"id"_s, edited ? edited->id : u"0"_s}, {u"section"_s, sectionId}};
        fields += entryFields(changed, me);
        // A meeting from a chat is linked to it once, when it is created (research §1 #19).
        // TODO(проверить на портале): chat_id and the chat's own «meeting created» message.
        // An existing event's CHAT_ID is its own meeting chat and is never sent back.
        if (!edited && !changed.chatId.isEmpty())
            fields.append({u"chat_id"_s, changed.chatId});
        const bool seriesEdit = edited && edited->recurrence.isRecurring();
        if (!seriesEdit) {
            appendRule(fields, changed.recurrence, false);
        } else {
            // calendar-live.md, «Повторы — проверено вживую»: date_from (entryFields) is the edited
            // occurrence with its new time, and current_date_from is ALWAYS the original date of that same
            // occurrence; the server shifts the series by the difference. date_from without
            // current_date_from, or the series start (~DATE_FROM) with it, shifts the series by days.
            // EVENT_RRULE goes only when the rule itself changed; "only this" makes an exception and the
            // rule does not matter there. "This and following" is one editEntry with rec_edit_mode=next.
            // Note: an edit of the whole series overwrites the own times of its exceptions.
            if (scope != RecurrenceScope::This && !(changed.recurrence == edited->recurrence))
                appendRule(fields, changed.recurrence, true);
            fields.append({u"rec_edit_mode"_s, scopeCode(scope)});
            fields.append({u"current_date_from"_s, siteDate(occurrenceDate(*edited))});
        }
        fields.append({u"requestUid"_s, QString::number(nextRequestUid())});
        saveEntry(request, action, std::move(fields));
    }, [this, request, action](const QString &detail) { failAction(request, action, detail); });
    return request;
}

QString CloudCalendar::createEvent(const CalendarEvent &draft)
{
    return submitEntry(CalendarAction::Create, nullptr, draft, RecurrenceScope::All);
}

QString CloudCalendar::updateEvent(const CalendarEvent &occurrence, const CalendarEvent &changed, RecurrenceScope scope)
{
    return submitEntry(CalendarAction::Update, &occurrence, changed, scope);
}

QString CloudCalendar::moveEvent(const CalendarEvent &occurrence, const QDateTime &start, const QDateTime &end,
                                 RecurrenceScope scope)
{
    // A move is an edit of the start and end through the same editEntry.
    auto changed = occurrence;
    changed.start = start;
    changed.end = end;
    return submitEntry(CalendarAction::Move, &occurrence, changed, scope);
}

QString CloudCalendar::deleteEvent(const CalendarEvent &occurrence, RecurrenceScope scope)
{
    const auto request = nextRequestId();
    const auto action = CalendarAction::Delete;
    if (occurrence.id.isEmpty()) {
        failAction(request, action, u"Событие не найдено"_s);
        return request;
    }
    const bool recurring = occurrence.recurrence.isRecurring();
    const auto removed = removalKeys(occurrence, recurring ? scope : RecurrenceScope::All);
    const auto done = [this, request, action, removed](const QJsonValue &) { finishEvents(request, action, removed); };
    if (recurring && scope == RecurrenceScope::This) {
        // Only this occurrence (calendar-live.md, Удаление): its date goes to EXDATE.
        change(request, action, kExcludeDateAction,
               {{u"entryId"_s, occurrence.id}, {u"excludeDate"_s, siteDate(occurrenceDate(occurrence))}}, done);
    } else if (recurring && scope == RecurrenceScope::ThisAndFollowing && occurrence.occurrenceIndex != 0) {
        // This and the following from a later occurrence: the series ends the day before (checked live).
        // From the first one changeRecurciveEntryUntil answers true and deletes nothing, so that case is
        // the whole series below; deleteCalendarEntry with recursionMode=next is never sent (it deletes
        // the whole series whatever the date).
        change(request, action, kEntryUntilAction,
               {{u"entryId"_s, occurrence.id}, {u"untilDate"_s, siteDate(occurrenceDate(occurrence).addDays(-1))}},
               done);
    } else {
        // The whole series is recursionMode=all (also "this and following" from the first occurrence);
        // a single event is an empty recursionMode (calendar-live.md).
        change(request, action, kDeleteEntryAction,
               {{u"entryId"_s, occurrence.id}, {u"recursionMode"_s, recurring ? u"all"_s : QString()},
                {u"requestUid"_s, QString::number(nextRequestUid())}},
               done);
    }
    return request;
}

QString CloudCalendar::respondToInvitation(const CalendarEvent &event, AttendeeStatus reply, RecurrenceScope scope)
{
    const auto request = nextRequestId();
    const auto action = CalendarAction::RespondToInvitation;
    if (reply != AttendeeStatus::Accepted && reply != AttendeeStatus::Declined && reply != AttendeeStatus::Pending) {
        failAction(request, action, u"Выберите ответ на приглашение"_s);
        return request;
    }
    // calendar-live.md 8a: entryId, entryParentId, status, recursionMode, currentDateFrom.
    change(request, action, kMeetingStatusAction,
           {{u"entryId"_s, event.id}, {u"entryParentId"_s, event.seriesId()}, {u"status"_s, attendeeStatusCode(reply)},
            {u"recursionMode"_s, scopeCode(scope)}, {u"currentDateFrom"_s, siteDate(occurrenceDate(event))}},
           [this, request, action](const QJsonValue &data) {
               applyCounters(data);
               finishEvents(request, action);
           });
    return request;
}

void CloudCalendar::requestInvitationCount()
{
    const auto operation = OperationCatalog::key(kCountersOp);
    const auto revision = m_revision;
    withMe(operation, [this, operation, revision](const QString &me) {
        m_host.http().ajax(kCountersAction, {{u"type"_s, u"user"_s}, {u"ownerId"_s, me}}, operation,
                           PortalHttp::Handler([this, revision](const QJsonValue &data) {
                               if (revision == m_revision)
                                   applyCounters(data);
                           }));
    }, [](const QString &) {});
}

void CloudCalendar::applyCounters(const QJsonValue &data)
{
    const auto value = invitationValue(data);
    if (value < 0 || value == m_invitations)
        return;
    m_invitations = value;
    emit invitationCountChanged(value);
}

QString CloudCalendar::setCalendarVisible(const QString &calendarId, bool visible)
{
    // Not checked on the portal: how the web client stores hidden calendars is unknown (research #14),
    // so the choice lives in this session and the views filter by CalendarSection::visible.
    const auto request = nextRequestId();
    if (visible)
        m_hidden.remove(calendarId);
    else
        m_hidden.insert(calendarId);
    for (auto &section : m_sections) {
        if (section.id == calendarId)
            section.visible = visible;
    }
    const auto revision = m_revision;
    QTimer::singleShot(0, this, [this, request, revision] {
        if (revision != m_revision)
            return;
        emit calendarsChanged();
        emit actionFinished(request, CalendarAction::SetCalendarVisible);
    });
    return request;
}

void CloudCalendar::setTracking(const QString &request, CalendarAction action, const QStringList &sections)
{
    // setTrackingSections without `type` changes only the displayed superposed sections and keeps the
    // portal's list of tracked colleagues (research #11, calendarajax.php). Not checked on the portal.
    Fields fields;
    for (const auto &id : sections)
        fields.append({u"sections[]"_s, id});
    fields.append({u"requestUid"_s, QString::number(nextRequestUid())});
    change(request, action, kSetTrackingAction, fields,
           [this, request, action](const QJsonValue &) { finishCalendars(request, action, true); });
}

QString CloudCalendar::trackUserCalendars(const QString &userId)
{
    const auto request = nextRequestId();
    const auto action = CalendarAction::TrackUserCalendars;
    if (userId.trimmed().isEmpty()) {
        failAction(request, action, u"Выберите сотрудника"_s);
        return request;
    }
    const auto operation = OperationCatalog::key(kTrackingOp, {userId});
    const auto revision = m_revision;
    const auto add = [this, request, action, operation, revision, userId] {
        m_host.http().ajax(kGetTrackingAction, {{u"type"_s, u"users"_s}, {u"userIdList[]"_s, userId}}, operation,
            PortalHttp::Handler([this, request, action, revision](const QJsonValue &data) {
                if (revision != m_revision)
                    return;
                auto sections = m_superposed;
                for (const auto &item : data.toObject().value(u"sections").toArray()) {
                    const auto id = text(item.toObject().value(u"ID"));
                    if (!id.isEmpty() && !sections.contains(id))
                        sections.append(id);
                }
                if (sections == m_superposed) {
                    failAction(request, action, u"Календари сотрудника недоступны или уже добавлены"_s);
                    return;
                }
                setTracking(request, action, sections);
            }, [this, request, action, revision](const QString &detail) {
                if (revision == m_revision)
                    failAction(request, action, detail);
            }));
    };
    if (m_sectionsLoaded)
        add();
    else
        fetchSections(add, [this, request, action](const QString &detail) { failAction(request, action, detail); });
    return request;
}

QString CloudCalendar::untrackCalendar(const QString &calendarId)
{
    const auto request = nextRequestId();
    const auto action = CalendarAction::UntrackCalendar;
    if (!m_superposed.contains(calendarId)) {
        failAction(request, action, u"Календарь не добавлен к вашим"_s);
        return request;
    }
    auto sections = m_superposed;
    sections.removeAll(calendarId);
    setTracking(request, action, sections);
    return request;
}

QString CloudCalendar::createCalendar(const QString &name, const QString &color)
{
    // editCalendarSection without id creates a section (research #12, not checked on the portal).
    const auto request = nextRequestId();
    const auto action = CalendarAction::CreateCalendar;
    if (name.trimmed().isEmpty()) {
        failAction(request, action, u"Введите название календаря"_s);
        return request;
    }
    const auto operation = OperationCatalog::key(kChangeOp, {request});
    withMe(operation, [this, request, action, name, color](const QString &me) {
        change(request, action, kEditSectionAction,
               {{u"type"_s, u"user"_s}, {u"ownerId"_s, me}, {u"name"_s, name.trimmed()}, {u"color"_s, color},
                {u"external_type"_s, u"local"_s}, {u"requestUid"_s, QString::number(nextRequestUid())}},
               [this, request, action](const QJsonValue &) { finishCalendars(request, action); });
    }, [this, request, action](const QString &detail) { failAction(request, action, detail); });
    return request;
}

QString CloudCalendar::updateCalendar(const QString &calendarId, const QString &name, const QString &color)
{
    // research #12, not checked on the portal: customization=Y renames another owner's section only for me.
    const auto request = nextRequestId();
    const auto action = CalendarAction::UpdateCalendar;
    const auto *target = section(calendarId);
    if (!target || name.trimmed().isEmpty()) {
        failAction(request, action, target ? u"Введите название календаря"_s : u"Календарь не найден"_s);
        return request;
    }
    Fields fields{{u"id"_s, calendarId}, {u"type"_s, target->calendarType}, {u"ownerId"_s, target->ownerId},
                  {u"name"_s, name.trimmed()}, {u"color"_s, color},
                  {u"requestUid"_s, QString::number(nextRequestUid())}};
    if (target->ownership != CalendarOwnership::Own)
        fields.append({u"customization"_s, u"Y"_s});
    change(request, action, kEditSectionAction, fields,
           [this, request, action](const QJsonValue &) { finishCalendars(request, action, true); });
    return request;
}

QString CloudCalendar::deleteCalendar(const QString &calendarId)
{
    // deleteCalendarSection{id} (research #13, not checked on the portal); its events go with it.
    const auto request = nextRequestId();
    const auto action = CalendarAction::DeleteCalendar;
    if (!section(calendarId)) {
        failAction(request, action, u"Календарь не найден"_s);
        return request;
    }
    change(request, action, kDeleteSectionAction,
           {{u"id"_s, calendarId}, {u"requestUid"_s, QString::number(nextRequestUid())}},
           [this, request, action, calendarId](const QJsonValue &) {
               const auto removed = sectionKeys(calendarId);
               forgetKeys(removed);
               if (!removed.isEmpty())
                   emit eventsRemoved(removed);
               finishCalendars(request, action, true);
           });
    return request;
}

void CloudCalendar::handlePull(const PullEvent &event)
{
    // Commands of research 3.1 (pull was not checked on the live portal). Own changes are already
    // re-read by finishEvents, so their echoes (the same requestUid) are dropped.
    if (!m_host.started() || isOwnEcho(event.params))
        return;
    const auto &command = event.command;
    const auto fields = event.params.value(u"fields").toObject();
    if (command == u"edit_event"_s) {
        emit eventsChanged();
    } else if (command == u"delete_event"_s) {
        const auto deleted = decodeEvent(fields, {}, {});
        if (!deleted.id.isEmpty() || !deleted.parentId.isEmpty()) {
            // A deleted row of a series takes every remembered occurrence of it.
            const auto removed = removalKeys(deleted, RecurrenceScope::All);
            forgetKeys(removed);
            emit eventsRemoved(removed);
        }
        emit eventsChanged();
    } else if (command == u"set_meeting_status"_s) {
        emit eventsChanged();
        if (!m_me.isEmpty() && text(fields.value(u"USER_ID")) == m_me)
            requestInvitationCount();
    } else if (command == u"edit_section"_s || command == u"change_section_subscription"_s
               || command == u"hidden_sections_updated"_s || command == u"change_section_customization"_s) {
        m_sectionsLoaded = false;
        emit calendarsChanged();
    } else if (command == u"delete_section"_s) {
        m_sectionsLoaded = false;
        emit calendarsChanged();
        emit eventsChanged();
    } else if (command == u"update_user_counters"_s) {
        if (invitationValue(event.params) >= 0)
            applyCounters(event.params);
        else
            requestInvitationCount();
    }
}

void CloudCalendar::withWorkDay(std::function<void()> then)
{
    if (m_workDayKnown) {
        then();
        return;
    }
    m_workDayWaiters.append(std::move(then));
    if (m_workDayWaiters.size() > 1)
        return; // the settings are on their way
    const auto revision = m_revision;
    const auto finish = [this, revision](const QJsonValue &result) {
        if (revision != m_revision)
            return;
        const auto settings = result.toObject();
        m_workDayStart = workTime(settings.value(u"work_time_start"));
        m_workDayEnd = workTime(settings.value(u"work_time_end"));
        m_workDayKnown = true;
        const auto waiters = std::exchange(m_workDayWaiters, {});
        for (const auto &waiter : waiters)
            waiter();
    };
    const auto url = OriginGuard(m_host.context().portalOrigin()).resolve(kSettingsPath);
    // Without the settings the planner still works: «first free time» then looks through the whole day.
    m_host.http().webRequest(url, {}, OperationCatalog::key(kSettingsOp), u"result"_s,
        PortalHttp::Handler(finish, [finish](const QString &) { finish(QJsonValue()); }));
}

QString CloudCalendar::requestBusy(const CalendarBusyQuery &query)
{
    const auto request = nextRequestId();
    if (!query.isValid()) {
        failLoad(request, u"Неверный диапазон дат"_s);
        return request;
    }
    const auto revision = m_revision;
    withWorkDay([this, request, query, revision] {
        if (revision == m_revision)
            loadPlanner(request, query);
    });
    return request;
}

void CloudCalendar::loadPlanner(const QString &request, const CalendarBusyQuery &query)
{
    const QTimeZone zone(zoneOf(query.zone).toUtf8());
    const auto local = [&zone](const QDateTime &moment) { return zone.isValid() ? moment.toTimeZone(zone) : moment; };
    const auto to = local(query.to);
    // dateFrom / dateTo are days in the site format: the last one is the day after the range unless the
    // range ends at its midnight. TODO(проверить на портале).
    const auto lastDate = to.time() == QTime(0, 0) ? to.date() : to.date().addDays(1);
    Fields fields{{u"entryId"_s, query.eventId.isEmpty() ? u"0"_s : query.eventId},
                  {u"dateFrom"_s, siteDate(local(query.from).date())},
                  {u"dateTo"_s, siteDate(lastDate)},
                  {u"timezone"_s, zoneOf(query.zone)},
                  // Exactly the people asked for: without it the portal adds the host and the current user.
                  {u"attendeesProvided"_s, u"Y"_s}};
    for (int i = 0; i < query.userIds.size(); ++i) {
        fields.append({u"entityList[%1][entityId]"_s.arg(i), u"user"_s});
        fields.append({u"entityList[%1][id]"_s.arg(i), query.userIds.at(i)});
    }
    if (!query.roomId.isEmpty())
        fields.append({u"location"_s, query.roomId});
    const auto operation = OperationCatalog::key(kPlannerOp, {request});
    const auto revision = m_revision;
    m_host.http().ajax(kPlannerAction, fields, operation,
        PortalHttp::Handler([this, request, query, operation, revision](const QJsonValue &data) {
            if (revision != m_revision)
                return;
            if (!data.isObject() || !data.toObject().value(u"entries").isArray()) {
                m_host.context().failShape(operation);
                failLoad(request, u"Портал вернул занятость в другом формате"_s);
                return;
            }
            auto busy = decodePlanner(data.toObject(), query);
            busy.workDayStart = m_workDayStart;
            busy.workDayEnd = m_workDayEnd;
            emit busyLoaded(request, busy);
        }, [this, request, revision](const QString &detail) {
            if (revision == m_revision)
                failLoad(request, detail);
        }));
}

QString CloudCalendar::prepareChatMeeting(const QString &dialogId)
{
    const auto request = nextRequestId();
    const auto id = dialogId.trimmed();
    bool numeric = false;
    if (id.startsWith(u"chat"_s) && (id.mid(4).toLongLong(&numeric), numeric)) {
        const auto chatNumber = id.mid(4);
        const auto operation = OperationCatalog::key(kChatMeetingOp, {request});
        const auto revision = m_revision;
        const auto url = OriginGuard(m_host.context().portalOrigin()).resolve(kChatMeetingPath);
        m_host.http().webRequest(url, {{u"CHAT_ID"_s, chatNumber}}, operation, u"result"_s,
            PortalHttp::Handler([this, request, chatNumber, operation, revision](const QJsonValue &result) {
                if (revision != m_revision)
                    return;
                if (!result.isObject()) {
                    m_host.context().failShape(operation);
                    failLoad(request, u"Портал вернул данные встречи в другом формате"_s);
                    return;
                }
                emit chatMeetingPrepared(request, decodeChatMeeting(result.toObject(), chatNumber));
            }, [this, request, revision](const QString &detail) {
                if (revision == m_revision)
                    failLoad(request, detail);
            }));
        return request;
    }
    if (id.toLongLong(&numeric) > 0 && numeric) {
        // A private dialog: its chat id is not known here, so the meeting is not linked to it.
        ChatMeetingDraft meeting;
        meeting.attendees.append({id, {}, AttendeeStatus::Pending});
        const auto revision = m_revision;
        QTimer::singleShot(0, this, [this, request, meeting, revision] {
            if (revision == m_revision)
                emit chatMeetingPrepared(request, meeting);
        });
        return request;
    }
    failLoad(request, u"Встречу можно создать только из чата портала"_s);
    return request;
}

} // namespace bx
