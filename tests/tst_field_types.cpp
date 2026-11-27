#include "core/universal/field_descriptor.h"
#include "core/universal/field_value.h"
#include "core/universal/record_patch.h"

#include <QTest>
#include <QTimeZone>

using namespace bx;

namespace {

QDateTime utc(int hour) { return QDateTime(QDate(2026, 11, 27), QTime(hour, 0), Qt::UTC); }

// One pair (smaller, larger) per FieldType: every type must order without throwing.
QVector<QPair<FieldValue, FieldValue>> pairsOfEveryType()
{
    FieldComposite a;
    a.set(QStringLiteral("x"), FieldValue::integer(1));
    FieldComposite b;
    b.set(QStringLiteral("x"), FieldValue::integer(2));
    return {
        {FieldValue::text(QStringLiteral("a"), FieldType::String), FieldValue::text(QStringLiteral("b"), FieldType::String)},
        {FieldValue::text(QStringLiteral("a"), FieldType::Text), FieldValue::text(QStringLiteral("b"), FieldType::Text)},
        {FieldValue::integer(1), FieldValue::integer(2)},
        {FieldValue::number(1.5), FieldValue::number(2.5)},
        {FieldValue::boolean(false), FieldValue::boolean(true)},
        {FieldValue::date(QDate(2026, 1, 1)), FieldValue::date(QDate(2026, 1, 2))},
        {FieldValue::dateTime(utc(1)), FieldValue::dateTime(utc(2))},
        {FieldValue::money({QStringLiteral("9.5"), QStringLiteral("RUB")}),
         FieldValue::money({QStringLiteral("10"), QStringLiteral("RUB")})},
        {FieldValue::text(QStringLiteral("a.ru"), FieldType::Url), FieldValue::text(QStringLiteral("b.ru"), FieldType::Url)},
        {FieldValue::text(QStringLiteral("A"), FieldType::Address), FieldValue::text(QStringLiteral("B"), FieldType::Address)},
        {FieldValue::file({QStringLiteral("1"), QStringLiteral("a.pdf")}),
         FieldValue::file({QStringLiteral("2"), QStringLiteral("b.pdf")})},
        {FieldValue::reference(FieldType::Enumeration, {QStringLiteral("2"), QStringLiteral("Альфа")}),
         FieldValue::reference(FieldType::Enumeration, {QStringLiteral("1"), QStringLiteral("Бета")})},
        {FieldValue::reference(FieldType::User, {QStringLiteral("9"), QStringLiteral("Анна")}),
         FieldValue::reference(FieldType::User, {QStringLiteral("1"), QStringLiteral("Борис")})},
        {FieldValue::reference(FieldType::Department, QStringLiteral("1")),
         FieldValue::reference(FieldType::Department, QStringLiteral("2"))},
        {FieldValue::link({QStringLiteral("crm:deal"), QStringLiteral("1"), QStringLiteral("А")}),
         FieldValue::link({QStringLiteral("crm:deal"), QStringLiteral("2"), QStringLiteral("Б")})},
        {FieldValue::reference(FieldType::Status, QStringLiteral("A")), FieldValue::reference(FieldType::Status, QStringLiteral("B"))},
        {FieldValue::reference(FieldType::Category, QStringLiteral("1")),
         FieldValue::reference(FieldType::Category, QStringLiteral("2"))},
        {FieldValue::reference(FieldType::IblockElement, QStringLiteral("1")),
         FieldValue::reference(FieldType::IblockElement, QStringLiteral("2"))},
        {FieldValue::reference(FieldType::IblockSection, QStringLiteral("1")),
         FieldValue::reference(FieldType::IblockSection, QStringLiteral("2"))},
        {FieldValue::reference(FieldType::HlblockElement, QStringLiteral("1")),
         FieldValue::reference(FieldType::HlblockElement, QStringLiteral("2"))},
        {FieldValue::text(QStringLiteral("<b>a</b>"), FieldType::Html), FieldValue::text(QStringLiteral("<b>b</b>"), FieldType::Html)},
        {FieldValue::multifield({QString(), QStringLiteral("WORK"), QStringLiteral("1")}),
         FieldValue::multifield({QString(), QStringLiteral("WORK"), QStringLiteral("2")})},
        {FieldValue::clients({{QStringLiteral("crm:company"), QStringLiteral("1"), QStringLiteral("А")}}),
         FieldValue::clients({{QStringLiteral("crm:company"), QStringLiteral("2"), QStringLiteral("Б")}})},
        {FieldValue::booking({QString(), QStringLiteral("user"), QStringLiteral("1"), utc(1), utc(2)}),
         FieldValue::booking({QString(), QStringLiteral("user"), QStringLiteral("1"), utc(3), utc(4)})},
        {FieldValue::text(QStringLiteral("a"), FieldType::Opaque), FieldValue::text(QStringLiteral("b"), FieldType::Opaque)},
        {FieldValue::composite(a), FieldValue::composite(b)},
    };
}

} // namespace

