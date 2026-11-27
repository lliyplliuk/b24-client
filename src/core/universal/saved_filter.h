#pragma once

#include "core/universal/filter_condition.h"

namespace bx {

// A named set of conditions the user keeps for a list. `portalId` is empty for a set made on this
// computer; portal presets (later, per dialect) will come with one and not be renamed or deleted here.
struct SavedFilter {
    QString name;
    QVector<FilterCondition> conditions;
    QString portalId{};

    bool operator==(const SavedFilter &other) const
    {
        return name == other.name && conditions == other.conditions && portalId == other.portalId;
    }
};

} // namespace bx
