#pragma once

#include <QPointer>

namespace bx {

class PullWatches;

// One held pull watch (PullWatches::hold). Releasing or destroying the handle stops extending
// the tag for this holder. Move-only; an account reset makes every handle inert.
class WatchHandle {
public:
    WatchHandle() = default;
    WatchHandle(PullWatches *owner, quint64 id);
    WatchHandle(WatchHandle &&other) noexcept;
    WatchHandle &operator=(WatchHandle &&other) noexcept;
    WatchHandle(const WatchHandle &) = delete;
    WatchHandle &operator=(const WatchHandle &) = delete;
    ~WatchHandle();

    bool isActive() const;
    void release();

private:
    QPointer<PullWatches> m_owner;
    quint64 m_id = 0;
};

} // namespace bx
