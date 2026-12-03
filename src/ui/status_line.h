#pragma once

#include <QString>

class QLabel;

namespace bx::ui {

// A message of a status line: plain text, the loading ring and the sign of a one-time result.
struct StatusMessage {
    QString text;
    bool loading = false;
    bool notice = false;
};

// The one place where a status line is written.
//
// A status line shows plain text: no HTML, no tooltip markup. Errors and states of a process
// («Загружаем…», the loading ring) hang until they are replaced, because they are true while
// they are on the screen.
void setStatusLabel(QLabel *label, const QString &text, bool loading = false);
// A one-time result («Файл сохранён: …»): plain text that hides itself after
// tunables::kStatusNoticeAutoHideMs. A newer message cancels the timer of the previous one,
// and only the message the timer was started for is hidden.
void setStatusNotice(QLabel *label, const QString &text);
// Writes the message as it is: a result hides itself, a state of a process stays.
void applyStatus(QLabel *label, const StatusMessage &status);
// Clears a status only while it still shows this text, so a newer status survives.
void clearStatusLabel(QLabel *label, const QString &text);

// The interval a result message is hidden after. The value of the owner is the default; the
// tests lower it, so that they do not wait for the real five seconds.
int statusNoticeAutoHideMs();
void setStatusNoticeAutoHideMs(int milliseconds);

} // namespace bx::ui
