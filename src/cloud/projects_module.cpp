#include "cloud/projects_module.h"

#include "cloud/projects_service.h"
#include "core/visible_areas.h"

namespace bx {

void ProjectsModule::reset()
{
    m_service.reset();
}

void ProjectsModule::visibleAreasChanged(const QSet<QString> &areas)
{
    if (areas.contains(area::projects))
        m_service.refreshUnreadCounts();
}

} // namespace bx
