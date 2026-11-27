#pragma once

#include <QLocale>
#include <QString>
#include <QTime>
#include <QTimeZone>

namespace bx::ui {

// How the calendar writes dates and splits weeks. The only place these come from: today the system
// locale; the portal's culture (И9, PortalCulture) replaces system() later without touching the views.
struct CalendarCulture {
    Qt::DayOfWeek firstDayOfWeek = Qt::Monday;
    QString timeFormat = QStringLiteral("HH:mm");
    QLocale names{QLocale::Russian, QLocale::Russia}; // month and weekday names: the client speaks Russian
    QTimeZone zone;                                   // day boundaries; invalid — the system local time
    QTime workdayStart{9, 0};                         // where the hour grid scrolls to

    static CalendarCulture system();
};

} // namespace bx::ui
