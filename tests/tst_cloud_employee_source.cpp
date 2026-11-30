#include "cloud_fixture.h"

#include "core/employees/employee_schema.h"
#include "core/employees/employees_api.h"
#include "core/universal/record_source.h"

#include <QDate>
#include <QSignalSpy>
#include <QTest>

using namespace bx;
using namespace cloud_test;

// The employee list of the cloud backend end to end: RecordSource requests of the «Сотрудники» section
// against the local portal stub. Answers are hand-written in the shape of the REST documentation
// (department.get, user.get, user.search, im.user.list.get); TODO(проверить на портале, Ж-4).

namespace {

const QString kDepartments = QStringLiteral("/rest/department.get.json");
const QString kUserGet = QStringLiteral("/rest/user.get.json");
const QString kUserSearch = QStringLiteral("/rest/user.search.json");
const QString kMessenger = QStringLiteral("/rest/im.user.list.get.json");

const QByteArray kUsersPage = R"({"result":[
 {"ID":"11","ACTIVE":true,"NAME":"Анна","LAST_NAME":"Петрова","UF_DEPARTMENT":[7],"IS_ONLINE":"Y"},
 {"ID":"12","ACTIVE":true,"NAME":"Борис","LAST_NAME":"Котов","UF_DEPARTMENT":[1],"IS_ONLINE":"N"}
],"next":50,"total":120})";

QByteArray messengerAnswer()
{
    // Анна is on vacation until a date far ahead, Борис is at work and uses the mobile application.
    return R"({"result":{"11":{"id":11,"absent":"2099-01-10T00:00:00+03:00","last_activity_date":"2026-11-27T10:15:00+03:00"},
                         "12":{"id":12,"absent":false,"mobile_last_date":"2026-11-20T09:00:00+03:00"}}})";
}

bool startBackend(CloudBackend &backend)
{
    QSignalSpy connected(&backend, &Backend::connectionChanged);
    backend.start();
    while (connected.isEmpty() || !connected.last().first().toBool()) {
        if (!connected.wait())
            return false;
    }
    return true;
}

RecordSource *sourceOf(CloudBackend &backend)
{
    auto *employees = backend.domains().get<EmployeesApi>();
    return employees ? employees->records() : nullptr;
}

// Collects every answer of a source; signals carry types QSignalSpy does not know.
struct Answers {
    QList<QPair<quint64, EntitySchema>> schemas;
    struct Page {
        quint64 request;
        QString cursor;
        QVector<Record> rows;
        QString next;
    };
    QList<Page> pages;
    QList<QPair<quint64, Record>> records;
    QList<RecordSourceError> failures;

    explicit Answers(RecordSource *source)
    {
        QObject::connect(source, &RecordSource::schemaLoaded, source,
                         [this](quint64 request, const EntitySchema &schema) { schemas.append({request, schema}); });
        QObject::connect(source, &RecordSource::pageLoaded, source,
                         [this](quint64 request, const RecordQuery &, const QString &cursor,
                                const QVector<Record> &rows, const QString &next) {
                             pages.append({request, cursor, rows, next});
                         });
        QObject::connect(source, &RecordSource::recordLoaded, source,
                         [this](quint64 request, const Record &record) { records.append({request, record}); });
        QObject::connect(source, &RecordSource::failed, source,
                         [this](const RecordSourceError &error) { failures.append(error); });
    }
    int total() const { return schemas.size() + pages.size() + records.size() + failures.size(); }
};

RecordQuery absentOnly()
{
    RecordQuery query;
    query.filters.append({employee_field::absent, FieldValue::boolean(true)});
    return query;
}

} // namespace

class TestCloudEmployeeSource : public CloudTestCase {
    Q_OBJECT

private slots:
    void schemaCollectsEveryDepartmentPage();
    void schemaWithoutDepartmentsStillLoads();
    void pageCarriesMessengerData();
    void searchAsksUserSearchAndEmptyPageSkipsTheMessenger();
    void absentOnlyKeepsAbsentPeopleAndNeedsTheMessenger();
    void unsupportedSortIsRefusedOnTheNextTurn();
    void portalErrorsAndForeignShapesFailThePage();
    void oneEmployeeById();
    void oneEmployeeRefusals();
    void listIsReadOnly();
    void cancelAndResetDropAnswers();
};

