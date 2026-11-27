#pragma once

#include "core/universal/field_filter.h"

#include <QMetaType>
#include <QVector>

namespace bx {

// What a list asks a source for. Page size is not here: the source uses the portal default.
struct RecordQuery {
    QString search{};
    QVector<FieldFilter> filters{};
    QString sortField{};
    bool descending = false;

    bool operator==(const RecordQuery &other) const
    {
        return search == other.search && filters == other.filters && sortField == other.sortField
            && descending == other.descending;
    }
};

} // namespace bx

Q_DECLARE_METATYPE(bx::RecordQuery)
