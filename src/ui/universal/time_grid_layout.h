#pragma once

#include "ui/universal/time_grid_item.h"

#include <QTimeZone>
#include <QVector>

// Pure placement of TimeGrid items: which day column, which minutes, which side-by-side column for
// overlapping items, which lane of the all-day strip. No widgets, so it is tested on its own.
namespace bx::ui::timegrid {

constexpr int kMinutesPerDay = 24 * 60;
// A very short item is drawn this tall, so it takes this much room when overlaps are resolved: two
// items that do not overlap in time but would overlap on screen (a 5-minute item at 9:00 and one at
// 9:05) are put side by side instead of drawn over each other. Deliberate: what is laid out is the
// picture, not the time.
constexpr int kShortestMinutes = 15;

// Minutes are wall-clock minutes of the viewer's zone (what the hour scale shows), not time elapsed
// since midnight. On a 23-hour day (clocks forward) 02:00–03:00 does not exist and is an empty band;
// on a 25-hour day (clocks back) 02:00–03:00 happens twice and both passes are drawn in the same
// band: an item there keeps its real length from its wall start, so nothing is lost or squeezed to
// nothing, at the cost of items of the two passes overlapping (they are then put side by side).
int wallMinute(const QDateTime &moment, const QTimeZone &zone);

// A timed item inside one day column. An item crossing midnight gives one segment per day.
struct TimedSegment {
    int item = -1;         // index into the items
    int day = -1;          // index into the days
    int startMinute = 0;   // wall-clock minute of the day, 0…kMinutesPerDay
    int endMinute = 0;
    int column = 0;        // side-by-side position among overlapping segments
    int columns = 1;       // how many side-by-side positions the overlap group needs
    bool continuesBefore = false;
    bool continuesAfter = false;

    bool operator==(const TimedSegment &other) const;
};

// An item of the all-day strip, clipped to the visible days.
struct AllDaySpan {
    int item = -1;
    int firstDay = 0;      // index into the days
    int lastDay = 0;       // inclusive
    int lane = 0;          // row of the strip
    bool continuesBefore = false;
    bool continuesAfter = false;

    bool operator==(const AllDaySpan &other) const;
};

// The strip takes all-day items and timed items lasting a whole day or longer (24 hours and up);
// the hour grid takes the rest.
bool belongsToAllDayStrip(const TimeGridItem &item);

// Segments of the hour grid for consecutive days in zone (invalid — the system local time).
// Overlapping segments of a day share its width: each gets a column of the group's columns.
QVector<TimedSegment> layoutTimed(const QVector<TimeGridItem> &items, const QVector<QDate> &days,
                                  const QTimeZone &zone);

// Spans of the all-day strip; a span takes the lowest lane free on all of its days.
QVector<AllDaySpan> layoutAllDay(const QVector<TimeGridItem> &items, const QVector<QDate> &days,
                                 const QTimeZone &zone);

int laneCount(const QVector<AllDaySpan> &spans);

// A place the keyboard can stop at: an item on one day. A multi-day span gives one stop per day.
struct NavStop {
    int item = -1;
    int day = 0;
    int order = 0; // top to bottom inside the day: strip lanes first, then timed segments by start

    bool operator==(const NavStop &other) const { return item == other.item && day == other.day; }
};

enum class NavMove { Left, Right, Up, Down };

// Stops ordered by day, then top to bottom.
QVector<NavStop> navigationStops(const QVector<TimedSegment> &segments, const QVector<AllDaySpan> &spans);
// The stop an arrow key leads to from `from` (an index into stops); -1 — nowhere to go.
// Left/Right: the nearest day that has stops, the stop closest in height; Up/Down: inside the day.
int moveStop(const QVector<NavStop> &stops, int from, NavMove move);

} // namespace bx::ui::timegrid