void TestCloudEmployeeSource::schemaCollectsEveryDepartmentPage()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kDepartments, [](const Request &request) -> QByteArray {
        if (request.field(QStringLiteral("start")).isEmpty())
            return R"({"result":[{"ID":"1","NAME":"Компания"},{"ID":"","NAME":"Без номера"}],"next":50})";
        // The portal repeats the cursor: the reading stops instead of looping.
        return R"({"result":[{"ID":"7","NAME":"Отдел &amp; продаж"}],"next":50})";
    });
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *source = sourceOf(backend);
    QVERIFY(source);
    Answers answers(source);

    const auto request = source->requestSchema();
    QTRY_COMPARE(answers.schemas.size(), 1);
    QCOMPARE(answers.schemas.first().first, request);
    QCOMPARE(fixture.requestsFor(kDepartments).size(), 2);
    const auto *department = answers.schemas.first().second.field(employee_field::department);
    QVERIFY(department);
    QStringList names;
    for (const auto &option : department->options)
        names.append(option.title);
    QCOMPARE(names, (QStringList{QStringLiteral("Компания"), QStringLiteral("Отдел & продаж")}));
}

void TestCloudEmployeeSource::schemaWithoutDepartmentsStillLoads()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kDepartments, QByteArray(R"({"error":"ACCESS_DENIED","error_description":"Нет доступа"})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *source = sourceOf(backend);
    Answers answers(source);

    source->requestSchema();
    QTRY_COMPARE(answers.schemas.size(), 1);
    QVERIFY(answers.schemas.first().second.field(employee_field::department)->options.isEmpty());

    // A foreign shape: the schema still comes, the backend reports the format.
    fixture.route(kDepartments, QByteArray(R"({"result":{"1":"Компания"}})"));
    QSignalSpy shape(&backend, &Backend::failed);
    source->requestSchema();
    QTRY_COMPARE(answers.schemas.size(), 2);
    QVERIFY(!shape.isEmpty());
    QVERIFY(answers.failures.isEmpty());
}

void TestCloudEmployeeSource::pageCarriesMessengerData()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kUserGet, kUsersPage);
    fixture.route(kMessenger, messengerAnswer());
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *source = sourceOf(backend);
    Answers answers(source);

    const auto request = source->requestPage(RecordQuery{}, QString());
    QTRY_COMPARE(answers.pages.size(), 1);
    const auto &page = answers.pages.first();
    QCOMPARE(page.request, request);
    QCOMPARE(page.next, QStringLiteral("50"));
    QCOMPARE(page.rows.size(), 2);
    QCOMPARE(page.rows.at(0).id, QStringLiteral("11"));
    QVERIFY(page.rows.at(0).value(employee_field::absent).toBool());
    QCOMPARE(page.rows.at(0).value(employee_field::absentUntil).toDate(), QDate(2099, 1, 10));
    QVERIFY(!page.rows.at(1).value(employee_field::absent).toBool());
    QVERIFY(page.rows.at(1).value(employee_field::mobileApp).toBool());

    const auto asked = fixture.requestsFor(kUserGet);
    QCOMPARE(asked.size(), 1);
    QCOMPARE(asked.first().field(QStringLiteral("FILTER[ACTIVE]")), QStringLiteral("Y"));
    const auto messenger = fixture.requestsFor(kMessenger);
    QCOMPARE(messenger.size(), 1);

    // The next page with the cursor; a repeated cursor ends the list.
    source->requestPage(RecordQuery{}, QStringLiteral("50"));
    QTRY_COMPARE(answers.pages.size(), 2);
    QCOMPARE(fixture.requestsFor(kUserGet).last().field(QStringLiteral("start")), QStringLiteral("50"));
    QCOMPARE(answers.pages.last().cursor, QStringLiteral("50"));
    QVERIFY(answers.pages.last().next.isEmpty());

    // Without the messenger's data the rows still show.
    fixture.route(kMessenger, QByteArray(R"({"error":"ERROR","error_description":"Мессенджер недоступен"})"));
    source->requestPage(RecordQuery{}, QString());
    QTRY_COMPARE(answers.pages.size(), 3);
    QCOMPARE(answers.pages.last().rows.size(), 2);
    QVERIFY(answers.failures.isEmpty());
}

