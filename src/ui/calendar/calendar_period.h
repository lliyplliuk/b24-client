#pragma once

#include "core/calendar/calendar_models.h"
#include "ui/calendar/calendar_culture.h"

#include <QVector>

namespace bx::ui {

enum class CalendarViewMode { Day, Week };

// The days a calendar view shows: a mode and any date inside the period.
class CalendarPeriod {
public:
    CalendarPeriod() = default;
    CalendarPeriod(CalendarViewMode mode, const QDate &anchor, const CalendarCulture &culture);

    CalendarViewMode mode() const { return m_mode; }
    QDate anchor() const { return m_anchor; }
    QDate first() const;
    QVector<QDate> days() const;
    CalendarRange range() const;
    bool contains(const QDate &date) const;

    CalendarPeriod next() const;
    CalendarPeriod previous() const;
    CalendarPeriod withMode(CalendarViewMode mode) const;
    CalendarPeriod at(const QDate &date) const;

    // «четверг, 26 ноября 2026», «23 – 29 ноября 2026», «30 ноября – 6 декабря 2026».
    QString title() const;

    bool operator==(const CalendarPeriod &other) const;

private:
    CalendarViewMode m_mode = CalendarViewMode::Week;
    QDate m_anchor;
    CalendarCulture m_culture;
};

} // namespace bx::ui
