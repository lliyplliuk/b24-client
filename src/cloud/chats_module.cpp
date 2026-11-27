#include "cloud/chats_module.h"

#include "cloud/chats_service.h"
#include "core/operations.h"

namespace bx {

void ChatsModule::reset()
{
    m_service.reset();
}

void ChatsModule::operationFailed(const QString &operation, const QString &)
{
    if (operation == operationKey(OperationKind::ChatHistoryIdentity))
        m_service.resumeHistoriesWithIdentity();
}

} // namespace bx
