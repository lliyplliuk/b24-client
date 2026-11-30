#pragma once

#include "core/worktime.h"

#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QTimeZone>

namespace bx {

// A workday as the client says it: a colleague's in «Сотрудники» and the header of a personal chat,
// and the user's own in «Рабочее время» — one set of words for both. Each source has its own reading
// of the portal (colleagueWorkdayFromStatus, ownWorkdayState); the words are colleagueWorkdayText. Unknown — nothing is known (no answer, no rights, a
// status the client does not know): nothing is shown.
enum class ColleagueWorkday { Unknown, NotStarted, Running, Paused, Finished };

// timeman.status of a user (STATUS: OPENED, PAUSED, CLOSED, EXPIRED; TIME_START with its offset).
// EXPIRED, a record without a start and a record of another day than today in the portal zone
// (`zone`; invalid: the system local time) all mean the day has not started today.
ColleagueWorkday colleagueWorkdayFromStatus(const QJsonObject &status, const QDateTime &now, const QTimeZone &zone);

// The user's own day (timeman.php): running, on a break; closed — not started when it can be started
// (CAN_OPEN=OPEN), finished otherwise. Expired and Unavailable have their own words: Unknown.
ColleagueWorkday ownWorkdayState(const WorkdayStatus &status);

// "Рабочий день начат", "На перерыве", "Рабочий день завершён", "Рабочий день не начат"; empty for
// Unknown. The words of the own day and of a colleague's.
QString colleagueWorkdayText(ColleagueWorkday state);
// The same words inside a line after other words: "рабочий день начат".
QString colleagueWorkdayPhrase(ColleagueWorkday state);

} // namespace bx
