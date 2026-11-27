#pragma once

#include "ui/universal/field_editor.h"

namespace bx::ui {

class TaskDescriptionEditor;

// Text: the task description editor (BBCode with formatting), as the card shows Text through it.
// Attachments are not offered: the field keeps text only.
class RichTextFieldEditor final : public FieldEditor {
public:
    RichTextFieldEditor(const FieldDescriptor &field, QWidget *parent);

    TaskDescriptionEditor *textEditor() const { return m_editor; }
    bool isEdited() const override;
    QWidget *focusTarget() const override;

protected:
    void load(const FieldValue &value) override;
    FieldValue current() const override;

private:
    TaskDescriptionEditor *m_editor;
    QString m_loaded;
};

} // namespace bx::ui
