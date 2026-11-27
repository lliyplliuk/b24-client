#pragma once

#include "cloud/cloud_module.h"
#include "core/employees/employees_api.h"

namespace bx {

class CloudEmployeeSource;
class CloudModuleHost;

// «Сотрудники» on the portal: the module and its domain API in one object, as CloudCalendar. The
// records come from CloudEmployeeSource (REST user.get, user.search, department.get and the
// messenger's im.user.list.get; architecture 7.0 — web methods first, intranetmobile only where the
// web gives HTML). TODO(проверить на портале, Ж-4).
class CloudEmployees final : public EmployeesApi, public CloudModule {
    Q_OBJECT
public:
    explicit CloudEmployees(CloudModuleHost &host);
    ~CloudEmployees() override;

    RecordSource *records() override;

    QLatin1String moduleId() const override { return id; }
    DomainApi *api() override { return this; }
    void reset() override;
    void registerOperations(OperationCatalog &catalog) override;

private:
    CloudEmployeeSource *m_source;
};

} // namespace bx
