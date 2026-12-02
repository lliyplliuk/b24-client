#include "cloud/cloud_backend.h"

#include "cloud/cloud_chat_fields.h"
#include "cloud/cloud_chat_metadata.h"
#include "cloud/cloud_rows.h"
#include "cloud/reaction_code.h"
#include "core/notification_targets.h"
#include "core/origin_guard.h"

#include <QJsonArray>
#include <QUrlQuery>
#include <algorithm>

namespace bx {
using chat_fields::positiveId;
using chat_fields::groupChatId;
using cloud_rows::field;
using cloud_rows::date;
using cloud_rows::maxAttachmentNames;
using cloud_rows::responseFiles;

namespace {

constexpr qsizetype maxMessageReactionKinds = 64;

QJsonObject messageParams(const QJsonObject &message)
{
    const auto params = message.value(QStringLiteral("params")).toObject();
    return params.isEmpty() ? message.value(QStringLiteral("PARAMS")).toObject() : params;
}

QString replyMessageId(const QJsonObject &message)
{
    const auto direct = positiveId(field(message, {"replyId"}));
    const auto id = direct > 0 ? direct : positiveId(field(messageParams(message), {"replyId", "REPLY_ID"}));
    return id > 0 ? QString::number(id) : QString();
}

bool forwardedMessage(const QJsonObject &message)
{
    const auto forward = message.value(QStringLiteral("forward")).toObject();
    const auto originalMessage = field(forward, {"id"});
    return (!originalMessage.isEmpty() && originalMessage != QLatin1String("0")) || positiveId(field(forward, {"userId"})) > 0;
}

bool deletedMessage(const QJsonObject &message)
{
    const auto params = messageParams(message);
    return message.value(QStringLiteral("isDeleted")).toBool()
        || params.value(QStringLiteral("IS_DELETED")) == QLatin1String("Y");
}

QJsonArray messageFileIds(const QJsonObject &message)
{
    auto ids = message.value(QStringLiteral("files")).toArray();
    if (ids.isEmpty())
        ids = message.value(QStringLiteral("fileIds")).toArray();
    if (ids.isEmpty()) {
        auto value = cloud_rows::oneOf(messageParams(message), {"FILE_ID", "fileId", "file_id"});
        if (value.isUndefined())
            value = cloud_rows::oneOf(message, {"FILE_ID", "fileId", "file_id"});
        if (!value.isUndefined())
            ids = value.isArray() ? value.toArray() : QJsonArray{value};
    }
    return ids;
}

} // namespace

QVector<Message> CloudBackend::decodeMessages(const QJsonObject &data, bool sortChronologically, const QString &dialog) const
{
    QHash<QString, QString> authors;
    QHash<QString, QString> authorPictures;
    for (const auto *key : {"usersShort", "users"}) {
        for (const auto row : data.value(QLatin1String(key)).toArray()) {
            const auto user = row.toObject();
            const auto userId = field(user, {"id", "ID"});
            if (const auto name = userName(user); !name.isEmpty())
                authors.insert(userId, name);
            if (const auto picture = field(user, {"avatar", "avatarUrl"}); !picture.isEmpty())
                authorPictures.insert(userId, picture);
        }
    }
    const auto authorOf = [](const QJsonObject &message) { return field(message, {"senderId", "authorId", "author_id", "AUTHOR_ID"}); };
    const auto authorLabel = [&authors](const QString &id) {
        const auto fallback = positiveId(id) == 0 ? QStringLiteral("Системное сообщение")
                                                 : QStringLiteral("Пользователь №%1").arg(id);
        return authors.value(id, fallback);
    };
    const auto rows = data.value(QStringLiteral("messages")).toArray();
    const auto explicitChat = positiveId(field(data, {"chatId", "CHAT_ID"}));
    const auto resolvedChat = badgeChatId(dialog);
    const auto expectedChat = resolvedChat > 0 ? resolvedChat : explicitChat;
    const auto sameChat = [expectedChat](const QJsonObject &message) {
        for (const auto *name : {"chatId", "chat_id", "CHAT_ID"}) {
            const auto value = message.value(QLatin1String(name));
            if (!value.isUndefined() && (expectedChat <= 0 || positiveId(cloud_rows::string(value)) != expectedChat))
                return false;
        }
        return true;
    };
    const auto viewerScope = settingsScope();
    const auto viewerDialog = viewerScope + QLatin1Char(':') + dialog;
    const auto chat = data.value(QStringLiteral("chat")).toObject();
    const auto role = field(chat, {"role"});
    const auto dialogId = chat.value(QStringLiteral("dialogId"));
    const auto componentId = chat.value(QStringLiteral("id"));
    const auto group = groupChatId(dialog);
    const bool matchingViewerHistory = sameChat(data) && sameChat(chat)
        && (componentId.isUndefined() || positiveId(cloud_rows::string(componentId)) == expectedChat)
        && (dialogId.isUndefined() || cloud_rows::string(dialogId) == dialog)
        && (group == 0 || group == expectedChat);
    if (group > 0 && !matchingViewerHistory) {
        m_messageViewerMembership.remove(viewerDialog);
    } else if (!viewerScope.isEmpty() && group > 0
               && positiveId(field(chat, {"id", "chatId"})) == group && !role.isEmpty()) {
        m_messageViewerMembership.insert(viewerDialog, new bool(role == QLatin1String("member")
            || role == QLatin1String("manager") || role == QLatin1String("owner")));
    }
    const auto *groupMember = m_messageViewerMembership.object(viewerDialog);
    const bool canRequestViewers = matchingViewerHistory && !viewerScope.isEmpty() && expectedChat > 0
        && (group > 0 ? (groupMember && *groupMember) : positiveId(dialog) > 0);
    const auto lastViews = chat.value(QStringLiteral("lastMessageViews")).toObject();
    const auto lastViewedMessage = positiveId(field(lastViews, {"messageId"}));
    const auto lastViewerCount = lastViews.value(QStringLiteral("countOfViewers")).toInteger(-1);
    // The portal names the first viewer of the last message (chat.lastMessageViews.firstViewers).
    // A personal chat shows the count without a name, so the name is only read for a group.
    const auto firstViewers = lastViews.value(QStringLiteral("firstViewers")).toArray();
    QString firstViewerName;
    for (const auto &row : firstViewers) {
        const auto name = field(row.toObject(), {"userName"});
        if (!name.isEmpty()) {
            firstViewerName = name;
            break;
        }
    }
    // The portal counts the viewers of the last message: without that number the line has
    // nothing to say.
    const auto lastViewers = lastViewerCount > 0 ? int(lastViewerCount) : 0;
    QHash<QString, QJsonObject> replySources;
    QSet<QString> replies;
    // A forwarded message keeps the reply link of the original, whose target lives in the forward source chat.
    QSet<QString> forwardedReplies;
    for (const auto &row : rows) {
        const auto id = replyMessageId(row.toObject());
        if (!id.isEmpty()) {
            replies.insert(id);
            if (forwardedMessage(row.toObject()))
                forwardedReplies.insert(id);
        }
        if (replies.size() >= tunables::kPageSizeMessages)
            break;
    }
    const auto rememberSource = [&replies, &forwardedReplies, &replySources, &sameChat](const QJsonValue &row, const QString &key = {}) {
        const auto source = row.toObject();
        const auto id = field(source, {"id", "ID"});
        const auto sourceId = positiveId(id.isEmpty() ? key : id);
        const auto canonicalId = QString::number(sourceId);
        if (sourceId > 0 && (key.isEmpty() || positiveId(key) == sourceId)
            && replies.contains(canonicalId) && (sameChat(source) || forwardedReplies.contains(canonicalId))) {
            replySources.insert(canonicalId, source);
        }
    };
    const auto additional = data.value(QStringLiteral("additionalMessages"));
    if (additional.isArray()) {
        for (const auto &row : additional.toArray())
            rememberSource(row);
    } else {
        const auto indexed = additional.toObject();
        for (auto it = indexed.constBegin(); it != indexed.constEnd(); ++it)
            rememberSource(it.value(), it.key());
    }
    for (const auto &row : rows)
        rememberSource(row);
    // reactionUsers names the first few people of each reaction; the names and photos come from the
    // users of the same page. The current user is the own flag, not a listed person.
    const auto reactionPeople = [this, &authors, &authorPictures](const QJsonArray &ids, int count) {
        QVector<Person> people;
        QSet<qint64> seen;
        for (const auto &value : ids) {
            if (people.size() >= count)
                break;
            const auto id = positiveId(cloud_rows::string(value));
            if (id <= 0 || seen.contains(id) || QString::number(id) == m_userId)
                continue;
            seen.insert(id);
            const auto key = QString::number(id);
            people.append({key, authors.value(key, QStringLiteral("Пользователь №%1").arg(id)), {},
                           avatarUrlFromPortal(authorPictures.value(key))});
        }
        return people;
    };
    QHash<QString, QVector<MessageReaction>> reactions;
    for (const auto &value : data.value(QStringLiteral("reactions")).toArray()) {
        const auto row = value.toObject();
        const auto id = positiveId(field(row, {"messageId"}));
        if (id <= 0 || reactions.size() >= tunables::kPageSizeMessages)
            continue;
        QSet<QString> own;
        for (const auto &item : row.value(QStringLiteral("ownReactions")).toArray()) {
            const auto code = item.toString();
            if (isReactionCode(code))
                own.insert(code);
        }
        QVector<MessageReaction> decoded;
        const auto counters = row.value(QStringLiteral("reactionCounters")).toObject();
        const auto listed = row.value(QStringLiteral("reactionUsers")).toObject();
        for (auto it = counters.constBegin(); it != counters.constEnd() && decoded.size() < maxMessageReactionKinds; ++it) {
            const auto count = it.value().toInt();
            if (count > 0 && isReactionCode(it.key())) {
                decoded.append({it.key(), count, own.remove(it.key())});
                decoded.last().people = reactionPeople(listed.value(it.key()).toArray(), count);
            }
        }
        for (const auto &code : std::as_const(own)) {
            if (decoded.size() >= maxMessageReactionKinds)
                break;
            decoded.append({code, 0, true});
        }
        reactions.insert(QString::number(id), std::move(decoded));
    }
    const auto files = responseFiles(data.value(QStringLiteral("files")));
    const auto filesFor = [this, &files](const QJsonObject &message) {
        QVector<MessageFile> result;
        for (const auto &id : messageFileIds(message)) {
            const auto fileId = cloud_rows::string(id);
            const auto file = files.value(fileId);
            auto entry = decodeChatFile(fileId, file);
            if (entry.name.isEmpty())
                continue;
            result.append(std::move(entry));
            if (result.size() >= maxAttachmentNames)
                break;
        }
        return result;
    };
    const auto *state = m_timeline.findMessageState(dialog);
    QVector<Message> messages;
    for (const auto row : rows) {
        if (messages.size() >= tunables::kPageSizeMessages)
            break;
        const auto message = row.toObject();
        const auto id = field(message, {"id", "ID"});
        if (id.isEmpty())
            continue;
        const auto authorId = authorOf(message);
        const auto timestamp = message.value(QStringLiteral("date"));
        const bool system = authorId == QLatin1String("0");
        const bool outgoing = !system && !m_userId.isEmpty() && m_userId == authorId;
        const auto numericId = positiveId(id);
        const auto explicitUnread = message.value(QStringLiteral("unread"));
        const bool readByCursor = state && numericId > 0
            && (numericId <= state->confirmedReadThrough || state->exactlyRead.contains(numericId)
                || (numericId <= state->lastReadId
                    && !(explicitUnread.toBool() && state->historyUnread.contains(numericId))));
        const bool unread = !dialog.isEmpty() && !outgoing && !readByCursor && (explicitUnread.isBool()
            ? explicitUnread.toBool()
            : state && !m_userId.isEmpty() && positiveId(authorId) > 0
                && state->lastReadId >= 0 && numericId > state->lastReadId && state->unreadCounter != 0);
        Message entry;
        entry.id = id;
        entry.author = authorLabel(authorId);
        entry.text = field(message, {"text", "TEXT"});
        entry.createdAt = date(timestamp.isUndefined() ? message.value(QStringLiteral("DATE_CREATE")) : timestamp);
        entry.outgoing = outgoing;
        entry.seenByOthers = outgoing && (message.value(QStringLiteral("viewedByOthers")).toBool()
            || (state && state->seenByOthers.contains(numericId)));
        if (numericId == lastViewedMessage && lastViewers > 0) {
            // The read receipt under the last message of the feed: the count of the portal
            // and the first viewer (a group chat names it, a personal chat does not).
            entry.viewers.count = lastViewers;
            const auto nameKey = dialog + QLatin1Char(':') + QString::number(numericId);
            entry.viewers.firstName = firstViewerName.isEmpty() ? m_messageViewerNames.value(nameKey)
                                                                : firstViewerName;
            entry.viewers.named = group > 0;
        }
        if (canRequestViewers && numericId > 0 && sameChat(message)) {
            const auto key = viewerDialog + QLatin1Char(':') + QString::number(numericId);
            if (deletedMessage(message)) {
                m_messageViewerCounts.remove(key);
            } else if (lastViewedMessage == numericId) {
                // The last message of the chat keeps the count of the portal, whoever wrote it:
                // the line under it and the list of the viewers belong to that message.
                m_messageViewerCounts.insert(key, new qint64(lastViewerCount));
            } else if (outgoing && !m_messageViewerCounts.contains(key)) {
                m_messageViewerCounts.insert(key, new qint64(-1));
            }
        }
        entry.system = system;
        entry.reactions = reactions.value(QString::number(numericId));
        entry.files = filesFor(message);
        if (!deletedMessage(message)) {
            const auto sticker = cloud_rows::decodeRichContent(entry, message, messageParams(message),
                                                              data.value(QStringLiteral("stickers")).toArray(),
                                                              m_session.origin);
            if (!sticker.isEmpty()) {
                entry.stickerUrl = messageImageUrlFromPortal(sticker, {}, false);
                if (!entry.stickerUrl.isEmpty()) {
                    MessageFile image;
                    image.isImage = true;
                    image.isSticker = true;
                    image.name = QStringLiteral("Стикер");
                    image.previewUrl = entry.stickerUrl;
                    entry.files.append(std::move(image));
                    entry.unsupportedContent = false;
                }
            }
            if (numericId > 0 && !dialog.isEmpty() && sameChat(message)) {
                entry.browserUrl = OriginGuard(m_session.origin).resolve(QStringLiteral("/online/"));
                QUrlQuery query;
                query.addQueryItem(QStringLiteral("IM_DIALOG"), dialog);
                query.addQueryItem(QStringLiteral("IM_MESSAGE"), id);
                entry.browserUrl.setQuery(query);
            }
        }
        for (const auto &file : entry.files)
            entry.attachments.append(file.name);
        entry.unread = unread;
        entry.authorAvatarUrl = avatarUrlFromPortal(authorPictures.value(authorId));
        const auto originalAuthor = field(message.value(QStringLiteral("forward")).toObject(), {"userId"});
        entry.forwarded = forwardedMessage(message);
        if (entry.forwarded)
            entry.forwardedAuthor = authors.value(originalAuthor);
        entry.replyId = replyMessageId(message);
        if (!entry.replyId.isEmpty()) {
            const auto reply = replySources.value(entry.replyId);
            if (!reply.isEmpty() && deletedMessage(reply)) {
                m_timeline.forgetReplyPreview(dialog, entry.replyId);
            } else if (!reply.isEmpty()) {
                entry.replyAuthor = authorLabel(authorOf(reply)).left(512);
                entry.replyText = field(reply, {"text", "TEXT"}).left(2000);
                entry.replyFiles = filesFor(reply);
                if (!dialog.isEmpty()) {
                    m_timeline.rememberReplyPreview(dialog, entry.replyId,
                        {entry.replyAuthor, entry.replyText, entry.replyFiles});
                }
            } else if (!dialog.isEmpty()) {
                if (const auto *cached = m_timeline.replyPreview(dialog, entry.replyId)) {
                    entry.replyAuthor = cached->author;
                    entry.replyText = cached->text;
                    entry.replyFiles = cached->files;
                }
            }
        }
        if (!dialog.isEmpty() && numericId > 0 && sameChat(message)) {
            const auto messageId = QString::number(numericId);
            if (deletedMessage(message))
                m_timeline.forgetReplyPreview(dialog, messageId);
            else
                m_timeline.rememberReplyPreview(dialog, messageId,
                    {entry.author.left(512), entry.text.left(2000), entry.files});
        }
        if (!deletedMessage(message) && !entry.system && !entry.forwarded && entry.replyId.isEmpty()
            && entry.text.trimmed().isEmpty() && entry.files.isEmpty() && !entry.poll)
            entry.unsupportedContent = true;
        messages.append(std::move(entry));
    }
    if (sortChronologically) {
        std::stable_sort(messages.begin(), messages.end(), [](const Message &left, const Message &right) {
            if (left.createdAt != right.createdAt)
                return left.createdAt < right.createdAt;
            return left.id.toLongLong() < right.id.toLongLong();
        });
    }
    return messages;
}

void CloudBackend::requestMessageContext(const QString &dialogId, const QString &messageId)
{
    const auto operation = operationKey(OperationKind::MessageContext, dialogId, messageId);
    const auto expectedMessage = portalTaskIdentifier(messageId);
    if (expectedMessage.isEmpty()) {
        emit failed(operation, QStringLiteral("Некорректный идентификатор сообщения"));
        return;
    }
    resolveDialog(dialogId, false, operation, operation,
                  [this, dialogId, messageId, expectedMessage, operation](const QString &canonicalDialog, qint64 chatId) {
        // The browser uses this batch for context and marks the message read in a separate command.
        // Loading a context here only needs the read-only command in that batch.
        const auto method = QStringLiteral("im.v2.Chat.Message.getContext?id=%1&range=25").arg(expectedMessage);
        m_portalHttp.restBatch({{QStringLiteral("context"), method}}, operation,
                   [this, dialogId, messageId, canonicalDialog, expectedMessage, chatId, operation](QJsonValue batch) {
            const auto result = batch.toObject().value(QStringLiteral("result")).toObject();
            const auto context = result.value(QStringLiteral("context")).toObject();
            const auto rows = context.value(QStringLiteral("messages"));
            if (!rows.isArray())
                return failShape(operation);
            const auto expectedChat = QString::number(chatId);
            const auto rootChatId = context.value(QStringLiteral("chatId"));
            const auto contextChatId = context.value(QStringLiteral("chat")).toObject().value(QStringLiteral("id"));
            if ((!rootChatId.isUndefined() && portalTaskIdentifier(cloud_rows::string(rootChatId)) != expectedChat)
                || (!contextChatId.isUndefined() && portalTaskIdentifier(cloud_rows::string(contextChatId)) != expectedChat))
                return failShape(operation);
            bool found = false;
            for (const auto value : rows.toArray()) {
                const auto row = value.toObject();
                const auto camelChat = row.value(QStringLiteral("chatId"));
                const auto snakeChat = row.value(QStringLiteral("chat_id"));
                if ((camelChat.isUndefined() && snakeChat.isUndefined())
                    || (!camelChat.isUndefined() && portalTaskIdentifier(cloud_rows::string(camelChat)) != expectedChat)
                    || (!snakeChat.isUndefined() && portalTaskIdentifier(cloud_rows::string(snakeChat)) != expectedChat)) {
                    emit failed(operation, QStringLiteral("Полученное сообщение относится к другому чату"));
                    return;
                }
                if (portalTaskIdentifier(cloud_rows::string(row.value(QStringLiteral("id")))) == expectedMessage)
                    found = true;
            }
            if (!found) {
                emit failed(operation, QStringLiteral("Сообщение отсутствует в истории чата"));
                return;
            }
            const auto messages = decodeMessages(context, true, canonicalDialog);
            if (std::none_of(messages.cbegin(), messages.cend(), [&](const auto &message) { return message.id == expectedMessage; }))
                return failShape(operation);
            emit messageContextLoaded(dialogId, messageId, messages);
        });
    });
}

} // namespace bx
