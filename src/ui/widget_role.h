#pragma once

class QWidget;

// Shared widget classes of the workspace style sheet. A widget gets a role through the dynamic
// property "role" (not an objectName per section), so every module that shows a list, a card, a
// kanban column, a feed, an empty state, a badge or an icon button gets the same look.
namespace bx::theme {

// ToolButton: a QToolButton that takes the common button look (others keep their own style sheet).
// Segment: one checkable button of a group of exclusive choices (day / week).
enum class Role { List, Card, KanbanColumn, Feed, EmptyState, Badge, IconButton, Segment, ToolButton };

// "alert" tint of a Badge (unread counters); other values are ignored by the style sheet.
enum class Tone { Neutral, Alert };

// Text roles of a label (dynamic property "textRole"): the fewest type styles, each one identical
// everywhere. Caption names a field; Meta is secondary text; Title heads a block; Page heads a
// section; Error is a problem message.
enum class TextRole { Caption, Meta, Title, Page, Error };

const char *roleName(Role role);
const char *textRoleName(TextRole role);
void setTextRole(QWidget *widget, TextRole role);
void setRole(QWidget *widget, Role role);
void setTone(QWidget *widget, Tone tone);

} // namespace bx::theme
