#pragma once

#include "ui/universal/time_grid_item.h"

#include <QLocale>
#include <QTimeZone>

namespace bx::ui::timegrid {

// «четверг, 26 ноября, 10:00 – 11:00, место, календарь…» or «…, весь день, …»: an item for screen
// readers, the same in every view (TimeGrid, MonthGrid, AgendaList). zone invalid — the system time.
QString describeItem(const TimeGridItem &item, const QTimeZone &zone, const QLocale &names, const QString &timeFormat);

// «10:00 – 11:00» or «весь день»: the time an item takes on one day of it; a piece of a longer item
// gives «до 11:00», «с 22:00», «весь день».
QString itemTimeOn(const TimeGridItem &item, const QDate &day, const QTimeZone &zone, const QString &timeFormat);

} // namespace bx::ui::timegrid
