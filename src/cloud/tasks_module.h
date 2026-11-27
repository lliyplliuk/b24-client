#pragma once

#include "cloud/cloud_module.h"

namespace bx {

class TasksService;

// Thin adapter: registers the existing TasksService in CloudBackend's module list.
class TasksModule final : public CloudModule {
public:
    explicit TasksModule(TasksService &service) : m_service(service) {}

    QLatin1String moduleId() const override { return QLatin1String("tasks"); }
    void reset() override;
    void registerOperations(OperationCatalog &) override {} // built-in operations name this module
    void operationFailed(const QString &operation, const QString &detail) override;

private:
    TasksService &m_service;
};

} // namespace bx
