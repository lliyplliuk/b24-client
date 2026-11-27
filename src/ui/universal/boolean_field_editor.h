#pragma once

#include "ui/universal/field_editor.h"

class QCheckBox;

namespace bx::ui {

// Boolean: a check box «Да». An unset value shows unchecked and stays unset until the user changes
// the box to something other than what was loaded.
class BooleanFieldEditor final : public FieldEditor {
public:
    BooleanFieldEditor(const FieldDescriptor &field, QWidget *parent);

    QCheckBox *checkBox() const { return m_box; }

protected:
    void load(const FieldValue &value) override;
    FieldValue current() const override;

private:
    QCheckBox *m_box;
    bool m_loaded = false;
};

} // namespace bx::ui
