#include "core/calendar/calendar_models.h"

namespace bx {

bool CalendarSection::operator==(const CalendarSection &other) const
{
    return id == other.id && name == other.name && color == other.color && calendarType == other.calendarType
           && ownerId == other.ownerId && ownership == other.ownership && visible == other.visible
           && canEdit == other.canEdit;
}

AttendeeStatus attendeeStatusFromCode(const QString &code)
{
    const auto upper = code.trimmed().toUpper();
    if (upper == QLatin1String("Y"))
        return AttendeeStatus::Accepted;
    if (upper == QLatin1String("N"))
        return AttendeeStatus::Declined;
    if (upper == QLatin1String("Q"))
        return AttendeeStatus::Pending;
    if (upper == QLatin1String("H"))
        return AttendeeStatus::Host;
    return AttendeeStatus::Unknown;
}

QString attendeeStatusCode(AttendeeStatus status)
{
    switch (status) {
    case AttendeeStatus::Accepted: return QStringLiteral("Y");
    case AttendeeStatus::Declined: return QStringLiteral("N");
    case AttendeeStatus::Pending: return QStringLiteral("Q");
    case AttendeeStatus::Host: return QStringLiteral("H");
    case AttendeeStatus::Unknown: break;
    }
    return {};
}

bool CalendarAttendee::operator==(const CalendarAttendee &other) const
{
    return userId == other.userId && name == other.name && status == other.status;
}

namespace {

const char *const kWeekdayCodes[] = {"MO", "TU", "WE", "TH", "FR", "SA", "SU"};

} // namespace

std::optional<WeekdayOccurrence> weekdayOccurrenceFromCode(const QString &code)
{
    const auto text = code.trimmed().toUpper();
    if (text.size() < 2)
        return std::nullopt;
    const auto dayCode = text.right(2);
    int day = 0;
    while (day < 7 && dayCode != QLatin1String(kWeekdayCodes[day]))
        ++day;
    if (day == 7)
        return std::nullopt;
    const auto prefix = text.left(text.size() - 2);
    int ordinal = 0;
    if (!prefix.isEmpty()) {
        bool ok = false;
        ordinal = prefix.toInt(&ok);
        if (!ok || ordinal == 0)
            return std::nullopt;
    }
    return WeekdayOccurrence{static_cast<Qt::DayOfWeek>(day + 1), ordinal};
}

QString weekdayOccurrenceCode(const WeekdayOccurrence &occurrence)
{
    const QString day = QLatin1String(kWeekdayCodes[int(occurrence.day) - 1]);
    return occurrence.ordinal == 0 ? day : QString::number(occurrence.ordinal) + day;
}

bool RecurrenceRule::operator==(const RecurrenceRule &other) const
{
    return frequency == other.frequency && interval == other.interval && byDay == other.byDay
           && byMonthDay == other.byMonthDay && byMonth == other.byMonth && count == other.count
           && until == other.until;
}

bool MeetingOptions::operator==(const MeetingOptions &other) const
{
    return notify == other.notify && open == other.open && hideGuests == other.hideGuests
           && allowInvite == other.allowInvite && reinvite == other.reinvite;
}

bool CalendarReminder::operator==(const CalendarReminder &other) const
{
    return kind == other.kind && count == other.count && time == other.time && moment == other.moment;
}

bool CalendarAttachment::operator==(const CalendarAttachment &other) const
{
    return id == other.id && name == other.name && url == other.url;
}

QString CalendarEvent::seriesId() const
{
    return parentId.isEmpty() ? id : parentId;
}

QString CalendarEvent::instanceKey() const
{
    return allDay ? calendarInstanceKey(seriesId(), start.date()) : calendarInstanceKey(seriesId(), start);
}

QString CalendarEvent::identityKey() const
{
    if (!recurrence.isRecurring())
        return seriesId();
    const auto original = originalStart.isValid() ? originalStart : start;
    return allDay ? calendarInstanceKey(seriesId(), original.date()) : calendarInstanceKey(seriesId(), original);
}

QDate CalendarEvent::lastDay() const
{
    if (allDay || end <= start)
        return allDay ? end.date() : start.date();
    // A timed event ending exactly at midnight stops before that day.
    const auto last = end.addSecs(-1);
    return last.date();
}

bool CalendarEvent::operator==(const CalendarEvent &other) const
{
    return id == other.id && parentId == other.parentId && sectionId == other.sectionId && name == other.name
           && start == other.start && end == other.end && originalStart == other.originalStart && recurrenceId == other.recurrenceId && allDay == other.allDay && timeZone == other.timeZone
           && endTimeZone == other.endTimeZone && recurrence == other.recurrence
           && occurrenceIndex == other.occurrenceIndex
           && excludedDates == other.excludedDates && location == other.location && locationId == other.locationId
           && description == other.description && color == other.color && accessibility == other.accessibility
           && isMeeting == other.isMeeting && organizerId == other.organizerId && meeting == other.meeting
           && attendeeCodes == other.attendeeCodes
           && attendees == other.attendees && myStatus == other.myStatus && reminders == other.reminders
           && importance == other.importance && isPrivate == other.isPrivate && videoCallUrl == other.videoCallUrl
           && chatId == other.chatId && attachments == other.attachments && canEdit == other.canEdit;
}

QString roomLocationId(const QString &roomCalendarId)
{
    return QStringLiteral("calendar_") + roomCalendarId;
}

QString calendarInstanceKey(const QString &seriesId, const QDateTime &occurrenceStart)
{
    // UTC seconds: the same moment written in any zone gives the same key.
    return seriesId + QLatin1Char('@') + QString::number(occurrenceStart.toSecsSinceEpoch());
}

QString calendarInstanceKey(const QString &seriesId, const QDate &allDayStart)
{
    return seriesId + QLatin1Char('@') + allDayStart.toString(Qt::ISODate);
}

QDateTime CalendarRange::startMoment() const
{
    return zone.isValid() ? from.startOfDay(zone) : from.startOfDay();
}

QDateTime CalendarRange::endMoment() const
{
    return zone.isValid() ? to.startOfDay(zone) : to.startOfDay();
}

bool CalendarRange::operator==(const CalendarRange &other) const
{
    return from == other.from && to == other.to && zone == other.zone;
}

bool CalendarRange::overlaps(const CalendarEvent &event) const
{
    if (!isValid())
        return false;
    if (event.allDay)
        return event.start.date() < to && event.lastDay() >= from;
    const QDateTime rangeStart = startMoment();
    const QDateTime rangeEnd = endMoment();
    if (event.start >= rangeEnd)
        return false;
    return event.end > rangeStart || event.start >= rangeStart;
}

bool seriesHasExceptions(const CalendarEvent &occurrence, const QVector<CalendarEvent> &loaded)
{
    if (!occurrence.recurrence.isRecurring())
        return false;
    if (!occurrence.excludedDates.isEmpty())
        return true;
    const auto series = occurrence.seriesId();
    for (const auto &event : loaded) {
        if (!event.recurrenceId.isEmpty() && (event.recurrenceId == series || event.recurrenceId == occurrence.id))
            return true;
        if (event.seriesId() == series && !event.excludedDates.isEmpty())
            return true;
    }
    return false;
}

} // namespace bx