class FieldTypesTest final : public QObject {
    Q_OBJECT
private slots:
    void newFileIsAnUploadNotBlank()
    {
        FieldFile local;
        local.name = QStringLiteral("скан.pdf");
        local.localPath = QStringLiteral("/home/u/скан.pdf");
        QVERIFY(local.isUpload());
        const FieldValue value = FieldValue::file(local);
        QVERIFY(!value.isEmpty());

        FieldFile fromDisk;
        fromDisk.diskObjectId = QStringLiteral("n42");
        QVERIFY(fromDisk.isUpload());
        QVERIFY(!FieldValue::file(fromDisk).isEmpty());
        QVERIFY(FieldValue::file(FieldFile{}).isEmpty());

        FieldDescriptor scan{QStringLiteral("scan"), QStringLiteral("Скан"), FieldType::File};
        EntitySchema schema;
        schema.fields.append(scan);
        RecordPatch patch;
        patch.set(scan.code, value);
        Record record;
        record.rights.update = true;
        QVERIFY(patch.validate(schema, record.rights, false).isEmpty());
        QVERIFY(patch.applyTo(record, schema));
        QCOMPARE(record.value(scan.code).toFile().localPath, QStringLiteral("/home/u/скан.pdf"));
    }

    void referencesKeepDisplayData()
    {
        const FieldReference anna{QStringLiteral("7"), QStringLiteral("Анна Петрова"),
                                  QUrl(QStringLiteral("https://p/a.png")), QUrl(QStringLiteral("https://p/u/7/"))};
        const FieldValue user = FieldValue::reference(FieldType::User, anna);
        QCOMPARE(user.toReference().title, QStringLiteral("Анна Петрова"));
        QCOMPARE(user.toReference().avatar, QUrl(QStringLiteral("https://p/a.png")));
        QCOMPARE(user.toId(), QStringLiteral("7"));

        const FieldValue many = FieldValue::references(FieldType::User, QVector<FieldReference>{anna});
        QCOMPARE(many.toReference(0).url, QUrl(QStringLiteral("https://p/u/7/")));

        const FieldValue link = FieldValue::link({QStringLiteral("crm:contact"), QStringLiteral("3"), QStringLiteral("ООО Ромашка")});
        QCOMPARE(link.toLink().title, QStringLiteral("ООО Ромашка"));
        QCOMPARE(FieldValue::clients({{QStringLiteral("crm:company"), QStringLiteral("1"), QStringLiteral("Ромашка")}})
                     .toLink()
                     .title,
                 QStringLiteral("Ромашка"));

        // Display data is not identity: a fresher title is not a change.
        QCOMPARE(user, FieldValue::reference(FieldType::User, QStringLiteral("7")));
        QVERIFY(link == FieldValue::link({QStringLiteral("crm:contact"), QStringLiteral("3")}));
    }

    void everyTypeOrdersWithoutThrowing()
    {
        for (const auto &pair : pairsOfEveryType()) {
            const FieldType type = pair.first.type();
            if (!FieldValue::orderable(type)) {
                QCOMPARE(type, FieldType::Composite);
                QCOMPARE(FieldValue::compare(pair.first, pair.second), 0);
                continue;
            }
            QVERIFY2(FieldValue::compare(pair.first, pair.second) < 0, qPrintable(QString::number(int(type))));
            QVERIFY(FieldValue::compare(pair.second, pair.first) > 0);
            QCOMPARE(FieldValue::compare(pair.first, pair.first), 0);
        }
        // Empty first; different families do not throw.
        QVERIFY(FieldValue::compare(FieldValue(), FieldValue::integer(1)) < 0);
        FieldValue::compare(FieldValue::integer(1), FieldValue::text(QStringLiteral("a"), FieldType::String));
        QCOMPARE(pairsOfEveryType().size(), int(FieldType::Opaque) + 1);
    }

    void moneyComparesNormalizedDecimals()
    {
        QCOMPARE(FieldMoney({QStringLiteral("10.50"), QStringLiteral("RUB")}).normalizedAmount(), QStringLiteral("10.5"));
        QCOMPARE(FieldMoney({QStringLiteral("010.00"), QStringLiteral("RUB")}).normalizedAmount(), QStringLiteral("10"));
        QCOMPARE(FieldMoney({QStringLiteral("-0.0"), QStringLiteral("RUB")}).normalizedAmount(), QStringLiteral("0"));
        QCOMPARE(FieldMoney({QStringLiteral("1,5"), QStringLiteral("RUB")}).normalizedAmount(), QString());
        QVERIFY(!FieldMoney({QStringLiteral("abc"), QStringLiteral("RUB")}).hasValidAmount());
        QVERIFY(FieldMoney({QStringLiteral("10.50"), QStringLiteral("RUB")}) == FieldMoney({QStringLiteral("10.5"), QStringLiteral("RUB")}));
        QVERIFY(FieldMoney::compareAmounts(QStringLiteral("-2"), QStringLiteral("-10")) > 0);
        QVERIFY(FieldMoney::compareAmounts(QStringLiteral("9.99"), QStringLiteral("10")) < 0);
        QVERIFY(FieldMoney::compareAmounts(QStringLiteral("10.10"), QStringLiteral("10.1")) == 0);

        FieldDescriptor amount{QStringLiteral("opportunity"), QStringLiteral("Сумма"), FieldType::Money};
        QCOMPARE(FieldValue::money({QStringLiteral("1e5"), QStringLiteral("RUB")}).check(amount), FieldErrorKind::Format);
        amount.format.precision = 2;
        QCOMPARE(FieldValue::money({QStringLiteral("1.25"), QStringLiteral("RUB")}).check(amount), FieldErrorKind::None);
        QCOMPARE(FieldValue::money({QStringLiteral("1.250"), QStringLiteral("RUB")}).check(amount), FieldErrorKind::None);
        QCOMPARE(FieldValue::money({QStringLiteral("1.255"), QStringLiteral("RUB")}).check(amount), FieldErrorKind::Format);
    }

