#include "cloud/notifications_module.h"

#include "cloud/notifications_service.h"

namespace bx {

void NotificationsModule::reset()
{
    m_service.resetSettings();
    m_service.reset();
}

void NotificationsModule::operationFailed(const QString &operation, const QString &)
{
    m_service.handleOperationFailure(operation);
}

} // namespace bx
