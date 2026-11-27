#include "cloud/pull_router.h"

#include <QTest>

using namespace bx;

class TestPullRouter : public QObject {
    Q_OBJECT

private slots:
    void deliversAModuleWithoutTouchingOtherRoutes();
    void commandRoutesRunBeforeModuleRoutes();
    void exclusiveCommandRouteHidesTheCommandFromModuleRoutes();
    void unroutedEventsAreReportedAndIgnored();
};

namespace {

PullEvent makeEvent(const QString &module, const QString &command)
{
    PullEvent result;
    result.module = module;
    result.command = command;
    result.params = QJsonObject{{QStringLiteral("id"), 7}};
    result.messageId = QStringLiteral("mid-1");
    return result;
}

} // namespace

void TestPullRouter::deliversAModuleWithoutTouchingOtherRoutes()
{
    PullRouter router;
    QStringList seen;
    router.subscribe(QLatin1String("im"), [&](const PullEvent &e) { seen.append(QStringLiteral("im:") + e.command); });
    router.subscribe(QLatin1String("calendar"), [&](const PullEvent &e) {
        seen.append(QStringLiteral("calendar:") + e.command);
        QCOMPARE(e.params.value(QStringLiteral("id")).toInt(), 7);
        QCOMPARE(e.messageId, QStringLiteral("mid-1"));
    });

    QVERIFY(router.dispatch(makeEvent(QStringLiteral("calendar"), QStringLiteral("edit_event"))));
    QVERIFY(router.dispatch(makeEvent(QStringLiteral("im"), QStringLiteral("message"))));
    QCOMPARE(seen, (QStringList{QStringLiteral("calendar:edit_event"), QStringLiteral("im:message")}));
}

void TestPullRouter::commandRoutesRunBeforeModuleRoutes()
{
    PullRouter router;
    QStringList seen;
    router.subscribe(QLatin1String("im"), [&](const PullEvent &) { seen.append(QStringLiteral("module")); });
    router.subscribe(QLatin1String("im"), QLatin1String("notifyAdd"),
                     [&](const PullEvent &) { seen.append(QStringLiteral("command")); });

    QVERIFY(router.dispatch(makeEvent(QStringLiteral("im"), QStringLiteral("notifyAdd"))));
    QCOMPARE(seen, (QStringList{QStringLiteral("command"), QStringLiteral("module")}));
    seen.clear();
    QVERIFY(router.dispatch(makeEvent(QStringLiteral("im"), QStringLiteral("message"))));
    QCOMPARE(seen, QStringList{QStringLiteral("module")});
}

void TestPullRouter::exclusiveCommandRouteHidesTheCommandFromModuleRoutes()
{
    PullRouter router;
    QStringList seen;
    router.subscribe(QLatin1String("im"), [&](const PullEvent &e) { seen.append(QStringLiteral("module:") + e.command); });
    router.subscribe(QLatin1String("im"), QLatin1String("Call::incoming"),
                     [&](const PullEvent &e) { seen.append(QStringLiteral("call:") + e.command); },
                     PullDelivery::Exclusive);

    QVERIFY(router.dispatch(makeEvent(QStringLiteral("im"), QStringLiteral("Call::incoming"))));
    QVERIFY(router.dispatch(makeEvent(QStringLiteral("im"), QStringLiteral("Call::ping"))));
    QCOMPARE(seen, (QStringList{QStringLiteral("call:Call::incoming"), QStringLiteral("module:Call::ping")}));
}

void TestPullRouter::unroutedEventsAreReportedAndIgnored()
{
    PullRouter router;
    int calls = 0;
    router.subscribe(QLatin1String("online"), QLatin1String("userStatus"), [&](const PullEvent &) { ++calls; });

    QVERIFY(!router.dispatch(makeEvent(QStringLiteral("disk"), QStringLiteral("file_changed"))));
    QVERIFY(!router.dispatch(makeEvent(QStringLiteral("online"), QStringLiteral("other"))));
    QCOMPARE(calls, 0);
}

QTEST_GUILESS_MAIN(TestPullRouter)
#include "tst_pull_router.moc"
