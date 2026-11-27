#pragma once

#include "core/calendar/calendar_models.h"
#include "ui/universal/time_grid_item.h"

#include <QVector>

namespace bx::ui {

// Events as TimeGrid items: key — the occurrence's instanceKey(); colour — the event's own, else its
// calendar's, else the accent; an unanswered invitation is tentative. Events of a calendar hidden in
// the sidebar are left out; an event of a calendar not (yet) loaded stays, in the accent colour.
// An event the user may change (canEdit) is movable: the grids let it be dragged.
// The description (for screen readers) names the calendar and the user's answer to a meeting.
QVector<TimeGridItem> calendarGridItems(const QVector<CalendarEvent> &events,
                                        const QVector<bx::CalendarSection> &calendars);

} // namespace bx::ui
