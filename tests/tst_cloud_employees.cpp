#include "cloud/employees/employee_decoder.h"
#include "cloud/employees/employee_request.h"
#include "core/employees/employee_filter.h"
#include "core/employees/employee_schema.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>
#include <QTimeZone>

using namespace bx;

// Answers below are hand-written stubs in the shape of the REST documentation (user.get,
// user.search, department.get, im.user.list.get); TODO(проверить на портале, Ж-4).

namespace {

QJsonValue json(const char *text)
{
    const QJsonDocument document = QJsonDocument::fromJson(QByteArray(text));
    return document.isArray() ? QJsonValue(document.array()) : QJsonValue(document.object());
}

QString field(const EmployeeRequest &request, const QString &name)
{
    for (const auto &pair : request.fields)
        if (pair.first == name)
            return pair.second;
    return QStringLiteral("<absent>");
}

bool has(const EmployeeRequest &request, const QString &name)
{
    return field(request, name) != QStringLiteral("<absent>");
}

QUrl avatar(const QString &value)
{
    return value.isEmpty() ? QUrl() : QUrl(QStringLiteral("https://portal.example") + value);
}

EntitySchema schemaWithDepartments()
{
    EmployeeSchemaOptions options;
    options.appUsage = true;
    EntitySchema schema = employeeSchema(options);
    setEmployeeDepartments(schema, {{QStringLiteral("1"), QStringLiteral("Компания")},
                                    {QStringLiteral("7"), QStringLiteral("Отдел продаж")}});
    return schema;
}

const char *const kUsers = R"({
  "result": [
    {"ID": "11", "ACTIVE": true, "NAME": "Анна", "LAST_NAME": "Петрова", "SECOND_NAME": "Игоревна",
     "EMAIL": "anna@example.com", "PERSONAL_PHOTO": "/upload/main/a1/anna.jpg",
     "WORK_POSITION": "Менеджер &amp; аналитик", "UF_DEPARTMENT": [7, 1],
     "WORK_PHONE": "+7 495 111-22-33", "PERSONAL_MOBILE": "+7 900 000-00-00", "UF_PHONE_INNER": 204,
     "IS_ONLINE": "Y", "LAST_ACTIVITY_DATE": "2026-11-27T10:15:00+03:00", "USER_TYPE": "employee"},
    {"ID": "12", "NAME": "", "LAST_NAME": "", "EMAIL": "", "UF_DEPARTMENT": [99],
     "IS_ONLINE": "N", "LAST_ACTIVITY_DATE": ""},
    {"ID": "abc", "NAME": "Без номера"},
    {"NAME": "Без ID"}
  ],
  "next": 50,
  "total": 120
})";

} // namespace

class CloudEmployeesTest final : public QObject {
    Q_OBJECT

private slots:
    void plainListReadsWorkingEmployees()
    {
        const auto request = EmployeeRequest::forQuery(RecordQuery{}, QString());
        QVERIFY(request);
        QCOMPARE(request->method, QStringLiteral("user.get"));
        QCOMPARE(request->path(), QStringLiteral("/rest/user.get.json"));
        QCOMPARE(field(*request, QStringLiteral("FILTER[ACTIVE]")), QStringLiteral("Y"));
        QCOMPARE(field(*request, QStringLiteral("FILTER[USER_TYPE]")), QStringLiteral("employee"));
        QVERIFY(!has(*request, QStringLiteral("start"))); // the first page: the portal's default offset
        QVERIFY(!has(*request, QStringLiteral("SORT")));
        QVERIFY(!request->absentOnly);
    }

    void searchAndFiltersBecomeTheRequest()
    {
        RecordQuery query;
        query.search = QStringLiteral("  Петрова ");
        EmployeeFilter filter;
        filter.departmentId = QStringLiteral("7");
        filter.onlineOnly = true;
        filter.absentOnly = true;
        query.filters = filter.toFilters();
        const auto request = EmployeeRequest::forQuery(query, QStringLiteral("50"));
        QVERIFY(request);
        QCOMPARE(request->method, QStringLiteral("user.search"));
        QCOMPARE(field(*request, QStringLiteral("FILTER[FIND]")), QStringLiteral("Петрова"));
        QCOMPARE(field(*request, QStringLiteral("FILTER[UF_DEPARTMENT]")), QStringLiteral("7"));
        QCOMPARE(field(*request, QStringLiteral("FILTER[IS_ONLINE]")), QStringLiteral("Y"));
        QCOMPARE(field(*request, QStringLiteral("start")), QStringLiteral("50"));
        // REST has no absence filter: the source filters the page itself.
        QVERIFY(request->absentOnly);
        QVERIFY(!has(*request, QStringLiteral("FILTER[ABSENT]")));
    }

