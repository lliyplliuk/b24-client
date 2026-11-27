#pragma once

#include <QString>

namespace bx {

// One phone, e-mail, site or messenger of a CRM multifield. id is the portal row id, needed to
// update or delete that row; empty for a new one.
struct FieldMultifieldItem {
    QString id;
    QString valueType; // "WORK", "MOBILE", "HOME"…; allowed ones are FieldDescriptor::valueTypes
    QString value;

    bool operator==(const FieldMultifieldItem &other) const
    {
        return id == other.id && valueType == other.valueType && value == other.value;
    }
};

} // namespace bx
