#include "core/universal/entity_schema.h"
#include "core/universal/field_descriptor.h"
#include "core/universal/field_value.h"
#include "core/universal/record.h"

#include <QTest>

using namespace bx;

class FieldCompositesTest final : public QObject {
    Q_OBJECT
private slots:
    void multifieldKeepsIdValueTypeAndValue()
    {
        FieldDescriptor phone{QStringLiteral("phone"), QStringLiteral("Телефон"), FieldType::Multifield};
        phone.multiple = true;
        phone.subtype = QStringLiteral("phone");
        phone.valueTypes = {{QStringLiteral("WORK"), QStringLiteral("Рабочий")},
                            {QStringLiteral("MOBILE"), QStringLiteral("Мобильный")}};

        const FieldValue numbers = FieldValue::multifields({{QStringLiteral("17"), QStringLiteral("WORK"),
                                                             QStringLiteral("+7 495 000-00-00")},
                                                            {QString(), QStringLiteral("MOBILE"),
                                                             QStringLiteral("+7 900 000-00-00")},
                                                            {QString(), QStringLiteral("MOBILE"), QString()}});
        QCOMPARE(numbers.type(), FieldType::Multifield);
        QCOMPARE(numbers.count(), 2); // blank value dropped
        QCOMPARE(numbers.toMultifield(0).id, QStringLiteral("17"));
        QCOMPARE(numbers.toMultifield(1).valueType, QStringLiteral("MOBILE"));
        QCOMPARE(numbers.check(phone), FieldErrorKind::None);

        const FieldValue fax = FieldValue::multifields({{QString(), QStringLiteral("FAX"), QStringLiteral("1")}});
        QCOMPARE(fax.check(phone), FieldErrorKind::UnknownOption);
    }

    void moneyIsOneValueFromBothDialects()
    {
        // userfieldconfig money: "100.50|RUB"
        const FieldMoney fromUserField = FieldMoney::fromUserField(QStringLiteral("100.50|RUB"));
        QCOMPARE(fromUserField.amount, QStringLiteral("100.50"));
        QCOMPARE(fromUserField.currency, QStringLiteral("RUB"));
        QCOMPARE(fromUserField.toUserField(), QStringLiteral("100.50|RUB"));
        QVERIFY(FieldMoney::fromUserField(QString()).amount.isEmpty());
        QCOMPARE(FieldMoney::fromUserField(QStringLiteral("7")).amount, QStringLiteral("7"));

        // crm.item.fields: opportunity + currencyId are two portal fields behind one Money field.
        FieldDescriptor amount{QStringLiteral("opportunity"), QStringLiteral("Сумма"), FieldType::Money};
        amount.sourceFields = {QStringLiteral("opportunity"), QStringLiteral("currencyId")};
        QCOMPARE(FieldValue::money({QStringLiteral("10"), QStringLiteral("USD")}).check(amount), FieldErrorKind::None);
    }

    void clientBindingsAreLinksOfAllowedTypes()
    {
        FieldDescriptor client{QStringLiteral("client"), QStringLiteral("Клиент"), FieldType::Client};
        client.multiple = true;
        client.linkEntityTypes = {QStringLiteral("crm:company"), QStringLiteral("crm:contact")};
        const FieldValue bindings = FieldValue::clients({{QStringLiteral("crm:company"), QStringLiteral("3")},
                                                         {QStringLiteral("crm:contact"), QStringLiteral("8")}});
        QCOMPARE(bindings.type(), FieldType::Client);
        QCOMPARE(bindings.toLink(1).id, QStringLiteral("8"));
        QCOMPARE(bindings.check(client), FieldErrorKind::None);
        QCOMPARE(FieldValue::clients({{QStringLiteral("crm:deal"), QStringLiteral("1")}}).check(client),
                 FieldErrorKind::UnknownOption);
    }

