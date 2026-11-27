#include "cloud/watch_handle.h"

#include "cloud/pull_watches.h"

#include <utility>

namespace bx {

WatchHandle::WatchHandle(PullWatches *owner, quint64 id) : m_owner(owner), m_id(id) {}

WatchHandle::WatchHandle(WatchHandle &&other) noexcept
    : m_owner(std::exchange(other.m_owner, nullptr)), m_id(std::exchange(other.m_id, 0))
{
}

WatchHandle &WatchHandle::operator=(WatchHandle &&other) noexcept
{
    if (this != &other) {
        release();
        m_owner = std::exchange(other.m_owner, nullptr);
        m_id = std::exchange(other.m_id, 0);
    }
    return *this;
}

WatchHandle::~WatchHandle()
{
    release();
}

bool WatchHandle::isActive() const
{
    return m_owner && m_owner->isHeld(m_id);
}

void WatchHandle::release()
{
    if (m_owner)
        m_owner->release(m_id);
    m_owner = nullptr;
    m_id = 0;
}

} // namespace bx
