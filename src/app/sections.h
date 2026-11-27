#pragma once

namespace bx::ui { class SectionRegistry; }

namespace bx::app {

// The single list of workspace sections, in rail order. The application builds the registry
// here, at its composition root, and hands it to MainWindow.
void registerSections(ui::SectionRegistry &registry);

} // namespace bx::app
