#pragma once

#include "core/json_text.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

namespace bx {

// The portal's mute list of a chat: the ids of the users whose notifications are off.
// It arrives as an array of ids or as a map "user id -> flag".
inline bool mutedListContains(const QJsonValue &list, const QString &user)
{
    if (user.isEmpty())
        return false;
    if (list.isArray()) {
        const auto entries = list.toArray();
        for (const auto &entry : entries) {
            if (jsonText(entry) == user)
                return true;
        }
        return false;
    }
    return list.toObject().value(user).toBool();
}

// The one rule of a muted chat: "the notifications of this chat are off for me".
// The portal keeps the mute list of the chat and, for chats muted for everybody, a plain flag.
inline bool chatMutedForUser(bool muted, const QJsonValue &muteList, const QString &user)
{
    return muted || mutedListContains(muteList, user);
}

} // namespace bx
