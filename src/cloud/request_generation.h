#pragma once

#include <QHash>
#include <QString>

namespace bx {

// Freshness of repeated reads by key: a new request for a key makes older responses stale.
// Modules use it from CloudModule::isCurrentResponse instead of keeping their own counters.
class RequestGeneration {
public:
    quint64 begin(const QString &key);                        // new generation, the previous one is stale
    bool isCurrent(const QString &key, quint64 generation) const;
    void reset();                                             // account change: every generation is stale

private:
    QHash<QString, quint64> m_current;
    quint64 m_next = 0;   // never reused, so a reset cannot revive an old generation
};

} // namespace bx
