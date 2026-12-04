#pragma once

#include "core/chat_categories.h"
#include "core/models.h"

namespace bx {

// The prefix of the preview of the last message of a chat. The rule lives here, in one place:
// a group chat (and the chat of a task, of a project, an open line - everything that is not a
// personal 1:1 chat) names the author of the last message, a personal chat names nobody,
// a system message and an unknown author name nobody too.
inline QString chatPreviewPrefix(const Chat &chat)
{
    if (isPersonalChat(chat))
        return {};
    if (chat.lastMessageAuthorOwn)
        return QStringLiteral("Вы: ");
    if (chat.lastMessageAuthorId <= 0)
        return {}; // a system message
    const auto name = chat.lastMessageAuthor.trimmed();
    if (name.isEmpty())
        return {}; // the author is unknown
    return name + QStringLiteral(": ");
}

} // namespace bx
