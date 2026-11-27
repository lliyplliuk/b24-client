#pragma once

#include "core/universal/entity_search_hit.h"

#include <QStringList>
#include <QVector>

#include <functional>

namespace bx {

// Looks up entities by name for the field editors (people, departments, links to other entities).
// Implementations: the portal entity selector (ui.entityselector.doSearch, later), test doubles,
// UnavailableEntitySearch until a section has a real one.
class EntitySearch {
public:
    // Called once per search, possibly before search() returns. error is non-empty when the search
    // failed; hits are then empty.
    using Answer = std::function<void(const QVector<EntitySearchHit> &hits, const QString &error)>;

    virtual ~EntitySearch() = default;

    // entityTypes: what may be found ("user"; FieldDescriptor::linkEntityTypes). An empty query asks
    // for the initial suggestions (recent, favourites).
    virtual void search(const QStringList &entityTypes, const QString &query, Answer answer) = 0;
};

} // namespace bx
