#pragma once

#include <QAccessibleInterface>

namespace bx::ui {

class TimeGridAccessible;

// One item of a TimeGrid for screen readers; see TimeGridAccessible.
class TimeGridItemAccessible final : public QAccessibleInterface, public QAccessibleActionInterface {
public:
    TimeGridItemAccessible(TimeGridAccessible *parent, int position);

    bool isValid() const override;
    QObject *object() const override { return nullptr; }
    QWindow *window() const override;
    QAccessibleInterface *parent() const override;
    QAccessibleInterface *child(int) const override { return nullptr; }
    QAccessibleInterface *childAt(int, int) const override { return nullptr; }
    int childCount() const override { return 0; }
    int indexOfChild(const QAccessibleInterface *) const override { return -1; }
    QString text(QAccessible::Text type) const override;
    void setText(QAccessible::Text, const QString &) override {}
    QRect rect() const override;
    QAccessible::Role role() const override { return QAccessible::ListItem; }
    QAccessible::State state() const override;
    void *interface_cast(QAccessible::InterfaceType type) override;

    QStringList actionNames() const override;
    void doAction(const QString &actionName) override;
    QStringList keyBindingsForAction(const QString &) const override { return {}; }

private:
    int item() const; // index into the grid's items, -1 when the position is gone

    TimeGridAccessible *m_parent;
    int m_position;
};

} // namespace bx::ui
