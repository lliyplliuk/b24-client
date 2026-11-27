#pragma once

#include "core/universal/entity_schema.h"
#include "core/universal/field_error.h"
#include "core/universal/record.h"

#include <QHash>

#include <optional>

namespace bx {

// Changes to a record by field code plus errors by field code. An empty value clears the field.
// Generalises TaskEdit: a field absent from the patch is left as it is. Per field it may also carry
// the value the edit started from (optimistic concurrency: TaskEdit::originalObserverIds,
// descriptionChecksum) and a note sent with the change (deadline change reason).
class RecordPatch {
public:
    void set(const QString &code, const FieldValue &value) { m_changed.insert(code, value); }
    void unset(const QString &code);
    bool contains(const QString &code) const { return m_changed.contains(code); }
    FieldValue value(const QString &code) const { return m_changed.value(code); }
    const QHash<QString, FieldValue> &changed() const { return m_changed; }
    bool hasChanges() const { return !m_changed.isEmpty(); }

    void expect(const QString &code, const FieldValue &oldValue) { m_expected.insert(code, oldValue); }
    std::optional<FieldValue> expected(const QString &code) const;
    void setNote(const QString &code, const QString &note) { m_notes.insert(code, note); }
    QString note(const QString &code) const { return m_notes.value(code); }
    const QHash<QString, QString> &notes() const { return m_notes; }

    void addError(const FieldError &error) { m_errors.append(error); }
    void setErrors(const QVector<FieldError> &errors) { m_errors = errors; }
    void clearErrors() { m_errors.clear(); }
    const QVector<FieldError> &errors() const { return m_errors; }
    QVector<FieldError> errorsFor(const QString &field) const;
    bool hasErrors() const { return !m_errors.isEmpty(); }

    // Client-side checks before sending: unknown, read-only, immutable (on update), locked by
    // rights, type and format, required. Rights are ignored on creation (no record yet). current is
    // the record being changed: requirement rules (stage-dependent) look at current + patch.
    QVector<FieldError> validate(const EntitySchema &schema, const RecordRights &rights, bool creating,
                                 const Record &current = Record()) const;
    // Conflict errors for fields whose current value differs from the expected one.
    QVector<FieldError> conflicts(const Record &current) const;
    // Fields whose state differs, each expecting its before value. Absent and typed-empty are the
    // same state; so are equal amounts written differently ("10.50", "10.5").
    static RecordPatch between(const Record &before, const Record &after);
    // Writes the changes into record; false if a value does not fit its field (record untouched).
    bool applyTo(Record &record, const EntitySchema &schema) const;

private:
    bool requiredByRule(const EntitySchema &schema, const QString &field, const Record &current) const;

    QHash<QString, FieldValue> m_changed;
    QHash<QString, FieldValue> m_expected;
    QHash<QString, QString> m_notes;
    QVector<FieldError> m_errors;
};

} // namespace bx
