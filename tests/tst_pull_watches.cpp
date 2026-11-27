#include "cloud/pull_watches.h"
#include "core/tunables.h"

#include <QJsonObject>
#include <QTest>
#include <QTimer>

#include <utility>

using namespace bx;

class TestPullWatches : public QObject {
    Q_OBJECT

private slots:
    void extendsHeldTagsOnTheApprovedPeriod();
    void refusedTagResubscribesItsHolders();
    void releasedHandleStopsExtendingItsTag();
    void resetDropsHoldsAndIgnoresLateReplies();
    void reconnectResubscribesEveryHolder();
};

namespace {

// Records pull.watch.extend calls; a test answers them by hand.
struct FakeExtend {
    QList<QStringList> calls;
    QList<PullWatches::ExtendReply> replies;

    PullWatches::ExtendRequest request()
    {
        return [this](const QStringList &tags, PullWatches::ExtendReply reply) {
            calls.append(tags);
            replies.append(std::move(reply));
        };
    }
};

QTimer *extendTimer(PullWatches &watches)
{
    return watches.findChild<QTimer *>(QStringLiteral("pull-watch-extend"));
}

bool tick(PullWatches &watches)
{
    auto *timer = extendTimer(watches);
    return timer && timer->isActive() && QMetaObject::invokeMethod(timer, "timeout");
}

} // namespace

void TestPullWatches::extendsHeldTagsOnTheApprovedPeriod()
{
    FakeExtend portal;
    PullWatches watches(portal.request());
    auto *timer = extendTimer(watches);
    QVERIFY(timer);
    QVERIFY(!timer->isActive());

    auto first = watches.hold(QStringLiteral("CRM_KANBANUPDATED_DEAL"), [] {});
    auto second = watches.hold(QStringLiteral("CALENDAR_PLANNER_5"), [] {});
    auto shared = watches.hold(QStringLiteral("CRM_KANBANUPDATED_DEAL"), [] {});
    QVERIFY(first.isActive() && second.isActive() && shared.isActive());
    QVERIFY(timer->isActive());
    QCOMPARE(timer->interval(), tunables::kPullWatchExtendIntervalMs);
    QCOMPARE(tunables::kPullWatchExtendIntervalMs, 29 * 60 * 1000);
    QVERIFY(portal.calls.isEmpty()); // the loading action already created the watch on the server

    QVERIFY(tick(watches));
    QCOMPARE(portal.calls.size(), 1);
    QCOMPARE(portal.calls.first(),
             (QStringList{QStringLiteral("CALENDAR_PLANNER_5"), QStringLiteral("CRM_KANBANUPDATED_DEAL")}));
    QVERIFY(tick(watches));
    QCOMPARE(portal.calls.size(), 2);
}

void TestPullWatches::refusedTagResubscribesItsHolders()
{
    FakeExtend portal;
    PullWatches watches(portal.request());
    int kanban = 0;
    int planner = 0;
    auto first = watches.hold(QStringLiteral("KANBAN"), [&] { ++kanban; });
    auto second = watches.hold(QStringLiteral("KANBAN"), [&] { ++kanban; });
    auto third = watches.hold(QStringLiteral("PLANNER"), [&] { ++planner; });

    QVERIFY(tick(watches));
    portal.replies.takeFirst()(QJsonObject{{QStringLiteral("KANBAN"), false}, {QStringLiteral("PLANNER"), true}});
    QCOMPARE(kanban, 2);
    QCOMPARE(planner, 0);
    // A failed request answers nothing: no tag is reported refused.
    QVERIFY(tick(watches));
    portal.replies.takeFirst()(QJsonObject{});
    QCOMPARE(kanban, 2);
    QCOMPARE(planner, 0);
}

void TestPullWatches::releasedHandleStopsExtendingItsTag()
{
    FakeExtend portal;
    PullWatches watches(portal.request());
    int calls = 0;
    auto kept = watches.hold(QStringLiteral("KEPT"), [&] { ++calls; });
    {
        auto dropped = watches.hold(QStringLiteral("DROPPED"), [&] { ++calls; });
        QVERIFY(dropped.isActive());
    }
    auto moved = watches.hold(QStringLiteral("MOVED"), [&] { ++calls; });
    WatchHandle target = std::move(moved);
    QVERIFY(!moved.isActive());
    QVERIFY(target.isActive());
    target.release();
    QVERIFY(!target.isActive());

    QCOMPARE(watches.tags(), QStringList{QStringLiteral("KEPT")});
    QVERIFY(tick(watches));
    QCOMPARE(portal.calls.last(), QStringList{QStringLiteral("KEPT")});
    kept.release();
    QVERIFY(watches.tags().isEmpty());
    QVERIFY(!extendTimer(watches)->isActive());
    QCOMPARE(calls, 0);
}

void TestPullWatches::resetDropsHoldsAndIgnoresLateReplies()
{
    FakeExtend portal;
    PullWatches watches(portal.request());
    int calls = 0;
    auto handle = watches.hold(QStringLiteral("OLD_ACCOUNT"), [&] { ++calls; });
    QVERIFY(tick(watches));

    watches.reset();
    QVERIFY(!handle.isActive());
    QVERIFY(watches.tags().isEmpty());
    QVERIFY(!extendTimer(watches)->isActive());
    portal.replies.takeFirst()(QJsonObject{{QStringLiteral("OLD_ACCOUNT"), false}});
    watches.pullReconnected();
    QCOMPARE(calls, 0);

    // A new hold after the reset starts extending again; the stale handle stays inert.
    auto fresh = watches.hold(QStringLiteral("NEW_ACCOUNT"), [&] { ++calls; });
    handle.release();
    QCOMPARE(watches.tags(), QStringList{QStringLiteral("NEW_ACCOUNT")});
    QVERIFY(extendTimer(watches)->isActive());
}

void TestPullWatches::reconnectResubscribesEveryHolder()
{
    FakeExtend portal;
    PullWatches watches(portal.request());
    QStringList reloaded;
    auto first = watches.hold(QStringLiteral("KANBAN"), [&] { reloaded.append(QStringLiteral("kanban")); });
    auto second = watches.hold(QStringLiteral("PLANNER"), [&] { reloaded.append(QStringLiteral("planner")); });

    watches.pullReconnected();
    reloaded.sort();
    QCOMPARE(reloaded, (QStringList{QStringLiteral("kanban"), QStringLiteral("planner")}));
    QVERIFY(portal.calls.isEmpty());
    QVERIFY(first.isActive() && second.isActive());
}

QTEST_GUILESS_MAIN(TestPullWatches)
#include "tst_pull_watches.moc"
