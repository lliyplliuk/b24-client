#pragma once

#include "cloud/cloud_module.h"

namespace bx {

class NotificationsService;

// Thin adapter: registers the existing NotificationsService in CloudBackend's module list.
class NotificationsModule final : public CloudModule {
public:
    explicit NotificationsModule(NotificationsService &service) : m_service(service) {}

    QLatin1String moduleId() const override { return QLatin1String("notifications"); }
    void reset() override;
    void registerOperations(OperationCatalog &) override {} // built-in operations name this module
    void registerPull(PullRouter &router) override;
    void operationFailed(const QString &operation, const QString &detail) override;

private:
    NotificationsService &m_service;
};

} // namespace bx
