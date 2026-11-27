#pragma once

#include "cloud/cloud_module.h"

namespace bx {

class ProjectsService;

// Thin adapter: registers the existing ProjectsService in CloudBackend's module list.
class ProjectsModule final : public CloudModule {
public:
    explicit ProjectsModule(ProjectsService &service) : m_service(service) {}

    QLatin1String moduleId() const override { return QLatin1String("projects"); }
    void reset() override;
    void registerOperations(OperationCatalog &) override {} // built-in operations name this module
    bool isCurrentResponse(const ParsedOperation &operation, const QString &key) const override;
    void visibleAreasChanged(const QSet<QString> &areas) override;

private:
    ProjectsService &m_service;
};

} // namespace bx
