#pragma once

#include <QLockFile>

namespace bx {

// The first instance owns the lock until this guard is destroyed.
class SingleInstance {
public:
    enum Status { First, AlreadyRunning, Error };

    SingleInstance();
    Status status() const { return m_status; }

private:
    QLockFile m_lock;
    Status m_status = Error;
};

} // namespace bx
