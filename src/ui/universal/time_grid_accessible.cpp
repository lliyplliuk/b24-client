#include "ui/universal/time_grid_accessible.h"

#include "ui/universal/time_grid.h"
#include "ui/universal/time_grid_item_accessible.h"

namespace bx::ui {

TimeGridAccessible::TimeGridAccessible(TimeGrid *grid) : QAccessibleWidget(grid, QAccessible::List) {}

TimeGridAccessible::~TimeGridAccessible()
{
    for (const auto id : std::as_const(m_children))
        QAccessible::deleteAccessibleInterface(id);
}

QAccessibleInterface *TimeGridAccessible::create(const QString &, QObject *object)
{
    if (auto *grid = qobject_cast<TimeGrid *>(object))
        return new TimeGridAccessible(grid);
    return nullptr;
}

TimeGrid *TimeGridAccessible::grid() const
{
    return static_cast<TimeGrid *>(widget());
}

int TimeGridAccessible::childCount() const
{
    return int(grid()->accessibleItems().size());
}

QAccessibleInterface *TimeGridAccessible::child(int index) const
{
    if (index < 0 || index >= childCount())
        return nullptr;
    // A child stands for a position; it reads the grid's current item at that position when asked.
    auto id = m_children.value(index);
    if (!id) {
        id = QAccessible::registerAccessibleInterface(
            new TimeGridItemAccessible(const_cast<TimeGridAccessible *>(this), index));
        m_children.insert(index, id);
    }
    return QAccessible::accessibleInterface(id);
}

int TimeGridAccessible::indexOfChild(const QAccessibleInterface *child) const
{
    for (auto it = m_children.cbegin(); it != m_children.cend(); ++it)
        if (QAccessible::accessibleInterface(it.value()) == child)
            return it.key() < childCount() ? it.key() : -1;
    return -1;
}

QAccessibleInterface *TimeGridAccessible::focusChild() const
{
    if (!grid()->hasFocus())
        return nullptr;
    const auto items = grid()->accessibleItems();
    const int position = int(items.indexOf(grid()->state().currentItem()));
    return position >= 0 ? child(position) : nullptr;
}

QAccessibleInterface *TimeGridAccessible::childAt(int x, int y) const
{
    const QPoint point = grid()->mapFromGlobal(QPoint(x, y));
    const auto items = grid()->accessibleItems();
    for (int i = 0; i < items.size(); ++i)
        if (grid()->itemRectOf(items.at(i)).contains(point))
            return child(i);
    return nullptr;
}

} // namespace bx::ui
