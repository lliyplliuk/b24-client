#include "ui/universal/rich_text_field_editor.h"

#include "ui/task_description_editor.h"

#include <QVBoxLayout>

namespace bx::ui {

RichTextFieldEditor::RichTextFieldEditor(const FieldDescriptor &field, QWidget *parent)
    : FieldEditor(field, parent), m_editor(new TaskDescriptionEditor(this))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_editor->setCaption(accessibleTitle(), QStringLiteral("Введите текст"));
    m_editor->setCompactHeight();
    m_editor->setUploadEnabled(false);
    layout->addWidget(m_editor);
    setFocusProxy(m_editor->inputWidget());
}

// The description editor tells no changes; the text it would save is compared with the loaded one.
bool RichTextFieldEditor::isEdited() const { return m_editor->bbCode() != m_loaded; }

QWidget *RichTextFieldEditor::focusTarget() const { return m_editor->inputWidget(); }

void RichTextFieldEditor::load(const FieldValue &value)
{
    m_editor->setBbCode(value.toText());
    m_loaded = m_editor->bbCode();
}

FieldValue RichTextFieldEditor::current() const { return FieldValue::text(m_editor->bbCode().trimmed(), field().type); }

} // namespace bx::ui
