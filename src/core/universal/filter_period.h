#pragma once

#include <QDate>
#include <QDateTime>
#include <QTimeZone>

namespace bx {

// A relative period of a date filter. It is resolved to days when the filter is built, in the
// user's zone, so «сегодня» saved yesterday means today.
enum class FilterPeriod { None, Today, ThisWeek, ThisMonth };

// What a relative period needs: today in the user's zone and the first day of the week.
struct FilterContext {
    struct Days {
        QDate first;
        QDate last;
        bool isValid() const { return first.isValid() && last.isValid(); }
    };

    QDate today{};
    QTimeZone zone{}; // invalid: the system local time
    Qt::DayOfWeek firstDay = Qt::Monday;

    // Today as seen in the zone at the moment `now`.
    static FilterContext at(const QDateTime &now, const QTimeZone &zone, Qt::DayOfWeek firstDay);

    // First and last day of the period; invalid Days for FilterPeriod::None.
    Days days(FilterPeriod period) const;
    // The first moment of a day and its last millisecond in the zone.
    QDateTime startOf(const QDate &day) const;
    QDateTime endOf(const QDate &day) const;
};

} // namespace bx
