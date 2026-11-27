#pragma once

#include "ui/universal/field_editor.h"

class QComboBox;
class QListWidget;

namespace bx::ui {

// Enumeration, Status (stage) and Category: the field options in their order. One value: a combo
// box with «Не выбрано» first; several: a list of check boxes. A loaded id the options do not know
// (a dictionary not loaded yet, a removed option) stays selectable under its own title.
class ChoiceFieldEditor final : public FieldEditor {
public:
    ChoiceFieldEditor(const FieldDescriptor &field, QWidget *parent);

    // nullptr for a multiple field.
    QComboBox *comboBox() const { return m_combo; }
    // nullptr for a single field.
    QListWidget *listWidget() const { return m_list; }

protected:
    void load(const FieldValue &value) override;
    FieldValue current() const override;

private:
    void fill(const FieldValue &value);

    QComboBox *m_combo = nullptr;
    QListWidget *m_list = nullptr;
};

} // namespace bx::ui
