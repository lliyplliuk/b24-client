#include "ui/chat_mute_action.h"

#include <QAction>
#include <QMenu>
#include <QObject>

namespace bx::ui {

QAction *addChatMuteAction(QMenu *menu, QObject *parent, bool muted, std::function<bool()> canChange,
                           std::function<void(bool)> toggle)
{
    auto *action = menu->addAction(muted ? QStringLiteral("Включить уведомления")
                                         : QStringLiteral("Выключить уведомления"));
    action->setEnabled(canChange());
    QObject::connect(action, &QAction::triggered, parent,
                     [canChange = std::move(canChange), toggle = std::move(toggle), muted] {
        if (canChange())
            toggle(!muted);
    });
    return action;
}

} // namespace bx::ui
