#pragma once

#include "core/universal/field_descriptor.h"
#include "core/universal/field_filter.h"
#include "core/universal/filter_period.h"

#include <QJsonObject>
#include <QString>
#include <QVector>

#include <optional>

namespace bx {

// One way to filter a field as the user sees it in the operator list: «содержит», «пусто»,
// «за период», «сегодня»…
struct FilterChoice {
    FilterOp op = FilterOp::AnyOf;
    FilterPeriod period = FilterPeriod::None; // Range only
    QString title;

    bool operator==(const FilterChoice &other) const { return op == other.op && period == other.period; }
};

// A filter as the user made it, before it becomes a FieldFilter: what is saved in a saved set and
// shown as a chip over the list. A relative period stays a period here and is turned into days
// when the filter is built, so it never goes stale. For Date and DateTime fields the values are
// dates (a day, not a moment): toFilter closes them into the user's day.
struct FilterCondition {
    QString field;
    FilterOp op = FilterOp::AnyOf;
    FilterPeriod period = FilterPeriod::None; // Range only: the bounds are the days of this period
    FieldValue value{};                       // the value; the lower bound of Range
    FieldValue upper{};                       // the upper bound of Range

    // The operators the field offers, in menu order; empty for a field nobody can filter.
    static QVector<FilterChoice> choicesFor(const FieldDescriptor &field);

    // How many values the user types: 0 (Empty, NotEmpty, a relative period), 1, or 2 (Range bounds).
    int inputCount() const;
    // Whether every value the operator needs is there.
    bool isComplete() const;
    // What the source is asked, or nothing while the condition is incomplete or does not fit the field.
    std::optional<FieldFilter> toFilter(const FieldDescriptor &descriptor, const FilterContext &context) const;

    QJsonObject toJson() const;
    // A condition read back from toJson; its field is empty when the object is not one.
    static FilterCondition fromJson(const QJsonObject &object);

    // Values compare by what they hold, not by how they were made: a condition read back from a saved
    // set equals the one that was saved.
    bool operator==(const FilterCondition &other) const
    {
        return field == other.field && op == other.op && period == other.period && sameValue(value, other.value)
            && sameValue(upper, other.upper);
    }

private:
    static bool sameValue(const FieldValue &left, const FieldValue &right)
    {
        return (left.isEmpty() && right.isEmpty()) || (left.type() == right.type() && left.items() == right.items());
    }
};

} // namespace bx
