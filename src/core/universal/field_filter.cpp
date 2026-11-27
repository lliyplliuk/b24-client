#include "core/universal/field_filter.h"

#include <variant>

namespace bx {

namespace {

bool itemEqual(const FieldValue::Item &left, const FieldValue::Item &right)
{
    if (const auto *a = std::get_if<QString>(&left))
        if (const auto *b = std::get_if<QString>(&right))
            return a->compare(*b, Qt::CaseInsensitive) == 0;
    if (const auto *a = std::get_if<FieldMoney>(&left))
        if (const auto *b = std::get_if<FieldMoney>(&right))
            return FieldMoney::compareAmounts(a->amount, b->amount) == 0;
    return left == right;
}

bool anyEqual(const FieldValue &held, const FieldValue &wanted)
{
    for (const FieldValue::Item &want : wanted.items())
        for (const FieldValue::Item &have : held.items())
            if (itemEqual(have, want))
                return true;
    return false;
}

bool equalsMatch(const FieldValue &held, const FieldValue &wanted)
{
    if (anyEqual(held, wanted))
        return true;
    // A flag nobody set is «нет».
    return held.isEmpty() && wanted.type() == FieldType::Boolean && !wanted.isEmpty() && !wanted.toBool();
}

bool containsMatch(const FieldValue &held, const FieldValue &wanted)
{
    const QStringList needles = wanted.texts();
    for (const QString &text : held.texts())
        for (const QString &needle : needles)
            if (text.contains(needle, Qt::CaseInsensitive))
                return true;
    return false;
}

// -1, 0, 1; nullopt-like 2 when the item and the bound are not the same kind of value.
int compareToBound(const FieldValue &item, const FieldValue &bound)
{
    if (item.items().isEmpty() || bound.items().isEmpty() || item.items().first().index() != bound.items().first().index())
        return 2;
    if (std::holds_alternative<FieldMoney>(item.items().first()))
        return FieldMoney::compareAmounts(item.toMoney().amount, bound.toMoney().amount);
    return FieldValue::compare(item, bound);
}

bool rangeMatch(const FieldValue &held, const FieldValue &lower, const FieldValue &upper)
{
    if (held.isEmpty())
        return false;
    for (int i = 0; i < held.count(); ++i) {
        const FieldValue one = held.item(i);
        if (!lower.isEmpty()) {
            const int low = compareToBound(one, lower);
            if (low == 2 || low < 0)
                continue;
        }
        if (!upper.isEmpty()) {
            const int high = compareToBound(one, upper);
            if (high == 2 || high > 0)
                continue;
        }
        return true;
    }
    return false;
}

} // namespace

bool FieldFilter::matches(const FieldValue &held) const
{
    switch (op) {
    case FilterOp::AnyOf: return anyEqual(held, value);
    case FilterOp::Equals: return equalsMatch(held, value);
    case FilterOp::NotEquals: return !equalsMatch(held, value);
    case FilterOp::Contains: return containsMatch(held, value);
    case FilterOp::Empty: return held.isEmpty();
    case FilterOp::NotEmpty: return !held.isEmpty();
    case FilterOp::Range: return rangeMatch(held, value, upper);
    }
    return false;
}

} // namespace bx
