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
    case Role::ToolButton: return "toolButton";
    }
    return "";
}

const char *textRoleName(TextRole role)
{
    switch (role) {
    case TextRole::Caption: return "caption";
    case TextRole::Meta: return "meta";
    case TextRole::Title: return "title";
    case TextRole::Page: return "page";
    case TextRole::Error: return "error";
    }
    return "";
}

void setTextRole(QWidget *widget, TextRole role)
{
    widget->setProperty("textRole", QString::fromLatin1(textRoleName(role)));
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
