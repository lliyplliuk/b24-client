#include "ui/calendar/calendar_culture.h"

namespace bx::ui {

CalendarCulture CalendarCulture::from(const PortalCulture &portal)
{
    CalendarCulture culture;
    culture.firstDayOfWeek = portal.firstDayOfWeek();
    culture.timeFormat = QLocale::system().timeFormat(QLocale::ShortFormat);
    culture.zone = portal.zone;
    if (portal.workdayStart.isValid())
        culture.workdayStart = portal.workdayStart;
    return culture;
}

CalendarCulture CalendarCulture::system()
{
    return from(PortalCulture{});
}

} // namespace bx::ui
