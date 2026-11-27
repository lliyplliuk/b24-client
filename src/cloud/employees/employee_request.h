#pragma once

#include "cloud/portal_http.h"
#include "core/universal/record_query.h"

#include <QString>

#include <optional>

namespace bx {

// One REST read of the employee list: the method, its form fields and what the portal cannot filter
// itself. Built from the list's RecordQuery and cursor by forQuery(); the one place that knows the
// REST names of the list's search, filters and sort.
// TODO(проверить на портале, Ж-4): the parameter names follow the REST documentation (user.get,
// user.search: FILTER[…], SORT, ORDER, start); none is checked on the live portal yet.
struct EmployeeRequest {
    QString method;             // "user.get" or, with a search text, "user.search"
    PortalHttp::Fields fields;
    // REST has no absence filter: the source keeps only absent employees of each page itself.
    bool absentOnly = false;

    QString path() const { return QStringLiteral("/rest/%1.json").arg(method); }

    // nullopt: the query sorts by a field REST cannot sort by.
    static std::optional<EmployeeRequest> forQuery(const RecordQuery &query, const QString &cursor);
    // One employee by id (RecordSource::requestRecord).
    static EmployeeRequest forUser(const QString &id);
    // A page of company departments (department.get); cursor as for the list.
    static EmployeeRequest forDepartments(const QString &cursor);
    // The messenger's data of these users (im.user.list.get): absence, last activity, applications.
    static EmployeeRequest forMessengerUsers(const QStringList &ids);
};

} // namespace bx
