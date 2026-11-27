#include "core/universal/field_composite.h"

#include "core/universal/field_value.h"

namespace bx {

FieldComposite::FieldComposite() = default;
FieldComposite::FieldComposite(const FieldComposite &other) = default;
FieldComposite &FieldComposite::operator=(const FieldComposite &other) = default;
FieldComposite::~FieldComposite() = default;

void FieldComposite::set(const QString &code, const FieldValue &value)
{
    const qsizetype index = m_codes.indexOf(code);
    if (index >= 0) {
        m_values[size_t(index)] = value;
        return;
    }
    m_codes.append(code);
    m_values.push_back(value);
}

FieldValue FieldComposite::part(const QString &code) const
{
    const qsizetype index = m_codes.indexOf(code);
    return index >= 0 ? m_values[size_t(index)] : FieldValue();
}

bool FieldComposite::isEmpty() const
{
    for (const FieldValue &value : m_values)
        if (!value.isEmpty())
            return false;
    return true;
}

bool FieldComposite::operator==(const FieldComposite &other) const
{
    return m_codes == other.m_codes && m_values == other.m_values;
}

} // namespace bx
