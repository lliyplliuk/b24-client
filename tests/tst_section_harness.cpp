#include "cloud_fixture.h"
#include "section_harness.h"

#include <QLabel>
#include <QListWidget>
#include <QTest>

using namespace bx;
using namespace bx::test;

namespace {

class StubApi final : public DomainApi {
    Q_OBJECT
public:
    static constexpr QLatin1String id{"stub"};
    QLatin1String domainId() const override { return id; }
};

class StubSection final : public ui::Section {
public:
    StubSection(StubApi *api, QWidget *parent) : m_api(api), m_widget(new QLabel(QStringLiteral("stub"), parent)) {}
    QWidget *widget() const override { return m_widget; }
    void activate() override {}
    void deactivate() override {}
    void refresh(ui::SectionRefresh) override {}
    void resetAccount(bool) override {}
    bool handleFailure(ui::SectionFailure &) override { return false; }
    StubApi *api() const { return m_api; }

private:
    StubApi *m_api;
    QLabel *m_widget;
};

} // namespace

class SectionHarnessTest final : public QObject {
    Q_OBJECT
private slots:
    void windowShowsTheSectionUnderTestWithItsDomain()
    {
        StubApi api;
        StubSection *created = nullptr;
        SectionHarness harness(QStringLiteral("stub"), [&](const ui::SectionContext &context) {
            created = new StubSection(context.backend->domains().get<StubApi>(), context.parent);
            return created;
        });
        harness.addDomain(&api);
        auto &window = harness.window();
        window.show();
        QVERIFY(created);
        QCOMPARE(created->api(), &api);
        auto *rail = window.findChild<QListWidget *>(QStringLiteral("sections"));
        QVERIFY(rail);
        QVERIFY(rail->count() >= 1);
        QCOMPARE(rail->item(rail->count() - 1)->toolTip().contains(QStringLiteral("Тест")), true);
    }

    void routesAnswerByActionAndHoldsWaitForRelease()
    {
        cloud_test::CloudFixture fixture;
        QVERIFY(fixture.start());
        const auto action = QStringLiteral("stub.api.load");
        fixture.route(action, [](const cloud_test::Request &request) {
            return cloud_test::ajaxResult(QByteArray(R"({"echo":")") + request.field(QStringLiteral("q")).toUtf8() + "\"}");
        });
        fixture.hold(action);
        QNetworkAccessManager manager;
        const QUrl url(QStringLiteral("http://127.0.0.1:%1/bitrix/services/main/ajax.php?action=%2")
                           .arg(fixture.session().origin.port()).arg(action));
        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
        auto *reply = manager.post(request, QByteArray("q=hi"));
        QTRY_COMPARE(fixture.requestsFor(action).size(), 1);
        QTRY_VERIFY(fixture.isHeld(action));
        QVERIFY(!reply->isFinished());
        fixture.release(action);
        QTRY_VERIFY(reply->isFinished());
        QVERIFY(reply->readAll().contains("\"echo\":\"hi\""));
        QVERIFY(!fixture.isHeld(action));
    }
};

QTEST_MAIN(SectionHarnessTest)
#include "tst_section_harness.moc"
