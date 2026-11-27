#include "ui/universal/item_list_entry_accessible.h"

#include "ui/universal/accessible_items.h"
#include "ui/universal/item_list_accessible.h"

#include <QWidget>

namespace bx::ui {

ItemListEntryAccessible::ItemListEntryAccessible(ItemListAccessible *parent, int position)
    : m_parent(parent), m_position(position)
{
}

bool ItemListEntryAccessible::exists() const
{
    return m_position < m_parent->items()->accessibleCount();
}

bool ItemListEntryAccessible::isValid() const
{
    return m_parent->isValid() && exists();
}

QWindow *ItemListEntryAccessible::window() const
{
    return m_parent->window();
}

QAccessibleInterface *ItemListEntryAccessible::parent() const
{
    return m_parent;
}

QString ItemListEntryAccessible::text(QAccessible::Text type) const
{
    if (!exists())
        return {};
    switch (type) {
    case QAccessible::Name:
        return m_parent->items()->accessibleName(m_position);
    case QAccessible::Description:
        return m_parent->items()->accessibleDescription(m_position);
    default:
        return {};
    }
}

QRect ItemListEntryAccessible::rect() const
{
    if (!exists())
        return {};
    auto *widget = m_parent->host();
    const auto local = m_parent->items()->accessibleRect(m_position);
    return local.isEmpty() ? QRect() : QRect(widget->mapToGlobal(local.topLeft()), local.size());
}

QAccessible::State ItemListEntryAccessible::state() const
{
    QAccessible::State state;
    state.focusable = true;
    state.selectable = true;
    state.invisible = rect().isEmpty();
    const bool current = exists() && m_position == m_parent->items()->accessibleCurrent();
    state.selected = current;
    state.focused = current && m_parent->host()->hasFocus();
    return state;
}

void *ItemListEntryAccessible::interface_cast(QAccessible::InterfaceType type)
{
    return type == QAccessible::ActionInterface ? static_cast<QAccessibleActionInterface *>(this) : nullptr;
}

QStringList ItemListEntryAccessible::actionNames() const
{
    return {pressAction()};
}

void ItemListEntryAccessible::doAction(const QString &actionName)
{
    if (actionName == pressAction() && exists())
        m_parent->items()->accessibleActivate(m_position);
}

} // namespace bx::ui
