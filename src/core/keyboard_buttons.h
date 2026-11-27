#pragma once

#include <QJsonValue>
#include <QString>
#include <QVector>

namespace bx {

// One button of a portal "keyboard": the raw notification buttons
// ([{TITLE, VALUE, TYPE}]) and the bot-keyboard JSON ([{TEXT, COMMAND, COMMAND_PARAMS, BG_COLOR}])
// decode to this same shape. Shared by notification buttons and chat bot keyboards.
// The shape is neutral: command-specific rules (e.g. notifyConfirm values) live with the caller.
struct KeyboardButton {
    QString title;
    QString value;         // answer value, e.g. "Y" / "N" for notification confirm
    QString type;          // accept / cancel / ...
    QString command;
    QString commandParams;
    QString background;    // CSS colour as sent by the portal, may be empty
    QString foreground;
    bool disabled = false;
    bool newRow = false;   // the button starts a new row of the keyboard
};

using KeyboardButtons = QVector<KeyboardButton>;

// Accepts an array (flat or rows of arrays), an object wrapping it (BUTTONS / buttons),
// or a JSON string of either. Keys are matched case-insensitively. Row breaks (NEWLINE items,
// rows of arrays) set newRow on the next button; items without a title are skipped. Anything else yields an empty list.
KeyboardButtons decodeKeyboardButtons(const QJsonValue &json);

} // namespace bx
