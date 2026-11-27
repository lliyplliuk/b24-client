#include "cloud/request_generation.h"

namespace bx {

quint64 RequestGeneration::begin(const QString &key)
{
    const auto generation = ++m_next;
    m_current.insert(key, generation);
    return generation;
}

bool RequestGeneration::isCurrent(const QString &key, quint64 generation) const
{
    const auto current = m_current.constFind(key);
    return current != m_current.cend() && *current == generation;
}

void RequestGeneration::reset()
{
    m_current.clear();
}

} // namespace bx
