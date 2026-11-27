#pragma once

#include "ui/chat_panel.h"
#include "ui/notifications_panel.h"
#include "ui/projects_panel.h"
#include "ui/section.h"
#include "ui/section_host.h"

namespace bx::ui {

// Shell services the four panels that predate sections still take directly.
// New sections use only SectionHost; this interface shrinks as the panels migrate.
class LegacySectionHost : public SectionHost {
public:
    virtual ChatPanel::Workspace chatWorkspace() = 0;
    virtual ProjectsPanel::Workspace projectsWorkspace() = 0;
    virtual NotificationsPanel::Workspace notificationsWorkspace() = 0;
    virtual void refreshTaskCard() = 0;

    // The panels are built only by a shell that implements this interface.
    static LegacySectionHost &of(const SectionContext &context)
    {
        return dynamic_cast<LegacySectionHost &>(*context.host);
    }
};

} // namespace bx::ui
