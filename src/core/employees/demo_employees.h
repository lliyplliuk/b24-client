#pragma once

#include "core/employees/employees_api.h"
#include "core/models.h"

#include <QVector>

namespace bx {

class MemoryRecordSource;

// Employees of the demo: the backend's demo people (the same ids and names as chats, tasks and the
// calendar) in two departments, with positions, contacts, presence, an absence and application use.
// Records live in a MemoryRecordSource, so search, filters and sorting behave as the list expects.
class DemoEmployees final : public EmployeesApi {
    Q_OBJECT
public:
    explicit DemoEmployees(const QVector<Person> &people, QObject *parent = nullptr);

    RecordSource *records() override;

private:
    MemoryRecordSource *m_records;
};

} // namespace bx
