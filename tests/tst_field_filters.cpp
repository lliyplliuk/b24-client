#include "core/universal/filter_condition.h"
#include "core/universal/memory_record_source.h"
#include "core/universal/saved_filter_store.h"
#include "core/universal/static_schema.h"

#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>

using namespace bx;

namespace {

const QString f = QStringLiteral("f");

FieldFilter filter(FilterOp op, const FieldValue &value = FieldValue(), const FieldValue &upper = FieldValue())
{
    return FieldFilter{f, value, op, upper};
}

FieldValue text(const QString &value) { return FieldValue::text(value, FieldType::String); }

QDateTime moscow(int year, int month, int day, int hour, int minute)
{
    return QDateTime(QDate(year, month, day), QTime(hour, minute), QTimeZone(3 * 3600));
}

FieldDescriptor descriptor(FieldType type)
{
    FieldDescriptor field;
    field.code = f;
    field.title = QStringLiteral("Поле");
    field.type = type;
    field.filterable = true;
    return field;
}

QVector<FilterOp> opsOf(FieldType type)
{
    QVector<FilterOp> ops;
    for (const FilterChoice &choice : FilterCondition::choicesFor(descriptor(type)))
        ops.append(choice.op);
    return ops;
}

EntitySchema dealSchema()
{
    StaticSchema schema({QStringLiteral("demo"), QStringLiteral("deal"), {}});
    schema.add(QStringLiteral("name"), QStringLiteral("Название"), FieldType::String).filterable = true;
    schema.add(QStringLiteral("age"), QStringLiteral("Возраст"), FieldType::Integer).filterable = true;
    schema.add(QStringLiteral("price"), QStringLiteral("Цена"), FieldType::Money).filterable = true;
    schema.add(QStringLiteral("created"), QStringLiteral("Создано"), FieldType::DateTime).filterable = true;
    schema.add(QStringLiteral("paid"), QStringLiteral("Оплачено"), FieldType::Boolean).filterable = true;
    schema.add(QStringLiteral("owner"), QStringLiteral("Ответственный"), FieldType::User).filterable = true;
    schema.setTitleField(QStringLiteral("name"));
    return schema.schema();
}

Record deal(const EntitySchema &schema, const QString &id, const QString &name, qint64 age)
{
    Record record;
    record.id = id;
    record.rights.update = true;
    record.set(*schema.field(QStringLiteral("name")), text(name));
    record.set(*schema.field(QStringLiteral("age")), FieldValue::integer(age));
    return record;
}

QStringList ids(const QVector<Record> &rows)
{
    QStringList out;
    for (const Record &row : rows)
        out << row.id;
    return out;
}

// Records 1 (Мск 28.11 23:30, оплачено, Анна), 2 (Мск 29.11 00:10, не оплачено, Борис), 3 (ничего, кроме названия).
struct Fixture {
    EntitySchema schema = dealSchema();
    MemoryRecordSource source{schema, 0};
    Fixture()
    {
        Record first = deal(schema, QStringLiteral("1"), QStringLiteral("Велосипед горный"), 30);
        first.set(*schema.field(QStringLiteral("price")), FieldValue::money({QStringLiteral("100.50"), QStringLiteral("RUB")}));
        first.set(*schema.field(QStringLiteral("created")), FieldValue::dateTime(moscow(2026, 11, 28, 23, 30)));
        first.set(*schema.field(QStringLiteral("paid")), FieldValue::boolean(true));
        first.set(*schema.field(QStringLiteral("owner")), FieldValue::reference(FieldType::User, QStringLiteral("10")));
        Record second = deal(schema, QStringLiteral("2"), QStringLiteral("Ремонт"), 25);
        second.set(*schema.field(QStringLiteral("price")), FieldValue::money({QStringLiteral("45000"), QStringLiteral("USD")}));
        second.set(*schema.field(QStringLiteral("created")), FieldValue::dateTime(moscow(2026, 11, 29, 0, 10)));
        second.set(*schema.field(QStringLiteral("paid")), FieldValue::boolean(false));
        second.set(*schema.field(QStringLiteral("owner")), FieldValue::reference(FieldType::User, QStringLiteral("11")));
        source.seed({first, second, deal(schema, QStringLiteral("3"), QStringLiteral("ВЕЛОмагазин"), 41)});
    }
    QStringList ask(const QVector<FieldFilter> &filters)
    {
        QSignalSpy pages(&source, &RecordSource::pageLoaded);
        RecordQuery query;
        query.filters = filters;
        source.requestPage(query, QString());
        if (!pages.wait())
            return {QStringLiteral("no answer")};
        return ids(pages.first().at(3).value<QVector<Record>>());
    }
    // The condition as the list builds it, in Moscow on 29 November 2026 (a Sunday).
    QVector<FieldFilter> built(const FilterCondition &condition) const
    {
        const FilterContext context =
            FilterContext::at(QDateTime(QDate(2026, 11, 28), QTime(23, 30), QTimeZone(0)), QTimeZone(3 * 3600), Qt::Monday);
        const FieldDescriptor *field = schema.field(condition.field);
        QVector<FieldFilter> out;
        if (field)
            if (const auto made = condition.toFilter(*field, context))
                out.append(*made);
        return out;
    }
};

} // namespace

