#pragma once

#include "core/link_resolvers.h"
#include "ui/glyphs.h"
#include "ui/section.h"

#include <QString>

#include <functional>

namespace bx::ui {

struct SectionDescriptor {
    QString id;                                      // stable string id: "chats", "projects"…
    QString title;                                   // rail item text, tooltip and accessible name
    QString railCaption;                             // shorter rail caption; empty means title
    Glyph icon = Glyph::Chat;
    std::function<Section *(const SectionContext &)> create;
    std::function<void(LinkResolvers &)> registerLinks;   // portal URLs the section recognises; optional
    // Whether the backend offers this section (its domain is registered); empty means always.
    std::function<bool(Backend &)> available;
};

} // namespace bx::ui
