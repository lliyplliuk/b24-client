#pragma once

#include "core/universal/field_value.h"

namespace bx {

// "Field holds any of the value items". Richer operators come with list filters (U1.5).
struct FieldFilter {
    QString field;
    FieldValue value;

    bool operator==(const FieldFilter &other) const { return field == other.field && value == other.value; }
};

} // namespace bx
