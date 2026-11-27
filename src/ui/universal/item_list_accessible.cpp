#include "ui/universal/item_list_accessible.h"

#include "ui/universal/accessible_items.h"
#include "ui/universal/item_list_entry_accessible.h"

#include <QWidget>

namespace bx::ui {

ItemListAccessible::ItemListAccessible(QWidget *widget, AccessibleItems *items)
    : QAccessibleWidget(widget, QAccessible::List), m_items(items)
{
}

ItemListAccessible::~ItemListAccessible()
{
    for (const auto id : std::as_const(m_children))
        QAccessible::deleteAccessibleInterface(id);
}

QAccessibleInterface *ItemListAccessible::create(const QString &, QObject *object)
{
    auto *widget = qobject_cast<QWidget *>(object);
    if (auto *items = dynamic_cast<AccessibleItems *>(widget))
        return new ItemListAccessible(widget, items);
    return nullptr;
}

void ItemListAccessible::install()
{
    static const bool installed = [] {
        QAccessible::installFactory(&ItemListAccessible::create);
        return true;
    }();
    Q_UNUSED(installed)
}

int ItemListAccessible::childCount() const
{
    return m_items->accessibleCount();
}

QAccessibleInterface *ItemListAccessible::child(int index) const
{
    if (index < 0 || index >= childCount())
        return nullptr;
    // A child stands for a position; it reads the widget's current item at that position when asked.
    auto id = m_children.value(index);
    if (!id) {
        id = QAccessible::registerAccessibleInterface(
            new ItemListEntryAccessible(const_cast<ItemListAccessible *>(this), index));
        m_children.insert(index, id);
    }
    return QAccessible::accessibleInterface(id);
}

int ItemListAccessible::indexOfChild(const QAccessibleInterface *child) const
{
    for (auto it = m_children.cbegin(); it != m_children.cend(); ++it)
        if (QAccessible::accessibleInterface(it.value()) == child)
            return it.key() < childCount() ? it.key() : -1;
    return -1;
}

QAccessibleInterface *ItemListAccessible::focusChild() const
{
    if (!widget()->hasFocus())
        return nullptr;
    const int position = m_items->accessibleCurrent();
    return position >= 0 ? child(position) : nullptr;
}

QAccessibleInterface *ItemListAccessible::childAt(int x, int y) const
{
    const QPoint point = widget()->mapFromGlobal(QPoint(x, y));
    for (int i = 0; i < childCount(); ++i)
        if (m_items->accessibleRect(i).contains(point))
            return child(i);
    return nullptr;
}

} // namespace bx::ui
