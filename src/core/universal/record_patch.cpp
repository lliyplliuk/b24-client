#include "core/universal/record_patch.h"

#include <QSet>

namespace bx {

void RecordPatch::unset(const QString &code)
{
    m_changed.remove(code);
    m_expected.remove(code);
    m_notes.remove(code);
}

std::optional<FieldValue> RecordPatch::expected(const QString &code) const
{
    const auto it = m_expected.constFind(code);
    if (it == m_expected.cend())
        return std::nullopt;
    return *it;
}

QVector<FieldError> RecordPatch::conflicts(const Record &current) const
{
    QVector<FieldError> errors;
    for (auto it = m_expected.cbegin(); it != m_expected.cend(); ++it)
        if (!FieldValue::sameState(current.value(it.key()), it.value()))
            errors.append({it.key(), FieldErrorKind::Conflict, QString()});
    return errors;
}

QVector<FieldError> RecordPatch::errorsFor(const QString &field) const
{
    QVector<FieldError> out;
    for (const FieldError &error : m_errors)
        if (error.field == field)
            out.append(error);
    return out;
}

bool RecordPatch::requiredByRule(const EntitySchema &schema, const QString &field, const Record &current) const
{
    for (const FieldRequirementRule &rule : schema.requirementRules) {
        if (rule.field != field)
            continue;
        const FieldValue state = m_changed.contains(rule.whenField) ? m_changed.value(rule.whenField)
                                                                    : current.value(rule.whenField);
        for (const QString &id : state.ids())
            if (rule.whenValues.contains(id))
                return true;
    }
    return false;
}

QVector<FieldError> RecordPatch::validate(const EntitySchema &schema, const RecordRights &rights, bool creating,
                                          const Record &current) const
{
    if (!creating && !rights.update)
        return {{QString(), FieldErrorKind::Locked, QString()}};
    QVector<FieldError> errors;
    for (const FieldDescriptor &field : schema.fields) {
        const bool present = m_changed.contains(field.code);
        const FieldValue value = present ? m_changed.value(field.code) : current.value(field.code);
        FieldErrorKind kind = FieldErrorKind::None;
        if (present && field.readOnly)
            kind = FieldErrorKind::ReadOnly;
        else if (present && field.immutable && !creating)
            kind = FieldErrorKind::Immutable;
        else if (present && !creating && !rights.canEdit(field.code))
            kind = FieldErrorKind::Locked;
        else if (present && value.check(field) != FieldErrorKind::None)
            kind = value.check(field);
        else if (value.isEmpty()
                 && ((field.isRequired(creating) && (creating || present))
                     || requiredByRule(schema, field.code, current)))
            kind = FieldErrorKind::Required;
        if (kind != FieldErrorKind::None)
            errors.append({field.code, kind, QString()});
    }
    for (auto it = m_changed.cbegin(); it != m_changed.cend(); ++it)
        if (!schema.field(it.key()))
            errors.append({it.key(), FieldErrorKind::UnknownField, QString()});
    return errors;
}

RecordPatch RecordPatch::between(const Record &before, const Record &after)
{
    RecordPatch patch;
    for (auto it = after.values().cbegin(); it != after.values().cend(); ++it)
        if (!FieldValue::sameState(before.value(it.key()), it.value())) {
            patch.set(it.key(), it.value());
            patch.expect(it.key(), before.value(it.key()));
        }
    for (auto it = before.values().cbegin(); it != before.values().cend(); ++it)
        if (!after.has(it.key()) && !it.value().isEmpty()) {
            patch.set(it.key(), FieldValue::empty(it.value().type(), it.value().isMultiple()));
            patch.expect(it.key(), it.value());
        }
    return patch;
}

bool RecordPatch::applyTo(Record &record, const EntitySchema &schema) const
{
    Record next = record;
    for (auto it = m_changed.cbegin(); it != m_changed.cend(); ++it) {
        const FieldDescriptor *field = schema.field(it.key());
        if (!field || !next.set(*field, it.value()))
            return false;
    }
    record = next;
    return true;
}

} // namespace bx
