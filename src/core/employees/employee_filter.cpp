#include "core/employees/employee_filter.h"

#include "core/employees/employee_schema.h"

namespace bx {

QVector<FieldFilter> EmployeeFilter::toFilters() const
{
    QVector<FieldFilter> filters;
    if (!departmentId.isEmpty())
        filters.append(FieldFilter{employee_field::department, FieldValue::reference(FieldType::Department, departmentId)});
    if (onlineOnly)
        filters.append(FieldFilter{employee_field::online, FieldValue::boolean(true)});
    if (absentOnly)
        filters.append(FieldFilter{employee_field::absent, FieldValue::boolean(true)});
    return filters;
}

EmployeeFilter EmployeeFilter::fromFilters(const QVector<FieldFilter> &filters)
{
    EmployeeFilter filter;
    for (const FieldFilter &item : filters) {
        if (item.value.isEmpty())
            continue;
        if (item.field == employee_field::department && item.value.type() == FieldType::Department)
            filter.departmentId = item.value.toId();
        else if (item.field == employee_field::online && item.value.type() == FieldType::Boolean)
            filter.onlineOnly = item.value.toBool();
        else if (item.field == employee_field::absent && item.value.type() == FieldType::Boolean)
            filter.absentOnly = item.value.toBool();
    }
    return filter;
}

} // namespace bx
