#include "core/universal/filter_period.h"

namespace bx {

FilterContext FilterContext::at(const QDateTime &now, const QTimeZone &zone, Qt::DayOfWeek firstDay)
{
    FilterContext context;
    context.zone = zone;
    context.firstDay = firstDay;
    context.today = (zone.isValid() ? now.toTimeZone(zone) : now.toLocalTime()).date();
    return context;
}

FilterContext::Days FilterContext::days(FilterPeriod period) const
{
    switch (period) {
    case FilterPeriod::None: break;
    case FilterPeriod::Today: return {today, today};
    case FilterPeriod::ThisWeek: {
        const int back = (today.dayOfWeek() - int(firstDay) + 7) % 7;
        const QDate first = today.addDays(-back);
        return {first, first.addDays(6)};
    }
    case FilterPeriod::ThisMonth: {
        const QDate first(today.year(), today.month(), 1);
        return {first, first.addMonths(1).addDays(-1)};
    }
    }
    return {};
}

QDateTime FilterContext::startOf(const QDate &day) const
{
    return zone.isValid() ? QDateTime(day, QTime(0, 0), zone) : QDateTime(day, QTime(0, 0));
}

QDateTime FilterContext::endOf(const QDate &day) const
{
    const QTime last(23, 59, 59, 999);
    return zone.isValid() ? QDateTime(day, last, zone) : QDateTime(day, last);
}

} // namespace bx
