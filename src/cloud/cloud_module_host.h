#pragma once

#include "cloud/cloud_service_context.h"

#include <QSet>
#include <QString>

#include <functional>

namespace bx {

class PullWatches;

// Everything a cloud module receives from CloudBackend. Grows with the shared cloud services
// (operation catalog, pull router, counters, files) as they appear.
class CloudModuleHost : public virtual SessionStateHost {
public:
    virtual PortalHttp &http() = 0;
    // Re-checks the portal session after a rejected request; onConfirmed(true) once it is valid.
    virtual void confirmSession(quint64 revision, std::function<void(bool)> onConfirmed = {}) = 0;
    virtual CloudServiceContext &context() = 0;    // portal origin, current user, shape failures, avatars
    virtual const QSet<QString> &visibleAreas() const = 0;
    virtual PullWatches &watches() = 0;            // pull tag watches kept alive for open views

protected:
    ~CloudModuleHost() override = default;
};

} // namespace bx
