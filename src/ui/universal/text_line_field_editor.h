#pragma once

#include "ui/universal/field_editor.h"

class QLineEdit;

namespace bx::ui {

// One line of text: String, Url, Address. The text is kept as typed; only the ends are trimmed.
class TextLineFieldEditor final : public FieldEditor {
public:
    TextLineFieldEditor(const FieldDescriptor &field, QWidget *parent);

    QLineEdit *lineEdit() const { return m_edit; }

protected:
    void load(const FieldValue &value) override;
    FieldValue current() const override;

private:
    QLineEdit *m_edit;
};

} // namespace bx::ui
