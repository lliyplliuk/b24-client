#include "cloud/notifications_module.h"

#include "cloud/notifications_service.h"
#include "cloud/pull_router.h"

namespace bx {

void NotificationsModule::reset()
{
    m_service.resetSettings();
    m_service.reset();
}

void NotificationsModule::registerPull(PullRouter &router)
{
    // Command routes run before the chats module's im route, so the notice is observed first.
    for (const auto *command : {"notify", "notifyAdd", "message", "messageChat"}) {
        router.subscribe(QLatin1String("im"), QLatin1String(command), [this](const PullEvent &event) {
            m_service.observePortalNotice(event.command, event.params);
        });
    }
}

void NotificationsModule::operationFailed(const QString &operation, const QString &)
{
    m_service.handleOperationFailure(operation);
}

} // namespace bx
