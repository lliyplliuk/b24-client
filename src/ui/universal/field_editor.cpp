#include "ui/universal/field_editor.h"

namespace bx::ui {

FieldEditor::FieldEditor(const FieldDescriptor &field, QWidget *parent)
    : QWidget(parent), m_field(field), m_initial(FieldValue::empty(field.type, field.multiple))
{
    setObjectName(QStringLiteral("fieldEditor_") + field.code);
    setAccessibleName(field.displayTitle());
}

void FieldEditor::setValue(const FieldValue &value)
{
    m_initial = value;
    m_loading = true;
    load(value);
    m_loading = false;
    m_edited = false;
}

FieldValue FieldEditor::value() const
{
    if (isReadOnly() || !isEdited())
        return m_initial;
    return current();
}

QWidget *FieldEditor::focusTarget() const
{
    if (QWidget *proxy = focusProxy())
        return proxy;
    return const_cast<FieldEditor *>(this);
}

void FieldEditor::setErrorText(const QString &text)
{
    m_error = text;
    refreshDescription();
}

void FieldEditor::markEdited()
{
    if (m_loading)
        return;
    m_edited = true;
    emit edited();
}

void FieldEditor::refreshDescription()
{
    QWidget *target = focusTarget();
    if (!target)
        return;
    target->setAccessibleDescription(m_error.isEmpty() ? QString() : QStringLiteral("Ошибка: %1").arg(m_error));
}

} // namespace bx::ui
