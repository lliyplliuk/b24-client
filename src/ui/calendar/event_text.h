#pragma once

#include "core/calendar/calendar_models.h"

#include <QString>
#include <QTimeZone>
#include <QVector>

// Human-readable Russian text for the parts of a calendar event: the card shows it, the editor and
// the grid can reuse it. Pure functions of the model, no widgets.
namespace bx::ui::event_text {

// "каждый второй понедельник", "по будням до 31.12". reference: the event's start, to leave the year
// out of an UNTIL date that falls into the same year.
QString recurrence(const RecurrenceRule &rule, const QDate &reference,
                   const QTimeZone &local = QTimeZone::systemTimeZone());

// Times in the viewer's zone (local): "25 ноября 2026, 10:00–11:00"; the event's zone is added only
// when it differs: "25 ноября 2026, 07:00–08:00 (Europe/Moscow)". All-day: "25 ноября 2026, весь день".
// An empty or unknown event zone shows the QDateTime as it is.
QString when(const CalendarEvent &event, const QTimeZone &local = QTimeZone::systemTimeZone());

// "за 15 минут", "накануне в 18:00", "10.12.2026 09:00".
QString reminder(const CalendarReminder &reminder);

struct AttendeeGroup {
    AttendeeStatus status = AttendeeStatus::Unknown;
    QString title; // "Идут", "Не идут", "Не ответили"
    QVector<CalendarAttendee> people;
};

// Non-empty groups: идут (the organizer counts as going) / не идут / не ответили. Q is "no answer yet"
// on the portal, so Pending and Unknown share the last group.
QVector<AttendeeGroup> groupAttendees(const QVector<CalendarAttendee> &attendees);

QString importance(EventImportance importance); // empty for Normal

} // namespace bx::ui::event_text
