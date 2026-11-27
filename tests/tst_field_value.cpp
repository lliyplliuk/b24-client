#include "core/universal/field_descriptor.h"
#include "core/universal/field_value.h"
#include "core/universal/record.h"

#include <QTest>

using namespace bx;

class FieldValueTest final : public QObject {
    Q_OBJECT
private slots:
    void itemIsOneItemOfTheSameType()
    {
        const FieldValue phones = FieldValue::multifields({{QStringLiteral("1"), QStringLiteral("WORK"), QStringLiteral("+7 1")},
                                                           {QStringLiteral("2"), QStringLiteral("MOBILE"), QStringLiteral("+7 2")}});
        const FieldValue second = phones.item(1);
        QCOMPARE(second.type(), FieldType::Multifield);
        QVERIFY(second.isValid());
        QVERIFY(!second.isMultiple());
        QCOMPARE(second.count(), 1);
        QCOMPARE(second.toMultifield().value, QStringLiteral("+7 2"));
        QVERIFY(phones.item(2).isEmpty());
        QVERIFY(phones.item(-1).isEmpty());
        QCOMPARE(phones.item(2).type(), FieldType::Multifield);
        const FieldValue people = FieldValue::users({QStringLiteral("10"), QStringLiteral("11")});
        QCOMPARE(people.item(0).toId(), QStringLiteral("10"));
        QCOMPARE(people.item(0).type(), FieldType::User);
    }

    void defaultValueIsEmptyAndUntyped()
    {
        const FieldValue value;
        QVERIFY(value.isEmpty());
        QVERIFY(value.isValid());
        QVERIFY(!value.isMultiple());
        QCOMPARE(value.type(), FieldType::Opaque);
        QCOMPARE(value.count(), 0);
    }

    void scalarConstructorsKeepTypeAndValue()
    {
        QCOMPARE(FieldValue::text(QStringLiteral("Сделка"), FieldType::String).toText(), QStringLiteral("Сделка"));
        QCOMPARE(FieldValue::integer(42).toInteger(), 42);
        QCOMPARE(FieldValue::integer(42).type(), FieldType::Integer);
        QCOMPARE(FieldValue::number(2.5).toNumber(), 2.5);
        QCOMPARE(FieldValue::boolean(true).toBool(), true);
        QCOMPARE(FieldValue::date(QDate(2026, 11, 27)).toDate(), QDate(2026, 11, 27));
        const QDateTime moment(QDate(2026, 11, 27), QTime(10, 30), Qt::UTC);
        QCOMPARE(FieldValue::dateTime(moment).toDateTime(), moment);

        const FieldValue money = FieldValue::money({QStringLiteral("1500.50"), QStringLiteral("RUB")});
        QCOMPARE(money.type(), FieldType::Money);
        QCOMPARE(money.toMoney().amount, QStringLiteral("1500.50"));
        QCOMPARE(money.toMoney().currency, QStringLiteral("RUB"));

        const FieldValue link = FieldValue::link({QStringLiteral("crm:contact"), QStringLiteral("7")});
        QCOMPARE(link.type(), FieldType::EntityLink);
        QCOMPARE(link.toLink().entityType, QStringLiteral("crm:contact"));
        QCOMPARE(link.toLink().id, QStringLiteral("7"));

        const FieldValue file = FieldValue::file({QStringLiteral("f1"), QStringLiteral("a.pdf"), QUrl(), 10});
        QCOMPARE(file.type(), FieldType::File);
        QCOMPARE(file.toFile().name, QStringLiteral("a.pdf"));

        const FieldValue stage = FieldValue::reference(FieldType::Status, QStringLiteral("C5:NEW"));
        QCOMPARE(stage.type(), FieldType::Status);
        QCOMPARE(stage.toId(), QStringLiteral("C5:NEW"));
    }

    void constructorRejectsWrongFamily()
    {
        QVERIFY(!FieldValue::text(QStringLiteral("x"), FieldType::Integer).isValid());
        QVERIFY(!FieldValue::reference(FieldType::Money, QStringLiteral("1")).isValid());
        QVERIFY(FieldValue::reference(FieldType::User, QStringLiteral("1")).isValid());
    }

    void emptinessIsNormalised()
    {
        QVERIFY(FieldValue::text(QString(), FieldType::String).isEmpty());
        QVERIFY(FieldValue::date(QDate()).isEmpty());
        QVERIFY(FieldValue::dateTime(QDateTime()).isEmpty());
        QVERIFY(FieldValue::money({QString(), QStringLiteral("RUB")}).isEmpty());
        QVERIFY(FieldValue::link({QStringLiteral("crm:deal"), QString()}).isEmpty());
        QVERIFY(FieldValue::users({}).isEmpty());
        QVERIFY(FieldValue::users({QString(), QString()}).isEmpty());
        QVERIFY(!FieldValue::boolean(false).isEmpty());
        QVERIFY(!FieldValue::integer(0).isEmpty());

        // A typed empty value still says which type it clears.
        const FieldValue cleared = FieldValue::empty(FieldType::User, true);
        QVERIFY(cleared.isEmpty());
        QVERIFY(cleared.isMultiple());
        QCOMPARE(cleared.type(), FieldType::User);
    }

