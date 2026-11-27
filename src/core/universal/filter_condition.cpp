#include "core/universal/filter_condition.h"

#include <QJsonArray>
#include <QJsonValue>

#include <utility>

namespace bx {

namespace {

enum class Group { Text, Number, Date, Boolean, Reference, Other };

Group groupOf(FieldType type)
{
    switch (type) {
    case FieldType::String:
    case FieldType::Text:
    case FieldType::Url:
    case FieldType::Address:
    case FieldType::Html: return Group::Text;
    case FieldType::Integer:
    case FieldType::Double:
    case FieldType::Money: return Group::Number;
    case FieldType::Date:
    case FieldType::DateTime: return Group::Date;
    case FieldType::Boolean: return Group::Boolean;
    case FieldType::Enumeration:
    case FieldType::User:
    case FieldType::Department:
    case FieldType::EntityLink:
    case FieldType::Status:
    case FieldType::Category:
    case FieldType::IblockElement:
    case FieldType::IblockSection:
    case FieldType::HlblockElement:
    case FieldType::Client: return Group::Reference;
    case FieldType::File:
    case FieldType::Multifield:
    case FieldType::ResourceBooking:
    case FieldType::Composite:
    case FieldType::Opaque: break;
    }
    return Group::Other;
}

QString titleOf(FilterOp op, FilterPeriod period)
{
    if (op == FilterOp::Range) {
        switch (period) {
        case FilterPeriod::None: return QStringLiteral("за период");
        case FilterPeriod::Today: return QStringLiteral("сегодня");
        case FilterPeriod::ThisWeek: return QStringLiteral("эта неделя");
        case FilterPeriod::ThisMonth: return QStringLiteral("этот месяц");
        }
    }
    switch (op) {
    case FilterOp::AnyOf: return QStringLiteral("один из");
    case FilterOp::Equals: return QStringLiteral("равно");
    case FilterOp::NotEquals: return QStringLiteral("не равно");
    case FilterOp::Contains: return QStringLiteral("содержит");
    case FilterOp::Empty: return QStringLiteral("пусто");
    case FilterOp::NotEmpty: return QStringLiteral("не пусто");
    case FilterOp::Range: break;
    }
    return QString();
}

FilterChoice choice(FilterOp op, FilterPeriod period = FilterPeriod::None)
{
    return {op, period, titleOf(op, period)};
}

// Numbers have a range, not a period.
FilterChoice rangeChoice() { return {FilterOp::Range, FilterPeriod::None, QStringLiteral("диапазон")}; }

// Names of the persisted forms. Types and operators are saved by name: reordering an enum must not
// change what an old saved set means.
struct TypeName {
    FieldType type;
    const char *name;
};

constexpr TypeName typeNames[] = {
    {FieldType::String, "String"},           {FieldType::Text, "Text"},
    {FieldType::Integer, "Integer"},         {FieldType::Double, "Double"},
    {FieldType::Boolean, "Boolean"},         {FieldType::Date, "Date"},
    {FieldType::DateTime, "DateTime"},       {FieldType::Money, "Money"},
    {FieldType::Url, "Url"},                 {FieldType::Address, "Address"},
    {FieldType::File, "File"},               {FieldType::Enumeration, "Enumeration"},
    {FieldType::User, "User"},               {FieldType::Department, "Department"},
    {FieldType::EntityLink, "EntityLink"},   {FieldType::Status, "Status"},
    {FieldType::Category, "Category"},       {FieldType::IblockElement, "IblockElement"},
    {FieldType::IblockSection, "IblockSection"}, {FieldType::HlblockElement, "HlblockElement"},
    {FieldType::Html, "Html"},               {FieldType::Multifield, "Multifield"},
    {FieldType::Client, "Client"},           {FieldType::ResourceBooking, "ResourceBooking"},
    {FieldType::Composite, "Composite"},     {FieldType::Opaque, "Opaque"},
};

struct OpName {
    FilterOp op;
    const char *name;
};

constexpr OpName opNames[] = {
    {FilterOp::AnyOf, "anyOf"}, {FilterOp::Equals, "equals"}, {FilterOp::NotEquals, "notEquals"},
    {FilterOp::Contains, "contains"}, {FilterOp::Empty, "empty"}, {FilterOp::NotEmpty, "notEmpty"},
    {FilterOp::Range, "range"},
};

struct PeriodName {
    FilterPeriod period;
    const char *name;
};

constexpr PeriodName periodNames[] = {
    {FilterPeriod::None, "none"}, {FilterPeriod::Today, "today"}, {FilterPeriod::ThisWeek, "week"},
    {FilterPeriod::ThisMonth, "month"},
};

QString typeName(FieldType type)
{
    for (const TypeName &entry : typeNames)
        if (entry.type == type)
            return QString::fromLatin1(entry.name);
    return QStringLiteral("Opaque");
}

std::optional<FieldType> typeFromName(const QString &name)
{
    for (const TypeName &entry : typeNames)
        if (name == QLatin1String(entry.name))
            return entry.type;
    return std::nullopt;
}

QString opName(FilterOp op)
{
    for (const OpName &entry : opNames)
        if (entry.op == op)
            return QString::fromLatin1(entry.name);
    return QStringLiteral("anyOf");
}

FilterOp opFromName(const QString &name)
{
    for (const OpName &entry : opNames)
        if (name == QLatin1String(entry.name))
            return entry.op;
    return FilterOp::AnyOf;
}

QString periodName(FilterPeriod period)
{
    for (const PeriodName &entry : periodNames)
        if (entry.period == period)
            return QString::fromLatin1(entry.name);
    return QStringLiteral("none");
}

FilterPeriod periodFromName(const QString &name)
{
    for (const PeriodName &entry : periodNames)
        if (name == QLatin1String(entry.name))
            return entry.period;
    return FilterPeriod::None;
}

QJsonObject valueToJson(const FieldValue &value)
{
    QJsonArray items;
    for (int i = 0; i < value.count(); ++i) {
        switch (value.type()) {
        case FieldType::String:
        case FieldType::Text:
        case FieldType::Url:
        case FieldType::Address:
        case FieldType::Html:
        case FieldType::Opaque: items.append(value.toText(i)); break;
        case FieldType::Integer: items.append(double(value.toInteger(i))); break;
        case FieldType::Double: items.append(value.toNumber(i)); break;
        case FieldType::Boolean: items.append(value.toBool(i)); break;
        case FieldType::Date: items.append(value.toDate(i).toString(Qt::ISODate)); break;
        case FieldType::DateTime: items.append(value.toDateTime(i).toString(Qt::ISODateWithMs)); break;
        case FieldType::Money:
            items.append(QJsonObject{{QStringLiteral("amount"), value.toMoney(i).amount},
                                     {QStringLiteral("currency"), value.toMoney(i).currency}});
            break;
        case FieldType::Enumeration:
        case FieldType::User:
        case FieldType::Department:
        case FieldType::Status:
        case FieldType::Category:
        case FieldType::IblockElement:
        case FieldType::IblockSection:
        case FieldType::HlblockElement:
            items.append(QJsonObject{{QStringLiteral("id"), value.toReference(i).id},
                                     {QStringLiteral("title"), value.toReference(i).title}});
            break;
        case FieldType::EntityLink:
        case FieldType::Client:
            items.append(QJsonObject{{QStringLiteral("entityType"), value.toLink(i).entityType},
                                     {QStringLiteral("id"), value.toLink(i).id},
                                     {QStringLiteral("title"), value.toLink(i).title}});
            break;
        case FieldType::File:
        case FieldType::Multifield:
        case FieldType::ResourceBooking:
        case FieldType::Composite: break; // only Empty / NotEmpty filter these: no value to keep
        }
    }
    return {{QStringLiteral("type"), typeName(value.type())}, {QStringLiteral("items"), items}};
}

FieldValue valueFromJson(const QJsonObject &object)
{
    const std::optional<FieldType> type = typeFromName(object.value(QStringLiteral("type")).toString());
    if (!type)
        return FieldValue();
    const QJsonArray items = object.value(QStringLiteral("items")).toArray();
    switch (*type) {
    case FieldType::String:
    case FieldType::Text:
    case FieldType::Url:
    case FieldType::Address:
    case FieldType::Html:
    case FieldType::Opaque: {
        QStringList texts;
        for (const QJsonValue &item : items)
            texts << item.toString();
        return FieldValue::texts(texts, *type);
    }
    case FieldType::Integer: {
        QVector<qint64> numbers;
        for (const QJsonValue &item : items)
            numbers.append(qint64(item.toDouble()));
        return FieldValue::integers(numbers);
    }
    case FieldType::Double: {
        QVector<double> numbers;
        for (const QJsonValue &item : items)
            numbers.append(item.toDouble());
        return FieldValue::numbers(numbers);
    }
    case FieldType::Boolean:
        return items.isEmpty() ? FieldValue::empty(FieldType::Boolean) : FieldValue::boolean(items.first().toBool());
    case FieldType::Date: {
        QVector<QDate> days;
        for (const QJsonValue &item : items)
            days.append(QDate::fromString(item.toString(), Qt::ISODate));
        return FieldValue::dates(days);
    }
    case FieldType::DateTime: {
        QVector<QDateTime> moments;
        for (const QJsonValue &item : items)
            moments.append(QDateTime::fromString(item.toString(), Qt::ISODateWithMs));
        return FieldValue::dateTimes(moments);
    }
    case FieldType::Money: {
        QVector<FieldMoney> amounts;
        for (const QJsonValue &item : items)
            amounts.append({item.toObject().value(QStringLiteral("amount")).toString(),
                            item.toObject().value(QStringLiteral("currency")).toString()});
        return FieldValue::monies(amounts);
    }
    case FieldType::Enumeration:
    case FieldType::User:
    case FieldType::Department:
    case FieldType::Status:
    case FieldType::Category:
    case FieldType::IblockElement:
    case FieldType::IblockSection:
    case FieldType::HlblockElement: {
        QVector<FieldReference> references;
        for (const QJsonValue &item : items)
            references.append({item.toObject().value(QStringLiteral("id")).toString(),
                               item.toObject().value(QStringLiteral("title")).toString()});
        return FieldValue::references(*type, references);
    }
    case FieldType::EntityLink:
    case FieldType::Client: {
        QVector<FieldLink> links;
        for (const QJsonValue &item : items)
            links.append({item.toObject().value(QStringLiteral("entityType")).toString(),
                          item.toObject().value(QStringLiteral("id")).toString(),
                          item.toObject().value(QStringLiteral("title")).toString()});
        return *type == FieldType::Client ? FieldValue::clients(links) : FieldValue::links(links);
    }
    case FieldType::File:
    case FieldType::Multifield:
    case FieldType::ResourceBooking:
    case FieldType::Composite: break;
    }
    return FieldValue::empty(*type);
}

} // namespace

QVector<FilterChoice> FilterCondition::choicesFor(const FieldDescriptor &field)
{
    switch (groupOf(field.type)) {
    case Group::Text:
        return {choice(FilterOp::Contains), choice(FilterOp::Equals), choice(FilterOp::NotEquals),
                choice(FilterOp::Empty), choice(FilterOp::NotEmpty)};
    case Group::Number:
        return {choice(FilterOp::Equals), choice(FilterOp::NotEquals), rangeChoice(), choice(FilterOp::Empty),
                choice(FilterOp::NotEmpty)};
    case Group::Date:
        return {choice(FilterOp::Range, FilterPeriod::Today), choice(FilterOp::Range, FilterPeriod::ThisWeek),
                choice(FilterOp::Range, FilterPeriod::ThisMonth), choice(FilterOp::Range),
                choice(FilterOp::Equals), choice(FilterOp::Empty), choice(FilterOp::NotEmpty)};
    case Group::Boolean: return {choice(FilterOp::Equals)};
    case Group::Reference: return {choice(FilterOp::AnyOf), choice(FilterOp::Empty), choice(FilterOp::NotEmpty)};
    case Group::Other: break;
    }
    return {choice(FilterOp::Empty), choice(FilterOp::NotEmpty)};
}

int FilterCondition::inputCount() const
{
    switch (op) {
    case FilterOp::Empty:
    case FilterOp::NotEmpty: return 0;
    case FilterOp::Range: return period == FilterPeriod::None ? 2 : 0;
    case FilterOp::AnyOf:
    case FilterOp::Equals:
    case FilterOp::NotEquals:
    case FilterOp::Contains: break;
    }
    return 1;
}

bool FilterCondition::isComplete() const
{
    switch (inputCount()) {
    case 0: return true;
    case 2: return !value.isEmpty() || !upper.isEmpty();
    default: break;
    }
    return !value.isEmpty();
}

std::optional<FieldFilter> FilterCondition::toFilter(const FieldDescriptor &descriptor, const FilterContext &context) const
{
    const bool moments = descriptor.type == FieldType::DateTime;
    const bool days = descriptor.type == FieldType::Date || moments;
    // A day written as a date becomes the user's day for a moment field.
    const auto edge = [&](const QDate &day, bool last) -> FieldValue {
        if (!moments)
            return FieldValue::date(day);
        return FieldValue::dateTime(last ? context.endOf(day) : context.startOf(day));
    };
    const auto bound = [&](const FieldValue &given, bool last) -> FieldValue {
        if (given.isEmpty() || !moments || given.type() != FieldType::Date)
            return given;
        return edge(given.toDate(), last);
    };
    if (!isComplete())
        return std::nullopt;
    switch (op) {
    case FilterOp::Empty:
    case FilterOp::NotEmpty: return FieldFilter{field, FieldValue(), op, FieldValue()};
    case FilterOp::Range: {
        if (period != FilterPeriod::None) {
            if (!days)
                return std::nullopt;
            const FilterContext::Days span = context.days(period);
            if (!span.isValid())
                return std::nullopt;
            return FieldFilter{field, edge(span.first, false), FilterOp::Range, edge(span.last, true)};
        }
        return FieldFilter{field, bound(value, false), FilterOp::Range, bound(upper, true)};
    }
    case FilterOp::Equals:
        if (moments && value.type() == FieldType::Date)
            return FieldFilter{field, bound(value, false), FilterOp::Range, bound(value, true)};
        break;
    case FilterOp::AnyOf:
    case FilterOp::NotEquals:
    case FilterOp::Contains: break;
    }
    return FieldFilter{field, value, op, FieldValue()};
}

QJsonObject FilterCondition::toJson() const
{
    return {{QStringLiteral("field"), field},
            {QStringLiteral("op"), opName(op)},
            {QStringLiteral("period"), periodName(period)},
            {QStringLiteral("value"), valueToJson(value)},
            {QStringLiteral("upper"), valueToJson(upper)}};
}

FilterCondition FilterCondition::fromJson(const QJsonObject &object)
{
    FilterCondition condition;
    condition.field = object.value(QStringLiteral("field")).toString();
    condition.op = opFromName(object.value(QStringLiteral("op")).toString());
    condition.period = periodFromName(object.value(QStringLiteral("period")).toString());
    condition.value = valueFromJson(object.value(QStringLiteral("value")).toObject());
    condition.upper = valueFromJson(object.value(QStringLiteral("upper")).toObject());
    return condition;
}

} // namespace bx
