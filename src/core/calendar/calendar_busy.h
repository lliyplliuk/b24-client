#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QTime>
#include <QTimeZone>
#include <QVector>

#include <optional>

namespace bx {

// How a person or a room is taken at some time (the planner, calendar-research.md §1 #10):
// Busy — an event; Tentative — an event marked «под вопросом» (ACCESSIBILITY quest); Away — an event
// marked «отсутствую» (ACCESSIBILITY absent); Absence — a vacation or a leave (isVacation).
enum class BusyKind { Busy, Tentative, Away, Absence };

struct BusyInterval {
    QDateTime start;
    QDateTime end;   // exclusive
    BusyKind kind = BusyKind::Busy;
    QString title;   // empty — the portal does not show it (a private event of a colleague)

    bool operator==(const BusyInterval &other) const;
};

enum class BusyOwner { Person, Room };

// One line of the planner: a person or a meeting room with the times they are taken.
struct BusyRow {
    BusyOwner owner = BusyOwner::Person;
    QString id;   // user id, or the room's CalendarEvent::locationId ("calendar_<id>")
    QString name; // empty — not known (the line shows the id)
    QVector<BusyInterval> intervals;

    bool operator==(const BusyRow &other) const;
};

// What the planner asks: the people and the room of the event over [from, to).
struct CalendarBusyQuery {
    QStringList userIds;
    QString roomId;  // CalendarEvent::locationId of a meeting room; empty — no room
    QDateTime from;
    QDateTime to;    // exclusive
    QString zone;    // IANA id of the viewer: the zone the portal writes the times in
    QString eventId; // the event being changed: its own time is not "busy"; empty — a new event

    bool isValid() const { return from.isValid() && to.isValid() && from < to; }
    bool operator==(const CalendarBusyQuery &other) const;
    bool operator!=(const CalendarBusyQuery &other) const { return !(*this == other); }
};

// The planner's answer.
struct CalendarBusy {
    QVector<BusyRow> rows;
    // maxPlannerUsers of the portal: how many people its planner shows at most; 0 — not known. The
    // client never sets a number of its own (owner's decision, К9).
    int maxPlannerUsers = 0;
    bool limitExceeded = false; // plannerLimitExceeded: some of the people are not shown
    // The working day of the portal (calendar.settings.get work_time_start / work_time_end) in the
    // query's zone; invalid — not known, «first free time» then looks through the whole day.
    QTime workDayStart;
    QTime workDayEnd;

    bool hasWorkDay() const;
    bool operator==(const CalendarBusy &other) const;
};

// The rows taken at some moment of [start, end). Every kind counts, «под вопросом» too: the portal's
// own warning names a tentative attendee as well.
QVector<BusyRow> busyConflicts(const CalendarBusy &busy, const QDateTime &start, const QDateTime &end);

// The warning the form shows before saving, in the words of the portal's refusals
// (calendarRefusalText): «Участник занят в это время: Имя, Имя» and «Переговорная занята в это время»,
// one per line; empty — nobody and nothing is taken.
QString busyWarning(const CalendarBusy &busy, const QDateTime &start, const QDateTime &end);

// The earliest start in [from, to) of `seconds` when every row is free, inside the working day of
// each day when busy knows it (hasWorkDay, in zone; an invalid zone — local time). nullopt — none.
std::optional<QDateTime> firstFreeSlot(const CalendarBusy &busy, const QDateTime &from, const QDateTime &to,
                                       qint64 seconds, const QTimeZone &zone);

// A piece of a planner line: fractions of the shown span [from, to), 0 at from and 1 at to.
struct BusyBand {
    double from = 0;
    double to = 0;
    BusyKind kind = BusyKind::Busy;

    bool operator==(const BusyBand &other) const;
};

// [start, end) clipped to the shown span; nullopt — outside it or empty.
std::optional<BusyBand> busyBand(const QDateTime &start, const QDateTime &end, const QDateTime &from,
                                 const QDateTime &to, BusyKind kind = BusyKind::Busy);
// The bands of a line, in the order of the intervals; intervals outside the span are left out.
QVector<BusyBand> busyBands(const QVector<BusyInterval> &intervals, const QDateTime &from, const QDateTime &to);

} // namespace bx
