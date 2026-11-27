#include "cloud/projects_module.h"

#include "cloud/projects_service.h"
#include "core/operation_catalog.h"
#include "core/visible_areas.h"

namespace bx {

void ProjectsModule::reset()
{
    m_service.reset();
}

bool ProjectsModule::isCurrentResponse(const ParsedOperation &operation, const QString &key) const
{
    return m_service.isCurrentResponse(operation.kind, key, OperationCatalog::key(*operation.spec, operation.ids));
}

void ProjectsModule::visibleAreasChanged(const QSet<QString> &areas)
{
    if (areas.contains(area::projects))
        m_service.refreshUnreadCounts();
}

} // namespace bx
