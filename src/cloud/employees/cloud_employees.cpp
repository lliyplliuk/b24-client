#include "cloud/employees/cloud_employees.h"

#include "cloud/employees/cloud_employee_source.h"

namespace bx {

CloudEmployees::CloudEmployees(CloudModuleHost &host) : m_source(new CloudEmployeeSource(host, this)) {}

CloudEmployees::~CloudEmployees() = default;

RecordSource *CloudEmployees::records()
{
    return m_source;
}

void CloudEmployees::reset()
{
    m_source->reset();
}

void CloudEmployees::registerOperations(OperationCatalog &catalog)
{
    CloudEmployeeSource::registerOperations(catalog);
}

} // namespace bx
