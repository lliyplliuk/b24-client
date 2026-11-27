#pragma once

#include "cloud/cloud_module.h"

namespace bx {

class ChatsService;

// Thin adapter: registers the existing ChatsService in CloudBackend's module list.
class ChatsModule final : public CloudModule {
public:
    explicit ChatsModule(ChatsService &service) : m_service(service) {}

    QLatin1String moduleId() const override { return QLatin1String("chats"); }
    void reset() override;
    void registerOperations(OperationCatalog &) override {} // built-in operations name this module
    void registerPull(PullRouter &router) override;
    void operationFailed(const QString &operation, const QString &detail) override;

private:
    ChatsService &m_service;
};

} // namespace bx
