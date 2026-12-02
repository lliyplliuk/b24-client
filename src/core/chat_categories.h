#pragma once

#include "core/chat_unread.h"
#include "core/models.h"

namespace bx {

// The kinds of chats the lists of the portal separate. The rule lives here: the kind of a chat
// comes from the portal and the same chat must look the same on every surface.
enum class ChatCategory { Chat, TaskChat, ProjectChat, ChannelChat };

// The chat of a task: the portal marks it with its own kind or with the id of the task
// ("tasksTask", "TASKS_TASK").
inline bool isTaskChatKind(const QString &kind)
{
    const auto normalized = kind.toLower();
    return normalized == QLatin1String("taskstask") || normalized == QLatin1String("tasks")
        || normalized == QLatin1String("tasks_task");
}

// The chat of a project: the portal links it to the group of the project ("SONET_GROUP",
// the entity type of a workgroup chat).
inline bool isProjectChatKind(const QString &kind)
{
    auto normalized = kind.toLower();
    normalized.remove(QLatin1Char('_'));
    return normalized == QLatin1String("sonetgroup") || normalized == QLatin1String("project");
}

// The channel of the portal: the type of the chat in the answer of the portal says so. The
// documented types of a channel are "channel", "openChannel" and "generalChannel"; "openchat"
// is the old name of the open chat.
inline bool isChannelChatKind(const QString &kind)
{
    const auto normalized = kind.toLower();
    return normalized == QLatin1String("channel") || normalized == QLatin1String("openchannel")
        || normalized == QLatin1String("generalchannel") || normalized == QLatin1String("openchat");
}

// A personal dialog: the portal keeps the private chats apart from the group ones.
inline bool isPersonalChat(const Chat &chat)
{
    return chat.kind == QLatin1String("im");
}

// The category of the chat: the chat of a task first, then the channel, then the chat of a project.
inline ChatCategory chatCategory(const Chat &chat)
{
    if (isTaskChat(chat) || isTaskChatKind(chat.kind))
        return ChatCategory::TaskChat;
    if (chat.channelChat || isChannelChatKind(chat.kind))
        return ChatCategory::ChannelChat;
    if (chat.projectChat || isProjectChatKind(chat.kind))
        return ChatCategory::ProjectChat;
    return ChatCategory::Chat;
}

} // namespace bx
