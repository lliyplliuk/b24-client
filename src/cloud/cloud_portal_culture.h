#pragma once

#include "cloud/cloud_module.h"
#include "core/portal_culture.h"

#include <functional>
#include <vector>

namespace bx {

class CloudModuleHost;

// Holds the portal culture of the signed-in user (core/portal_culture.h): the defaults until the
// settings arrive, then what calendar.settings.get says; back to the defaults with the account scope.
class CloudPortalCulture final : public CloudModule {
public:
    // `changed` runs whenever the culture becomes a different one (loaded or reset).
    CloudPortalCulture(CloudModuleHost &host, std::function<void()> changed);

    const PortalCulture &culture() const { return m_culture; }
    // One request: calendar.settings.get. Optional: a failure keeps the defaults silently. Does nothing
    // while a read is on its way or once the culture is loaded.
    void load();
    bool loaded() const { return m_loaded; }
    // Runs then() when the culture is loaded (a failed read counts: the defaults stay); starts the read if needed.
    void whenLoaded(std::function<void()> then);

    QLatin1String moduleId() const override;
    void reset() override;
    void registerOperations(OperationCatalog &catalog) override;

private:
    void apply(const PortalCulture &culture);
    void finish();

    CloudModuleHost &m_host;
    std::function<void()> m_changed;
    PortalCulture m_culture;
    quint64 m_revision = 0;
    bool m_loaded = false;
    bool m_loading = false;
    std::vector<std::function<void()>> m_waiters;
};

} // namespace bx
