#include "core/universal/field_value.h"

#include "core/universal/field_descriptor.h"

#include <QFileInfo>
#include <QRegularExpression>

namespace bx {

namespace {

template<typename T, typename Source> QVector<FieldValue::Item> itemsOf(const Source &values)
{
    QVector<FieldValue::Item> items;
    items.reserve(values.size());
    for (const auto &value : values)
        items.append(T(value));
    return items;
}

template<typename T> int sign(const T &left, const T &right) { return left < right ? -1 : (right < left ? 1 : 0); }

int textOrder(const QString &left, const QString &right)
{
    const int order = QString::localeAwareCompare(left, right);
    return order < 0 ? -1 : (order > 0 ? 1 : 0);
}

int titled(const QString &leftTitle, const QString &leftId, const QString &rightTitle, const QString &rightId)
{
    if (const int byTitle = textOrder(leftTitle, rightTitle); byTitle != 0)
        return byTitle;
    return textOrder(leftId, rightId);
}

int order(const QString &a, const QString &b) { return textOrder(a, b); }
int order(qint64 a, qint64 b) { return sign(a, b); }
int order(double a, double b) { return sign(a, b); }
int order(bool a, bool b) { return sign(int(a), int(b)); }
int order(const QDate &a, const QDate &b) { return sign(a, b); }
int order(const QDateTime &a, const QDateTime &b) { return sign(a, b); }
int order(const FieldMoney &a, const FieldMoney &b)
{
    if (const int amount = FieldMoney::compareAmounts(a.amount, b.amount); amount != 0)
        return amount;
    return textOrder(a.currency, b.currency);
}
int order(const FieldFile &a, const FieldFile &b) { return titled(a.name, a.id, b.name, b.id); }
int order(const FieldLink &a, const FieldLink &b)
{
    if (const int type = textOrder(a.entityType, b.entityType); type != 0)
        return type;
    return titled(a.title, a.id, b.title, b.id);
}
int order(const FieldMultifieldItem &a, const FieldMultifieldItem &b)
{
    if (const int value = textOrder(a.value, b.value); value != 0)
        return value;
    return textOrder(a.valueType, b.valueType);
}
int order(const FieldBooking &a, const FieldBooking &b)
{
    if (const int start = sign(a.start, b.start); start != 0)
        return start;
    return titled(a.resourceType, a.resourceId, b.resourceType, b.resourceId);
}
int order(const FieldComposite &, const FieldComposite &) { return 0; }
int order(const FieldReference &a, const FieldReference &b) { return titled(a.title, a.id, b.title, b.id); }

// Exact check, no epsilon: the double fits when printing it with that many decimals reads back
// the very same double.
bool fitsPrecision(double value, int precision)
{
    return QString::number(value, 'f', precision).toDouble() == value;
}

} // namespace

FieldValue::Family FieldValue::familyOf(FieldType type)
{
    switch (type) {
    case FieldType::String:
    case FieldType::Text:
    case FieldType::Url:
    case FieldType::Html:
    case FieldType::Address:
    case FieldType::Opaque:
        return Family::Text;
    case FieldType::Integer:
        return Family::Integer;
    case FieldType::Double:
        return Family::Number;
    case FieldType::Boolean:
        return Family::Boolean;
    case FieldType::Date:
        return Family::Date;
    case FieldType::DateTime:
        return Family::DateTime;
    case FieldType::Money:
        return Family::Money;
    case FieldType::File:
        return Family::File;
    case FieldType::EntityLink:
    case FieldType::Client:
        return Family::Link;
    case FieldType::Multifield:
        return Family::Multifield;
    case FieldType::ResourceBooking:
        return Family::Booking;
    case FieldType::Composite:
        return Family::Composite;
    case FieldType::Enumeration:
    case FieldType::User:
    case FieldType::Department:
    case FieldType::Status:
    case FieldType::Category:
    case FieldType::IblockElement:
    case FieldType::IblockSection:
    case FieldType::HlblockElement:
        return Family::Reference;
    }
    return Family::Text;
}

bool FieldValue::blank(const Item &item)
{
    if (const auto *text = std::get_if<QString>(&item))
        return text->isEmpty();
    if (const auto *day = std::get_if<QDate>(&item))
        return !day->isValid();
    if (const auto *moment = std::get_if<QDateTime>(&item))
        return !moment->isValid();
    if (const auto *money = std::get_if<FieldMoney>(&item))
        return money->amount.isEmpty();
    if (const auto *file = std::get_if<FieldFile>(&item))
        return file->isBlank();
    if (const auto *link = std::get_if<FieldLink>(&item))
        return link->id.isEmpty();
    if (const auto *entry = std::get_if<FieldMultifieldItem>(&item))
        return entry->value.isEmpty();
    if (const auto *slot = std::get_if<FieldBooking>(&item))
        return slot->resourceId.isEmpty();
    if (const auto *parts = std::get_if<FieldComposite>(&item))
        return parts->isEmpty();
    if (const auto *reference = std::get_if<FieldReference>(&item))
        return reference->id.isEmpty();
    return false;
}

FieldValue FieldValue::make(FieldType type, Family family, bool multiple, QVector<Item> items)
{
    FieldValue value;
    value.m_type = type;
    value.m_multiple = multiple;
    value.m_valid = familyOf(type) == family;
    if (!value.m_valid)
        return value;
    for (Item &item : items)
        if (!blank(item))
            value.m_items.append(std::move(item));
    return value;
}

FieldValue FieldValue::empty(FieldType type, bool multiple) { return make(type, familyOf(type), multiple, {}); }

FieldValue FieldValue::item(int index) const
{
    FieldValue out;
    out.m_type = m_type;
    out.m_valid = m_valid;
    if (index >= 0 && index < m_items.size())
        out.m_items.append(m_items.at(index));
    return out;
}

FieldValue FieldValue::text(const QString &value, FieldType type) { return make(type, Family::Text, false, {Item(value)}); }

FieldValue FieldValue::texts(const QStringList &values, FieldType type)
{
    return make(type, Family::Text, true, itemsOf<QString>(values));
}

FieldValue FieldValue::integer(qint64 value) { return make(FieldType::Integer, Family::Integer, false, {Item(value)}); }

FieldValue FieldValue::integers(const QVector<qint64> &values)
{
    return make(FieldType::Integer, Family::Integer, true, itemsOf<qint64>(values));
}

FieldValue FieldValue::number(double value) { return make(FieldType::Double, Family::Number, false, {Item(value)}); }

FieldValue FieldValue::numbers(const QVector<double> &values)
{
    return make(FieldType::Double, Family::Number, true, itemsOf<double>(values));
}

FieldValue FieldValue::boolean(bool value) { return make(FieldType::Boolean, Family::Boolean, false, {Item(value)}); }

FieldValue FieldValue::date(const QDate &value) { return make(FieldType::Date, Family::Date, false, {Item(value)}); }

FieldValue FieldValue::dates(const QVector<QDate> &values)
{
    return make(FieldType::Date, Family::Date, true, itemsOf<QDate>(values));
}

FieldValue FieldValue::dateTime(const QDateTime &value)
{
    return make(FieldType::DateTime, Family::DateTime, false, {Item(value)});
}

FieldValue FieldValue::dateTimes(const QVector<QDateTime> &values)
{
    return make(FieldType::DateTime, Family::DateTime, true, itemsOf<QDateTime>(values));
}

FieldValue FieldValue::money(const FieldMoney &value) { return make(FieldType::Money, Family::Money, false, {Item(value)}); }

FieldValue FieldValue::monies(const QVector<FieldMoney> &values)
{
    return make(FieldType::Money, Family::Money, true, itemsOf<FieldMoney>(values));
}

FieldValue FieldValue::file(const FieldFile &value) { return make(FieldType::File, Family::File, false, {Item(value)}); }

FieldValue FieldValue::files(const QVector<FieldFile> &values)
{
    return make(FieldType::File, Family::File, true, itemsOf<FieldFile>(values));
}

FieldValue FieldValue::link(const FieldLink &value)
{
    return make(FieldType::EntityLink, Family::Link, false, {Item(value)});
}

FieldValue FieldValue::links(const QVector<FieldLink> &values)
{
    return make(FieldType::EntityLink, Family::Link, true, itemsOf<FieldLink>(values));
}

FieldValue FieldValue::clients(const QVector<FieldLink> &values)
{
    return make(FieldType::Client, Family::Link, true, itemsOf<FieldLink>(values));
}

FieldValue FieldValue::multifield(const FieldMultifieldItem &value)
{
    return make(FieldType::Multifield, Family::Multifield, false, {Item(value)});
}

FieldValue FieldValue::multifields(const QVector<FieldMultifieldItem> &values)
{
    return make(FieldType::Multifield, Family::Multifield, true, itemsOf<FieldMultifieldItem>(values));
}

FieldValue FieldValue::booking(const FieldBooking &value)
{
    return make(FieldType::ResourceBooking, Family::Booking, false, {Item(value)});
}

FieldValue FieldValue::bookings(const QVector<FieldBooking> &values)
{
    return make(FieldType::ResourceBooking, Family::Booking, true, itemsOf<FieldBooking>(values));
}

FieldValue FieldValue::composite(const FieldComposite &value)
{
    return make(FieldType::Composite, Family::Composite, false, {Item(value)});
}

FieldValue FieldValue::composites(const QVector<FieldComposite> &values)
{
    return make(FieldType::Composite, Family::Composite, true, itemsOf<FieldComposite>(values));
}

FieldValue FieldValue::reference(FieldType type, const QString &id)
{
    return make(type, Family::Reference, false, {Item(FieldReference{id})});
}

FieldValue FieldValue::reference(FieldType type, const FieldReference &value)
{
    return make(type, Family::Reference, false, {Item(value)});
}

FieldValue FieldValue::references(FieldType type, const QStringList &ids)
{
    QVector<Item> items;
    for (const QString &id : ids)
        items.append(FieldReference{id});
    return make(type, Family::Reference, true, items);
}

FieldValue FieldValue::references(FieldType type, const QVector<FieldReference> &values)
{
    return make(type, Family::Reference, true, itemsOf<FieldReference>(values));
}

template<typename T> T FieldValue::at(int index) const
{
    if (index < 0 || index >= m_items.size())
        return T{};
    if (const auto *item = std::get_if<T>(&m_items.at(index)))
        return *item;
    return T{};
}

QString FieldValue::toText(int index) const { return at<QString>(index); }
qint64 FieldValue::toInteger(int index) const { return at<qint64>(index); }
double FieldValue::toNumber(int index) const { return at<double>(index); }
bool FieldValue::toBool(int index) const { return at<bool>(index); }
QDate FieldValue::toDate(int index) const { return at<QDate>(index); }
QDateTime FieldValue::toDateTime(int index) const { return at<QDateTime>(index); }
FieldMoney FieldValue::toMoney(int index) const { return at<FieldMoney>(index); }
FieldFile FieldValue::toFile(int index) const { return at<FieldFile>(index); }
FieldLink FieldValue::toLink(int index) const { return at<FieldLink>(index); }
FieldMultifieldItem FieldValue::toMultifield(int index) const { return at<FieldMultifieldItem>(index); }
FieldBooking FieldValue::toBooking(int index) const { return at<FieldBooking>(index); }
FieldComposite FieldValue::toComposite(int index) const { return at<FieldComposite>(index); }
FieldReference FieldValue::toReference(int index) const { return at<FieldReference>(index); }

QStringList FieldValue::texts() const
{
    QStringList out;
    for (const Item &item : m_items)
        if (const auto *text = std::get_if<QString>(&item))
            out << *text;
    return out;
}

QStringList FieldValue::ids() const
{
    QStringList out;
    for (const Item &item : m_items)
        if (const auto *reference = std::get_if<FieldReference>(&item))
            out << reference->id;
    return out;
}

FieldErrorKind FieldValue::check(const FieldDescriptor &field) const
{
    if (!m_valid)
        return FieldErrorKind::TypeMismatch;
    if (isEmpty())
        return FieldErrorKind::None;
    if (m_type != field.type)
        return FieldErrorKind::TypeMismatch;
    if (m_multiple != field.multiple)
        return FieldErrorKind::MultipleMismatch;
    if ((field.format.minItems && count() < *field.format.minItems)
        || (field.format.maxItems && count() > *field.format.maxItems))
        return FieldErrorKind::Format;
    for (const Item &item : m_items)
        if (const FieldErrorKind kind = checkItem(item, field); kind != FieldErrorKind::None)
            return kind;
    return FieldErrorKind::None;
}

FieldErrorKind FieldValue::checkItem(const Item &item, const FieldDescriptor &field) const
{
    const FieldFormat &format = field.format;
    if (const auto *reference = std::get_if<FieldReference>(&item)) {
        const bool optioned = m_type == FieldType::Enumeration || m_type == FieldType::Status
            || m_type == FieldType::Category;
        // Options may arrive later from a dictionary; until then any id is accepted.
        if (optioned && !field.options.isEmpty() && !field.option(reference->id))
            return FieldErrorKind::UnknownOption;
        return FieldErrorKind::None;
    }
    if (const auto *text = std::get_if<QString>(&item)) {
        if ((format.minLength && text->size() < *format.minLength)
            || (format.maxLength && text->size() > *format.maxLength))
            return FieldErrorKind::Format;
        if (!format.pattern.isEmpty()
            && !QRegularExpression(QRegularExpression::anchoredPattern(format.pattern)).match(*text).hasMatch())
            return FieldErrorKind::Format;
        return FieldErrorKind::None;
    }
    if (const auto *money = std::get_if<FieldMoney>(&item)) {
        if (!money->hasValidAmount() || (format.precision && money->decimals() > *format.precision))
            return FieldErrorKind::Format;
        if ((format.minimum && FieldMoney::compareAmounts(money->amount, QString::number(*format.minimum, 'g', 17)) < 0)
            || (format.maximum
                && FieldMoney::compareAmounts(money->amount, QString::number(*format.maximum, 'g', 17)) > 0))
            return FieldErrorKind::Format;
        return FieldErrorKind::None;
    }
    if (const auto *link = std::get_if<FieldLink>(&item))
        return field.linkEntityTypes.isEmpty() || field.linkEntityTypes.contains(link->entityType)
            ? FieldErrorKind::None
            : FieldErrorKind::UnknownOption;
    if (const auto *entry = std::get_if<FieldMultifieldItem>(&item))
        return field.valueTypes.isEmpty() || field.valueType(entry->valueType) ? FieldErrorKind::None
                                                                               : FieldErrorKind::UnknownOption;
    if (const auto *file = std::get_if<FieldFile>(&item)) {
        if (format.maxFileSize && file->size > *format.maxFileSize)
            return FieldErrorKind::Format;
        if (!format.fileExtensions.isEmpty()
            && !format.fileExtensions.contains(QFileInfo(file->name).suffix(), Qt::CaseInsensitive))
            return FieldErrorKind::Format;
        return FieldErrorKind::None;
    }
    if (const auto *parts = std::get_if<FieldComposite>(&item)) {
        for (const QString &code : parts->codes()) {
            const FieldDescriptor *child = field.child(code);
            if (!child)
                return FieldErrorKind::UnknownField;
            if (const FieldErrorKind kind = parts->part(code).check(*child); kind != FieldErrorKind::None)
                return kind;
        }
        return FieldErrorKind::None;
    }
    double number = 0;
    if (const auto *whole = std::get_if<qint64>(&item))
        number = double(*whole);
    else if (const auto *real = std::get_if<double>(&item))
        number = *real;
    else
        return FieldErrorKind::None;
    if ((format.minimum && number < *format.minimum) || (format.maximum && number > *format.maximum))
        return FieldErrorKind::Format;
    if (format.precision && std::holds_alternative<double>(item) && !fitsPrecision(number, *format.precision))
        return FieldErrorKind::Format;
    return FieldErrorKind::None;
}

int FieldValue::compareItems(const Item &left, const Item &right)
{
    if (left.index() != right.index())
        return sign(left.index(), right.index());
    return std::visit(
        [&right](const auto &a) {
            using T = std::decay_t<decltype(a)>;
            return order(a, std::get<T>(right)); // same index: never throws
        },
        left);
}

int FieldValue::compare(const FieldValue &left, const FieldValue &right)
{
    if (!orderable(left.type()) || !orderable(right.type()))
        return 0;
    const int shared = int(std::min(left.m_items.size(), right.m_items.size()));
    for (int i = 0; i < shared; ++i)
        if (const int item = compareItems(left.m_items.at(i), right.m_items.at(i)); item != 0)
            return item;
    return sign(left.m_items.size(), right.m_items.size());
}

bool FieldValue::operator==(const FieldValue &other) const
{
    return m_type == other.m_type && m_multiple == other.m_multiple && m_valid == other.m_valid
        && m_items == other.m_items;
}

} // namespace bx
