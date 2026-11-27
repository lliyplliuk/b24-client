#pragma once

#include "ui/universal/field_editor.h"
#include "ui/universal/field_editor_context.h"

#include <QVector>

namespace bx::ui {

class FieldEditorFactory;

// Composite: an editor per part (FieldDescriptor::children) from the same factory, each under its
// caption. The value holds the parts that are filled, in the order of the children.
class CompositeFieldEditor final : public FieldEditor {
public:
    CompositeFieldEditor(const FieldDescriptor &field, const FieldEditorContext &context,
                         const FieldEditorFactory &factory, QWidget *parent);

    FieldEditor *part(const QString &code) const;
    bool isEdited() const override;
    QString inputError() const override;
    QWidget *focusTarget() const override;

protected:
    void load(const FieldValue &value) override;
    FieldValue current() const override;

private:
    QVector<FieldEditor *> m_parts;
};

} // namespace bx::ui
