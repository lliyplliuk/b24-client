#pragma once

#include <QString>

namespace bx {

enum class FieldErrorKind {
    None,
    UnknownField,     // the schema has no such field
    TypeMismatch,     // value type differs from the field type
    MultipleMismatch, // a list for a single field or a single value for a multiple field
    UnknownOption,    // enumeration value outside the field options
    Format,           // FieldFormat violated (length, range)
    Required,         // a required field is empty
    ReadOnly,         // the field is never written by the client
    Immutable,        // the field is set only on creation
    Locked,           // the record rights forbid the change (field empty: the whole record)
    Conflict,         // the field changed on the portal since the edit started (RecordPatch::expect)
    Rejected,         // the portal refused; message carries its text
};

// An error bound to one field; an empty field means the record as a whole.
struct FieldError {
    QString field;
    FieldErrorKind kind = FieldErrorKind::None;
    QString message;

    bool operator==(const FieldError &other) const
    {
        return field == other.field && kind == other.kind && message == other.message;
    }
};

} // namespace bx
