#pragma once

#include "cloud/pull_event.h"

#include <QHash>
#include <QLatin1String>
#include <QString>

#include <functional>
#include <vector>

namespace bx {

// How a command route shares its command with the module-wide routes of the same module.
enum class PullDelivery {
    Shared,     // module-wide routes still receive the command after the command routes
    Exclusive,  // the command belongs to its command routes only
};

// Table of pull routes: module_id (and optionally command) -> subscribers. PullChannel decodes
// socket frames and dispatches them here; cloud modules subscribe in CloudModule::registerPull,
// so a new module needs no change in PullChannel.
class PullRouter {
public:
    using Handler = std::function<void(const PullEvent &)>;

    // Every command of the module that no exclusive command route claims.
    void subscribe(QLatin1String module, Handler handler);
    // One command of the module. Command routes run before module-wide routes, in subscription order.
    void subscribe(QLatin1String module, QLatin1String command, Handler handler,
                   PullDelivery delivery = PullDelivery::Shared);
    // False when no route takes the event: it is logged and ignored (the one path for unknown modules).
    bool dispatch(const PullEvent &event) const;

private:
    struct Route {
        Handler handler;
        PullDelivery delivery;
    };
    QHash<QString, std::vector<Handler>> m_modules;
    QHash<QString, QHash<QString, std::vector<Route>>> m_commands;
};

} // namespace bx
