#include "core/universal/record_source.h"

namespace bx {

RecordSource::RecordSource(QObject *parent) : QObject(parent) {}

RecordSource::~RecordSource() = default;

void RecordSource::cancel(quint64 request)
{
    if (request >= m_firstLive && request < m_next)
        m_cancelled.insert(request);
}

void RecordSource::reset()
{
    m_firstLive = m_next;
    m_cancelled.clear();
}

quint64 RecordSource::beginRequest() { return m_next++; }

bool RecordSource::settle(quint64 request)
{
    const bool cancelled = m_cancelled.remove(request);
    return !cancelled && request >= m_firstLive;
}

} // namespace bx
