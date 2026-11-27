#pragma once

#include "core/operations.h"

#include <QHash>
#include <QString>

namespace bx {

class CloudModule;

// Routes per-operation questions to the module that owns the operation (OperationSpec::owner).
// Operations without an owner, or whose owner is not registered, belong to the backend itself.
class OperationDispatcher {
public:
    void add(CloudModule &module);
    CloudModule *owner(const ParsedOperation &operation) const;
    bool isCurrentResponse(const ParsedOperation &operation, const QString &key) const;

private:
    QHash<QString, CloudModule *> m_modules;
};

} // namespace bx
