#include "core/universal/unavailable_entity_search.h"

namespace bx {

void UnavailableEntitySearch::search(const QStringList &entityTypes, const QString &query, Answer answer)
{
    Q_UNUSED(entityTypes);
    Q_UNUSED(query);
    if (answer)
        answer({}, errorText());
}

QString UnavailableEntitySearch::errorText() { return QStringLiteral("Поиск пока недоступен"); }

} // namespace bx
