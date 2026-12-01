#pragma once

#include "core/models.h"

#include <algorithm>

namespace bx {

inline bool isTaskChat(const Chat &chat)
{
    return chat.taskChat || !chat.taskId.isEmpty();
}

inline int visibleUnreadCount(int unread, bool marked)
{
    return std::max(unread, static_cast<int>(marked));
}

inline bool isChatVisible(bool dismissed, bool showDismissed)
{
    return !dismissed || showDismissed;
}

inline bool countsAsUnreadDialog(int visibleUnread, bool dismissed = false, bool showDismissed = false)
{
    return visibleUnread > 0 && isChatVisible(dismissed, showDismissed);
}

} // namespace bx
