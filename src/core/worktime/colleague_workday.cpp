#include "core/worktime/colleague_workday.h"

using namespace Qt::StringLiterals;

namespace bx {

namespace {

QDate dayIn(const QDateTime &moment, const QTimeZone &zone)
{
    return (zone.isValid() ? moment.toTimeZone(zone) : moment.toLocalTime()).date();
}

} // namespace

ColleagueWorkday colleagueWorkdayFromStatus(const QJsonObject &status, const QDateTime &now, const QTimeZone &zone)
{
    const QString state = status.value(u"STATUS").toString();
    ColleagueWorkday known;
    if (state == u"OPENED")
        known = ColleagueWorkday::Running;
    else if (state == u"PAUSED")
        known = ColleagueWorkday::Paused;
    else if (state == u"CLOSED")
        known = ColleagueWorkday::Finished;
    else if (state == u"EXPIRED")
        return ColleagueWorkday::NotStarted;
    else
        return ColleagueWorkday::Unknown;
    const QDateTime start = QDateTime::fromString(status.value(u"TIME_START").toString(), Qt::ISODate);
    if (!start.isValid() || dayIn(start, zone) != dayIn(now, zone))
        return ColleagueWorkday::NotStarted;
    return known;
}

ColleagueWorkday ownWorkdayState(const WorkdayStatus &status)
{
    switch (status.state) {
    case WorkdayState::Running: return ColleagueWorkday::Running;
    case WorkdayState::Paused: return ColleagueWorkday::Paused;
    case WorkdayState::Closed: return status.canStart ? ColleagueWorkday::NotStarted : ColleagueWorkday::Finished;
    case WorkdayState::Expired:
    case WorkdayState::Unavailable: break;
    }
    return ColleagueWorkday::Unknown;
}

QString colleagueWorkdayText(ColleagueWorkday state)
{
    switch (state) {
    case ColleagueWorkday::Running: return u"Рабочий день начат"_s;
    case ColleagueWorkday::Paused: return u"На перерыве"_s;
    case ColleagueWorkday::Finished: return u"Рабочий день завершён"_s;
    case ColleagueWorkday::NotStarted: return u"Рабочий день не начат"_s;
    case ColleagueWorkday::Unknown: break;
    }
    return {};
}

QString colleagueWorkdayPhrase(ColleagueWorkday state)
{
    const QString text = colleagueWorkdayText(state);
    return text.isEmpty() ? text : text.left(1).toLower() + text.mid(1);
}

} // namespace bx
