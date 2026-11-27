#include "cloud/operation_dispatcher.h"

#include "cloud/cloud_module.h"
#include "core/operation_catalog.h"

namespace bx {

void OperationDispatcher::add(CloudModule &module)
{
    Q_ASSERT_X(!m_modules.contains(module.moduleId()), "OperationDispatcher::add", "duplicate module id");
    m_modules.insert(module.moduleId(), &module);
}

CloudModule *OperationDispatcher::owner(const ParsedOperation &operation) const
{
    if (!operation.spec || operation.spec->owner.isEmpty())
        return nullptr;
    return m_modules.value(operation.spec->owner);
}

bool OperationDispatcher::isCurrentResponse(const ParsedOperation &operation, const QString &key) const
{
    const auto *module = owner(operation);
    return !module || module->isCurrentResponse(operation, key);
}

} // namespace bx
