#pragma once

#include <QRect>
#include <QString>

namespace bx::ui {

// A widget that paints its items itself and offers them to screen readers as a list: TimeGrid,
// MonthGrid. ItemListAccessible reads the items through this interface by position (keyboard order).
class AccessibleItems {
public:
    virtual int accessibleCount() const = 0;
    virtual QString accessibleName(int position) const = 0;
    virtual QString accessibleDescription(int position) const = 0;
    // In the widget's coordinates; empty when the item is not drawn.
    virtual QRect accessibleRect(int position) const = 0;
    // The position the keyboard is on; -1 — none.
    virtual int accessibleCurrent() const = 0;
    virtual void accessibleActivate(int position) = 0;

protected:
    ~AccessibleItems() = default;
};

} // namespace bx::ui
