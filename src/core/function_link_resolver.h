#pragma once

#include "core/link_resolver.h"

#include <functional>
#include <utility>

namespace bx {

// A resolver that is a single function, for the families that need no state.
class FunctionLinkResolver final : public LinkResolver {
public:
    using Function = std::function<std::optional<NavTarget>(const QUrl &portal, const QUrl &url)>;

    explicit FunctionLinkResolver(Function function) : m_function(std::move(function)) {}
    std::optional<NavTarget> resolve(const QUrl &portal, const QUrl &url) const override
    {
        return m_function(portal, url);
    }

private:
    Function m_function;
};

} // namespace bx
