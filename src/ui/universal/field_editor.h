#pragma once

#include "core/universal/field_descriptor.h"
#include "core/universal/field_value.h"

#include <QWidget>

namespace bx::ui {

// The editor of one field value in the record form, made by FieldEditorFactory. setValue() loads a
// value (not an edit); value() gives it back exactly while the user has not changed anything, so
// an untouched editor never shows up in RecordPatch::between, and the value the widgets hold once
// the user did. Text the widgets cannot turn into a value ("12a" in a number) is inputError().
class FieldEditor : public QWidget {
    Q_OBJECT
public:
    FieldEditor(const FieldDescriptor &field, QWidget *parent);

    const FieldDescriptor &field() const { return m_field; }
    void setValue(const FieldValue &value);
    FieldValue value() const;
    // Whether the user changed the widgets since setValue.
    virtual bool isEdited() const { return m_edited; }
    // Shows the value without letting the user change it (Opaque, booking without an editor).
    virtual bool isReadOnly() const { return false; }
    // Why the typed text is not a value of the field; empty when it is one (or the editor is empty).
    virtual QString inputError() const { return QString(); }
    // The widget the form focuses: the first input.
    virtual QWidget *focusTarget() const;
    // Says the field error to screen readers on the focus target; empty clears it.
    void setErrorText(const QString &text);
    QString errorText() const { return m_error; }

signals:
    void edited();

protected:
    // Puts the value into the widgets; signals the widgets send meanwhile are not edits.
    virtual void load(const FieldValue &value) = 0;
    // The value the widgets hold now.
    virtual FieldValue current() const = 0;
    // Subclasses call it from their widgets' change signals.
    void markEdited();
    const FieldValue &initialValue() const { return m_initial; }
    // The accessible name every input of the field carries: the field title.
    QString accessibleTitle() const { return m_field.displayTitle(); }

private:
    void refreshDescription();

    FieldDescriptor m_field;
    FieldValue m_initial;
    bool m_loading = false;
    bool m_edited = false;
    QString m_error;
};

} // namespace bx::ui
