#pragma once

#include "core/universal/entity_schema.h"

namespace bx {

// Dialect 0: a schema described in the section's code (employees, disk, mail list, tasks).
class StaticSchema {
public:
    explicit StaticSchema(const EntityKey &entity);

    // The reference stays valid until the next add().
    FieldDescriptor &add(const QString &code, const QString &title, FieldType type);
    void setTitleField(const QString &code) { m_schema.titleField = code; }
    void addRequirementRule(const FieldRequirementRule &rule) { m_schema.requirementRules.append(rule); }
    void addFeature(const QString &feature) { m_schema.features.insert(feature); }
    const EntitySchema &schema() const { return m_schema; }

private:
    EntitySchema m_schema;
};

} // namespace bx
