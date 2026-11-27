#include "core/employees/employee_schema.h"

#include "core/universal/static_schema.h"

namespace bx {

namespace {

QString text(const char *utf8) { return QString::fromUtf8(utf8); }

} // namespace

EntitySchema employeeSchema(const EmployeeSchemaOptions &options)
{
    StaticSchema schema({QStringLiteral("employees"), QStringLiteral("user"), QString()});
    schema.add(employee_field::name, text("Сотрудник"), FieldType::User).sortable = true;
    schema.add(employee_field::position, text("Должность"), FieldType::String).sortable = true;
    {
        FieldDescriptor &department = schema.add(employee_field::department, text("Подразделение"),
                                                 FieldType::Department);
        department.multiple = true;
        department.filterable = true;
        department.optionsSource = QStringLiteral("department.get");
    }
    {
        FieldDescriptor &email = schema.add(employee_field::email, text("E-mail"), FieldType::Multifield);
        email.subtype = QStringLiteral("email");
        email.multiple = true;
        email.valueTypes = {{QStringLiteral("WORK"), text("Рабочий")}};
    }
    {
        FieldDescriptor &phone = schema.add(employee_field::phone, text("Телефон"), FieldType::Multifield);
        phone.subtype = QStringLiteral("phone");
        phone.multiple = true;
        phone.valueTypes = {{QStringLiteral("WORK"), text("Рабочий")},
                            {QStringLiteral("MOBILE"), text("Мобильный")},
                            {QStringLiteral("INNER"), text("Внутренний")}};
    }
    schema.add(employee_field::online, text("В сети"), FieldType::Boolean).filterable = true;
    schema.add(employee_field::lastActivity, text("Был(а) в сети"), FieldType::DateTime);
    schema.add(employee_field::absent, text("Отсутствует"), FieldType::Boolean).filterable = true;
    schema.add(employee_field::absentUntil, text("Отсутствует до"), FieldType::Date).hidden = true;
    if (options.appUsage) {
        schema.add(employee_field::mobileApp, text("Мобильное приложение"), FieldType::Boolean);
        schema.add(employee_field::desktopApp, text("Десктоп-приложение"), FieldType::Boolean);
    }
    schema.setTitleField(employee_field::name);
    EntitySchema result = schema.schema();
    for (FieldDescriptor &field : result.fields)
        field.readOnly = true; // the list only reads; profile changes are the profile's (С2)
    return result;
}

void setEmployeeDepartments(EntitySchema &schema, const QVector<FieldOption> &departments)
{
    for (FieldDescriptor &field : schema.fields)
        if (field.code == employee_field::department)
            field.options = departments;
}

} // namespace bx
