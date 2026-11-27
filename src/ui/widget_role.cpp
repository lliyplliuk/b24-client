#include "ui/widget_role.h"

#include <QWidget>

namespace bx::theme {

const char *roleName(Role role)
{
    switch (role) {
    case Role::List: return "list";
    case Role::Card: return "card";
    case Role::KanbanColumn: return "kanbanColumn";
    case Role::Feed: return "feed";
    case Role::EmptyState: return "empty";
    case Role::Badge: return "badge";
    case Role::IconButton: return "iconButton";
    case Role::Segment: return "segment";
    }
    return "";
}

void setRole(QWidget *widget, Role role)
{
    widget->setProperty("role", QString::fromLatin1(roleName(role)));
}

void setTone(QWidget *widget, Tone tone)
{
    widget->setProperty("tone", tone == Tone::Alert ? QStringLiteral("alert") : QString());
}

} // namespace bx::theme
