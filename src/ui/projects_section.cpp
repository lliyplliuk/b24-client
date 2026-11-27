#include "ui/projects_section.h"

#include "ui/legacy_section_host.h"
#include "ui/projects_panel.h"
#include "ui/section_registry.h"
#include "core/visible_areas.h"

namespace bx::ui {

ProjectsSection::ProjectsSection(const SectionContext &context)
    : m_host(LegacySectionHost::of(context))
    , m_backend(context.backend)
    , m_panel(new ProjectsPanel(context.backend, m_host.projectsWorkspace(), context.parent))
{
    connect(m_panel, &ProjectsPanel::statusChanged, this, &Section::statusChanged);
    connect(m_panel, &ProjectsPanel::avatarsRequested, this, &Section::avatarsRequested);
    connect(m_panel, &ProjectsPanel::avatarRowsChanged, this, &Section::avatarRowsChanged);
    connect(m_panel, &ProjectsPanel::taskRequested, this, &Section::taskRequested);
    connect(m_panel, &ProjectsPanel::refreshRequested, this, &Section::refreshRequested);
    connect(m_panel, &ProjectsPanel::sectionRequested, this, [this] { emit showRequested(true); });
}

QWidget *ProjectsSection::widget() const
{
    return m_panel;
}

void ProjectsSection::activate()
{
    m_panel->setSectionActive(true);
}

void ProjectsSection::deactivate()
{
    m_panel->setSectionActive(false);
}

void ProjectsSection::shown()
{
    m_panel->resumeSearch();
}

void ProjectsSection::refresh(SectionRefresh kind)
{
    m_panel->refresh(kind == SectionRefresh::Full);
    m_host.refreshTaskCard();
}

void ProjectsSection::resetAccount(bool previousAccount)
{
    m_panel->resetAccount(previousAccount);
    if (previousAccount)
        m_panel->resetTaskChats();
}

bool ProjectsSection::handleFailure(SectionFailure &failure)
{
    return m_panel->handleFailure(failure.operation, failure.kind, failure.ids, failure.reason, failure.footer);
}

void ProjectsSection::accountScopeChanged()
{
    m_panel->updateColumnWidthContext(m_backend->settingsScope());
}

void registerProjectsSection(SectionRegistry &registry)
{
    registry.add({QString(area::projects), QStringLiteral("Проекты"), {}, Glyph::Projects,
                  [](const SectionContext &context) { return new ProjectsSection(context); }});
}

} // namespace bx::ui
