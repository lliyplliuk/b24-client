#pragma once

#include "core/domain_api.h"

namespace bx {

class RecordSource;

// Domain «Сотрудники»: the company's employees as records of employeeSchema() through the universal
// record source (search, filters by department, presence and absence — EmployeeFilter, paging by
// cursor). The list is read-only; the profile (С2), the company structure (С3) and invitations (С4)
// come as further operations of this domain.
class EmployeesApi : public DomainApi {
    Q_OBJECT
public:
    static constexpr QLatin1String id{"employees"};

    explicit EmployeesApi(QObject *parent = nullptr);
    ~EmployeesApi() override;

    QLatin1String domainId() const override { return id; }

    // Owned by the domain and alive as long as it is.
    virtual RecordSource *records() = 0;
};

} // namespace bx
