#pragma once

#include "ui/universal/field_editor.h"
#include "ui/universal/field_editor_context.h"

namespace bx::ui {

class EntityPicker;

// User fields: the shared people picker (EntityPicker, as in tasks, chats and the calendar), one
// person or several. Search goes to EntitySearch with the entity type "user"; without a search the
// chosen people can only be removed.
class PeopleFieldEditor final : public FieldEditor {
public:
    PeopleFieldEditor(const FieldDescriptor &field, const FieldEditorContext &context, QWidget *parent);

    EntityPicker *picker() const { return m_picker; }
    QWidget *focusTarget() const override;

    static QString entityType() { return QStringLiteral("user"); }

protected:
    void load(const FieldValue &value) override;
    FieldValue current() const override;

private:
    EntityPicker *m_picker;
};

} // namespace bx::ui