    void multipleValuesKeepOrderAndDropBlanks()
    {
        const FieldValue people = FieldValue::users({QStringLiteral("3"), QString(), QStringLiteral("1")});
        QVERIFY(people.isMultiple());
        QCOMPARE(people.type(), FieldType::User);
        QCOMPARE(people.count(), 2);
        QCOMPARE(people.ids(), (QStringList{QStringLiteral("3"), QStringLiteral("1")}));

        const FieldValue one = FieldValue::texts({QStringLiteral("a")}, FieldType::String);
        QVERIFY(one.isMultiple());
        QCOMPARE(one.texts(), QStringList{QStringLiteral("a")});
        QVERIFY(!FieldValue::text(QStringLiteral("a"), FieldType::String).isMultiple());
    }

    void equalityComparesTypeMultiplicityAndItems()
    {
        QCOMPARE(FieldValue::users({QStringLiteral("1")}), FieldValue::users({QStringLiteral("1")}));
        QVERIFY(FieldValue::users({QStringLiteral("1")}) != FieldValue::reference(FieldType::User, QStringLiteral("1")));
        QVERIFY(FieldValue::integer(1) != FieldValue::number(1));
        QVERIFY(FieldValue::money({QStringLiteral("1"), QStringLiteral("RUB")})
                != FieldValue::money({QStringLiteral("1"), QStringLiteral("USD")}));
    }

    void checkAgainstDescriptor()
    {
        FieldDescriptor observers{QStringLiteral("observers"), QStringLiteral("Наблюдатели"), FieldType::User};
        observers.multiple = true;
        QCOMPARE(FieldValue::users({QStringLiteral("1")}).check(observers), FieldErrorKind::None);
        QCOMPARE(FieldValue::reference(FieldType::User, QStringLiteral("1")).check(observers),
                 FieldErrorKind::MultipleMismatch);
        QCOMPARE(FieldValue::integer(1).check(observers), FieldErrorKind::TypeMismatch);
        QCOMPARE(FieldValue::empty(FieldType::User, true).check(observers), FieldErrorKind::None);

        FieldDescriptor source{QStringLiteral("sourceId"), QStringLiteral("Источник"), FieldType::Enumeration};
        source.options = {{QStringLiteral("CALL"), QStringLiteral("Звонок")}, {QStringLiteral("WEB"), QStringLiteral("Сайт")}};
        QCOMPARE(FieldValue::reference(FieldType::Enumeration, QStringLiteral("WEB")).check(source), FieldErrorKind::None);
        QCOMPARE(FieldValue::reference(FieldType::Enumeration, QStringLiteral("FAX")).check(source),
                 FieldErrorKind::UnknownOption);

        FieldDescriptor title{QStringLiteral("title"), QStringLiteral("Название"), FieldType::String};
        title.format.maxLength = 3;
        QCOMPARE(FieldValue::text(QStringLiteral("abc"), FieldType::String).check(title), FieldErrorKind::None);
        QCOMPARE(FieldValue::text(QStringLiteral("abcd"), FieldType::String).check(title), FieldErrorKind::Format);

        FieldDescriptor percent{QStringLiteral("probability"), QStringLiteral("Вероятность"), FieldType::Integer};
        percent.format.minimum = 0;
        percent.format.maximum = 100;
        QCOMPARE(FieldValue::integer(100).check(percent), FieldErrorKind::None);
        QCOMPARE(FieldValue::integer(101).check(percent), FieldErrorKind::Format);

        QCOMPARE(FieldValue::text(QStringLiteral("x"), FieldType::Integer).check(percent), FieldErrorKind::TypeMismatch);
    }

    void recordAcceptsOnlyFittingValues()
    {
        FieldDescriptor amount{QStringLiteral("opportunity"), QStringLiteral("Сумма"), FieldType::Money};
        Record record;
        record.id = QStringLiteral("1");
        QVERIFY(record.set(amount, FieldValue::money({QStringLiteral("10"), QStringLiteral("RUB")})));
        QVERIFY(!record.set(amount, FieldValue::number(10)));
        QCOMPARE(record.value(QStringLiteral("opportunity")).toMoney().amount, QStringLiteral("10"));
        QVERIFY(record.value(QStringLiteral("missing")).isEmpty());
        QVERIFY(record.has(QStringLiteral("opportunity")));
    }

    void opaqueFieldKeepsRawText()
    {
        FieldDescriptor unknown{QStringLiteral("UF_CRM_9"), QStringLiteral("Новое поле"), FieldType::Opaque};
        unknown.portalType = QStringLiteral("rest_42_custom");
        Record record;
        QVERIFY(record.set(unknown, FieldValue::text(QStringLiteral("{raw}"), FieldType::Opaque)));
        QCOMPARE(record.value(unknown.code).toText(), QStringLiteral("{raw}"));
        QVERIFY(!unknown.editable());
    }
};

QTEST_GUILESS_MAIN(FieldValueTest)
#include "tst_field_value.moc"
