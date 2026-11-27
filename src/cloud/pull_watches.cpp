#include "cloud/pull_watches.h"

#include "core/operation_catalog.h"
#include "core/tunables.h"

#include <QPointer>

#include <utility>
#include <vector>

namespace bx {

const OperationSpec &PullWatches::extendOperation()
{
    // Background upkeep: a failure stays silent and the next period tries again; no repeats.
    static constexpr OperationSpec spec(QLatin1String("pull-watch-extend"), 0, RequestPolicy::Optional,
                                        OperationAccess::Service, false, false, QLatin1String(), nullptr);
    return spec;
}

PullWatches::PullWatches(ExtendRequest request, QObject *parent)
    : QObject(parent), m_request(std::move(request)), m_extend(this)
{
    m_extend.setObjectName(QStringLiteral("pull-watch-extend"));
    m_extend.setInterval(tunables::kPullWatchExtendIntervalMs);
    m_extend.setTimerType(Qt::VeryCoarseTimer);
    connect(&m_extend, &QTimer::timeout, this, &PullWatches::extend);
}

WatchHandle PullWatches::hold(const QString &tag, std::function<void()> resubscribe)
{
    const auto id = ++m_nextId;
    m_holds.emplace(id, Hold{tag, std::move(resubscribe)});
    if (!m_extend.isActive())
        m_extend.start();
    return WatchHandle(this, id);
}

QStringList PullWatches::tags() const
{
    QStringList result;
    for (const auto &[id, hold] : m_holds) {
        Q_UNUSED(id)
        if (!result.contains(hold.tag))
            result.append(hold.tag);
    }
    result.sort();
    return result;
}

void PullWatches::pullReconnected()
{
    resubscribe([](const Hold &) { return true; });
}

void PullWatches::reset()
{
    ++m_generation;
    m_holds.clear();
    m_extend.stop();
}

void PullWatches::release(quint64 id)
{
    m_holds.erase(id);
    if (m_holds.empty())
        m_extend.stop();
}

void PullWatches::extend()
{
    const auto held = tags();
    if (held.isEmpty() || !m_request)
        return;
    const QPointer<PullWatches> self(this);
    const auto generation = m_generation;
    m_request(held, [self, generation](const QJsonObject &result) {
        if (!self || generation != self->m_generation)
            return;
        // Like the web client: only a tag the portal answers falsy lost its watch.
        self->resubscribe([&result](const Hold &hold) {
            const auto value = result.value(hold.tag);
            return !value.isUndefined() && !value.toVariant().toBool();
        });
    });
}

void PullWatches::resubscribe(const std::function<bool(const Hold &)> &matches)
{
    // Callbacks may hold or release watches while they run, so they are collected first.
    std::vector<std::pair<quint64, std::function<void()>>> callbacks;
    for (const auto &[id, hold] : m_holds) {
        if (hold.resubscribe && matches(hold))
            callbacks.emplace_back(id, hold.resubscribe);
    }
    const auto generation = m_generation;
    for (const auto &[id, callback] : callbacks) {
        if (generation != m_generation)
            return;
        if (isHeld(id))
            callback();
    }
}

} // namespace bx
