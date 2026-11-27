#include "ui/universal/card_extension_registry.h"

#include <utility>

namespace bx::ui {

bool CardExtensionRegistry::matches(const EntityKey &registered, const EntityKey &entity)
{
    return registered.domain == entity.domain && registered.type == entity.type
        && (registered.scope.isEmpty() || registered.scope == entity.scope);
}

void CardExtensionRegistry::add(const EntityKey &entity, CardExtensionFactory factory)
{
    if (factory)
        m_entries.push_back({entity, std::move(factory)});
}

std::vector<std::unique_ptr<CardExtension>> CardExtensionRegistry::create(const EntityKey &entity) const
{
    std::vector<std::unique_ptr<CardExtension>> out;
    for (const Entry &entry : m_entries)
        if (matches(entry.entity, entity))
            if (std::unique_ptr<CardExtension> extension = entry.factory())
                out.push_back(std::move(extension));
    return out;
}

bool CardExtensionRegistry::covers(const EntityKey &entity) const
{
    for (const Entry &entry : m_entries)
        if (matches(entry.entity, entity))
            return true;
    return false;
}

} // namespace bx::ui
