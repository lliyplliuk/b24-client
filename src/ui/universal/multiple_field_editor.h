#pragma once

#include "ui/universal/field_editor.h"

#include <QVector>

#include <functional>

class QPushButton;
class QVBoxLayout;

namespace bx::ui {

// A multiple field edited item by item: a single editor per item (made by the factory for the same
// field with multiple off), «Добавить» and «×» per item. Empty items are dropped from the value.
class MultipleFieldEditor final : public FieldEditor {
public:
    using ItemFactory = std::function<FieldEditor *(QWidget *parent)>;

    MultipleFieldEditor(const FieldDescriptor &field, ItemFactory makeItem, QWidget *parent);

    int itemCount() const { return int(m_items.size()); }
    FieldEditor *itemEditor(int index) const { return m_items.at(index).editor; }
    QPushButton *removeButton(int index) const { return m_items.at(index).remove; }
    QPushButton *addButton() const { return m_add; }
    void addItem();
    void removeItem(int index);

    bool isEdited() const override;
    QString inputError() const override;
    QWidget *focusTarget() const override;

    // A multiple value of the type made of single values (empty ones skipped).
    static FieldValue combine(FieldType type, const QVector<FieldValue> &items);

protected:
    void load(const FieldValue &value) override;
    FieldValue current() const override;

private:
    struct Item {
        QWidget *box = nullptr;
        FieldEditor *editor = nullptr;
        QPushButton *remove = nullptr;
    };
    Item &append(const FieldValue &value);
    void clearItems();

    ItemFactory m_makeItem;
    QVBoxLayout *m_itemsLayout;
    QPushButton *m_add;
    QVector<Item> m_items;
    bool m_reshaped = false; // an item was added or removed since load
};

} // namespace bx::ui
