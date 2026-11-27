#pragma once

#include "core/universal/field_filter.h"

#include <QString>
#include <QVector>

namespace bx {

// The filters of the employee list: one department, only those online, only those absent. It is
// the one translation between the filter bar and RecordQuery::filters, both ways, so the view and
// every source read the same filters the same way.
struct EmployeeFilter {
    QString departmentId{}; // empty: every department
    bool onlineOnly = false;
    bool absentOnly = false;

    bool isEmpty() const { return departmentId.isEmpty() && !onlineOnly && !absentOnly; }
    QVector<FieldFilter> toFilters() const;
    // Filters on other fields, and values other than the ones toFilters makes, are ignored.
    static EmployeeFilter fromFilters(const QVector<FieldFilter> &filters);

    bool operator==(const EmployeeFilter &other) const
    {
        return departmentId == other.departmentId && onlineOnly == other.onlineOnly && absentOnly == other.absentOnly;
    }
    bool operator!=(const EmployeeFilter &other) const { return !(*this == other); }
};

} // namespace bx
