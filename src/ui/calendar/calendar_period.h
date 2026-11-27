#pragma once

#include "core/calendar/calendar_models.h"
#include "ui/calendar/calendar_culture.h"

#include <QMetaType>
#include <QVector>

#include <optional>

namespace bx::ui {

enum class CalendarViewMode { Day, Week, Month, List };

// "day", "week", "month", "list": how a view is saved; an unknown name gives nothing.
QString calendarViewModeName(CalendarViewMode mode);
std::optional<CalendarViewMode> calendarViewMode(const QString &name);

// The days a calendar view shows: a mode and any date inside the period. A month shows the whole
// weeks (from the culture's first day) that hold its days, 4 to 6 rows; the list reads the same range
// as the month, its first portion, and moves by months too.
class CalendarPeriod {
public:
    CalendarPeriod() = default;
    CalendarPeriod(CalendarViewMode mode, const QDate &anchor, const CalendarCulture &culture);

    CalendarViewMode mode() const { return m_mode; }
    QDate anchor() const { return m_anchor; }
    QDate first() const;
    // The first day of the anchor's month: the month a month or list view is about.
    QDate monthStart() const;
    QVector<QDate> days() const;
    CalendarRange range() const;
    bool contains(const QDate &date) const;

    CalendarPeriod next() const;
    CalendarPeriod previous() const;
    CalendarPeriod withMode(CalendarViewMode mode) const;
    CalendarPeriod at(const QDate &date) const;
    CalendarPeriod withCulture(const CalendarCulture &culture) const; // the same mode and anchor, another first day

    // «четверг, 26 ноября 2026», «23 – 29 ноября 2026», «30 ноября – 6 декабря 2026», «ноябрь 2026».
    QString title() const;

    bool operator==(const CalendarPeriod &other) const;

private:
    CalendarViewMode m_mode = CalendarViewMode::Week;
    QDate m_anchor;
    CalendarCulture m_culture;
};

} // namespace bx::ui

Q_DECLARE_METATYPE(bx::ui::CalendarViewMode)
