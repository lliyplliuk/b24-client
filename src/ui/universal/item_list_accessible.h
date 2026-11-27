#pragma once

#include <QAccessibleWidget>
#include <QHash>

namespace bx::ui {

class AccessibleItems;

// A widget with AccessibleItems for screen readers: a list whose children are its items
// (ItemListEntryAccessible), in keyboard order, each with a name and a description.
class ItemListAccessible final : public QAccessibleWidget {
public:
    ItemListAccessible(QWidget *widget, AccessibleItems *items);
    ~ItemListAccessible() override;

    // QAccessible::InterfaceFactory for widgets that implement AccessibleItems.
    static QAccessibleInterface *create(const QString &className, QObject *object);
    // Installs create() once; every widget with AccessibleItems calls it on construction.
    static void install();

    int childCount() const override;
    QAccessibleInterface *child(int index) const override;
    int indexOfChild(const QAccessibleInterface *child) const override;
    QAccessibleInterface *focusChild() const override;
    QAccessibleInterface *childAt(int x, int y) const override;

    AccessibleItems *items() const { return m_items; }
    QWidget *host() const { return widget(); }

private:
    AccessibleItems *m_items;
    mutable QHash<int, QAccessible::Id> m_children; // by position among the items
};

} // namespace bx::ui
