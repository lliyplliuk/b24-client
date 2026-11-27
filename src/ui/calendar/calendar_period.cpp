#include "ui/calendar/calendar_period.h"

namespace bx::ui {

CalendarPeriod::CalendarPeriod(CalendarViewMode mode, const QDate &anchor, const CalendarCulture &culture)
    : m_mode(mode), m_anchor(anchor), m_culture(culture)
{
}

QDate CalendarPeriod::first() const
{
    if (m_mode == CalendarViewMode::Day || !m_anchor.isValid())
        return m_anchor;
    const int back = (m_anchor.dayOfWeek() - int(m_culture.firstDayOfWeek) + 7) % 7;
    return m_anchor.addDays(-back);
}

QVector<QDate> CalendarPeriod::days() const
{
    QVector<QDate> result;
    const auto start = first();
    if (!start.isValid())
        return result;
    const int count = m_mode == CalendarViewMode::Day ? 1 : 7;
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
    return at(m_anchor.addDays(m_mode == CalendarViewMode::Day ? 1 : 7));
}

CalendarPeriod CalendarPeriod::previous() const
{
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

QString CalendarPeriod::title() const
{
    const auto &names = m_culture.names;
    if (m_mode == CalendarViewMode::Day)
        return names.toString(m_anchor, QStringLiteral("dddd, d MMMM yyyy"));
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
