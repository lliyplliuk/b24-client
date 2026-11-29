#include "ui/universal/text_line_field_editor.h"
#include "ui/glyph_button.h"

#include "ui/task_dialog_controls.h"

#include <QHBoxLayout>
#include <QLineEdit>

namespace bx::ui {

TextLineFieldEditor::TextLineFieldEditor(const FieldDescriptor &field, QWidget *parent)
    : FieldEditor(field, parent), m_edit(new QLineEdit(this))
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    editor(m_edit);
    m_edit->setAccessibleName(accessibleTitle());
    ui::enableClearButton(m_edit);
    if (field.type == FieldType::Url)
        m_edit->setPlaceholderText(QStringLiteral("https://"));
    layout->addWidget(m_edit);
    setFocusProxy(m_edit);
    connect(m_edit, &QLineEdit::textEdited, this, [this] { markEdited(); });
}

void TextLineFieldEditor::load(const FieldValue &value) { m_edit->setText(value.toText()); }

FieldValue TextLineFieldEditor::current() const { return FieldValue::text(m_edit->text().trimmed(), field().type); }

} // namespace bx::ui
