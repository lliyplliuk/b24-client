#pragma once

#include <QString>

namespace bx {

// One variant of an Enumeration, Status or Category field. Vector order is display order.
struct FieldOption {
    QString id;
    QString title;
    QString color{};     // stages: "#39A8EF"
    QString semantics{}; // stages: "P" in progress, "S" success, "F" failure
    QString xmlId{};     // userfield enum XML_ID: stable code that survives renames
    bool isDefault = false;

    bool operator==(const FieldOption &other) const
    {
        return id == other.id && title == other.title && color == other.color && semantics == other.semantics
            && xmlId == other.xmlId && isDefault == other.isDefault;
    }
};

} // namespace bx
