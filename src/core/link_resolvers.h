#pragma once

#include "core/link_resolver.h"

#include <memory>
#include <vector>

namespace bx {

// Ordered set of portal link recognisers; the first one that knows the URL wins.
class LinkResolvers {
public:
    void add(std::unique_ptr<LinkResolver> resolver);
    std::optional<NavTarget> resolve(const QUrl &portal, const QUrl &url) const;

private:
    std::vector<std::unique_ptr<LinkResolver>> m_resolvers;
};

} // namespace bx
