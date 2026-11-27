#pragma once

#include <QLatin1String>
#include <QSet>
#include <QString>

namespace bx {

// One portal section inside CloudBackend. The backend keeps a list of modules and drives
// account reset, failures and visible areas through it instead of hand-written lists.
class CloudModule {
public:
    virtual ~CloudModule() = default;

    virtual QLatin1String moduleId() const = 0;
    // The account scope changed or the backend stopped: drop everything tied to the account.
    virtual void reset() = 0;
    // The workspace now shows these areas (core/visible_areas.h).
    virtual void visibleAreasChanged(const QSet<QString> &areas) { Q_UNUSED(areas) }
    // Every failed operation reaches every module; a module reacts only to its own operations.
    virtual void operationFailed(const QString &operation, const QString &detail)
    {
        Q_UNUSED(operation) Q_UNUSED(detail)
    }
};

} // namespace bx
