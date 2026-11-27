#pragma once

#include "core/universal/field_value.h"

namespace bx {

// How a filter compares the value a record holds with the value the filter carries.
//   AnyOf     the record holds any of the filter's items (lists, people, links)
//   Equals    the record holds an item equal to one of the filter's (text ignores case, money ignores
//             the currency); an unset Boolean equals «нет»
//   NotEquals the opposite of Equals; an empty value is not equal to anything
//   Contains  some text of the record contains some text of the filter (ignoring case)
//   Empty     the record holds nothing in the field
//   NotEmpty  the record holds something
//   Range     some item of the record lies between `value` (lower) and `upper`, both inclusive; either
//             bound may be empty (open). Date and moment bounds are closed by the caller: a whole day
//             is [start of day, end of day] in the user's zone (see FilterCondition::toFilter).
enum class FilterOp { AnyOf, Equals, NotEquals, Contains, Empty, NotEmpty, Range };

// One condition a list asks a source for. The default operator keeps the first meaning of the
// filter: "field holds any of the value items".
struct FieldFilter {
    QString field;
    FieldValue value;
    FilterOp op = FilterOp::AnyOf;
    FieldValue upper{};

    // Whether a record that holds `held` in the field passes. The one place the operators are defined;
    // MemoryRecordSource applies it, a portal source turns the same filter into its own request.
    bool matches(const FieldValue &held) const;

    bool operator==(const FieldFilter &other) const
    {
        return field == other.field && value == other.value && op == other.op && upper == other.upper;
    }
};

} // namespace bx
