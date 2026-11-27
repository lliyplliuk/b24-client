#pragma once

#include "ui/universal/time_grid_layout.h"

#include <QDateTime>
#include <QLocale>
#include <QString>
#include <QVector>

namespace bx::ui::timegrid {

// Geometry shared by the header strip and the hour canvas, so their columns line up.
constexpr int kGutterWidth = 58;
constexpr int kHourHeight = 48;
constexpr int kDayHeaderHeight = 34;
constexpr int kLaneHeight = 22;
constexpr int kItemGap = 2;

// What the TimeGrid shows; the header and the canvas paint from the same copy.
struct State {
    QVector<QDate> days;
    QTimeZone zone;
    QVector<TimeGridItem> items;
    QVector<TimedSegment> segments;
    QVector<AllDaySpan> spans;
    QDateTime now;
    QString timeFormat = QStringLiteral("HH:mm");
    QLocale names;
    int current = -1;     // keyboard stop (index into navigationStops) while the grid has focus
    bool focused = false;
    QVector<NavStop> stops;

    int currentItem() const { return current >= 0 && current < stops.size() ? stops.at(current).item : -1; }

    double dayWidth(int width) const
    {
        return days.isEmpty() ? 0 : double(width - kGutterWidth) / days.size();
    }
};

} // namespace bx::ui::timegrid
