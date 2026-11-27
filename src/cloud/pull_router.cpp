#include "cloud/pull_router.h"

#include <QLoggingCategory>

#include <utility>

namespace bx {

namespace {

Q_LOGGING_CATEGORY(pullLog, "bitrix24.pull")

} // namespace

void PullRouter::subscribe(QLatin1String module, Handler handler)
{
    m_modules[QString(module)].push_back(std::move(handler));
}

void PullRouter::subscribe(QLatin1String module, QLatin1String command, Handler handler, PullDelivery delivery)
{
    m_commands[QString(module)][QString(command)].push_back({std::move(handler), delivery});
}

bool PullRouter::dispatch(const PullEvent &event) const
{
    bool delivered = false;
    bool exclusive = false;
    if (const auto commands = m_commands.constFind(event.module); commands != m_commands.cend()) {
        if (const auto routes = commands->constFind(event.command); routes != commands->cend()) {
            // Copies: a handler may subscribe more routes while it runs.
            const auto handlers = *routes;
            for (const auto &route : handlers) {
                route.handler(event);
                delivered = true;
                exclusive = exclusive || route.delivery == PullDelivery::Exclusive;
            }
        }
    }
    if (!exclusive) {
        if (const auto routes = m_modules.constFind(event.module); routes != m_modules.cend()) {
            const auto handlers = *routes;
            for (const auto &handler : handlers) {
                handler(event);
                delivered = true;
            }
        }
    }
    if (!delivered)
        qCDebug(pullLog) << "Unrouted pull event" << event.module << event.command;
    return delivered;
}

} // namespace bx
