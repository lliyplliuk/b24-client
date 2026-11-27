#pragma once

#include "core/universal/entity_key.h"
#include "core/universal/field_descriptor.h"
#include "core/universal/field_requirement_rule.h"

#include <QMetaType>
#include <QHash>
#include <QSet>

namespace bx {

struct EntitySchema {
    EntityKey entity;
    QVector<FieldDescriptor> fields;
    QString titleField{};
    // Optional parts of the entity that switch UI blocks on: "stages", "categories", "client",
    // "products", "observers", "recycleBin"… (crm.type flags isStagesEnabled and the like).
    QSet<QString> features{};
    // Requirements that depend on the record state, such as CRM "required from stage".
    QVector<FieldRequirementRule> requirementRules{};

    const FieldDescriptor *field(const QString &code) const
    {
        for (const FieldDescriptor &candidate : fields)
            if (candidate.code == code)
                return &candidate;
        return nullptr;
    }

    // Fills titles the portal did not send (Rest Integration View) from another source; a title
    // already present is kept.
    void resolveTitles(const QHash<QString, QString> &titles)
    {
        for (FieldDescriptor &candidate : fields)
            if (candidate.title.isEmpty())
                candidate.title = titles.value(candidate.code);
    }
};

} // namespace bx

Q_DECLARE_METATYPE(bx::EntitySchema)
