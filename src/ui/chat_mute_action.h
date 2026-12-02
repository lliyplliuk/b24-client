#pragma once

#include <functional>

class QAction;
class QMenu;
class QObject;

namespace bx::ui {

// The one chat action "the notifications of the chat": the same item in the menu of a row of the
// chat list and in the menu of the open chat. The item names the state to switch to:
// "Выключить уведомления" for a chat with the notifications on, "Включить уведомления" for a muted one.
QAction *addChatMuteAction(QMenu *menu, QObject *parent, bool muted, std::function<bool()> canChange,
                           std::function<void(bool)> toggle);

} // namespace bx::ui
