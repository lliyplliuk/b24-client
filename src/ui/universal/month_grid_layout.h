#pragma once

#include "ui/universal/time_grid_layout.h"

#include <QVector>

// Pure placement of items in a month grid: rows of seven days; in each day cell, under the day
// number, the bars of all-day and day-long items first (their lanes from the TimeGrid strip layout,
// one row of the grid per week), then the timed items of the day by start. No widgets.
namespace bx::ui::monthgrid {

// One drawn piece: a bar over consecutive days of one week, or a timed item on one day.
struct MonthEntry {
    int item = -1;     // index into the items
    int firstDay = 0;  // index into the days
    int lastDay = 0;   // inclusive, in the same week as firstDay
    int row = 0;       // line of the cell under the day number
    bool span = false; // a bar (all-day or day-long); otherwise a timed line
    bool continuesBefore = false;
    bool continuesAfter = false;
};

struct MonthLayout {
    QVector<MonthEntry> entries; // what is drawn
    QVector<int> more;           // per day: how many of its items «ещё N» stands for; 0 — all drawn
};

// days: whole weeks (a multiple of seven). rows: lines a cell has room for. When a day has more
// items than lines, its last line is «ещё N» and the items from that line on are not drawn.
MonthLayout layoutMonth(const QVector<TimeGridItem> &items, const QVector<QDate> &days, const QTimeZone &zone,
                        int rows);

// A place the keyboard can stop at: an item on one day, or a day's «ещё N» (item -1).
struct MonthStop {
    int item = -1;
    int day = 0;
    int row = 0;

    bool operator==(const MonthStop &other) const { return item == other.item && day == other.day; }
};

// Stops by day, then line; «ещё N» last in its day.
QVector<MonthStop> monthStops(const MonthLayout &layout);
// Up/Down: the next line of the day, past its edge the nearest week above or below on the same
// weekday; Left/Right: the nearest day with stops, the line closest in height. -1 — nowhere to go.
int moveMonthStop(const QVector<MonthStop> &stops, int from, timegrid::NavMove move);

} // namespace bx::ui::monthgrid
