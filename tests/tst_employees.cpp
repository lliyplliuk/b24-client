#include "core/demo_backend.h"
#include "core/employees/demo_employees.h"
#include "core/employees/employee_filter.h"
#include "core/employees/employee_schema.h"
#include "core/universal/record_source.h"

#include <QSignalSpy>
#include <QTest>

using namespace bx;

namespace {

QStringList codes(const EntitySchema &schema)
{
    QStringList out;
    for (const FieldDescriptor &field : schema.fields)
        out << field.code;
    return out;
}

QVector<Person> people()
{
    return {{QStringLiteral("1"), QStringLiteral("Алексей Морозов"), {}, {}},
            {QStringLiteral("2"), QStringLiteral("Ирина Соколова"), {}, {}},
            {QStringLiteral("3"), QStringLiteral("Тимлид"), {}, {}}};
}

// The rows of one page the source answers for the query.
QVector<Record> page(RecordSource *source, const RecordQuery &query)
{
    QSignalSpy loaded(source, &RecordSource::pageLoaded);
    const quint64 request = source->requestPage(query, QString());
    if (!loaded.wait(1000))
        return {};
    const QList<QVariant> answer = loaded.first();
    if (answer.at(0).value<quint64>() != request)
        return {};
    return answer.at(3).value<QVector<Record>>();
}

QStringList ids(const QVector<Record> &rows)
{
    QStringList out;
    for (const Record &row : rows)
        out << row.id;
    return out;
}

} // namespace