    void compositeMapsNestedObjects()
    {
        // Rest Integration View "datatype" / OpenAPI "object" with known properties.
        FieldDescriptor size{QStringLiteral("size"), QStringLiteral("Габариты"), FieldType::Composite};
        size.children.push_back(FieldDescriptor{QStringLiteral("width"), QStringLiteral("Ширина"), FieldType::Double});
        size.children.push_back(FieldDescriptor{QStringLiteral("unit"), QStringLiteral("Единица"), FieldType::String});

        FieldComposite parts;
        parts.set(QStringLiteral("width"), FieldValue::number(1.5));
        parts.set(QStringLiteral("unit"), FieldValue::text(QStringLiteral("м"), FieldType::String));
        const FieldValue value = FieldValue::composite(parts);
        QCOMPARE(value.type(), FieldType::Composite);
        QCOMPARE(value.toComposite().part(QStringLiteral("width")).toNumber(), 1.5);
        QVERIFY(value.toComposite().part(QStringLiteral("height")).isEmpty());
        QCOMPARE(value.check(size), FieldErrorKind::None);
        QVERIFY(FieldValue::composite(FieldComposite{}).isEmpty());

        FieldComposite wrong;
        wrong.set(QStringLiteral("width"), FieldValue::text(QStringLiteral("x"), FieldType::String));
        QCOMPARE(FieldValue::composite(wrong).check(size), FieldErrorKind::TypeMismatch);
        FieldComposite extra;
        extra.set(QStringLiteral("depth"), FieldValue::number(1));
        QCOMPARE(FieldValue::composite(extra).check(size), FieldErrorKind::UnknownField);

        Record record;
        QVERIFY(record.set(size, value));
        QCOMPARE(record.value(QStringLiteral("size")), value);
    }

    void formatKeepsEveryDeclaredConstraint()
    {
        FieldDescriptor code{QStringLiteral("code"), QStringLiteral("Код"), FieldType::String};
        code.format.minLength = 2;
        code.format.pattern = QStringLiteral("[A-Z]+");
        QCOMPARE(FieldValue::text(QStringLiteral("AB"), FieldType::String).check(code), FieldErrorKind::None);
        QCOMPARE(FieldValue::text(QStringLiteral("A"), FieldType::String).check(code), FieldErrorKind::Format);
        QCOMPARE(FieldValue::text(QStringLiteral("Ab"), FieldType::String).check(code), FieldErrorKind::Format);

        FieldDescriptor tags{QStringLiteral("tags"), QStringLiteral("Метки"), FieldType::String};
        tags.multiple = true;
        tags.format.minItems = 1;
        tags.format.maxItems = 2;
        QCOMPARE(FieldValue::texts({QStringLiteral("a"), QStringLiteral("b")}, FieldType::String).check(tags),
                 FieldErrorKind::None);
        QCOMPARE(FieldValue::texts({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}, FieldType::String)
                     .check(tags),
                 FieldErrorKind::Format);

        FieldDescriptor price{QStringLiteral("price"), QStringLiteral("Цена"), FieldType::Double};
        price.format.precision = 2;
        QCOMPARE(FieldValue::number(1.25).check(price), FieldErrorKind::None);
        QCOMPARE(FieldValue::number(1.255).check(price), FieldErrorKind::Format);

        FieldDescriptor scan{QStringLiteral("scan"), QStringLiteral("Скан"), FieldType::File};
        scan.format.maxFileSize = 100;
        scan.format.fileExtensions = {QStringLiteral("pdf")};
        QCOMPARE(FieldValue::file({QStringLiteral("1"), QStringLiteral("a.PDF"), QUrl(), 100}).check(scan),
                 FieldErrorKind::None);
        QCOMPARE(FieldValue::file({QStringLiteral("1"), QStringLiteral("a.pdf"), QUrl(), 101}).check(scan),
                 FieldErrorKind::Format);
        QCOMPARE(FieldValue::file({QStringLiteral("1"), QStringLiteral("a.png"), QUrl(), 1}).check(scan),
                 FieldErrorKind::Format);
    }

    void titleMayArriveLater()
    {
        // Rest Integration View gives no titles: the field still works, titles come from another call.
        EntitySchema schema;
        schema.fields.append(FieldDescriptor{QStringLiteral("QUANTITY"), QString(), FieldType::Double});
        schema.fields.append(FieldDescriptor{QStringLiteral("NAME"), QStringLiteral("Имя"), FieldType::String});
        QCOMPARE(schema.field(QStringLiteral("QUANTITY"))->displayTitle(), QStringLiteral("QUANTITY"));

        schema.resolveTitles({{QStringLiteral("QUANTITY"), QStringLiteral("Количество")},
                              {QStringLiteral("NAME"), QStringLiteral("Другое")}});
        QCOMPARE(schema.field(QStringLiteral("QUANTITY"))->displayTitle(), QStringLiteral("Количество"));
        QCOMPARE(schema.field(QStringLiteral("NAME"))->title, QStringLiteral("Имя")); // portal title wins
    }
};

QTEST_GUILESS_MAIN(FieldCompositesTest)
#include "tst_field_composites.moc"