    void sortBecomesTheRequest()
    {
        RecordQuery query;
        query.sortField = employee_field::name;
        query.descending = true;
        auto request = EmployeeRequest::forQuery(query, QString());
        QVERIFY(request);
        QCOMPARE(field(*request, QStringLiteral("SORT")), QStringLiteral("LAST_NAME"));
        QCOMPARE(field(*request, QStringLiteral("ORDER")), QStringLiteral("DESC"));

        query.sortField = employee_field::position;
        query.descending = false;
        request = EmployeeRequest::forQuery(query, QString());
        QCOMPARE(field(*request, QStringLiteral("SORT")), QStringLiteral("WORK_POSITION"));
        QCOMPARE(field(*request, QStringLiteral("ORDER")), QStringLiteral("ASC"));

        query.sortField = employee_field::lastActivity; // REST cannot sort by it
        QVERIFY(!EmployeeRequest::forQuery(query, QString()));
    }

    void otherRequests()
    {
        const EmployeeRequest user = EmployeeRequest::forUser(QStringLiteral("11"));
        QCOMPARE(user.method, QStringLiteral("user.get"));
        QCOMPARE(field(user, QStringLiteral("FILTER[ID]")), QStringLiteral("11"));

        const EmployeeRequest departments = EmployeeRequest::forDepartments(QStringLiteral("50"));
        QCOMPARE(departments.path(), QStringLiteral("/rest/department.get.json"));
        QCOMPARE(field(departments, QStringLiteral("start")), QStringLiteral("50"));

        const EmployeeRequest messenger = EmployeeRequest::forMessengerUsers({QStringLiteral("11"), QStringLiteral("12")});
        QCOMPARE(messenger.path(), QStringLiteral("/rest/im.user.list.get.json"));
        QCOMPARE(field(messenger, QStringLiteral("ID[0]")), QStringLiteral("11"));
        QCOMPARE(field(messenger, QStringLiteral("ID[1]")), QStringLiteral("12"));
    }

    void decodesAPageOfUsers()
    {
        const EntitySchema schema = schemaWithDepartments();
        const auto page = employee_decoder::decodePage(schema, json(kUsers), avatar);
        QVERIFY(page);
        QCOMPARE(page->nextCursor, QStringLiteral("50"));
        QCOMPARE(page->rows.size(), 2); // users without a valid ID are skipped

        const Record &anna = page->rows.at(0);
        QCOMPARE(anna.id, QStringLiteral("11"));
        const FieldReference person = anna.value(employee_field::name).toReference();
        QCOMPARE(person.id, QStringLiteral("11"));
        QCOMPARE(person.title, QStringLiteral("Анна Петрова"));
        QCOMPARE(person.avatar, QUrl(QStringLiteral("https://portal.example/upload/main/a1/anna.jpg")));
        QCOMPARE(anna.value(employee_field::position).toText(), QStringLiteral("Менеджер & аналитик"));
        const FieldValue departments = anna.value(employee_field::department);
        QCOMPARE(departments.ids(), (QStringList{QStringLiteral("7"), QStringLiteral("1")}));
        QCOMPARE(departments.toReference(0).title, QStringLiteral("Отдел продаж"));
        QCOMPARE(anna.value(employee_field::email).toMultifield().value, QStringLiteral("anna@example.com"));
        const FieldValue phones = anna.value(employee_field::phone);
        QCOMPARE(phones.count(), 3);
        QCOMPARE(phones.toMultifield(0).valueType, QStringLiteral("WORK"));
        QCOMPARE(phones.toMultifield(1).valueType, QStringLiteral("MOBILE"));
        QCOMPARE(phones.toMultifield(2).valueType, QStringLiteral("INNER"));
        QCOMPARE(phones.toMultifield(2).value, QStringLiteral("204"));
        QVERIFY(anna.value(employee_field::online).toBool());
        const QDateTime seen = anna.value(employee_field::lastActivity).toDateTime();
        QCOMPARE(seen, QDateTime(QDate(2026, 11, 27), QTime(7, 15), QTimeZone::utc()));
        QCOMPARE(seen.offsetFromUtc(), 3 * 3600); // kept in the zone the portal sent

        const Record &empty = page->rows.at(1);
        QCOMPARE(empty.value(employee_field::name).toReference().title, QStringLiteral("Пользователь №12"));
        QVERIFY(empty.value(employee_field::email).isEmpty());
        QVERIFY(empty.value(employee_field::phone).isEmpty());
        QVERIFY(!empty.value(employee_field::online).toBool());
        QVERIFY(empty.value(employee_field::lastActivity).isEmpty());
        // A department the structure did not list keeps its id, without a title.
        QCOMPARE(empty.value(employee_field::department).toReference().id, QStringLiteral("99"));
        QVERIFY(empty.value(employee_field::department).toReference().title.isEmpty());
    }

