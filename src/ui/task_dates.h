#pragma once

#include <QString>

namespace bx::ui {

// A task date of the portal (ISO date or ISO timestamp) as the client shows it: dd.MM.yyyy, with
// the local time for a timestamp. An unreadable value is returned as it is. The one formatter for
// the deadline of a task in the card, the board and the lists.
QString formatTaskDate(const QString &value);

} // namespace bx::ui
