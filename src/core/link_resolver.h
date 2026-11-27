#pragma once

#include "core/nav_target.h"

#include <QUrl>

#include <optional>

namespace bx {

// Recognises one family of portal URLs. Each section registers its own.
class LinkResolver {
public:
    virtual ~LinkResolver() = default;
    // `portal` is the origin of the signed-in portal; foreign origins resolve to nothing.
    virtual std::optional<NavTarget> resolve(const QUrl &portal, const QUrl &url) const = 0;
};

} // namespace bx