    void doublePrecisionWithoutEpsilon()
    {
        FieldDescriptor price{QStringLiteral("price"), QStringLiteral("Цена"), FieldType::Double};
        price.format.precision = 2;
        QCOMPARE(FieldValue::number(1.25).check(price), FieldErrorKind::None);
        QCOMPARE(FieldValue::number(0.07).check(price), FieldErrorKind::None);
        QCOMPARE(FieldValue::number(1.255).check(price), FieldErrorKind::Format);
    }

    void absentAndTypedEmptyAreTheSameState()
    {
        FieldDescriptor amount{QStringLiteral("opportunity"), QStringLiteral("Сумма"), FieldType::Money};
        Record before;
        Record after;
        after.set(amount, FieldValue::empty(FieldType::Money));
        QVERIFY(!RecordPatch::between(before, after).hasChanges());

        before.set(amount, FieldValue::money({QStringLiteral("10.50"), QStringLiteral("RUB")}));
        after.set(amount, FieldValue::money({QStringLiteral("10.5"), QStringLiteral("RUB")}));
        QVERIFY(!RecordPatch::between(before, after).hasChanges());

        RecordPatch patch;
        patch.set(amount.code, FieldValue::money({QStringLiteral("11"), QStringLiteral("RUB")}));
        patch.expect(amount.code, FieldValue::empty(FieldType::Money));
        QVERIFY(patch.conflicts(Record{}).isEmpty());
        patch.expect(amount.code, FieldValue::money({QStringLiteral("10.5"), QStringLiteral("RUB")}));
        QVERIFY(patch.conflicts(before).isEmpty());
    }

    void hlblockAndResourceBooking()
    {
        FieldDescriptor color{QStringLiteral("UF_COLOR"), QStringLiteral("Цвет"), FieldType::HlblockElement};
        color.settings.insert(QStringLiteral("hlblockId"), 3);
        const FieldValue red = FieldValue::reference(FieldType::HlblockElement, {QStringLiteral("5"), QStringLiteral("Красный")});
        QCOMPARE(red.check(color), FieldErrorKind::None);
        QVERIFY(color.editable());

        FieldDescriptor visit{QStringLiteral("UF_BOOKING"), QStringLiteral("Запись"), FieldType::ResourceBooking};
        visit.multiple = true;
        const FieldBooking slot{QStringLiteral("11"), QStringLiteral("user"), QStringLiteral("7"), utc(9), utc(10),
                                QStringLiteral("Консультация")};
        const FieldValue booked = FieldValue::bookings({slot});
        QCOMPARE(booked.type(), FieldType::ResourceBooking);
        QCOMPARE(booked.toBooking().service, QStringLiteral("Консультация"));
        QCOMPARE(booked.check(visit), FieldErrorKind::None);
        QVERIFY(visit.editable());
        QVERIFY(FieldValue::booking(FieldBooking{}).isEmpty());

        FieldOption option{QStringLiteral("12"), QStringLiteral("Да")};
        option.xmlId = QStringLiteral("YES");
        QCOMPARE(option.xmlId, QStringLiteral("YES"));
    }

    void dateTimeKeepsPortalOffset()
    {
        const QDateTime portal = QDateTime::fromString(QStringLiteral("2026-11-27T10:00:00+03:00"), Qt::ISODate);
        const FieldValue value = FieldValue::dateTime(portal);
        QCOMPARE(value.toDateTime().offsetFromUtc(), 3 * 3600);
        QCOMPARE(value.toDateTime().time(), QTime(10, 0));
        // Same instant written in another zone is the same value: no change, no conflict.
        QCOMPARE(value, FieldValue::dateTime(utc(7)));
        // Display converts to the user's zone.
        QCOMPARE(value.toDateTime().toTimeZone(QTimeZone(3600)).time(), QTime(8, 0));
        // A Date has no zone.
        QCOMPARE(FieldValue::date(QDate(2026, 11, 27)).toDate(), QDate(2026, 11, 27));
    }
};

QTEST_GUILESS_MAIN(FieldTypesTest)
#include "tst_field_types.moc"
