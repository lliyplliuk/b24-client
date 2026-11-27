#pragma once

#include <QColor>
#include <QDate>
#include <QDateTime>
#include <QString>

namespace bx::ui {

// One block a TimeGrid shows: a calendar event, a booking… The grid knows nothing of the domain;
// the owner of the grid turns its records into items and maps the key back on a click.
struct TimeGridItem {
    QString key;     // reported by TimeGrid::itemActivated
    QString title;
    QString detail;  // second line: place, resource…
    QString description; // for screen readers after the date and time: calendar, my answer…
    bool allDay = false;
    QDateTime start; // timed: the first moment
    QDateTime end;   // timed: exclusive
    QDate firstDay;  // all-day: the first day
    QDate lastDay;   // all-day: the last day, inclusive
    QColor color;
    bool tentative = false; // not confirmed yet (an unanswered invitation): drawn hollow
    // The owner may change its time: TimeGrid lets it be dragged to another time or day and its end be
    // dragged, MonthGrid lets it be dragged to another day.
    bool movable = false;
};

} // namespace bx::ui
