#pragma once

#include <QAccessibleWidget>
#include <QHash>

namespace bx::ui {

class TimeGrid;

// A TimeGrid for screen readers: a list whose children are its items (TimeGridItemAccessible),
// in keyboard order, each with its title as the name and date, time and details as the description.
class TimeGridAccessible final : public QAccessibleWidget {
public:
    explicit TimeGridAccessible(TimeGrid *grid);
    ~TimeGridAccessible() override;

    // QAccessible::InterfaceFactory for TimeGrid widgets.
    static QAccessibleInterface *create(const QString &className, QObject *object);

    int childCount() const override;
    QAccessibleInterface *child(int index) const override;
    int indexOfChild(const QAccessibleInterface *child) const override;
    QAccessibleInterface *focusChild() const override;
    QAccessibleInterface *childAt(int x, int y) const override;

    TimeGrid *grid() const;

private:
    mutable QHash<int, QAccessible::Id> m_children; // by position among the grid's items
};

} // namespace bx::ui
