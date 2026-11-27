#include "ui/universal/time_grid_item_accessible.h"

#include "ui/universal/time_grid.h"
#include "ui/universal/time_grid_accessible.h"

namespace bx::ui {

TimeGridItemAccessible::TimeGridItemAccessible(TimeGridAccessible *parent, int position)
    : m_parent(parent), m_position(position)
{
}

int TimeGridItemAccessible::item() const
{
    const auto items = m_parent->grid()->accessibleItems();
    return m_position < items.size() ? items.at(m_position) : -1;
}

bool TimeGridItemAccessible::isValid() const
{
    return m_parent->isValid() && item() >= 0;
}

QWindow *TimeGridItemAccessible::window() const
{
    return m_parent->window();
}

QAccessibleInterface *TimeGridItemAccessible::parent() const
{
    return m_parent;
}

QString TimeGridItemAccessible::text(QAccessible::Text type) const
{
    const int index = item();
    if (index < 0)
        return {};
    auto *grid = m_parent->grid();
    switch (type) {
    case QAccessible::Name:
        return grid->state().items.at(index).title;
    case QAccessible::Description:
        return grid->describe(index);
    default:
        return {};
    }
}

QRect TimeGridItemAccessible::rect() const
{
    auto *grid = m_parent->grid();
    const auto local = grid->itemRectOf(item());
    return local.isEmpty() ? QRect() : QRect(grid->mapToGlobal(local.topLeft()), local.size());
}

QAccessible::State TimeGridItemAccessible::state() const
{
    QAccessible::State state;
    auto *grid = m_parent->grid();
    const int index = item();
    state.focusable = true;
    state.selectable = true;
    state.invisible = rect().isEmpty();
    const bool current = index >= 0 && index == grid->state().currentItem();
    state.selected = current;
    state.focused = current && grid->hasFocus();
    return state;
}

void *TimeGridItemAccessible::interface_cast(QAccessible::InterfaceType type)
{
    return type == QAccessible::ActionInterface ? static_cast<QAccessibleActionInterface *>(this) : nullptr;
}

QStringList TimeGridItemAccessible::actionNames() const
{
    return {pressAction()};
}

void TimeGridItemAccessible::doAction(const QString &actionName)
{
    const int index = item();
    if (actionName == pressAction() && index >= 0)
        emit m_parent->grid()->itemActivated(m_parent->grid()->state().items.at(index).key);
}

} // namespace bx::ui
