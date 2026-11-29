#pragma once

#include <QDate>
#include <QDateTime>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QTime>
#include <QTimeZone>

#include <optional>

namespace bx {

// How the portal writes dates and splits weeks for the signed-in user. The one place these come from:
// worktime, the calendar and the list cells read it instead of keeping their own formats. Until the
// portal's answer arrives (or when it does not come) every value is the one the client had hardcoded:
// dd.MM.yyyy, the system zone and the system first day of the week, so behaviour does not change.
struct PortalCulture {
    QString dateFormat = QStringLiteral("dd.MM.yyyy");           // Qt format of a date written to / read from the portal
    QString dateTimeFormat = QStringLiteral("dd.MM.yyyy HH:mm"); // Qt format of a date with time written to the portal
    std::optional<Qt::DayOfWeek> firstDay;                       // nullopt: the system's first day
    QTimeZone zone;                                              // the user's zone on the portal; invalid: the system local time
    QTime workdayStart;                                          // working hours of the portal; invalid: not known
    QTime workdayEnd;

    Qt::DayOfWeek firstDayOfWeek() const;
    QString date(const QDate &date) const { return date.toString(dateFormat); }
    QString dateTime(const QDateTime &moment) const { return moment.toString(dateTimeFormat); }
    // A date at the start of a portal value ("29.11.2026", "29.11.2026 10:00:00"); invalid when it is not one.
    QDate parseDate(const QString &value) const;
    // The time after the date of a portal value ("HH:mm:ss" or "HH:mm"); invalid when there is none.
    QTime parseTime(const QString &value) const;

    // Reads calendar.settings.get (one request at the start of a session) on top of `base`; a value that
    // is absent or not understood leaves the base one. UNVERIFIED on the portal: the key names below
    // (FORMAT_DATE, FORMAT_DATETIME, week_start, timezone, utc_offset, work_time_start / work_time_end) come
    // from the research (BX.message, calendar.settings.get), only work_time_* are known from CCalendar.
    static PortalCulture fromSettings(const QJsonObject &settings, const PortalCulture &base);
    static PortalCulture fromSettings(const QJsonObject &settings) { return fromSettings(settings, PortalCulture()); }
    // A portal format ("DD.MM.YYYY HH:MI:SS") as a Qt one ("dd.MM.yyyy HH:mm:ss"); `fallback` when it has a
    // token the client does not know or does not survive a write and a read of a probe date.
    static QString qtFormat(const QString &portalFormat, const QString &fallback, bool withTime);
    // work_time_start / work_time_end: whole hours (9, "9"), half hours as "9.30". Invalid when absent.
    static QTime workTime(const QJsonValue &value);

    bool operator==(const PortalCulture &other) const;
    bool operator!=(const PortalCulture &other) const { return !(*this == other); }
};

} // namespace bx
