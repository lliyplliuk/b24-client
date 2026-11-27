#include "core/employees/demo_employees.h"

#include "core/employees/employee_schema.h"
#include "core/universal/memory_record_source.h"

#include <QDateTime>

namespace bx {

namespace {

QString text(const char *utf8) { return QString::fromUtf8(utf8); }

const QString kSales = QStringLiteral("1");
const QString kDevelopment = QStringLiteral("2");

QVector<FieldOption> demoDepartments()
{
    return {{kSales, text("Отдел продаж")}, {kDevelopment, text("Разработка")}};
}

void put(Record &record, const EntitySchema &schema, const QString &code, const FieldValue &value)
{
    if (const FieldDescriptor *field = schema.field(code))
        record.set(*field, value);
}

Record demoEmployee(const EntitySchema &schema, const Person &person, int index)
{
    static const char *const positions[] = {"Руководитель отдела продаж", "Менеджер по продажам", "Ведущий разработчик"};
    const QDateTime now = QDateTime::currentDateTime();
    const bool sales = index % 3 != 2;
    const FieldOption department = demoDepartments().at(sales ? 0 : 1);

    Record record;
    record.id = person.id;
    put(record, schema, employee_field::name,
        FieldValue::reference(FieldType::User, FieldReference{person.id, person.name, person.avatarUrl}));
    put(record, schema, employee_field::position,
        FieldValue::text(person.position.isEmpty() ? text(positions[index % 3]) : person.position, FieldType::String));
    put(record, schema, employee_field::department,
        FieldValue::references(FieldType::Department, QVector<FieldReference>{{department.id, department.title}}));
    put(record, schema, employee_field::email,
        FieldValue::multifields({{QString(), QStringLiteral("WORK"), QStringLiteral("user%1@example.com").arg(person.id)}}));
    put(record, schema, employee_field::phone,
        FieldValue::multifields({{QString(), QStringLiteral("WORK"), QStringLiteral("+7 495 000-00-%1").arg(10 + index)},
                                 {QString(), QStringLiteral("INNER"), QString::number(100 + index)}}));
    const bool online = index == 0;
    put(record, schema, employee_field::online, FieldValue::boolean(online));
    put(record, schema, employee_field::lastActivity, FieldValue::dateTime(online ? now : now.addSecs(-3600 * (index + 1))));
    const bool absent = index == 1;
    put(record, schema, employee_field::absent, FieldValue::boolean(absent));
    if (absent)
        put(record, schema, employee_field::absentUntil, FieldValue::date(now.date().addDays(7)));
    put(record, schema, employee_field::mobileApp, FieldValue::boolean(index != 2));
    put(record, schema, employee_field::desktopApp, FieldValue::boolean(index == 0));
    return record;
}

} // namespace

DemoEmployees::DemoEmployees(const QVector<Person> &people, QObject *parent) : EmployeesApi(parent)
{
    EmployeeSchemaOptions options;
    options.appUsage = true;
    EntitySchema schema = employeeSchema(options);
    setEmployeeDepartments(schema, demoDepartments());
    QVector<Record> records;
    for (int index = 0; index < people.size(); ++index)
        records.append(demoEmployee(schema, people.at(index), index));
    // The demo has a handful of people: one page.
    m_records = new MemoryRecordSource(schema, 0, this);
    m_records->seed(records);
}

RecordSource *DemoEmployees::records()
{
    return m_records;
}

} // namespace bx
