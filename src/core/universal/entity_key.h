#pragma once

#include <QString>

namespace bx {

// Which entity a schema or record belongs to: {domain:"crm", type:"2", scope:"category=5"}.
struct EntityKey {
    QString domain;
    QString type;
    QString scope;

    bool operator==(const EntityKey &other) const
    {
        return domain == other.domain && type == other.type && scope == other.scope;
    }
};

} // namespace bx
