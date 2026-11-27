#include "ui/universal/time_grid_item_text.h"

#include "ui/universal/time_grid_layout.h"

#include <QStringList>

namespace bx::ui::timegrid {

namespace {

QDateTime zoned(const QDateTime &moment, const QTimeZone &zone)
{
    return zone.isValid() ? moment.toTimeZone(zone) : moment.toLocalTime();
}

} // namespace

QString describeItem(const TimeGridItem &item, const QTimeZone &zone, const QLocale &names, const QString &timeFormat)
{
    const auto day = QStringLiteral("dddd, d MMMM");
    QStringList parts;
    if (item.allDay || belongsToAllDayStrip(item)) {
        const QDate first = item.allDay ? item.firstDay : item.start.date();
        const QDate last = item.allDay ? item.lastDay : item.end.date();
        parts << (last > first ? names.toString(first, day) + QStringLiteral(" – ") + names.toString(last, day)
                               : names.toString(first, day))
              << QStringLiteral("весь день");
    } else {
        const auto from = zoned(item.start, zone), to = zoned(item.end, zone);
        parts << names.toString(from.date(), day)
              << from.time().toString(timeFormat) + QStringLiteral(" – ") + to.time().toString(timeFormat);
    }
    if (!item.detail.isEmpty())
        parts << item.detail;
    if (!item.description.isEmpty())
        parts << item.description;
    return parts.join(QStringLiteral(", "));
}

QString itemTimeOn(const TimeGridItem &item, const QDate &day, const QTimeZone &zone, const QString &timeFormat)
{
    if (item.allDay || belongsToAllDayStrip(item))
        return QStringLiteral("весь день");
    const auto from = zoned(item.start, zone), to = zoned(item.end, zone);
    const bool startsHere = from.date() == day;
    const bool endsHere = to.date() == day || (to.date() == day.addDays(1) && to.time() == QTime(0, 0));
    if (startsHere && endsHere)
        return from.time().toString(timeFormat) + QStringLiteral(" – ") + to.time().toString(timeFormat);
    if (startsHere)
        return QStringLiteral("с ") + from.time().toString(timeFormat);
    if (endsHere)
        return QStringLiteral("до ") + to.time().toString(timeFormat);
    return QStringLiteral("весь день");
}

} // namespace bx::ui::timegrid
