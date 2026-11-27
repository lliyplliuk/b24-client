#include "ui/universal/month_grid_layout.h"

#include <algorithm>

namespace bx::ui::monthgrid {

namespace {

constexpr int kWeek = 7;

struct Placed {
    int item = -1;
    int lane = 0; // row the item takes in the cell, before «ещё» cuts it
    bool span = false;
};

} // namespace

MonthLayout layoutMonth(const QVector<TimeGridItem> &items, const QVector<QDate> &days, const QTimeZone &zone,
                        int rows)
{
    MonthLayout layout;
    layout.more = QVector<int>(days.size(), 0);
    for (int week = 0; week + kWeek <= days.size(); week += kWeek) {
        const auto weekDays = days.mid(week, kWeek);
        const auto spans = timegrid::layoutAllDay(items, weekDays, zone);
        const auto segments = timegrid::layoutTimed(items, weekDays, zone);
        // The line each day's items take: bars keep their lane, timed items fill the free lines.
        QVector<QVector<Placed>> placed(kWeek);
        QVector<int> limit(kWeek, rows);
        for (int day = 0; day < kWeek; ++day) {
            QVector<bool> taken;
            for (const auto &span : spans) {
                if (day < span.firstDay || day > span.lastDay)
                    continue;
                if (taken.size() <= span.lane)
                    taken.resize(span.lane + 1, false);
                taken[span.lane] = true;
                placed[day].append({span.item, span.lane, true});
            }
            QVector<const timegrid::TimedSegment *> timed;
            for (const auto &segment : segments)
                if (segment.day == day)
                    timed.append(&segment);
            std::stable_sort(timed.begin(), timed.end(), [](const auto *a, const auto *b) {
                return a->startMinute < b->startMinute;
            });
            int line = 0;
            for (const auto *segment : timed) {
                while (line < taken.size() && taken.at(line))
                    ++line;
                placed[day].append({segment->item, line++, false});
            }
            int deepest = -1;
            for (const auto &entry : std::as_const(placed[day]))
                deepest = std::max(deepest, entry.lane);
            if (deepest >= rows)
                limit[day] = std::max(0, rows - 1); // the last line is «ещё N»
            int hidden = 0;
            for (const auto &entry : std::as_const(placed[day]))
                hidden += entry.lane >= limit[day] ? 1 : 0;
            layout.more[week + day] = hidden;
        }
        // Bars: one piece per run of days where their lane is drawn.
        for (const auto &span : spans) {
            int day = span.firstDay;
            while (day <= span.lastDay) {
                if (span.lane >= limit[day]) {
                    ++day;
                    continue;
                }
                const int first = day;
                while (day + 1 <= span.lastDay && span.lane < limit[day + 1])
                    ++day;
                MonthEntry entry;
                entry.item = span.item;
                entry.firstDay = week + first;
                entry.lastDay = week + day;
                entry.row = span.lane;
                entry.span = true;
                entry.continuesBefore = first > span.firstDay || span.continuesBefore;
                entry.continuesAfter = day < span.lastDay || span.continuesAfter;
                layout.entries.append(entry);
                ++day;
            }
        }
        for (int day = 0; day < kWeek; ++day) {
            for (const auto &entry : std::as_const(placed[day])) {
                if (entry.lane >= limit[day] || entry.span)
                    continue;
                MonthEntry line;
                line.item = entry.item;
                line.firstDay = line.lastDay = week + day;
                line.row = entry.lane;
                layout.entries.append(line);
            }
        }
    }
    return layout;
}

QVector<MonthStop> monthStops(const MonthLayout &layout)
{
    QVector<MonthStop> stops;
    for (const auto &entry : layout.entries)
        for (int day = entry.firstDay; day <= entry.lastDay; ++day)
            stops.append({entry.item, day, entry.row});
    for (int day = 0; day < layout.more.size(); ++day)
        if (layout.more.at(day) > 0)
            stops.append({-1, day, 1 << 20});
    std::stable_sort(stops.begin(), stops.end(), [](const MonthStop &a, const MonthStop &b) {
        return a.day != b.day ? a.day < b.day : a.row < b.row;
    });
    return stops;
}

int moveMonthStop(const QVector<MonthStop> &stops, int from, timegrid::NavMove move)
{
    using timegrid::NavMove;
    if (from < 0 || from >= stops.size())
        return stops.isEmpty() ? -1 : 0;
    const auto &current = stops.at(from);
    const auto firstOf = [&](int day) {
        for (int i = 0; i < stops.size(); ++i)
            if (stops.at(i).day == day)
                return i;
        return -1;
    };
    const auto lastOf = [&](int day) {
        for (int i = int(stops.size()) - 1; i >= 0; --i)
            if (stops.at(i).day == day)
                return i;
        return -1;
    };
    if (move == NavMove::Up || move == NavMove::Down) {
        const int step = move == NavMove::Down ? 1 : -1;
        const int next = from + step;
        if (next >= 0 && next < stops.size() && stops.at(next).day == current.day)
            return next;
        const int lastDay = stops.last().day;
        for (int day = current.day + step * kWeek; day >= 0 && day <= lastDay; day += step * kWeek) {
            const int found = step > 0 ? firstOf(day) : lastOf(day);
            if (found >= 0)
                return found;
        }
        return -1;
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
    int best = -1;
    for (int i = 0; i < stops.size(); ++i) {
        if (stops.at(i).day != day)
            continue;
        if (current.item >= 0 && stops.at(i).item == current.item)
            return i;
        if (best < 0 || std::abs(stops.at(i).row - current.row) < std::abs(stops.at(best).row - current.row))
            best = i;
    }
    return best;
}

} // namespace bx::ui::monthgrid
