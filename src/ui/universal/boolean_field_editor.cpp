#include "ui/universal/boolean_field_editor.h"

#include <QCheckBox>
#include <QHBoxLayout>

namespace bx::ui {

BooleanFieldEditor::BooleanFieldEditor(const FieldDescriptor &field, QWidget *parent)
    : FieldEditor(field, parent), m_box(new QCheckBox(QStringLiteral("Да"), this))
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_box->setAccessibleName(accessibleTitle());
    layout->addWidget(m_box);
    layout->addStretch(1);
    setFocusProxy(m_box);
    connect(m_box, &QCheckBox::toggled, this, [this] { markEdited(); });
}

void BooleanFieldEditor::load(const FieldValue &value)
{
    m_loaded = value.toBool();
    m_box->setChecked(m_loaded);
}

FieldValue BooleanFieldEditor::current() const
{
    if (m_box->isChecked() == m_loaded)
        return initialValue();
    return FieldValue::boolean(m_box->isChecked());
}

} // namespace bx::ui
