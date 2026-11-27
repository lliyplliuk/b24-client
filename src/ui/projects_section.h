#pragma once

#include "ui/section.h"

namespace bx {

class ProjectsPanel;

namespace ui {

class LegacySectionHost;
class SectionRegistry;

// Section adapter over the existing projects panel.
class ProjectsSection final : public Section {
    Q_OBJECT
public:
    explicit ProjectsSection(const SectionContext &context);

    ProjectsPanel *panel() const { return m_panel; }
    QWidget *widget() const override;
    void activate() override;
    void deactivate() override;
    void shown() override;
    void refresh(SectionRefresh kind) override;
    void resetAccount(bool previousAccount) override;
    bool handleFailure(SectionFailure &failure) override;
    void accountScopeChanged() override;

private:
    LegacySectionHost &m_host;
    Backend *m_backend;
    ProjectsPanel *m_panel = nullptr;
};

void registerProjectsSection(SectionRegistry &registry);

} // namespace ui
} // namespace bx
