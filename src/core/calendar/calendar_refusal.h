#pragma once

#include <QString>

namespace bx {

// Error codes of calendar.api.calendarentryajax.editEntry (calendar-research.md §1, #4): the reasons
// the portal refuses to create or change an event.
namespace calendar_refusal {
inline constexpr char kAccessDenied[] = "edit_entry_access_denied";
inline constexpr char kUserBusy[] = "edit_entry_user_busy";
inline constexpr char kLocationBusy[] = "edit_entry_location_busy";
inline constexpr char kLocationBusyRecurrence[] = "edit_entry_location_busy_recurrence";
inline constexpr char kMaxAttendeesReached[] = "edit_entry_max_attendees_reached";
inline constexpr char kSave[] = "edit_entry_save";
} // namespace calendar_refusal

// The text CalendarApi::actionFailed carries for a refused Create or Update: a plain Russian reason for
// a known code; the portal's own message is added when it names more (the busy attendee). An unknown
// code gives the portal's message, or a general text when there is none.
QString calendarRefusalText(const QString &code, const QString &portalMessage = {});

} // namespace bx
