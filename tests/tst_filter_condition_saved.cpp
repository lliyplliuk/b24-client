#include "core/universal/filter_condition.h"

#include <QTest>
#include <QTimeZone>

using namespace bx;

// A saved filter set keeps each condition as JSON; reading it back must give the same condition for
// every kind of value, and anything it cannot read becomes an empty value rather than a wrong one. A
// relative period of a field that has no days, or a context without today, builds no filter.

namespace {

FieldDescriptor descriptor(FieldType type)
{
    FieldDescriptor field;
    field.code = QStringLiteral("f");
    field.type = type;
    return field;
}

FilterCondition roundTrip(const FilterCondition &condition)
{
    return FilterCondition::fromJson(condition.toJson());
}

} // namespace

class TestFilterConditionSaved : public QObject {
    Q_OBJECT

private slots:
    void numbersMomentsAndLinksSurviveSaving();
    void valuesWithoutItemsAndUnknownNames();
    void relativePeriodsNeedDaysAndToday();
};

void TestFilterConditionSaved::numbersMomentsAndLinksSurviveSaving()
{
    FilterCondition numbers{QStringLiteral("price"), FilterOp::Range, FilterPeriod::None,
                            FieldValue::numbers({1.5}), FieldValue::numbers({99.25})};
    QCOMPARE(roundTrip(numbers), numbers);

    const QDateTime moment(QDate(2026, 11, 30), QTime(10, 15, 30, 250), QTimeZone::utc());
    FilterCondition moments{QStringLiteral("created"), FilterOp::Equals, FilterPeriod::None,
                            FieldValue::dateTimes({moment}), {}};
    const auto readMoments = roundTrip(moments);
    QCOMPARE(readMoments.value.toDateTime(), moment);

    const QVector<FieldLink> links{{QStringLiteral("crm:contact"), QStringLiteral("7"), QStringLiteral("Анна")}};
    for (const auto &value : {FieldValue::links(links), FieldValue::clients(links)}) {
        FilterCondition linked{QStringLiteral("client"), FilterOp::AnyOf, FilterPeriod::None, value, {}};
        const auto read = roundTrip(linked);
        QCOMPARE(read.value.type(), value.type());
        QCOMPARE(read.value.toLink().entityType, QStringLiteral("crm:contact"));
        QCOMPARE(read.value.toLink().title, QStringLiteral("Анна"));
    }
}

void TestFilterConditionSaved::valuesWithoutItemsAndUnknownNames()
{
    // Files, multifields, bookings and composites are filtered only by «пусто»: no value is kept.
    for (const auto type : {FieldType::File, FieldType::Multifield, FieldType::ResourceBooking, FieldType::Composite}) {
        FilterCondition empty{QStringLiteral("f"), FilterOp::NotEmpty, FilterPeriod::None, FieldValue::empty(type), {}};
        const auto read = roundTrip(empty);
        QCOMPARE(read.op, FilterOp::NotEmpty);
        QCOMPARE(read.value.type(), type);
        QVERIFY(read.value.isEmpty());
    }

    // An unknown type, operator or period from a newer version reads as nothing in particular.
    const auto read = FilterCondition::fromJson(QJsonObject{
        {QStringLiteral("field"), QStringLiteral("f")}, {QStringLiteral("op"), QStringLiteral("someday")},
        {QStringLiteral("period"), QStringLiteral("decade")},
        {QStringLiteral("value"), QJsonObject{{QStringLiteral("type"), QStringLiteral("Hologram")}}}});
    QCOMPARE(read.op, FilterOp::AnyOf);
    QCOMPARE(read.period, FilterPeriod::None);
    QVERIFY(read.value.isEmpty());
}

void TestFilterConditionSaved::relativePeriodsNeedDaysAndToday()
{
    const auto context = FilterContext::at(QDateTime(QDate(2026, 11, 30), QTime(12, 0), QTimeZone::utc()),
                                           QTimeZone::utc(), Qt::Monday);
    FilterCondition today{QStringLiteral("f"), FilterOp::Range, FilterPeriod::Today, {}, {}};
    QVERIFY(!today.toFilter(descriptor(FieldType::Integer), context)); // a number has no days
    QVERIFY(!today.toFilter(descriptor(FieldType::Date), FilterContext{})); // no today known
    QVERIFY(today.toFilter(descriptor(FieldType::Date), context));

    // «равно» for a date field stays an equality.
    FilterCondition equals{QStringLiteral("f"), FilterOp::Equals, FilterPeriod::None,
                           FieldValue::date(QDate(2026, 11, 30)), {}};
    const auto filter = equals.toFilter(descriptor(FieldType::Date), context);
    QVERIFY(filter);
    QCOMPARE(filter->op, FilterOp::Equals);
}

QTEST_GUILESS_MAIN(TestFilterConditionSaved)
#include "tst_filter_condition_saved.moc"
