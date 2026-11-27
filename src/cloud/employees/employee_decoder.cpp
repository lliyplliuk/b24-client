#include "cloud/employees/employee_decoder.h"

#include "core/employees/employee_schema.h"
#include "core/message_markup.h"
#include "core/notification_targets.h"

#include <QDateTime>
#include <QJsonArray>

using namespace Qt::StringLiterals;

namespace bx::employee_decoder {

namespace {

QString text(const QJsonValue &value)
{
    if (value.isString())
        return value.toString().trimmed();
    if (value.isDouble())
        return QString::number(value.toInteger());
    return {};
}

QString plain(const QJsonValue &value)
{
    return markup::plainText(text(value), markup::TextFormat::PortalNotification).simplified();
}

QString identifier(const QJsonValue &value)
{
    return portalTaskIdentifier(text(value));
}

bool flag(const QJsonValue &value)
{
    if (value.isBool())
        return value.toBool();
    if (value.isDouble())
        return value.toDouble() != 0;
    const QString code = value.toString().trimmed();
    return code.compare(u"Y"_s, Qt::CaseInsensitive) == 0 || code == u"1"_s
        || code.compare(u"true"_s, Qt::CaseInsensitive) == 0;
}

// An ISO 8601 moment, kept with the offset the portal sent; false, "" and garbage give an invalid one.
QDateTime moment(const QJsonValue &value)
{
    if (!value.isString())
        return {};
    return QDateTime::fromString(value.toString().trimmed(), Qt::ISODate);
}

void put(Record &record, const EntitySchema &schema, const QString &code, const FieldValue &value)
{
    if (const FieldDescriptor *field = schema.field(code))
        record.set(*field, value);
}

QString cursorOf(const QJsonObject &response)
{
    const QJsonValue next = response.value(u"next"_s);
    const qint64 offset = next.isDouble() ? next.toInteger() : text(next).toLongLong();
    return offset > 0 ? QString::number(offset) : QString();
}

} // namespace

std::optional<Record> decodeUser(const EntitySchema &schema, const QJsonObject &user, const AvatarUrl &avatarUrl)
{
    const QString id = identifier(user.value(u"ID"_s));
    if (id.isEmpty())
        return std::nullopt;
    Record record;
    record.id = id;

    QString name = (plain(user.value(u"NAME"_s)) + u' ' + plain(user.value(u"LAST_NAME"_s))).simplified();
    if (name.isEmpty())
        name = plain(user.value(u"EMAIL"_s));
    if (name.isEmpty())
        name = u"Пользователь №%1"_s.arg(id);
    const QUrl avatar = avatarUrl ? avatarUrl(text(user.value(u"PERSONAL_PHOTO"_s))) : QUrl();
    put(record, schema, employee_field::name, FieldValue::reference(FieldType::User, FieldReference{id, name, avatar}));
    put(record, schema, employee_field::position, FieldValue::text(plain(user.value(u"WORK_POSITION"_s)), FieldType::String));

    QVector<FieldReference> departments;
    const QJsonValue departmentIds = user.value(u"UF_DEPARTMENT"_s);
    const QJsonArray list = departmentIds.isArray() ? departmentIds.toArray() : QJsonArray{departmentIds};
    const FieldDescriptor *departmentField = schema.field(employee_field::department);
    for (const QJsonValue &item : list) {
        const QString departmentId = identifier(item);
        if (departmentId.isEmpty())
            continue;
        const FieldOption *option = departmentField ? departmentField->option(departmentId) : nullptr;
        departments.append(FieldReference{departmentId, option ? option->title : QString()});
    }
    put(record, schema, employee_field::department, FieldValue::references(FieldType::Department, departments));

    put(record, schema, employee_field::email,
        FieldValue::multifields({{QString(), u"WORK"_s, text(user.value(u"EMAIL"_s))}}));
    put(record, schema, employee_field::phone,
        FieldValue::multifields({{QString(), u"WORK"_s, text(user.value(u"WORK_PHONE"_s))},
                                 {QString(), u"MOBILE"_s, text(user.value(u"PERSONAL_MOBILE"_s))},
                                 {QString(), u"INNER"_s, text(user.value(u"UF_PHONE_INNER"_s))}}));
    const QJsonValue online = user.value(u"IS_ONLINE"_s);
    if (!online.isUndefined() && !online.isNull())
        put(record, schema, employee_field::online, FieldValue::boolean(flag(online)));
    const QDateTime lastActivity = moment(user.value(u"LAST_ACTIVITY_DATE"_s));
    if (lastActivity.isValid())
        put(record, schema, employee_field::lastActivity, FieldValue::dateTime(lastActivity));
    return record;
}

std::optional<Page> decodePage(const EntitySchema &schema, const QJsonValue &response, const AvatarUrl &avatarUrl)
{
    const QJsonObject object = response.toObject();
    const QJsonValue result = object.value(u"result"_s);
    if (!result.isArray())
        return std::nullopt;
    Page page;
    for (const QJsonValue &item : result.toArray())
        if (auto record = decodeUser(schema, item.toObject(), avatarUrl))
            page.rows.append(*record);
    page.nextCursor = cursorOf(object);
    return page;
}

std::optional<Departments> decodeDepartments(const QJsonValue &response)
{
    const QJsonObject object = response.toObject();
    const QJsonValue result = object.value(u"result"_s);
    if (!result.isArray())
        return std::nullopt;
    Departments departments;
    for (const QJsonValue &item : result.toArray()) {
        const QJsonObject row = item.toObject();
        const QString id = identifier(row.value(u"ID"_s));
        const QString name = plain(row.value(u"NAME"_s));
        if (id.isEmpty() || name.isEmpty())
            continue;
        departments.options.append(FieldOption{id, name});
    }
    departments.nextCursor = cursorOf(object);
    return departments;
}

QHash<QString, QJsonObject> messengerUsers(const QJsonValue &result)
{
    QHash<QString, QJsonObject> users;
    if (result.isArray()) {
        for (const QJsonValue &item : result.toArray()) {
            const QJsonObject user = item.toObject();
            const QString id = identifier(user.value(u"id"_s));
            if (!id.isEmpty())
                users.insert(id, user);
        }
        return users;
    }
    const QJsonObject keyed = result.toObject();
    for (auto it = keyed.constBegin(); it != keyed.constEnd(); ++it) {
        const QString id = portalTaskIdentifier(it.key());
        const QJsonObject user = it.value().toObject();
        if (id.isEmpty() || user.isEmpty())
            continue;
        const QJsonValue embedded = user.value(u"id"_s);
        if (embedded.isUndefined() || identifier(embedded) == id)
            users.insert(id, user);
    }
    return users;
}

void applyMessengerUser(Record &record, const EntitySchema &schema, const QJsonObject &user, const QDate &today)
{
    if (user.isEmpty())
        return;
    // absent: false, or the moment the absence ends (the messenger's user format).
    const QDateTime absentUntil = moment(user.value(u"absent"_s));
    const bool absent = absentUntil.isValid() && absentUntil.date() >= today;
    put(record, schema, employee_field::absent, FieldValue::boolean(absent));
    if (absent)
        put(record, schema, employee_field::absentUntil, FieldValue::date(absentUntil.date()));
    else
        record.remove(employee_field::absentUntil);
    const QDateTime lastActivity = moment(user.value(u"last_activity_date"_s));
    if (lastActivity.isValid())
        put(record, schema, employee_field::lastActivity, FieldValue::dateTime(lastActivity));
    // TODO(проверить на портале, Ж-4): whether a date of the last use is how the portal tells an
    // installed application (the employee list of the web shows it from intranet data).
    put(record, schema, employee_field::mobileApp, FieldValue::boolean(moment(user.value(u"mobile_last_date"_s)).isValid()));
    put(record, schema, employee_field::desktopApp,
        FieldValue::boolean(moment(user.value(u"desktop_last_date"_s)).isValid()));
}

} // namespace bx::employee_decoder
