#include "ui/universal/time_grid_layout.h"

#include <algorithm>

namespace bx::ui::timegrid {

namespace {

QDateTime dayStart(const QDate &day, const QTimeZone &zone)
{
    return zone.isValid() ? day.startOfDay(zone) : day.startOfDay();
}

QDate dateIn(const QDateTime &moment, const QTimeZone &zone)
{
    return zone.isValid() ? moment.toTimeZone(zone).date() : moment.toLocalTime().date();
}

// Columns for one day's segments: overlapping segments form a group; inside a group each takes
// the first column whose previous segment has ended, and the group's width is its column count.
void assignColumns(QVector<TimedSegment> &segments, const QVector<int> &dayOrder)
{
    int groupBegin = 0;
    int groupEnd = 0; // last minute reached by the current group
    QVector<int> columnEnds;
    auto closeGroup = [&](int end) {
        for (int i = groupBegin; i < end; ++i)
            segments[dayOrder.at(i)].columns = int(columnEnds.size());
    };
    for (int i = 0; i < dayOrder.size(); ++i) {
        auto &segment = segments[dayOrder.at(i)];
        const int visibleEnd = std::max(segment.endMinute, segment.startMinute + kShortestMinutes);
        if (i > groupBegin && segment.startMinute >= groupEnd) {
            closeGroup(i);
            groupBegin = i;
            columnEnds.clear();
        }
        int column = 0;
        while (column < columnEnds.size() && columnEnds.at(column) > segment.startMinute)
            ++column;
        if (column == columnEnds.size())
            columnEnds.append(visibleEnd);
        else
            columnEnds[column] = visibleEnd;
        segment.column = column;
        groupEnd = i == groupBegin ? visibleEnd : std::max(groupEnd, visibleEnd);
    }
    closeGroup(int(dayOrder.size()));
}

} // namespace

int wallMinute(const QDateTime &moment, const QTimeZone &zone)
{
    const QTime time = (zone.isValid() ? moment.toTimeZone(zone) : moment.toLocalTime()).time();
    return time.hour() * 60 + time.minute();
}

bool TimedSegment::operator==(const TimedSegment &other) const
{
    return item == other.item && day == other.day && startMinute == other.startMinute
           && endMinute == other.endMinute && column == other.column && columns == other.columns
           && continuesBefore == other.continuesBefore && continuesAfter == other.continuesAfter;
}

bool AllDaySpan::operator==(const AllDaySpan &other) const
{
    return item == other.item && firstDay == other.firstDay && lastDay == other.lastDay && lane == other.lane
           && continuesBefore == other.continuesBefore && continuesAfter == other.continuesAfter;
}

bool belongsToAllDayStrip(const TimeGridItem &item)
{
    return item.allDay || item.start.secsTo(item.end) >= qint64(kMinutesPerDay) * 60;
}

QVector<TimedSegment> layoutTimed(const QVector<TimeGridItem> &items, const QVector<QDate> &days,
                                  const QTimeZone &zone)
{
    QVector<TimedSegment> segments;
    for (int index = 0; index < items.size(); ++index) {
        const auto &item = items.at(index);
        if (belongsToAllDayStrip(item) || !item.start.isValid())
            continue;
        const auto end = item.end > item.start ? item.end : item.start;
        for (int day = 0; day < days.size(); ++day) {
            const auto from = dayStart(days.at(day), zone);
            const auto to = dayStart(days.at(day).addDays(1), zone);
            const bool zeroLength = end == item.start;
            if (item.start >= to || (zeroLength ? item.start < from : end <= from))
                continue;
            TimedSegment segment;
            segment.item = index;
            segment.day = day;
            segment.continuesBefore = item.start < from;
            segment.continuesAfter = end > to;
            segment.startMinute = segment.continuesBefore ? 0 : wallMinute(item.start, zone);
            segment.endMinute = end >= to ? kMinutesPerDay : wallMinute(end, zone);
            if (segment.endMinute <= segment.startMinute && end > item.start) {
                // Inside the repeated hour of a clocks-back day the wall end is not after the wall
                // start: keep the real length from the wall start instead.
                const qint64 elapsed = std::max(item.start, from).secsTo(end) / 60;
                segment.endMinute = int(std::min<qint64>(segment.startMinute + elapsed, kMinutesPerDay));
            }
            if (zeroLength)
                segment.endMinute = std::min(segment.startMinute + kShortestMinutes, kMinutesPerDay);
            segments.append(segment);
        }
    }
    for (int day = 0; day < days.size(); ++day) {
        QVector<int> order;
        for (int i = 0; i < segments.size(); ++i)
            if (segments.at(i).day == day)
                order.append(i);
        // Earlier first; of equal starts, the longer one first, so it keeps the leftmost column.
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
            const auto &left = segments.at(a), &right = segments.at(b);
            if (left.startMinute != right.startMinute)
                return left.startMinute < right.startMinute;
            return left.endMinute > right.endMinute;
        });
        assignColumns(segments, order);
    }
    return segments;
}

