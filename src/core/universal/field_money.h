#pragma once

#include <QString>

namespace bx {

// Money as one value. Amount is a decimal string ("-12.50"): money never goes through double.
// crm.item.fields keeps it in two portal fields (FieldDescriptor::sourceFields), userfields in one
// "100|RUB" string. Equality compares the normalized amount, so "10.50" equals "10.5".
struct FieldMoney {
    QString amount;
    QString currency;

    static FieldMoney fromUserField(const QString &text);
    QString toUserField() const;

    bool hasValidAmount() const { return !normalizedAmount().isEmpty(); }
    // Canonical decimal: no plus sign, no leading or trailing zeros, "-0" is "0". Empty if the
    // amount is not a plain decimal (digits with an optional point; no exponent, no comma).
    QString normalizedAmount() const;
    int decimals() const;
    // Exact decimal comparison of two amounts; invalid amounts compare as text.
    static int compareAmounts(const QString &left, const QString &right);

    bool operator==(const FieldMoney &other) const;
};

} // namespace bx
