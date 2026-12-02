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

// A muted chat keeps its unread badge in the list, but the common counters of the portal
// (the dock and the sum of the rail) do not count it: the notifications of the chat are off.
inline bool countsAsUnreadDialog(int visibleUnread, bool dismissed = false, bool showDismissed = false,
                                 bool muted = false)
{
    return visibleUnread > 0 && !muted && isChatVisible(dismissed, showDismissed);
}

// How many messages a chat adds to the sum of the rail: a muted chat adds nothing.
// The one rule of the muted chat, in the one place.
inline int railMessageCount(int visibleUnread, bool muted)
{
    return muted ? 0 : visibleUnread;
}

} // namespace bx
