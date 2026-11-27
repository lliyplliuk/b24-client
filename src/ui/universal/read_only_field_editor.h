#pragma once

#include "ui/universal/field_editor.h"
#include "ui/universal/field_editor_context.h"

class QLabel;
class QVBoxLayout;

namespace bx::ui {

// A field the form shows but does not edit: Opaque, Html, a booking (no booking editor yet), a
// multiple Boolean. The value is the card's full view (createCardValueView); note says why it is
// not editable («только просмотр»). value() is always the loaded value.
class ReadOnlyFieldEditor final : public FieldEditor {
public:
    ReadOnlyFieldEditor(const FieldDescriptor &field, const FieldEditorContext &context, const QString &note,
                        QWidget *parent);

    bool isReadOnly() const override { return true; }
    QWidget *focusTarget() const override { return nullptr; }
    QLabel *noteLabel() const { return m_note; }
    // The current full view; replaced on every load.
    QWidget *view() const { return m_view; }

protected:
    void load(const FieldValue &value) override;
    FieldValue current() const override { return initialValue(); }

private:
    FieldEditorContext m_context;
    QVBoxLayout *m_layout;
    QWidget *m_view = nullptr;
    QLabel *m_note;
};

} // namespace bx::ui
