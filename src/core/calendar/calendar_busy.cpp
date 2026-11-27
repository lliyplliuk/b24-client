#include "core/calendar/calendar_busy.h"

#include "core/calendar/calendar_refusal.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace bx {

bool BusyInterval::operator==(const BusyInterval &other) const
{
    return start == other.start && end == other.end && kind == other.kind && title == other.title;
}

bool BusyRow::operator==(const BusyRow &other) const
{
    return owner == other.owner && id == other.id && name == other.name && intervals == other.intervals;
}

bool CalendarBusyQuery::operator==(const CalendarBusyQuery &other) const
{
    return userIds == other.userIds && roomId == other.roomId && from == other.from && to == other.to
           && zone == other.zone && eventId == other.eventId;
}

bool CalendarBusy::hasWorkDay() const
{
    return workDayStart.isValid() && workDayEnd.isValid() && workDayStart < workDayEnd;
}

bool CalendarBusy::operator==(const CalendarBusy &other) const
{
    return rows == other.rows && maxPlannerUsers == other.maxPlannerUsers && limitExceeded == other.limitExceeded
           && workDayStart == other.workDayStart && workDayEnd == other.workDayEnd;
}

bool BusyBand::operator==(const BusyBand &other) const
{
    return from == other.from && to == other.to && kind == other.kind;
}

namespace {

bool overlaps(const BusyInterval &interval, const QDateTime &start, const QDateTime &end)
{
    return interval.start.isValid() && interval.end.isValid() && interval.start < end && start < interval.end;
}

bool taken(const BusyRow &row, const QDateTime &start, const QDateTime &end)
{
    return std::any_of(row.intervals.begin(), row.intervals.end(),
                       [&](const BusyInterval &interval) { return overlaps(interval, start, end); });
}

QDateTime at(const QDate &date, const QTime &time, const QTimeZone &zone)
{
    return zone.isValid() ? QDateTime(date, time, zone) : QDateTime(date, time);
}

} // namespace

QVector<BusyRow> busyConflicts(const CalendarBusy &busy, const QDateTime &start, const QDateTime &end)
{
    QVector<BusyRow> result;
    if (!start.isValid() || !end.isValid() || !(start < end))
        return result;
    std::copy_if(busy.rows.begin(), busy.rows.end(), std::back_inserter(result),
                 [&](const BusyRow &row) { return taken(row, start, end); });
    return result;
}

QString busyWarning(const CalendarBusy &busy, const QDateTime &start, const QDateTime &end)
{
    QStringList people;
    bool room = false;
    for (const auto &row : busyConflicts(busy, start, end)) {
        if (row.owner == BusyOwner::Room)
            room = true;
        else
            people.append(row.name.isEmpty() ? row.id : row.name);
    }
    QStringList lines;
    if (!people.isEmpty())
        lines.append(calendarRefusalText(QString::fromLatin1(calendar_refusal::kUserBusy), people.join(QStringLiteral(", "))));
    if (room)
        lines.append(calendarRefusalText(QString::fromLatin1(calendar_refusal::kLocationBusy)));
    return lines.join(QLatin1Char('\n'));
}

std::optional<QDateTime> firstFreeSlot(const CalendarBusy &busy, const QDateTime &from, const QDateTime &to,
                                       qint64 seconds, const QTimeZone &zone)
{
    if (!from.isValid() || !to.isValid() || seconds <= 0)
        return std::nullopt;
    QVector<BusyInterval> all;
    for (const auto &row : busy.rows)
        for (const auto &interval : row.intervals)
            if (interval.start.isValid() && interval.end.isValid() && interval.start < interval.end)
                all.append(interval);
    const bool workDay = busy.hasWorkDay();
    auto candidate = from;
    // Every turn moves the candidate forward (to the working day's start, the next day, or the end of
    // an interval in its way), so the search ends at `to`.
    while (candidate.addSecs(seconds) <= to) {
        if (workDay) {
            const auto local = zone.isValid() ? candidate.toTimeZone(zone) : candidate.toLocalTime();
            const auto day = local.date();
            const auto open = at(day, busy.workDayStart, zone);
            const auto close = at(day, busy.workDayEnd, zone);
            if (candidate < open) {
                candidate = open;
                continue;
            }
            if (candidate.addSecs(seconds) > close) {
                candidate = at(day.addDays(1), busy.workDayStart, zone);
                continue;
            }
        }
        const auto end = candidate.addSecs(seconds);
        QDateTime blocked;
        for (const auto &interval : std::as_const(all))
            if (overlaps(interval, candidate, end) && (!blocked.isValid() || blocked < interval.end))
                blocked = interval.end;
        if (!blocked.isValid())
            return candidate;
        candidate = blocked;
    }
    return std::nullopt;
}

std::optional<BusyBand> busyBand(const QDateTime &start, const QDateTime &end, const QDateTime &from,
                                 const QDateTime &to, BusyKind kind)
{
    if (!start.isValid() || !end.isValid() || !from.isValid() || !to.isValid() || !(from < to))
        return std::nullopt;
    const auto first = std::max(start, from);
    const auto last = std::min(end, to);
    if (!(first < last))
        return std::nullopt;
    const double span = double(from.msecsTo(to));
    return BusyBand{double(from.msecsTo(first)) / span, double(from.msecsTo(last)) / span, kind};
}

QVector<BusyBand> busyBands(const QVector<BusyInterval> &intervals, const QDateTime &from, const QDateTime &to)
{
    QVector<BusyBand> result;
    for (const auto &interval : intervals)
        if (const auto band = busyBand(interval.start, interval.end, from, to, interval.kind))
            result.append(*band);
    return result;
}

} // namespace bx
