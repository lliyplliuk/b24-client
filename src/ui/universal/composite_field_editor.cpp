#include "ui/universal/composite_field_editor.h"

#include "ui/universal/field_editor_factory.h"

#include <QFormLayout>
#include <QLabel>

namespace bx::ui {

CompositeFieldEditor::CompositeFieldEditor(const FieldDescriptor &field, const FieldEditorContext &context,
                                           const FieldEditorFactory &factory, QWidget *parent)
    : FieldEditor(field, parent)
{
    auto *layout = new QFormLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    for (const FieldDescriptor &child : field.children) {
        FieldDescriptor named = child;
        named.title = QStringLiteral("%1: %2").arg(field.displayTitle(), child.displayTitle());
        FieldEditor *part = factory.create(named, context, this);
        part->setValue(FieldValue::empty(child.type, child.multiple));
        auto *caption = new QLabel(child.displayTitle(), this);
        caption->setTextFormat(Qt::PlainText);
        if (QWidget *target = part->focusTarget())
            caption->setBuddy(target);
        layout->addRow(caption, part);
        connect(part, &FieldEditor::edited, this, [this] { markEdited(); });
        m_parts.append(part);
    }
}

FieldEditor *CompositeFieldEditor::part(const QString &code) const
{
    for (FieldEditor *editor : m_parts)
        if (editor->field().code == code)
            return editor;
    return nullptr;
}

bool CompositeFieldEditor::isEdited() const
{
    for (const FieldEditor *editor : m_parts)
        if (editor->isEdited())
            return true;
    return false;
}

QString CompositeFieldEditor::inputError() const
{
    for (const FieldEditor *editor : m_parts)
        if (const QString error = editor->inputError(); !error.isEmpty())
            return QStringLiteral("%1: %2").arg(field().child(editor->field().code)->displayTitle(), error);
    return QString();
}

QWidget *CompositeFieldEditor::focusTarget() const
{
    for (const FieldEditor *editor : m_parts)
        if (QWidget *target = editor->focusTarget())
            return target;
    return nullptr;
}

void CompositeFieldEditor::load(const FieldValue &value)
{
    const FieldComposite parts = value.toComposite();
    for (FieldEditor *editor : m_parts) {
        const FieldValue part = parts.part(editor->field().code);
        editor->setValue(part.isEmpty() ? FieldValue::empty(editor->field().type, editor->field().multiple) : part);
    }
}

FieldValue CompositeFieldEditor::current() const
{
    FieldComposite parts;
    for (const FieldEditor *editor : m_parts) {
        const FieldValue part = editor->value();
        if (!part.isEmpty())
            parts.set(editor->field().code, part);
    }
    if (parts.isEmpty())
        return FieldValue::empty(FieldType::Composite);
    return FieldValue::composite(parts);
}

} // namespace bx::ui