QVector<AllDaySpan> layoutAllDay(const QVector<TimeGridItem> &items, const QVector<QDate> &days,
                                 const QTimeZone &zone)
{
    QVector<AllDaySpan> spans;
    if (days.isEmpty())
        return spans;
    const QDate firstVisible = days.first();
    const QDate lastVisible = days.last();
    for (int index = 0; index < items.size(); ++index) {
        const auto &item = items.at(index);
        if (!belongsToAllDayStrip(item))
            continue;
        QDate first = item.firstDay;
        QDate last = item.lastDay;
        if (!item.allDay) {
            first = dateIn(item.start, zone);
            last = dateIn(item.end.addSecs(-1), zone);
        }
        if (!first.isValid())
            continue;
        if (!last.isValid() || last < first)
            last = first;
        if (last < firstVisible || first > lastVisible)
            continue;
        AllDaySpan span;
        span.item = index;
        span.continuesBefore = first < firstVisible;
        span.continuesAfter = last > lastVisible;
        span.firstDay = int(firstVisible.daysTo(std::max(first, firstVisible)));
        span.lastDay = int(firstVisible.daysTo(std::min(last, lastVisible)));
        spans.append(span);
    }
    // By first day, the longer span first of equal starts; each takes the lowest lane free on all its days.
    std::stable_sort(spans.begin(), spans.end(), [](const AllDaySpan &a, const AllDaySpan &b) {
        if (a.firstDay != b.firstDay)
            return a.firstDay < b.firstDay;
        return a.lastDay - a.firstDay > b.lastDay - b.firstDay;
    });
    QVector<QVector<bool>> taken; // [lane][day]
    for (auto &span : spans) {
        int lane = 0;
        for (;; ++lane) {
            if (lane == taken.size())
                taken.append(QVector<bool>(days.size(), false));
            bool free = true;
            for (int day = span.firstDay; day <= span.lastDay && free; ++day)
                free = !taken.at(lane).at(day);
            if (free)
                break;
        }
        for (int day = span.firstDay; day <= span.lastDay; ++day)
            taken[lane][day] = true;
        span.lane = lane;
    }
    return spans;
}

QVector<NavStop> navigationStops(const QVector<TimedSegment> &segments, const QVector<AllDaySpan> &spans)
{
    QVector<NavStop> stops;
    for (const auto &span : spans)
        for (int day = span.firstDay; day <= span.lastDay; ++day)
            stops.append({span.item, day, span.lane - 10000});
    for (const auto &segment : segments)
        stops.append({segment.item, segment.day, segment.startMinute * 16 + segment.column});
    std::stable_sort(stops.begin(), stops.end(), [](const NavStop &a, const NavStop &b) {
        return a.day != b.day ? a.day < b.day : a.order < b.order;
    });
    return stops;
}

int moveStop(const QVector<NavStop> &stops, int from, NavMove move)
{
    if (from < 0 || from >= stops.size())
        return stops.isEmpty() ? -1 : 0;
    const auto &current = stops.at(from);
    if (move == NavMove::Up || move == NavMove::Down) {
        const int next = from + (move == NavMove::Down ? 1 : -1);
        return next >= 0 && next < stops.size() && stops.at(next).day == current.day ? next : -1;
    }
    const int step = move == NavMove::Right ? 1 : -1;
    int day = -1;
    for (int i = from + step; i >= 0 && i < stops.size(); i += step) {
        if (stops.at(i).day != current.day) {
            day = stops.at(i).day;
            break;
        }
    }
    if (day < 0)
        return -1;
    // On the new day: the same item when it spans there, otherwise the stop closest in height.
    int best = -1;
    for (int i = 0; i < stops.size(); ++i) {
        if (stops.at(i).day != day)
            continue;
        if (stops.at(i).item == current.item)
            return i;
        if (best < 0 || std::abs(stops.at(i).order - current.order) < std::abs(stops.at(best).order - current.order))
            best = i;
    }
    return best;
}

int laneCount(const QVector<AllDaySpan> &spans)
{
    int lanes = 0;
    for (const auto &span : spans)
        lanes = std::max(lanes, span.lane + 1);
    return lanes;
}

} // namespace bx::ui::timegrid
