#pragma once

#include "core/universal/entity_schema.h"
#include "core/universal/record.h"

#include <QDate>
#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QUrl>

#include <functional>
#include <optional>

namespace bx {

// Decoders of the employee answers. Shapes are the documented REST ones (apidocs.bitrix24.ru),
// TODO(проверить на портале, Ж-4): none of them is checked on the live portal yet.
namespace employee_decoder {

// The portal's avatar address made absolute and safe (CloudServiceContext::avatarUrlFromPortal).
using AvatarUrl = std::function<QUrl(const QString &value)>;

struct Page {
    QVector<Record> rows;
    QString nextCursor; // REST "next": the offset of the next page; empty after the last one
};

// One user of user.get / user.search: ID, NAME, LAST_NAME, SECOND_NAME, PERSONAL_PHOTO,
// WORK_POSITION, UF_DEPARTMENT [ids], EMAIL, WORK_PHONE, PERSONAL_MOBILE, UF_PHONE_INNER, IS_ONLINE
// ("Y"/"N"), LAST_ACTIVITY_DATE (ISO 8601). Department titles come from the schema's options.
// nullopt: no valid ID.
std::optional<Record> decodeUser(const EntitySchema &schema, const QJsonObject &user, const AvatarUrl &avatarUrl);
// The whole answer of user.get / user.search with its meta: {result:[users], next, total}.
// nullopt: result is not an array. Users without a valid ID are skipped.
std::optional<Page> decodePage(const EntitySchema &schema, const QJsonValue &response, const AvatarUrl &avatarUrl);

// department.get with its meta: {result:[{ID, NAME, SORT, PARENT, UF_HEAD}], next}. Departments
// without ID or NAME are skipped. nullopt: result is not an array.
struct Departments {
    QVector<FieldOption> options;
    QString nextCursor;
};
std::optional<Departments> decodeDepartments(const QJsonValue &response);

// The result of im.user.list.get by user id: an object keyed by id or an array of users with "id"
// (both shapes are read, as the chats read them). A null user or one whose "id" differs from its key
// is skipped.
QHash<QString, QJsonObject> messengerUsers(const QJsonValue &result);
// im.user.list.get: {result:{"<id>": {absent, last_activity_date, mobile_last_date,
// desktop_last_date…} | null}}, the messenger's user format. Adds what it knows to the record:
// absence (absent is false or the last moment of the absence), last activity, and, when the schema
// has the columns, application use (a date of the last use means the application is installed).
void applyMessengerUser(Record &record, const EntitySchema &schema, const QJsonObject &user, const QDate &today);

} // namespace employee_decoder

} // namespace bx
