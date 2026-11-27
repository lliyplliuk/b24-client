#include "core/universal/static_schema.h"

namespace bx {

StaticSchema::StaticSchema(const EntityKey &entity) { m_schema.entity = entity; }

FieldDescriptor &StaticSchema::add(const QString &code, const QString &title, FieldType type)
{
    m_schema.fields.append(FieldDescriptor{code, title, type});
    return m_schema.fields.last();
}

} // namespace bx
