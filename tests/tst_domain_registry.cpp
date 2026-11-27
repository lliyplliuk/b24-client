#include "core/demo_backend.h"
#include "core/domain_registry.h"
#include "core/calendar/calendar_api.h"
#include "core/worktime/worktime_api.h"

#include <QSignalSpy>
#include <QTest>

using namespace bx;

namespace {

// A domain Backend has never heard of.
class GreetingApi final : public DomainApi {
    Q_OBJECT
public:
    static constexpr QLatin1String id{"greeting"};
    QLatin1String domainId() const override { return id; }
    void fail() { emit failed(QStringLiteral("greeting:1"), QStringLiteral("недоступно")); }
};

class OtherApi final : public DomainApi {
    Q_OBJECT
public:
    static constexpr QLatin1String id{"other"};
    QLatin1String domainId() const override { return id; }
};

} // namespace

class DomainRegistryTest final : public QObject {
    Q_OBJECT
private slots:
    void newDomainIsReachableThroughBackendWithoutBackendChanges()
    {
        DemoBackend backend;
        QVERIFY(!backend.domains().get<GreetingApi>());
        QVERIFY(!backend.domains().find(GreetingApi::id));

        GreetingApi greeting;
        backend.domains().add(&greeting);
        QCOMPARE(backend.domains().get<GreetingApi>(), &greeting);
        QCOMPARE(backend.domains().find(QLatin1String("greeting")), &greeting);
        QVERIFY(!backend.domains().get<OtherApi>());

        QSignalSpy failures(&backend, &Backend::failed);
        greeting.fail();
        QCOMPARE(failures.count(), 1);
        QCOMPARE(failures.first().value(0).toString(), QStringLiteral("greeting:1"));
        QCOMPARE(failures.first().value(1).toString(), QStringLiteral("недоступно"));
    }

    void removedDomainBecomesUnavailable()
    {
        DemoBackend backend;
        {
            GreetingApi greeting;
            backend.domains().add(&greeting);
            QVERIFY(backend.domains().get<GreetingApi>());
        }
        QVERIFY(!backend.domains().get<GreetingApi>());
    }

    void demoOffersWorktimeDomain()
    {
        DemoBackend backend;
        auto *worktime = backend.domains().get<WorktimeApi>();
        QVERIFY(worktime);
        QVector<WorkdayStatus> loaded;
        connect(worktime, &WorktimeApi::workdayLoaded, this, [&](const WorkdayStatus &status) { loaded.append(status); });
        worktime->requestWorkday();
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first().state, WorkdayState::Unavailable);
    }

    void demoOffersCalendarDomain()
    {
        DemoBackend backend;
        auto *calendar = backend.domains().get<CalendarApi>();
        QVERIFY(calendar);
        QCOMPARE(backend.domains().find(QLatin1String("calendar")), calendar);
        QSignalSpy loaded(calendar, &CalendarApi::calendarsLoaded);
        calendar->requestCalendars();
        QVERIFY(loaded.wait(1000));
        QVERIFY(!loaded.first().value(1).value<QVector<CalendarSection>>().isEmpty());
    }
};

QTEST_GUILESS_MAIN(DomainRegistryTest)
#include "tst_domain_registry.moc"