class EmployeesTest final : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        qRegisterMetaType<QVector<Record>>();
        qRegisterMetaType<RecordQuery>();
    }

    void schemaHasTheListColumns()
    {
        const EntitySchema schema = employeeSchema();
        QCOMPARE(schema.entity.domain, QStringLiteral("employees"));
        QCOMPARE(schema.titleField, employee_field::name);
        QCOMPARE(codes(schema), (QStringList{employee_field::name, employee_field::position, employee_field::department,
                                             employee_field::email, employee_field::phone, employee_field::online,
                                             employee_field::lastActivity, employee_field::absent,
                                             employee_field::absentUntil}));
        QCOMPARE(schema.field(employee_field::name)->type, FieldType::User);
        QVERIFY(schema.field(employee_field::name)->sortable);
        QCOMPARE(schema.field(employee_field::department)->type, FieldType::Department);
        QVERIFY(schema.field(employee_field::department)->multiple);
        QVERIFY(schema.field(employee_field::department)->filterable);
        QCOMPARE(schema.field(employee_field::phone)->type, FieldType::Multifield);
        QCOMPARE(schema.field(employee_field::phone)->subtype, QStringLiteral("phone"));
        QVERIFY(schema.field(employee_field::phone)->valueType(QStringLiteral("INNER")));
        QCOMPARE(schema.field(employee_field::email)->subtype, QStringLiteral("email"));
        QVERIFY(schema.field(employee_field::online)->filterable);
        QVERIFY(schema.field(employee_field::absent)->filterable);
        QVERIFY(schema.field(employee_field::absentUntil)->hidden);
        for (const FieldDescriptor &field : schema.fields)
            QVERIFY2(!field.editable(), qPrintable(field.code)); // the list only reads
        // No web method gives two-factor authentication: there is no such column at all.
        QVERIFY(!codes(schema).contains(QStringLiteral("twoFactor")));
        QVERIFY(!schema.field(employee_field::mobileApp));
    }

    void applicationColumnsOnlyWhenTheSourceHasThem()
    {
        EmployeeSchemaOptions options;
        options.appUsage = true;
        const EntitySchema schema = employeeSchema(options);
        QCOMPARE(schema.field(employee_field::mobileApp)->type, FieldType::Boolean);
        QCOMPARE(schema.field(employee_field::desktopApp)->type, FieldType::Boolean);
        QVERIFY(!schema.field(employee_field::mobileApp)->hidden);
    }

    void departmentsBecomeOptions()
    {
        EntitySchema schema = employeeSchema();
        setEmployeeDepartments(schema, {{QStringLiteral("5"), QStringLiteral("Бухгалтерия")}});
        const FieldDescriptor *department = schema.field(employee_field::department);
        QCOMPARE(department->options.size(), 1);
        QCOMPARE(department->option(QStringLiteral("5"))->title, QStringLiteral("Бухгалтерия"));
    }

    void filterGoesToTheQueryAndBack()
    {
        QVERIFY(EmployeeFilter().toFilters().isEmpty());
        QVERIFY(EmployeeFilter().isEmpty());
        EmployeeFilter filter;
        filter.departmentId = QStringLiteral("7");
        filter.onlineOnly = true;
        filter.absentOnly = true;
        const QVector<FieldFilter> filters = filter.toFilters();
        QCOMPARE(filters.size(), 3);
        QCOMPARE(filters.at(0).field, employee_field::department);
        QCOMPARE(filters.at(0).value.toId(), QStringLiteral("7"));
        QCOMPARE(filters.at(1).field, employee_field::online);
        QVERIFY(filters.at(1).value.toBool());
        QCOMPARE(filters.at(2).field, employee_field::absent);
        QCOMPARE(EmployeeFilter::fromFilters(filters), filter);

        // Foreign filters are not the employee filters.
        const QVector<FieldFilter> foreign{{QStringLiteral("stage"), FieldValue::reference(FieldType::Status, QStringLiteral("NEW"))},
                                           {employee_field::online, FieldValue::text(QStringLiteral("Y"), FieldType::String)}};
        QVERIFY(EmployeeFilter::fromFilters(foreign).isEmpty());
    }

    void demoBackendOffersTheDomain()
    {
        DemoBackend backend;
        auto *employees = backend.domains().get<EmployeesApi>();
        QVERIFY(employees);
        QCOMPARE(backend.domains().find(QLatin1String("employees")), employees);
        QVERIFY(employees->records());
    }

    void demoEmployeesSearchAndFilter()
    {
        DemoEmployees demo(people());
        RecordSource *source = demo.records();

        QSignalSpy schemaLoaded(source, &RecordSource::schemaLoaded);
        source->requestSchema();
        QVERIFY(schemaLoaded.wait(1000));
        const EntitySchema schema = schemaLoaded.first().at(1).value<EntitySchema>();
        QVERIFY(schema.field(employee_field::mobileApp));
        QCOMPARE(schema.field(employee_field::department)->options.size(), 2);

        const QVector<Record> all = page(source, {});
        QCOMPARE(ids(all), (QStringList{QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3")}));
        const Record &first = all.first();
        QCOMPARE(first.value(employee_field::name).toReference().title, QStringLiteral("Алексей Морозов"));
        QVERIFY(!first.value(employee_field::position).isEmpty());
        QCOMPARE(first.value(employee_field::department).toReference().title, QStringLiteral("Отдел продаж"));
        QVERIFY(!first.value(employee_field::phone).isEmpty());

        // Search by the person's name (the title field holds people).
        RecordQuery byName;
        byName.search = QStringLiteral("соколова");
        QCOMPARE(ids(page(source, byName)), QStringList{QStringLiteral("2")});

        EmployeeFilter online;
        online.onlineOnly = true;
        RecordQuery onlineQuery;
        onlineQuery.filters = online.toFilters();
        QCOMPARE(ids(page(source, onlineQuery)), QStringList{QStringLiteral("1")});

        EmployeeFilter absent;
        absent.absentOnly = true;
        RecordQuery absentQuery;
        absentQuery.filters = absent.toFilters();
        const QVector<Record> away = page(source, absentQuery);
        QCOMPARE(ids(away), QStringList{QStringLiteral("2")});
        QVERIFY(away.first().value(employee_field::absentUntil).toDate().isValid());

        EmployeeFilter development;
        development.departmentId = QStringLiteral("2");
        RecordQuery departmentQuery;
        departmentQuery.filters = development.toFilters();
        QCOMPARE(ids(page(source, departmentQuery)), QStringList{QStringLiteral("3")});
    }
};

QTEST_GUILESS_MAIN(EmployeesTest)
#include "tst_employees.moc"
