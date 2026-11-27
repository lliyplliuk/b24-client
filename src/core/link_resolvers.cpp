#include "core/link_resolvers.h"

namespace bx {

void LinkResolvers::add(std::unique_ptr<LinkResolver> resolver)
{
    if (resolver)
        m_resolvers.push_back(std::move(resolver));
}

std::optional<NavTarget> LinkResolvers::resolve(const QUrl &portal, const QUrl &url) const
{
    for (const auto &resolver : m_resolvers) {
        if (auto target = resolver->resolve(portal, url))
            return target;
    }
    return std::nullopt;
}

} // namespace bx
