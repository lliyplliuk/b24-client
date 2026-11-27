#include "cloud/chats_module.h"

#include "cloud/chats_service.h"
#include "cloud/pull_router.h"
#include "core/operations.h"

namespace bx {

void ChatsModule::reset()
{
    m_service.reset();
}

void ChatsModule::registerPull(PullRouter &router)
{
    router.subscribe(QLatin1String("im"), [this](const PullEvent &event) {
        m_service.handleImPull(event.command, event.params, event.extra, event.messageId);
    });
}

void ChatsModule::operationFailed(const QString &operation, const QString &)
{
    if (operation == operationKey(OperationKind::ChatHistoryIdentity))
        m_service.resumeHistoriesWithIdentity();
}

} // namespace bx
