#pragma once

#include "cloud/watch_handle.h"

#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QTimer>

#include <functional>
#include <map>

namespace bx {

struct OperationSpec;

// Pull tag watches. Many module events reach only users who watch a tag; the portal adds the
// watch on its side when data is loaded by a subscribing action, and the client keeps it alive
// with pull.watch.extend like the portal web client (pull.client.js). A module holds the tag
// returned by its loader while the view is open:
// - every tunables::kPullWatchExtendIntervalMs all held tags are extended;
// - a tag the portal reports as not extended (tag -> false) calls its holders' resubscribe,
//   which reloads the data with the same subscribing action;
// - after the pull socket reconnects every holder resubscribes (events may have been missed);
// - reset() (account change, stop) drops all holds; their handles become inert.
// Request and reply shape — check on the portal (Ж-3): pull.watch.extend{TAGS[]} -> {tag: bool}.
class PullWatches final : public QObject {
    Q_OBJECT

public:
    using ExtendReply = std::function<void(const QJsonObject &result)>;
    using ExtendRequest = std::function<void(const QStringList &tags, ExtendReply reply)>;

    // The pull.watch.extend operation; CloudBackend registers it in its operation catalog.
    static const OperationSpec &extendOperation();

    explicit PullWatches(ExtendRequest request, QObject *parent = nullptr);

    [[nodiscard]] WatchHandle hold(const QString &tag, std::function<void()> resubscribe);
    // Held tags, sorted and unique.
    QStringList tags() const;
    void pullReconnected();
    void reset();

private:
    friend class WatchHandle;
    struct Hold {
        QString tag;
        std::function<void()> resubscribe;
    };

    bool isHeld(quint64 id) const { return m_holds.count(id) != 0; }
    void release(quint64 id);
    void extend();
    void resubscribe(const std::function<bool(const Hold &)> &matches);

    ExtendRequest m_request;
    QTimer m_extend;
    std::map<quint64, Hold> m_holds;
    quint64 m_nextId = 0;
    quint64 m_generation = 0;
};

} // namespace bx