    void lastPageAndBrokenShapes()
    {
        const EntitySchema schema = schemaWithDepartments();
        const auto last = employee_decoder::decodePage(schema, json(R"({"result": [], "total": 0})"), avatar);
        QVERIFY(last);
        QVERIFY(last->rows.isEmpty());
        QVERIFY(last->nextCursor.isEmpty());
        QVERIFY(!employee_decoder::decodePage(schema, json(R"({"result": {"ID": "1"}})"), avatar));
        QVERIFY(!employee_decoder::decodePage(schema, json(R"({"error": "ACCESS_DENIED"})"), avatar));
    }

    void decodesDepartments()
    {
        const auto departments = employee_decoder::decodeDepartments(json(R"({
          "result": [
            {"ID": "1", "NAME": "Компания", "SORT": 500, "UF_HEAD": "1"},
            {"ID": "7", "NAME": "Отдел продаж", "SORT": 500, "PARENT": "1", "UF_HEAD": "11"},
            {"ID": "8", "NAME": ""},
            {"NAME": "Без ID"}
          ],
          "next": 50
        })"));
        QVERIFY(departments);
        QCOMPARE(departments->options.size(), 2);
        QCOMPARE(departments->options.at(1).id, QStringLiteral("7"));
        QCOMPARE(departments->options.at(1).title, QStringLiteral("Отдел продаж"));
        QCOMPARE(departments->nextCursor, QStringLiteral("50"));
        QVERIFY(!employee_decoder::decodeDepartments(json(R"({"result": null})")));
    }

    void messengerDataAddsAbsenceAndApplications()
    {
        const EntitySchema schema = schemaWithDepartments();
        auto page = employee_decoder::decodePage(schema, json(kUsers), avatar);
        QVERIFY(page);
        const auto users = employee_decoder::messengerUsers(json(R"({
          "result": {
            "11": {"id": 11, "absent": "2026-12-05T00:00:00+03:00", "last_activity_date": "2026-11-28T09:00:00+03:00",
                   "mobile_last_date": "2026-11-20T12:00:00+03:00", "desktop_last_date": false},
            "12": {"id": 12, "absent": false, "mobile_last_date": false, "desktop_last_date": "2026-11-01T08:00:00+03:00"},
            "13": null,
            "14": {"id": 15}
          }
        })").toObject().value(QStringLiteral("result")));
        QCOMPARE(users.size(), 2); // a null user and one whose id differs from its key are skipped
        const QDate today(2026, 11, 28);

        Record &anna = page->rows[0];
        employee_decoder::applyMessengerUser(anna, schema, users.value(QStringLiteral("11")), today);
        QVERIFY(anna.value(employee_field::absent).toBool());
        QCOMPARE(anna.value(employee_field::absentUntil).toDate(), QDate(2026, 12, 5));
        QCOMPARE(anna.value(employee_field::lastActivity).toDateTime(),
                 QDateTime(QDate(2026, 11, 28), QTime(6, 0), QTimeZone::utc()));
        QVERIFY(anna.value(employee_field::mobileApp).toBool());
        QVERIFY(!anna.value(employee_field::desktopApp).toBool());

        Record &other = page->rows[1];
        employee_decoder::applyMessengerUser(other, schema, users.value(QStringLiteral("12")), today);
        QVERIFY(!other.value(employee_field::absent).toBool());
        QVERIFY(!other.has(employee_field::absentUntil));
        QVERIFY(!other.value(employee_field::mobileApp).toBool());
        QVERIFY(other.value(employee_field::desktopApp).toBool());

        // An absence that ended before today is not an absence.
        Record ended = page->rows[1];
        employee_decoder::applyMessengerUser(ended, schema,
            json(R"({"absent": "2026-11-20T00:00:00+03:00"})").toObject(), today);
        QVERIFY(!ended.value(employee_field::absent).toBool());

        // An array of users is read as well.
        const auto listed = employee_decoder::messengerUsers(json(R"([{"id": 11}, {"id": "x"}])"));
        QCOMPARE(listed.keys(), QStringList{QStringLiteral("11")});
    }
};

QTEST_GUILESS_MAIN(CloudEmployeesTest)
#include "tst_cloud_employees.moc"
