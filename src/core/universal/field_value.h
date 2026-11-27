#pragma once

#include "core/universal/field_booking.h"
#include "core/universal/field_composite.h"
#include "core/universal/field_error.h"
#include "core/universal/field_file.h"
#include "core/universal/field_link.h"
#include "core/universal/field_money.h"
#include "core/universal/field_multifield_item.h"
#include "core/universal/field_reference.h"
#include "core/universal/field_type.h"

#include <QDate>
#include <QDateTime>
#include <QStringList>
#include <QVector>

#include <variant>

namespace bx {

struct FieldDescriptor;

// A typed field value: one item or a list, possibly empty. Built only through the constructors
// below, each of which accepts only its family of FieldType; a wrong type gives an invalid value
// that no field accepts. Blank items (empty string or id, null date, money without amount, file
// that is neither on the portal nor an upload) are dropped, so "empty" has one meaning everywhere.
// Families:
//   text       String, Text, Url, Html, Address, Opaque -> QString
//   integer    Integer                                  -> qint64
//   number     Double                                   -> double
//   boolean    Boolean                                  -> bool
//   date       Date                                     -> QDate (calendar day, no zone)
//   dateTime   DateTime                                 -> QDateTime (see below)
//   money      Money                                    -> FieldMoney
//   file       File                                     -> FieldFile
//   link       EntityLink, Client                       -> FieldLink
//   multifield Multifield                               -> FieldMultifieldItem
//   booking    ResourceBooking                          -> FieldBooking
//   composite  Composite                                -> FieldComposite
//   reference  Enumeration, Status, Category, User, Department, IblockElement, IblockSection,
//              HlblockElement                           -> FieldReference (id + display data)
//
// DateTime zones: a decoder stores the moment with the offset or zone the portal sent
// ("2026-11-27T10:00:00+03:00" stays +03:00); nothing converts it on the way in. Equality and
// ordering compare instants, so the same moment written in another zone is not a change. Views
// convert to the user's zone (portal culture) only for display: toDateTime().toTimeZone(zone).
class FieldValue {
public:
    using Item = std::variant<QString, qint64, double, bool, QDate, QDateTime, FieldMoney, FieldFile, FieldLink,
                              FieldMultifieldItem, FieldBooking, FieldComposite, FieldReference>;

    FieldValue() = default; // empty, untyped (Opaque), single

    static FieldValue empty(FieldType type, bool multiple = false);
    static FieldValue text(const QString &value, FieldType type);
    static FieldValue texts(const QStringList &values, FieldType type);
    static FieldValue integer(qint64 value);
    static FieldValue integers(const QVector<qint64> &values);
    static FieldValue number(double value);
    static FieldValue numbers(const QVector<double> &values);
    static FieldValue boolean(bool value);
    static FieldValue date(const QDate &value);
    static FieldValue dates(const QVector<QDate> &values);
    static FieldValue dateTime(const QDateTime &value);
    static FieldValue dateTimes(const QVector<QDateTime> &values);
    static FieldValue money(const FieldMoney &value);
    static FieldValue monies(const QVector<FieldMoney> &values);
    static FieldValue file(const FieldFile &value);
    static FieldValue files(const QVector<FieldFile> &values);
    static FieldValue link(const FieldLink &value);
    static FieldValue links(const QVector<FieldLink> &values);
    static FieldValue clients(const QVector<FieldLink> &values);
    static FieldValue multifield(const FieldMultifieldItem &value);
    static FieldValue multifields(const QVector<FieldMultifieldItem> &values);
    static FieldValue booking(const FieldBooking &value);
    static FieldValue bookings(const QVector<FieldBooking> &values);
    static FieldValue composite(const FieldComposite &value);
    static FieldValue composites(const QVector<FieldComposite> &values);
    static FieldValue reference(FieldType type, const QString &id);
    static FieldValue reference(FieldType type, const FieldReference &value);
    static FieldValue references(FieldType type, const QStringList &ids);
    static FieldValue references(FieldType type, const QVector<FieldReference> &values);
    static FieldValue users(const QStringList &ids) { return references(FieldType::User, ids); }

    FieldType type() const { return m_type; }
    bool isValid() const { return m_valid; }
    bool isMultiple() const { return m_multiple; }
    bool isEmpty() const { return m_items.isEmpty(); }
    int count() const { return int(m_items.size()); }
    const QVector<Item> &items() const { return m_items; }
    // The item at index as a single value of the same type (empty when index is out of range): views
    // that show every item of a list on its own line render them one by one.
    FieldValue item(int index) const;

    // Item accessors; a missing item or another family gives a default value.
    QString toText(int index = 0) const;
    qint64 toInteger(int index = 0) const;
    double toNumber(int index = 0) const;
    bool toBool(int index = 0) const;
    QDate toDate(int index = 0) const;
    QDateTime toDateTime(int index = 0) const;
    FieldMoney toMoney(int index = 0) const;
    FieldFile toFile(int index = 0) const;
    FieldLink toLink(int index = 0) const;
    FieldMultifieldItem toMultifield(int index = 0) const;
    FieldBooking toBooking(int index = 0) const;
    FieldComposite toComposite(int index = 0) const;
    FieldReference toReference(int index = 0) const;
    QString toId(int index = 0) const { return toReference(index).id; }
    QStringList texts() const; // text family items
    QStringList ids() const;   // reference family ids

    // Whether the value may be written to the field. Empty values always fit (they clear the field).
    FieldErrorKind check(const FieldDescriptor &field) const;

    // Total order for sorting: empty first, then item by item. References and links order by
    // title, then id; money by exact decimal; files by name; bookings by start. Composite values
    // have no order (orderable() is false, compare() gives 0).
    static bool orderable(FieldType type) { return type != FieldType::Composite; }
    static int compare(const FieldValue &left, const FieldValue &right);
    // Same field state: both empty (absent and typed-empty alike) or equal.
    static bool sameState(const FieldValue &left, const FieldValue &right)
    {
        return (left.isEmpty() && right.isEmpty()) || left == right;
    }

    bool operator==(const FieldValue &other) const;
    bool operator!=(const FieldValue &other) const { return !(*this == other); }

private:
    enum class Family {
        Text,
        Integer,
        Number,
        Boolean,
        Date,
        DateTime,
        Money,
        File,
        Link,
        Multifield,
        Booking,
        Composite,
        Reference
    };
    static Family familyOf(FieldType type);
    static bool blank(const Item &item);
    static int compareItems(const Item &left, const Item &right);
    static FieldValue make(FieldType type, Family family, bool multiple, QVector<Item> items);
    FieldErrorKind checkItem(const Item &item, const FieldDescriptor &field) const;
    template<typename T> T at(int index) const;

    FieldType m_type = FieldType::Opaque;
    bool m_multiple = false;
    bool m_valid = true;
    QVector<Item> m_items;
};

} // namespace bx
