#pragma once

#include "app/sections.h"
#include "core/demo_backend.h"
#include "core/domain_api.h"
#include "ui/main_window.h"
#include "ui/section_registry.h"

#include <QString>

#include <functional>
#include <memory>

namespace bx::test {

// Scaffold for the test of a new workspace section: a MainWindow over a DemoBackend whose registry
// holds the application's built-in sections (MainWindow still reads the legacy panels they create)
// followed by the section under test. A test supplies the domain (a hand-written stub) and the
// section factory; no copy of the window and registry set-up is needed.
//
//   SectionHarness harness(QStringLiteral("calendar"), [](const ui::SectionContext &c) { ... });
//   harness.addDomain(&stubCalendarApi);
//   auto &window = harness.window();
class SectionHarness final {
public:
    using Factory = std::function<ui::Section *(const ui::SectionContext &)>;

    SectionHarness(const QString &sectionId, Factory factory, const QString &title = QStringLiteral("Тест"))
    {
        app::registerSections(m_registry);
        ui::SectionDescriptor descriptor;
        descriptor.id = sectionId;
        descriptor.title = title;
        descriptor.create = std::move(factory);
        m_registry.add(std::move(descriptor));
    }

    // Mutable until window() is first called; the section is offered only with its domain registered.
    ui::SectionRegistry &registry() { return m_registry; }
    DemoBackend &backend() { return m_backend; }
    // Not owned: the test keeps the double alive for as long as the window.
    void addDomain(DomainApi *api) { m_backend.domains().add(api); }

    // The workspace over the registry; created on first use, after the domains are registered.
    MainWindow &window()
    {
        if (!m_window)
            m_window = std::make_unique<MainWindow>(&m_backend, m_registry);
        return *m_window;
    }

private:
    DemoBackend m_backend;
    ui::SectionRegistry m_registry;
    std::unique_ptr<MainWindow> m_window;
};

} // namespace bx::test