void TestCloudEmployeeSource::searchAsksUserSearchAndEmptyPageSkipsTheMessenger()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kUserSearch, QByteArray(R"({"result":[],"total":0})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *source = sourceOf(backend);
    Answers answers(source);

    RecordQuery query;
    query.search = QStringLiteral("  Анна ");
    source->requestPage(query, QString());
    QTRY_COMPARE(answers.pages.size(), 1);
    QVERIFY(answers.pages.first().rows.isEmpty());
    QCOMPARE(fixture.requestsFor(kUserSearch).first().field(QStringLiteral("FILTER[FIND]")), QStringLiteral("Анна"));
    QVERIFY(fixture.requestsFor(kMessenger).isEmpty());
}

void TestCloudEmployeeSource::absentOnlyKeepsAbsentPeopleAndNeedsTheMessenger()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kUserGet, kUsersPage);
    fixture.route(kMessenger, messengerAnswer());
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *source = sourceOf(backend);
    Answers answers(source);

    source->requestPage(absentOnly(), QString());
    QTRY_COMPARE(answers.pages.size(), 1);
    QCOMPARE(answers.pages.first().rows.size(), 1);
    QCOMPARE(answers.pages.first().rows.first().id, QStringLiteral("11"));
    QCOMPARE(answers.pages.first().next, QStringLiteral("50"));

    // Without the messenger nobody can tell who is absent: the page fails instead of showing everyone.
    fixture.route(kMessenger, QByteArray(R"({"error":"ERROR","error_description":"Мессенджер недоступен"})"));
    const auto failing = source->requestPage(absentOnly(), QString());
    QTRY_COMPARE(answers.failures.size(), 1);
    QCOMPARE(answers.failures.first().request, failing);
    QCOMPARE(answers.failures.first().kind, RecordSourceErrorKind::Transport);
    QCOMPARE(answers.pages.size(), 1);
}

void TestCloudEmployeeSource::unsupportedSortIsRefusedOnTheNextTurn()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *source = sourceOf(backend);
    Answers answers(source);

    RecordQuery query;
    query.sortField = QStringLiteral("absent");
    const auto request = source->requestPage(query, QString());
    QCOMPARE(answers.total(), 0); // never inside the call
    QTRY_COMPARE(answers.failures.size(), 1);
    QCOMPARE(answers.failures.first().request, request);
    QCOMPARE(answers.failures.first().kind, RecordSourceErrorKind::InvalidQuery);
    QVERIFY(answers.failures.first().detail.contains(QStringLiteral("absent")));
    QVERIFY(fixture.requestsFor(kUserGet).isEmpty());
}

void TestCloudEmployeeSource::portalErrorsAndForeignShapesFailThePage()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kUserGet, QByteArray(R"({"error":"ACCESS_DENIED","error_description":"Доступ запрещён"})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *source = sourceOf(backend);
    Answers answers(source);

    source->requestPage(RecordQuery{}, QString());
    QTRY_COMPARE(answers.failures.size(), 1);
    QCOMPARE(answers.failures.first().kind, RecordSourceErrorKind::Portal);

    fixture.route(kUserGet, QByteArray(R"({"result":{"11":{"ID":"11"}}})"));
    QSignalSpy shape(&backend, &Backend::failed);
    source->requestPage(RecordQuery{}, QString());
    QTRY_COMPARE(answers.failures.size(), 2);
    QCOMPARE(answers.failures.last().kind, RecordSourceErrorKind::Portal);
    QCOMPARE(answers.failures.last().detail, QStringLiteral("Портал вернул сотрудников в другом формате"));
    QVERIFY(!shape.isEmpty());
    QVERIFY(answers.pages.isEmpty());
}

void TestCloudEmployeeSource::oneEmployeeById()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    // The portal answers more rows than asked: only the requested one is the record.
    fixture.route(kUserGet, kUsersPage);
    fixture.route(kMessenger, messengerAnswer());
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *source = sourceOf(backend);
    Answers answers(source);

    const auto request = source->requestRecord(QStringLiteral("12"));
    QTRY_COMPARE(answers.records.size(), 1);
    QCOMPARE(answers.records.first().first, request);
    QCOMPARE(answers.records.first().second.id, QStringLiteral("12"));
    QVERIFY(answers.records.first().second.value(employee_field::mobileApp).toBool());
    QCOMPARE(fixture.requestsFor(kUserGet).first().field(QStringLiteral("FILTER[ID]")), QStringLiteral("12"));
}

