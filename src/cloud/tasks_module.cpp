#include "cloud/tasks_module.h"

#include "cloud/tasks_service.h"

namespace bx {

void TasksModule::reset()
{
    m_service.reset();
}

void TasksModule::operationFailed(const QString &operation, const QString &)
{
    m_service.handleOperationFailure(operation);
}

} // namespace bx
