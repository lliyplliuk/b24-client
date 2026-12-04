#pragma once

#include "core/chat_categories.h"
#include "core/chat_mute.h"

#include <QJsonArray>
#include <QJsonObject>
#include <optional>

namespace bx {

inline constexpr int freshPopupSeconds = 10;

QString validDialog(const QString &candidate);
bool matchesRequestedHistory(const QJsonObject &history, const QString &dialog, qint64 expectedChatId);
qint64 recentMessageId(const QJsonObject &message);
std::optional<qint64> explicitMessageAuthorId(const QJsonObject &message);
qint64 groupDialogChatId(const QString &dialog);

// The types of the entity of a chat, as the portal reports them: the type of the link to the task
// or to the group of the project, and the type of the entity itself.
struct ChatEntityTypes {
    QString linkType;   // entityLink.type
    QString entityType; // entityType / entity_type
};

// The entity types of a chat: the metadata of the chat first, the row of the list after it.
ChatEntityTypes chatEntityTypes(const QJsonObject &chat, const QJsonObject &row);

// The kind of a chat and the types of its entity, read with the rules of core/chat_categories.h:
// the cloud brings the strings of the answer, the rule of the kinds lives in the core.
bool isTaskChatMetadata(const QString &kind, const ChatEntityTypes &types);
bool isProjectChatMetadata(const QString &kind, const ChatEntityTypes &types);
bool isChannelChatMetadata(const QString &kind, const ChatEntityTypes &types);
QJsonObject pullChatMetadata(const QJsonObject &params, const QString &dialog, const QString &chatId);
bool isTaskChatMetadata(const QJsonObject &chat);
bool isRecentTaskChat(bool metadataTaskChat, bool listedTask, const QJsonArray &sections);
std::optional<bool> dismissedPersonalUser(const QString &dialog, const QJsonObject &row, const QJsonObject &user);
bool isPersonalMetadata(const QString &dialog, const QString &type);
QString userName(const QJsonObject &user);
// The name of the author of a message for the preview of a chat: the short name (the name
// without the surname) when the portal gives one, the name of the employee otherwise.
QString previewAuthorName(const QJsonObject &user);
// The preview name of the author with this id among the users of an answer or of a pull event
// (usersShort and users, a list of rows or a map by id); empty when the author is not there.
QString messageAuthorName(const QJsonObject &payload, qint64 authorId);

std::optional<int> chatUnreadCount(const QJsonValue &value);

} // namespace bx