void TestCloudEmployeeSource::oneEmployeeRefusals()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kUserGet, kUsersPage);
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *source = sourceOf(backend);
    Answers answers(source);

    // Not a portal id: refused without a request.
    const auto invalid = source->requestRecord(QStringLiteral("abc"));
    QTRY_COMPARE(answers.failures.size(), 1);
    QCOMPARE(answers.failures.at(0).request, invalid);
    QCOMPARE(answers.failures.at(0).kind, RecordSourceErrorKind::NotFound);
    QVERIFY(fixture.requestsFor(kUserGet).isEmpty());

    // The portal does not list the id.
    source->requestRecord(QStringLiteral("99"));
    QTRY_COMPARE(answers.failures.size(), 2);
    QCOMPARE(answers.failures.at(1).kind, RecordSourceErrorKind::NotFound);
    QCOMPARE(answers.failures.at(1).recordId, QStringLiteral("99"));

    fixture.route(kUserGet, QByteArray(R"({"result":"no"})"));
    source->requestRecord(QStringLiteral("11"));
    QTRY_COMPARE(answers.failures.size(), 3);
    QCOMPARE(answers.failures.at(2).detail, QStringLiteral("Портал вернул сотрудника в другом формате"));

    fixture.route(kUserGet, QByteArray(R"({"error":"ACCESS_DENIED","error_description":"Доступ запрещён"})"));
    source->requestRecord(QStringLiteral("11"));
    QTRY_COMPARE(answers.failures.size(), 4);
    QCOMPARE(answers.failures.at(3).kind, RecordSourceErrorKind::Portal);
    QVERIFY(answers.records.isEmpty());
}

void TestCloudEmployeeSource::listIsReadOnly()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *source = sourceOf(backend);
    Answers answers(source);
    // A connected pull channel can precede the remaining startup HTTP replies.
    QTRY_VERIFY(CloudTestAccess::http(backend).pendingRequests().isEmpty());
    const auto before = fixture.requests.size();

    const auto saved = source->save(QStringLiteral("11"), RecordPatch{});
    const auto removed = source->remove(QStringLiteral("11"));
    QTRY_COMPARE(answers.failures.size(), 2);
    QCOMPARE(answers.failures.at(0).request, saved);
    QCOMPARE(answers.failures.at(0).kind, RecordSourceErrorKind::Forbidden);
    QCOMPARE(answers.failures.at(1).request, removed);
    QCOMPARE(answers.failures.at(1).detail, QStringLiteral("Список сотрудников только для чтения"));
    QCOMPARE(fixture.requests.size(), before);
}

void TestCloudEmployeeSource::cancelAndResetDropAnswers()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kUserGet, kUsersPage);
    fixture.route(kMessenger, messengerAnswer());
    fixture.route(kDepartments, QByteArray(R"({"result":[{"ID":"1","NAME":"Компания"}]})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *source = sourceOf(backend);
    Answers answers(source);

    // A cancelled page and record: the portal is asked, nothing is answered.
    const auto page = source->requestPage(RecordQuery{}, QString());
    source->cancel(page);
    const auto record = source->requestRecord(QStringLiteral("11"));
    source->cancel(record);
    const auto schema = source->requestSchema();
    source->cancel(schema);
    QTRY_VERIFY(fixture.requestsFor(kUserGet).size() == 2 && !fixture.requestsFor(kDepartments).isEmpty());

    // The account changes while a page waits for the messenger: the answer is dropped.
    fixture.hold(kMessenger);
    source->requestPage(RecordQuery{}, QString());
    QTRY_VERIFY(fixture.isHeld(kMessenger));
    source->reset();
    fixture.release(kMessenger);
    fixture.hold(kUserGet);
    source->requestPage(RecordQuery{}, QString());
    QTRY_VERIFY(fixture.isHeld(kUserGet));
    source->reset();
    fixture.release(kUserGet);
    fixture.hold(kDepartments);
    source->requestSchema();
    QTRY_VERIFY(fixture.isHeld(kDepartments));
    source->reset();
    fixture.release(kDepartments);

    // Answers after the reset come normally.
    source->requestPage(RecordQuery{}, QString());
    QTRY_COMPARE(answers.pages.size(), 1);
    QTest::qWait(50);
    QCOMPARE(answers.total(), 1);
}

QTEST_MAIN(TestCloudEmployeeSource)
#include "tst_cloud_employee_source.moc"
