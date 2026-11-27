#include "core/universal/demo_records.h"

#include "core/universal/static_schema.h"

#include <QTimeZone>

namespace bx {

namespace {

QString text(const char *utf8) { return QString::fromUtf8(utf8); }

QDateTime moscow(int year, int month, int day, int hour, int minute)
{
    return QDateTime(QDate(year, month, day), QTime(hour, minute), QTimeZone(3 * 3600));
}

FieldDescriptor &filterable(FieldDescriptor &field)
{
    field.filterable = true;
    return field;
}

FieldReference person(const char *id, const char *name) { return {text(id), text(name)}; }

} // namespace

EntitySchema demoRecordSchema()
{
    StaticSchema schema({QStringLiteral("demo"), QStringLiteral("deal"), QString()});
    filterable(schema.add(QStringLiteral("title"), text("Название"), FieldType::String)).sortable = true;
    schema.add(QStringLiteral("description"), text("Описание"), FieldType::Text).hidden = true;
    filterable(schema.add(QStringLiteral("count"), text("Количество"), FieldType::Integer)).sortable = true;
    {
        FieldDescriptor &rating = schema.add(QStringLiteral("rating"), text("Оценка"), FieldType::Double);
        rating.sortable = true;
        rating.filterable = true;
        rating.format.precision = 1;
    }
    filterable(schema.add(QStringLiteral("paid"), text("Оплачено"), FieldType::Boolean));
    filterable(schema.add(QStringLiteral("due"), text("Срок"), FieldType::Date)).sortable = true;
    filterable(schema.add(QStringLiteral("createdAt"), text("Создано"), FieldType::DateTime)).sortable = true;
    filterable(schema.add(QStringLiteral("amount"), text("Сумма"), FieldType::Money)).sortable = true;
    schema.add(QStringLiteral("site"), text("Сайт"), FieldType::Url).hidden = true;
    schema.add(QStringLiteral("address"), text("Адрес"), FieldType::Address).hidden = true;
    filterable(schema.add(QStringLiteral("contract"), text("Договор"), FieldType::File));
    filterable(schema.add(QStringLiteral("priority"), text("Приоритет"), FieldType::Enumeration)).options = {
        {QStringLiteral("low"), text("Низкий"), QStringLiteral("#9aa5ad")},
        {QStringLiteral("high"), text("Высокий"), QStringLiteral("#ff5752")},
    };
    filterable(schema.add(QStringLiteral("owner"), text("Ответственный"), FieldType::User)).sortable = true;
    {
        FieldDescriptor &observers = schema.add(QStringLiteral("observers"), text("Наблюдатели"), FieldType::User);
        observers.multiple = true;
        observers.hidden = true;
    }
    filterable(schema.add(QStringLiteral("department"), text("Подразделение"), FieldType::Department));
    filterable(schema.add(QStringLiteral("company"), text("Компания"), FieldType::EntityLink)).linkEntityTypes = {
        QStringLiteral("crm:company")};
    {
        FieldDescriptor &stage = schema.add(QStringLiteral("stage"), text("Стадия"), FieldType::Status);
        stage.sortable = true;
        stage.filterable = true;
        stage.options = {
            {QStringLiteral("NEW"), text("Новая"), QStringLiteral("#39A8EF"), QStringLiteral("P")},
            {QStringLiteral("WON"), text("Успешна"), QStringLiteral("#7BD500"), QStringLiteral("S")},
            {QStringLiteral("LOSE"), text("Провалена"), QStringLiteral("#FF5752"), QStringLiteral("F")},
        };
    }
    filterable(schema.add(QStringLiteral("category"), text("Воронка"), FieldType::Category)).options = {
        {QStringLiteral("0"), text("Общая")},
        {QStringLiteral("5"), text("Партнёры")},
    };
    schema.add(QStringLiteral("product"), text("Товар"), FieldType::IblockElement).hidden = true;
    schema.add(QStringLiteral("catalogSection"), text("Раздел каталога"), FieldType::IblockSection).hidden = true;
    schema.add(QStringLiteral("dictionary"), text("Справочник"), FieldType::HlblockElement).hidden = true;
    schema.add(QStringLiteral("note"), text("Заметка"), FieldType::Html).hidden = true;
    {
        FieldDescriptor &phone = schema.add(QStringLiteral("phone"), text("Телефон"), FieldType::Multifield);
        phone.subtype = QStringLiteral("phone");
        phone.multiple = true;
        phone.valueTypes = {{QStringLiteral("WORK"), text("Рабочий")}, {QStringLiteral("MOBILE"), text("Мобильный")}};
    }
    {
        FieldDescriptor &client = schema.add(QStringLiteral("client"), text("Клиент"), FieldType::Client);
        client.multiple = true;
        client.linkEntityTypes = {QStringLiteral("crm:contact"), QStringLiteral("crm:company")};
    }
    schema.add(QStringLiteral("booking"), text("Бронирование"), FieldType::ResourceBooking);
    {
        FieldDescriptor &size = schema.add(QStringLiteral("size"), text("Габариты"), FieldType::Composite);
        size.children.push_back(FieldDescriptor{QStringLiteral("width"), text("Ширина"), FieldType::Integer});
        size.children.push_back(FieldDescriptor{QStringLiteral("height"), text("Высота"), FieldType::Integer});
        size.children.push_back(FieldDescriptor{QStringLiteral("unit"), text("Единица"), FieldType::String});
    }
    {
        FieldDescriptor &legacy = schema.add(QStringLiteral("legacy"), text("Старое поле"), FieldType::Opaque);
        legacy.portalType = QStringLiteral("rest_42_x");
    }
    schema.setTitleField(QStringLiteral("title"));
    return schema.schema();
}

QVector<Record> demoRecords(const EntitySchema &schema)
{
    const auto field = [&schema](const char *code) -> const FieldDescriptor & {
        return *schema.field(QString::fromLatin1(code));
    };
    QVector<Record> records;
    const auto make = [&records](const QString &id) -> Record & {
        Record record;
        record.id = id;
        record.rights.update = true;
        record.rights.remove = true;
        records.append(record);
        return records.last();
    };

    {
        Record &deal = make(QStringLiteral("1"));
        deal.set(field("title"), FieldValue::text(text("Поставка велосипедов"), FieldType::String));
        deal.set(field("description"), FieldValue::text(text("Первая партия\nдо конца года"), FieldType::Text));
        deal.set(field("count"), FieldValue::integer(12500));
        deal.set(field("rating"), FieldValue::number(4.5));
        deal.set(field("paid"), FieldValue::boolean(true));
        deal.set(field("due"), FieldValue::date(QDate(2026, 12, 31)));
        deal.set(field("createdAt"), FieldValue::dateTime(moscow(2026, 11, 27, 10, 0)));
        deal.set(field("amount"), FieldValue::money({QStringLiteral("1250000.50"), QStringLiteral("RUB")}));
        deal.set(field("site"), FieldValue::text(QStringLiteral("https://example.com"), FieldType::Url));
        deal.set(field("address"), FieldValue::text(text("Москва, ул. Тверская, 1"), FieldType::Address));
        deal.set(field("contract"), FieldValue::file({QStringLiteral("501"), text("Договор поставки.pdf")}));
        deal.set(field("priority"), FieldValue::reference(FieldType::Enumeration, QStringLiteral("high")));
        deal.set(field("owner"), FieldValue::reference(FieldType::User, person("10", "Анна Смирнова")));
        deal.set(field("observers"), FieldValue::references(FieldType::User, QVector<FieldReference>{
                                                                 person("11", "Борис Орлов"), person("12", "Вера Ким")}));
        deal.set(field("department"), FieldValue::reference(FieldType::Department, person("3", "Отдел продаж")));
        deal.set(field("company"), FieldValue::link({QStringLiteral("crm:company"), QStringLiteral("7"), text("ООО «Вело»")}));
        deal.set(field("stage"), FieldValue::reference(FieldType::Status, QStringLiteral("NEW")));
        deal.set(field("category"), FieldValue::reference(FieldType::Category, QStringLiteral("0")));
        deal.set(field("product"), FieldValue::reference(FieldType::IblockElement, person("900", "Велосипед городской")));
        deal.set(field("catalogSection"), FieldValue::reference(FieldType::IblockSection, person("90", "Велосипеды")));
        deal.set(field("dictionary"), FieldValue::reference(FieldType::HlblockElement, person("4", "Красный")));
        deal.set(field("note"), FieldValue::text(QStringLiteral("<p>Звонить <b>после 12</b></p>"), FieldType::Html));
        deal.set(field("phone"), FieldValue::multifields({{QStringLiteral("1"), QStringLiteral("WORK"), QStringLiteral("+7 495 000-00-01")},
                                                          {QStringLiteral("2"), QStringLiteral("MOBILE"), QStringLiteral("+7 900 000-00-02")}}));
        deal.set(field("client"), FieldValue::clients({{QStringLiteral("crm:contact"), QStringLiteral("21"), text("Иван Петров")},
                                                       {QStringLiteral("crm:company"), QStringLiteral("7"), text("ООО «Вело»")}}));
        deal.set(field("booking"), FieldValue::booking({QString(), QStringLiteral("user"), QStringLiteral("10"),
                                                        moscow(2026, 12, 1, 10, 0), moscow(2026, 12, 1, 11, 30),
                                                        text("Консультация")}));
        FieldComposite size;
        size.set(QStringLiteral("width"), FieldValue::integer(120));
        size.set(QStringLiteral("height"), FieldValue::integer(80));
        size.set(QStringLiteral("unit"), FieldValue::text(text("см"), FieldType::String));
        deal.set(field("size"), FieldValue::composite(size));
        deal.set(field("legacy"), FieldValue::text(QStringLiteral("{\"x\":1}"), FieldType::Opaque));
    }
    {
        Record &deal = make(QStringLiteral("2"));
        deal.set(field("title"), FieldValue::text(text("Ремонт парка"), FieldType::String));
        deal.set(field("count"), FieldValue::integer(3));
        deal.set(field("rating"), FieldValue::number(3.0));
        deal.set(field("paid"), FieldValue::boolean(false));
        deal.set(field("due"), FieldValue::date(QDate(2027, 1, 15)));
        deal.set(field("createdAt"), FieldValue::dateTime(moscow(2026, 11, 20, 23, 30)));
        deal.set(field("amount"), FieldValue::money({QStringLiteral("45000"), QStringLiteral("USD")}));
        deal.set(field("priority"), FieldValue::reference(FieldType::Enumeration, QStringLiteral("low")));
        deal.set(field("owner"), FieldValue::reference(FieldType::User, person("11", "Борис Орлов")));
        deal.set(field("stage"), FieldValue::reference(FieldType::Status, QStringLiteral("WON")));
        deal.set(field("category"), FieldValue::reference(FieldType::Category, QStringLiteral("5")));
        deal.set(field("client"), FieldValue::clients({{QStringLiteral("crm:contact"), QStringLiteral("22"), text("Мария Лебедева")}}));
    }
    {
        Record &deal = make(QStringLiteral("3"));
        deal.set(field("title"), FieldValue::text(text("Аренда склада"), FieldType::String));
        deal.set(field("count"), FieldValue::integer(1));
        deal.set(field("amount"), FieldValue::money({QStringLiteral("-300.75"), QStringLiteral("EUR")}));
        deal.set(field("owner"), FieldValue::reference(FieldType::User, person("12", "Вера Ким")));
        deal.set(field("stage"), FieldValue::reference(FieldType::Status, QStringLiteral("LOSE")));
        deal.set(field("contract"), FieldValue::file({QStringLiteral("502"), text("Акт.docx")}));
    }
    {
        Record &deal = make(QStringLiteral("4"));
        deal.set(field("title"), FieldValue::text(text("Обучение механиков"), FieldType::String));
        deal.set(field("count"), FieldValue::integer(8));
        deal.set(field("createdAt"), FieldValue::dateTime(moscow(2026, 10, 2, 9, 15)));
        deal.set(field("stage"), FieldValue::reference(FieldType::Status, QStringLiteral("NEW")));
    }
    {
        Record &deal = make(QStringLiteral("5"));
        deal.set(field("title"), FieldValue::text(text("Сервисный договор"), FieldType::String));
        deal.set(field("count"), FieldValue::integer(40));
        deal.set(field("amount"), FieldValue::money({QStringLiteral("99.90"), QStringLiteral("RUB")}));
        deal.set(field("owner"), FieldValue::reference(FieldType::User, person("10", "Анна Смирнова")));
        deal.set(field("stage"), FieldValue::reference(FieldType::Status, QStringLiteral("WON")));
    }
    return records;
}

} // namespace bx
