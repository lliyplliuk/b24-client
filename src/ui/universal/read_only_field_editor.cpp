#include "ui/universal/read_only_field_editor.h"

#include "ui/theme.h"
#include "ui/universal/card_value_view.h"

#include <QLabel>
#include <QVBoxLayout>

namespace bx::ui {

ReadOnlyFieldEditor::ReadOnlyFieldEditor(const FieldDescriptor &field, const FieldEditorContext &context,
                                         const QString &note, QWidget *parent)
    : FieldEditor(field, parent), m_context(context), m_layout(new QVBoxLayout(this)), m_note(new QLabel(note, this))
{
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(2);
    m_note->setObjectName(QStringLiteral("fieldEditorNote"));
    m_note->setTextFormat(Qt::PlainText);
    m_note->setWordWrap(true);
    m_note->setStyleSheet(theme::expand(QStringLiteral("color: @muted@; font-size: 12px;")));
    m_note->setVisible(!note.isEmpty());
    m_layout->addWidget(m_note);
    setAccessibleDescription(note);
    load(initialValue());
}

void ReadOnlyFieldEditor::load(const FieldValue &value)
{
    if (m_view) {
        m_layout->removeWidget(m_view);
        delete m_view;
    }
    m_view = createCardValueView(field(), value, m_context.culture, m_context.avatars, this);
    m_layout->insertWidget(0, m_view);
}

} // namespace bx::ui
