#include "core/universal/record.h"

namespace bx {

bool Record::set(const FieldDescriptor &field, const FieldValue &value)
{
    if (value.check(field) != FieldErrorKind::None)
        return false;
    m_values.insert(field.code, value);
    return true;
}

} // namespace bx
