#include "ui/calendar/calendar_period.h"

#include <utility>

namespace bx::ui {

namespace {

bool byMonth(CalendarViewMode mode)
{
    return mode == CalendarViewMode::Month || mode == CalendarViewMode::List;
}

const std::pair<CalendarViewMode, QLatin1String> kModeNames[] = {
    {CalendarViewMode::Day, QLatin1String("day")},
    {CalendarViewMode::Week, QLatin1String("week")},
    {CalendarViewMode::Month, QLatin1String("month")},
    {CalendarViewMode::List, QLatin1String("list")},
};

} // namespace

QString calendarViewModeName(CalendarViewMode mode)
{
    for (const auto &[candidate, name] : kModeNames)
        if (candidate == mode)
            return name;
    return {};
}

std::optional<CalendarViewMode> calendarViewMode(const QString &name)
{
    for (const auto &[mode, candidate] : kModeNames)
        if (candidate == name)
            return mode;
    return std::nullopt;
}

CalendarPeriod::CalendarPeriod(CalendarViewMode mode, const QDate &anchor, const CalendarCulture &culture)
    : m_mode(mode), m_anchor(anchor), m_culture(culture)
{
}

QDate CalendarPeriod::monthStart() const
{
    return m_anchor.isValid() ? QDate(m_anchor.year(), m_anchor.month(), 1) : QDate();
}

QDate CalendarPeriod::first() const
{
    if (m_mode == CalendarViewMode::Day || !m_anchor.isValid())
        return m_anchor;
    const QDate day = byMonth(m_mode) ? monthStart() : m_anchor;
    const int back = (day.dayOfWeek() - int(m_culture.firstDayOfWeek) + 7) % 7;
    return day.addDays(-back);
}

QVector<QDate> CalendarPeriod::days() const
{
    QVector<QDate> result;
    const auto start = first();
    if (!start.isValid())
        return result;
    int count = m_mode == CalendarViewMode::Day ? 1 : 7;
    if (byMonth(m_mode)) {
        const QDate last = monthStart().addMonths(1).addDays(-1);
        count = int((start.daysTo(last) / 7 + 1) * 7);
    }
    for (int i = 0; i < count; ++i)
        result.append(start.addDays(i));
    return result;
}

CalendarRange CalendarPeriod::range() const
{
    const auto shown = days();
    if (shown.isEmpty())
        return {};
    return {shown.first(), shown.last().addDays(1), m_culture.zone};
}

bool CalendarPeriod::contains(const QDate &date) const
{
    const auto shown = range();
    return shown.isValid() && date >= shown.from && date < shown.to;
}

CalendarPeriod CalendarPeriod::next() const
{
    if (byMonth(m_mode))
        return at(m_anchor.addMonths(1)); // the same day of the month (clamped), for the day and week views
    return at(m_anchor.addDays(m_mode == CalendarViewMode::Day ? 1 : 7));
}

CalendarPeriod CalendarPeriod::previous() const
{
    if (byMonth(m_mode))
        return at(m_anchor.addMonths(-1));
    return at(m_anchor.addDays(m_mode == CalendarViewMode::Day ? -1 : -7));
}

CalendarPeriod CalendarPeriod::withMode(CalendarViewMode mode) const
{
    return {mode, m_anchor, m_culture};
}

CalendarPeriod CalendarPeriod::at(const QDate &date) const
{
    return {m_mode, date, m_culture};
}

CalendarPeriod CalendarPeriod::withCulture(const CalendarCulture &culture) const
{
    return {m_mode, m_anchor, culture};
}

QString CalendarPeriod::title() const
{
    const auto &names = m_culture.names;
    if (m_mode == CalendarViewMode::Day)
        return names.toString(m_anchor, QStringLiteral("dddd, d MMMM yyyy"));
    if (byMonth(m_mode) && m_anchor.isValid())
        return names.standaloneMonthName(m_anchor.month()) + QLatin1Char(' ') + QString::number(m_anchor.year());
    const auto shown = days();
    if (shown.isEmpty())
        return {};
    const QDate from = shown.first(), to = shown.last();
    const auto dash = QStringLiteral(" – ");
    if (from.year() != to.year())
        return names.toString(from, QStringLiteral("d MMMM yyyy")) + dash + names.toString(to, QStringLiteral("d MMMM yyyy"));
    if (from.month() != to.month())
        return names.toString(from, QStringLiteral("d MMMM")) + dash + names.toString(to, QStringLiteral("d MMMM yyyy"));
    return QString::number(from.day()) + dash + names.toString(to, QStringLiteral("d MMMM yyyy"));
}

bool CalendarPeriod::operator==(const CalendarPeriod &other) const
{
    return m_mode == other.m_mode && m_anchor == other.m_anchor
           && m_culture.firstDayOfWeek == other.m_culture.firstDayOfWeek;
}

} // namespace bx::ui
