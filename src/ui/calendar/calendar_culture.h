#pragma once

#include "core/portal_culture.h"

#include <QLocale>
#include <QString>
#include <QTime>
#include <QTimeZone>

namespace bx::ui {

// How the calendar writes dates and splits weeks. The only place these come from: the portal's culture
// (PortalCulture; the system's first day, zone and time format until the portal has answered).
struct CalendarCulture {
    Qt::DayOfWeek firstDayOfWeek = Qt::Monday;
    QString timeFormat = QStringLiteral("HH:mm");
    QLocale names{QLocale::Russian, QLocale::Russia}; // month and weekday names: the client speaks Russian
    QTimeZone zone;                                   // day boundaries; invalid — the system local time
    QTime workdayStart{9, 0};                         // where the hour grid scrolls to

    static CalendarCulture from(const PortalCulture &portal);
    static CalendarCulture system(); // from(PortalCulture{}): nothing known of the portal

    bool operator==(const CalendarCulture &other) const
    {
        return firstDayOfWeek == other.firstDayOfWeek && timeFormat == other.timeFormat && names == other.names
            && zone == other.zone && workdayStart == other.workdayStart;
    }
    bool operator!=(const CalendarCulture &other) const { return !(*this == other); }
};

} // namespace bx::ui
