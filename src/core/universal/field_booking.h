#pragma once

#include <QDateTime>
#include <QString>

namespace bx {

// One slot of a "resourcebooking" userfield: who or what is booked, when, for which service.
struct FieldBooking {
    QString id;           // portal booking id; empty for a new one
    QString resourceType; // "user" or a resource type code
    QString resourceId;
    QDateTime start{};
    QDateTime end{};
    QString service{};

    bool operator==(const FieldBooking &other) const
    {
        return id == other.id && resourceType == other.resourceType && resourceId == other.resourceId
            && start == other.start && end == other.end && service == other.service;
    }
};

} // namespace bx
