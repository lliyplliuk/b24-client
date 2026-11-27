#include "ui/calendar/calendar_culture.h"

namespace bx::ui {

CalendarCulture CalendarCulture::system()
{
    const QLocale locale = QLocale::system();
    CalendarCulture culture;
    culture.firstDayOfWeek = locale.firstDayOfWeek();
    culture.timeFormat = locale.timeFormat(QLocale::ShortFormat);
    return culture;
}

} // namespace bx::ui