class FieldFiltersTest final : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QVERIFY(m_settings.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
    }

    // --- operators by field type ---

    void operatorsByType()
    {
        using Ops = QVector<FilterOp>;
        const Ops text{FilterOp::Contains, FilterOp::Equals, FilterOp::NotEquals, FilterOp::Empty, FilterOp::NotEmpty};
        for (const FieldType type : {FieldType::String, FieldType::Text, FieldType::Url, FieldType::Address, FieldType::Html})
            QCOMPARE(opsOf(type), text);
        const Ops number{FilterOp::Equals, FilterOp::NotEquals, FilterOp::Range, FilterOp::Empty, FilterOp::NotEmpty};
        for (const FieldType type : {FieldType::Integer, FieldType::Double, FieldType::Money})
            QCOMPARE(opsOf(type), number);
        const Ops date{FilterOp::Range, FilterOp::Range, FilterOp::Range, FilterOp::Range,
                       FilterOp::Equals, FilterOp::Empty, FilterOp::NotEmpty};
        QCOMPARE(opsOf(FieldType::Date), date);
        QCOMPARE(opsOf(FieldType::DateTime), date);
        QCOMPARE(opsOf(FieldType::Boolean), (Ops{FilterOp::Equals}));
        const Ops list{FilterOp::AnyOf, FilterOp::Empty, FilterOp::NotEmpty};
        for (const FieldType type : {FieldType::Enumeration, FieldType::Status, FieldType::Category, FieldType::User,
                                     FieldType::Department, FieldType::EntityLink, FieldType::Client})
            QCOMPARE(opsOf(type), list);
        for (const FieldType type : {FieldType::File, FieldType::Multifield, FieldType::Composite, FieldType::Opaque})
            QCOMPARE(opsOf(type), (Ops{FilterOp::Empty, FilterOp::NotEmpty}));
    }

    void dateChoicesNameTheRelativePeriods()
    {
        QStringList titles;
        QVector<FilterPeriod> periods;
        for (const FilterChoice &choice : FilterCondition::choicesFor(descriptor(FieldType::Date))) {
            titles << choice.title;
            periods.append(choice.period);
        }
        QCOMPARE(titles.mid(0, 4), (QStringList{"сегодня", "эта неделя", "этот месяц", "за период"}));
        QCOMPARE(periods.mid(0, 4), (QVector<FilterPeriod>{FilterPeriod::Today, FilterPeriod::ThisWeek,
                                                           FilterPeriod::ThisMonth, FilterPeriod::None}));
    }

    void inputCountFollowsTheOperator()
    {
        FilterCondition condition;
        condition.op = FilterOp::Empty;
        QCOMPARE(condition.inputCount(), 0);
        condition.op = FilterOp::Contains;
        QCOMPARE(condition.inputCount(), 1);
        condition.op = FilterOp::Range;
        QCOMPARE(condition.inputCount(), 2);
        condition.period = FilterPeriod::Today;
        QCOMPARE(condition.inputCount(), 0);
        QVERIFY(condition.isComplete());
    }

    // --- operators -> FieldFilter semantics ---

    void textOperators()
    {
        const FieldValue held = text(QStringLiteral("Велосипед горный"));
        QVERIFY(filter(FilterOp::Contains, text(QStringLiteral("ГОРН"))).matches(held));
        QVERIFY(!filter(FilterOp::Contains, text(QStringLiteral("шоссе"))).matches(held));
        QVERIFY(filter(FilterOp::Equals, text(QStringLiteral("велосипед ГОРНЫЙ"))).matches(held));
        QVERIFY(!filter(FilterOp::Equals, text(QStringLiteral("Велосипед"))).matches(held));
        QVERIFY(filter(FilterOp::NotEquals, text(QStringLiteral("Велосипед"))).matches(held));
        QVERIFY(!filter(FilterOp::NotEquals, text(QStringLiteral("велосипед горный"))).matches(held));
        QVERIFY(filter(FilterOp::NotEquals, text(QStringLiteral("x"))).matches(FieldValue::empty(FieldType::String)));
        QVERIFY(!filter(FilterOp::Contains, text(QStringLiteral("x"))).matches(FieldValue::empty(FieldType::String)));
    }

    void emptyAndNotEmpty()
    {
        const FieldValue none = FieldValue::empty(FieldType::Integer);
        QVERIFY(filter(FilterOp::Empty).matches(none));
        QVERIFY(!filter(FilterOp::Empty).matches(FieldValue::integer(0)));
        QVERIFY(filter(FilterOp::NotEmpty).matches(FieldValue::integer(0)));
        QVERIFY(!filter(FilterOp::NotEmpty).matches(none));
        QVERIFY(filter(FilterOp::Empty).matches(FieldValue()));
    }

    void numberRangeIsInclusiveAndMayBeOpen()
    {
        const FieldValue ten = FieldValue::integer(10);
        const FieldValue twenty = FieldValue::integer(20);
        const FieldValue fifteen = FieldValue::integer(15);
        QVERIFY(filter(FilterOp::Range, ten, twenty).matches(fifteen));
        QVERIFY(filter(FilterOp::Range, ten, twenty).matches(ten));
        QVERIFY(filter(FilterOp::Range, ten, twenty).matches(twenty));
        QVERIFY(!filter(FilterOp::Range, ten, twenty).matches(FieldValue::integer(21)));
        QVERIFY(filter(FilterOp::Range, fifteen).matches(twenty));       // from 15
        QVERIFY(!filter(FilterOp::Range, fifteen).matches(ten));
        QVERIFY(filter(FilterOp::Range, FieldValue(), fifteen).matches(ten)); // up to 15
        QVERIFY(!filter(FilterOp::Range, FieldValue(), fifteen).matches(twenty));
        QVERIFY(!filter(FilterOp::Range, ten, twenty).matches(FieldValue::empty(FieldType::Integer)));
        QVERIFY(filter(FilterOp::Equals, FieldValue::integer(10)).matches(ten));
        QVERIFY(!filter(FilterOp::Equals, FieldValue::integer(10)).matches(twenty));
    }

    void moneyCompareIgnoresTheCurrency()
    {
        const FieldValue held = FieldValue::money({QStringLiteral("100.50"), QStringLiteral("RUB")});
        const auto bound = [](const char *amount) { return FieldValue::money({QString::fromLatin1(amount), QStringLiteral("USD")}); };
        QVERIFY(filter(FilterOp::Range, bound("100"), bound("101")).matches(held));
        QVERIFY(!filter(FilterOp::Range, bound("100.51"), bound("200")).matches(held));
        QVERIFY(filter(FilterOp::Equals, bound("100.5")).matches(held));
    }

    void booleanEquals()
    {
        QVERIFY(filter(FilterOp::Equals, FieldValue::boolean(true)).matches(FieldValue::boolean(true)));
        QVERIFY(!filter(FilterOp::Equals, FieldValue::boolean(true)).matches(FieldValue::boolean(false)));
        QVERIFY(filter(FilterOp::Equals, FieldValue::boolean(false)).matches(FieldValue::boolean(false)));
        // A flag nobody set is «нет».
        QVERIFY(filter(FilterOp::Equals, FieldValue::boolean(false)).matches(FieldValue::empty(FieldType::Boolean)));
        QVERIFY(!filter(FilterOp::Equals, FieldValue::boolean(true)).matches(FieldValue::empty(FieldType::Boolean)));
    }

    void anyOfPeople()
    {
        const FieldValue wanted = FieldValue::users({QStringLiteral("10"), QStringLiteral("12")});
        QVERIFY(filter(FilterOp::AnyOf, wanted).matches(FieldValue::reference(FieldType::User, QStringLiteral("12"))));
        QVERIFY(!filter(FilterOp::AnyOf, wanted).matches(FieldValue::reference(FieldType::User, QStringLiteral("11"))));
        QVERIFY(filter(FilterOp::AnyOf, wanted).matches(FieldValue::users({QStringLiteral("11"), QStringLiteral("10")})));
        QVERIFY(!filter(FilterOp::AnyOf, wanted).matches(FieldValue::empty(FieldType::User)));
        // The old two-argument form still means «any of».
        FieldFilter legacy{QStringLiteral("owner"), wanted};
        QCOMPARE(legacy.op, FilterOp::AnyOf);
    }

    // --- the condition the user made -> the filter the source gets ---

    void incompleteConditionAsksNothing()
    {
        Fixture fixture;
        FilterCondition condition;
        condition.field = QStringLiteral("name");
        condition.op = FilterOp::Contains;
        QVERIFY(!condition.isComplete());
        QVERIFY(fixture.built(condition).isEmpty());
        condition.field = QStringLiteral("nothing");
        condition.value = text(QStringLiteral("x"));
        QVERIFY(fixture.built(condition).isEmpty());
    }

    void relativePeriodsResolveInTheUsersZone()
    {
        // 28 November 23:30 UTC is already 29 November 02:30 in Moscow; the 29th is a Sunday.
        const QDateTime now(QDate(2026, 11, 28), QTime(23, 30), QTimeZone(0));
        const FilterContext moscowContext = FilterContext::at(now, QTimeZone(3 * 3600), Qt::Monday);
        QCOMPARE(moscowContext.today, QDate(2026, 11, 29));
        QCOMPARE(moscowContext.days(FilterPeriod::Today).first, QDate(2026, 11, 29));
        QCOMPARE(moscowContext.days(FilterPeriod::Today).last, QDate(2026, 11, 29));
        QCOMPARE(moscowContext.days(FilterPeriod::ThisWeek).first, QDate(2026, 11, 23));
        QCOMPARE(moscowContext.days(FilterPeriod::ThisWeek).last, QDate(2026, 11, 29));
        QCOMPARE(moscowContext.days(FilterPeriod::ThisMonth).first, QDate(2026, 11, 1));
        QCOMPARE(moscowContext.days(FilterPeriod::ThisMonth).last, QDate(2026, 11, 30));
        QVERIFY(!moscowContext.days(FilterPeriod::None).isValid());

        const FilterContext utcContext = FilterContext::at(now, QTimeZone(0), Qt::Monday);
        QCOMPARE(utcContext.today, QDate(2026, 11, 28));
        QCOMPARE(utcContext.days(FilterPeriod::ThisWeek).first, QDate(2026, 11, 23));

        // The week starts where the portal says: on Sunday the 29th starts the next week.
        const FilterContext sundayStart = FilterContext::at(now, QTimeZone(3 * 3600), Qt::Sunday);
        QCOMPARE(sundayStart.days(FilterPeriod::ThisWeek).first, QDate(2026, 11, 29));
        QCOMPARE(sundayStart.days(FilterPeriod::ThisWeek).last, QDate(2026, 12, 5));

        // The end of February, and a month that ends on the 31st.
        const FilterContext leap = FilterContext::at(QDateTime(QDate(2028, 2, 10), QTime(12, 0), QTimeZone(0)), QTimeZone(0), Qt::Monday);
        QCOMPARE(leap.days(FilterPeriod::ThisMonth).last, QDate(2028, 2, 29));
    }

    void todayOfAMomentFieldIsTheUsersDay()
    {
        Fixture fixture;
        FilterCondition today;
        today.field = QStringLiteral("created");
        today.op = FilterOp::Range;
        today.period = FilterPeriod::Today;
        const QVector<FieldFilter> filters = fixture.built(today);
        QCOMPARE(filters.size(), 1);
        QCOMPARE(filters.first().value.toDateTime(), moscow(2026, 11, 29, 0, 0));
        QCOMPARE(filters.first().upper.toDateTime().time(), QTime(23, 59, 59, 999));
        // 29 November 00:10 in Moscow is «сегодня»; 28 November 23:30 is not.
        QCOMPARE(fixture.ask(filters), (QStringList{"2"}));

        today.period = FilterPeriod::ThisWeek;
        QCOMPARE(fixture.ask(fixture.built(today)), (QStringList{"1", "2"}));
        today.period = FilterPeriod::ThisMonth;
        QCOMPARE(fixture.ask(fixture.built(today)), (QStringList{"1", "2"}));
    }

    void aDayEqualsTheWholeDayOfAMomentField()
    {
        Fixture fixture;
        FilterCondition day;
        day.field = QStringLiteral("created");
        day.op = FilterOp::Equals;
        day.value = FieldValue::date(QDate(2026, 11, 28));
        QCOMPARE(fixture.ask(fixture.built(day)), (QStringList{"1"}));
        day.value = FieldValue::date(QDate(2026, 11, 29));
        QCOMPARE(fixture.ask(fixture.built(day)), (QStringList{"2"}));
    }

    void dayRangeOfAMomentFieldIncludesBothEnds()
    {
        Fixture fixture;
        FilterCondition span;
        span.field = QStringLiteral("created");
        span.op = FilterOp::Range;
        span.value = FieldValue::date(QDate(2026, 11, 28));
        span.upper = FieldValue::date(QDate(2026, 11, 29));
        QCOMPARE(fixture.ask(fixture.built(span)), (QStringList{"1", "2"}));
        span.value = FieldValue::empty(FieldType::Date);
        span.upper = FieldValue::date(QDate(2026, 11, 28)); // up to and including the 28th
        QCOMPARE(fixture.ask(fixture.built(span)), (QStringList{"1"}));
    }

    void periodNeedsADateField()
    {
        Fixture fixture;
        FilterCondition today;
        today.field = QStringLiteral("age");
        today.op = FilterOp::Range;
        today.period = FilterPeriod::Today;
        QVERIFY(fixture.built(today).isEmpty());
    }

    // --- MemoryRecordSource applies the filters ---

    void memorySourceAppliesEveryOperator()
    {
        Fixture fixture;
        QCOMPARE(fixture.ask({FieldFilter{QStringLiteral("name"), text(QStringLiteral("вело")), FilterOp::Contains}}),
                 (QStringList{"1", "3"}));
        QCOMPARE(fixture.ask({FieldFilter{QStringLiteral("age"), FieldValue::integer(26), FilterOp::Range, FieldValue::integer(40)}}),
                 (QStringList{"1"}));
        QCOMPARE(fixture.ask({FieldFilter{QStringLiteral("age"), FieldValue::integer(25), FilterOp::NotEquals}}),
                 (QStringList{"1", "3"}));
        QCOMPARE(fixture.ask({FieldFilter{QStringLiteral("price"), FieldValue(), FilterOp::Empty}}), (QStringList{"3"}));
        QCOMPARE(fixture.ask({FieldFilter{QStringLiteral("price"), FieldValue(), FilterOp::NotEmpty}}), (QStringList{"1", "2"}));
        QCOMPARE(fixture.ask({FieldFilter{QStringLiteral("paid"), FieldValue::boolean(false), FilterOp::Equals}}),
                 (QStringList{"2", "3"}));
        QCOMPARE(fixture.ask({FieldFilter{QStringLiteral("owner"), FieldValue::users({QStringLiteral("10"), QStringLiteral("11")})}}),
                 (QStringList{"1", "2"}));
    }

    void filtersCombineWithAndAndWithSearch()
    {
        Fixture fixture;
        QCOMPARE(fixture.ask({FieldFilter{QStringLiteral("name"), text(QStringLiteral("вело")), FilterOp::Contains},
                              FieldFilter{QStringLiteral("age"), FieldValue::integer(35), FilterOp::Range, FieldValue()}}),
                 (QStringList{"3"}));
        QSignalSpy pages(&fixture.source, &RecordSource::pageLoaded);
        RecordQuery query;
        query.search = QStringLiteral("ремонт");
        query.filters = {FieldFilter{QStringLiteral("age"), FieldValue::integer(35), FilterOp::Range, FieldValue()}};
        fixture.source.requestPage(query, QString());
        QVERIFY(pages.wait());
        QVERIFY(ids(pages.first().at(3).value<QVector<Record>>()).isEmpty());
    }

    // --- saving conditions ---

    void conditionSurvivesJson()
    {
        FilterCondition range;
        range.field = QStringLiteral("created");
        range.op = FilterOp::Range;
        range.value = FieldValue::date(QDate(2026, 11, 1));
        range.upper = FieldValue::date(QDate(2026, 11, 30));
        FilterCondition period;
        period.field = QStringLiteral("created");
        period.op = FilterOp::Range;
        period.period = FilterPeriod::ThisWeek;
        FilterCondition people;
        people.field = QStringLiteral("owner");
        people.op = FilterOp::AnyOf;
        people.value = FieldValue::references(FieldType::User, QVector<FieldReference>{{QStringLiteral("10"), QStringLiteral("Анна")}});
        FilterCondition money;
        money.field = QStringLiteral("price");
        money.op = FilterOp::Range;
        money.value = FieldValue::money({QStringLiteral("10.5"), QStringLiteral("RUB")});
        FilterCondition empty;
        empty.field = QStringLiteral("price");
        empty.op = FilterOp::NotEmpty;
        FilterCondition flag;
        flag.field = QStringLiteral("paid");
        flag.op = FilterOp::Equals;
        flag.value = FieldValue::boolean(false);
        FilterCondition match;
        match.field = QStringLiteral("name");
        match.op = FilterOp::Contains;
        match.value = text(QStringLiteral("вело"));
        FilterCondition number;
        number.field = QStringLiteral("age");
        number.op = FilterOp::Equals;
        number.value = FieldValue::integer(42);
        for (const FilterCondition &condition : {range, period, people, money, empty, flag, match, number}) {
            const FilterCondition back = FilterCondition::fromJson(condition.toJson());
            QCOMPARE(back.field, condition.field);
            QCOMPARE(back.op, condition.op);
            QCOMPARE(back.period, condition.period);
            QCOMPARE(back.value.type(), condition.value.type());
            QCOMPARE(back.value.items(), condition.value.items());
            QCOMPARE(back.upper.items(), condition.upper.items());
        }
        QVERIFY(FilterCondition::fromJson(QJsonObject()).field.isEmpty());
    }

    void savedSetsLiveUnderTheirKey()
    {
        FilterCondition one;
        one.field = QStringLiteral("name");
        one.op = FilterOp::Contains;
        one.value = text(QStringLiteral("вело"));
        FilterCondition two;
        two.field = QStringLiteral("price");
        two.op = FilterOp::NotEmpty;

        SavedFilterStore store(QStringLiteral("test/a/filters"));
        QVERIFY(store.names().isEmpty());
        QVERIFY(store.save(QStringLiteral("  Велосипеды  "), {one}));
        QVERIFY(store.save(QStringLiteral("С ценой"), {two, one}));
        QCOMPARE(store.names(), (QStringList{"Велосипеды", "С ценой"}));
        QCOMPARE(store.find(QStringLiteral("с ЦЕНОЙ")).conditions.size(), 2);

        // Another store on the same key sees it; another key does not.
        QCOMPARE(SavedFilterStore(QStringLiteral("test/a/filters")).names().size(), 2);
        QVERIFY(SavedFilterStore(QStringLiteral("test/b/filters")).names().isEmpty());

        // Saving under a name that exists replaces that set, in its place.
        QVERIFY(store.save(QStringLiteral("велосипеды"), {two}));
        QCOMPARE(store.names(), (QStringList{"Велосипеды", "С ценой"}));
        QCOMPARE(store.find(QStringLiteral("Велосипеды")).conditions, (QVector<FilterCondition>{two}));

        // Blank name, nothing to save.
        QVERIFY(!store.save(QStringLiteral("   "), {one}));
        QVERIFY(!store.save(QStringLiteral("Пустой"), {}));
        QCOMPARE(store.names().size(), 2);
    }

    void savedSetsCanBeRenamedAndDeleted()
    {
        FilterCondition one;
        one.field = QStringLiteral("name");
        one.op = FilterOp::Contains;
        one.value = text(QStringLiteral("вело"));
        SavedFilterStore store(QStringLiteral("test/c/filters"));
        QVERIFY(store.save(QStringLiteral("Первый"), {one}));
        QVERIFY(store.save(QStringLiteral("Второй"), {one}));

        QVERIFY(store.rename(QStringLiteral("Первый"), QStringLiteral(" Главный ")));
        QCOMPARE(store.names(), (QStringList{"Главный", "Второй"}));
        QVERIFY(!store.rename(QStringLiteral("Главный"), QStringLiteral("второй"))); // taken
        QVERIFY(!store.rename(QStringLiteral("Главный"), QStringLiteral("  ")));
        QVERIFY(!store.rename(QStringLiteral("Нет такого"), QStringLiteral("Любой")));
        QVERIFY(store.rename(QStringLiteral("Главный"), QStringLiteral("ГЛАВНЫЙ"))); // only the case changes
        QCOMPARE(store.names(), (QStringList{"ГЛАВНЫЙ", "Второй"}));

        QVERIFY(store.remove(QStringLiteral("второй")));
        QVERIFY(!store.remove(QStringLiteral("Второй")));
        QCOMPARE(store.names(), (QStringList{"ГЛАВНЫЙ"}));
        QVERIFY(store.remove(QStringLiteral("главный")));
        QVERIFY(store.names().isEmpty());
        QVERIFY(store.find(QStringLiteral("ГЛАВНЫЙ")).name.isEmpty());
    }

    void storeWithoutKeyKeepsNothing()
    {
        FilterCondition one;
        one.field = QStringLiteral("name");
        one.op = FilterOp::Empty;
        SavedFilterStore store{QString()};
        QVERIFY(!store.save(QStringLiteral("Набор"), {one}));
        QVERIFY(store.names().isEmpty());
    }

private:
    QTemporaryDir m_settings;
};

QTEST_GUILESS_MAIN(FieldFiltersTest)
#include "tst_field_filters.moc"
