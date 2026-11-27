#include "cloud/employees/employee_request.h"

#include "core/employees/employee_filter.h"
#include "core/employees/employee_schema.h"

using namespace Qt::StringLiterals;

namespace bx {

namespace {

// REST sort keys of the sortable columns.
QString sortKey(const QString &field)
{
    if (field == employee_field::name)
        return u"LAST_NAME"_s;
    if (field == employee_field::position)
        return u"WORK_POSITION"_s;
    return {};
}

void addCursor(PortalHttp::Fields &fields, const QString &cursor)
{
    if (!cursor.isEmpty())
        fields.append({u"start"_s, cursor});
}

} // namespace

std::optional<EmployeeRequest> EmployeeRequest::forQuery(const RecordQuery &query, const QString &cursor)
{
    EmployeeRequest request;
    const QString search = query.search.trimmed();
    request.method = search.isEmpty() ? u"user.get"_s : u"user.search"_s;
    // Working employees only: no dismissed users, extranet users, bots or e-mail users.
    request.fields = {{u"FILTER[ACTIVE]"_s, u"Y"_s}, {u"FILTER[USER_TYPE]"_s, u"employee"_s}};
    if (!search.isEmpty())
        request.fields.append({u"FILTER[FIND]"_s, search});
    const EmployeeFilter filter = EmployeeFilter::fromFilters(query.filters);
    if (!filter.departmentId.isEmpty())
        request.fields.append({u"FILTER[UF_DEPARTMENT]"_s, filter.departmentId});
    if (filter.onlineOnly)
        request.fields.append({u"FILTER[IS_ONLINE]"_s, u"Y"_s});
    request.absentOnly = filter.absentOnly;
    if (!query.sortField.isEmpty()) {
        const QString key = sortKey(query.sortField);
        if (key.isEmpty())
            return std::nullopt;
        request.fields.append({u"SORT"_s, key});
        request.fields.append({u"ORDER"_s, query.descending ? u"DESC"_s : u"ASC"_s});
    }
    addCursor(request.fields, cursor);
    return request;
}

EmployeeRequest EmployeeRequest::forUser(const QString &id)
{
    EmployeeRequest request;
    request.method = u"user.get"_s;
    request.fields = {{u"FILTER[ID]"_s, id}};
    return request;
}

EmployeeRequest EmployeeRequest::forDepartments(const QString &cursor)
{
    EmployeeRequest request;
    request.method = u"department.get"_s;
    request.fields = {{u"sort"_s, u"SORT"_s}, {u"order"_s, u"ASC"_s}};
    addCursor(request.fields, cursor);
    return request;
}

EmployeeRequest EmployeeRequest::forMessengerUsers(const QStringList &ids)
{
    EmployeeRequest request;
    request.method = u"im.user.list.get"_s;
    // Indexed as the chats read the same method (ChatsService::hydrateRecentUserStatuses).
    for (const QString &id : ids)
        request.fields.append({u"ID[%1]"_s.arg(request.fields.size()), id});
    return request;
}

} // namespace bx
