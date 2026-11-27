#pragma once

#include "core/universal/entity_search.h"

namespace bx {

// The stand-in until a section brings a real entity search: every search fails with a plain text,
// so a link editor still shows and removes what is chosen.
class UnavailableEntitySearch final : public EntitySearch {
public:
    void search(const QStringList &entityTypes, const QString &query, Answer answer) override;
    static QString errorText();
};

} // namespace bx
