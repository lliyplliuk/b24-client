#pragma once

class QWidget;

// Shared widget classes of the workspace style sheet. A widget gets a role through the dynamic
// property "role" (not an objectName per section), so every module that shows a list, a card, a
// kanban column, a feed, an empty state, a badge or an icon button gets the same look.
namespace bx::theme {

// Segment: one checkable button of a group of exclusive choices (day / week).
enum class Role { List, Card, KanbanColumn, Feed, EmptyState, Badge, IconButton, Segment };

// "alert" tint of a Badge (unread counters); other values are ignored by the style sheet.
enum class Tone { Neutral, Alert };

const char *roleName(Role role);
void setRole(QWidget *widget, Role role);
void setTone(QWidget *widget, Tone tone);

} // namespace bx::theme
