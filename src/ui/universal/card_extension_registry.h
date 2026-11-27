#pragma once

#include "core/universal/entity_key.h"
#include "ui/universal/card_extension.h"

#include <functional>
#include <memory>
#include <vector>

namespace bx::ui {

using CardExtensionFactory = std::function<std::unique_ptr<CardExtension>()>;

// Which card extensions an entity has. A section registers a factory per entity; every card of that
// entity makes its own extensions from it, in registration order. A registration with an empty scope
// covers every scope of the domain and type (all CRM deal categories); one with a scope only that one.
class CardExtensionRegistry {
public:
    void add(const EntityKey &entity, CardExtensionFactory factory);
    std::vector<std::unique_ptr<CardExtension>> create(const EntityKey &entity) const;
    bool covers(const EntityKey &entity) const;

private:
    struct Entry {
        EntityKey entity;
        CardExtensionFactory factory;
    };
    static bool matches(const EntityKey &registered, const EntityKey &entity);

    std::vector<Entry> m_entries;
};

} // namespace bx::ui
