#pragma once

#include "app/sections.h"
#include "ui/section_registry.h"

namespace bx::test {

// The application's sections in a registry owned by the tests.
inline const ui::SectionRegistry &workspaceSections()
{
    static const ui::SectionRegistry registry = [] {
        ui::SectionRegistry sections;
        app::registerSections(sections);
        return sections;
    }();
    return registry;
}

} // namespace bx::test
