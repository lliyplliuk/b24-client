#pragma once

#include <QString>
#include <QStringList>

#include <functional>

class QInputDialog;
class QMessageBox;
class QObject;
class QWidget;

namespace bx {
class Backend;
}

namespace bx::ui {

// Words of a prompt: window title, the question or field caption, the accept button (names the action).
struct PromptText {
    QString title;
    QString label;
    QString accept;
    QString objectName;
};

// Blocking startup question, before the sign-in or workspace event loop starts.
bool confirmSecondInstance();

// Prompts and confirmations that never run their own event loop: window-modal open(), deleted on close.
// Safe from a menu action: menus here delete themselves once hidden, and a nested loop (getText, exec)
// let that deletion run while QMenu was still on the stack (crash on return).
// The dialog closes unanswered when the backend switches accounts (backend may be null). `accepted` runs
// in `receiver`'s context, so it is dropped when the receiver is gone; it gets the trimmed, non-empty text.
// The suggested text is shown unselected: a value to confirm, not to overwrite by the first key.
QInputDialog *openTextPrompt(QWidget *parent, const PromptText &text, const QString &initial, Backend *backend,
                             QObject *receiver, std::function<void(const QString &)> accepted);
// The same with an editable list of suggestions; the first one is filled in.
QInputDialog *openItemPrompt(QWidget *parent, const PromptText &text, const QStringList &items, Backend *backend,
                             QObject *receiver, std::function<void(const QString &)> accepted);
// A warning with the accept button and «Отмена» (the default and the Escape answer).
QMessageBox *openConfirmation(QWidget *parent, const PromptText &text, Backend *backend, QObject *receiver,
                              std::function<void()> accepted);

} // namespace bx::ui
