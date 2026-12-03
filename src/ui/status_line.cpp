#include "ui/status_line.h"

#include "core/tunables.h"
#include "ui/loading_indicator.h"

#include <QLabel>
#include <QPointer>
#include <QTimer>

namespace bx::ui {
namespace {

// The number of the message in the status line. Every new message raises it, so a timer of an
// older message sees that its text is not the current one and hides nothing.
constexpr const char *kStatusGeneration = "bxStatusGeneration";

int statusNoticeAutoHide = tunables::kStatusNoticeAutoHideMs;

int raiseGeneration(QLabel *label)
{
    const auto generation = label->property(kStatusGeneration).toInt() + 1;
    label->setProperty(kStatusGeneration, generation);
    return generation;
}

} // namespace

void setStatusLabel(QLabel *label, const QString &text, bool loading)
{
    // A new message cancels the timer of the previous one.
    raiseGeneration(label);
    label->setText(text);
    setLoadingIndicator(label, loading && !text.isEmpty());
    label->setVisible(!text.isEmpty());
}

void setStatusNotice(QLabel *label, const QString &text)
{
    setStatusLabel(label, text);
    if (text.isEmpty() || statusNoticeAutoHide <= 0)
        return;
    const auto generation = raiseGeneration(label);
    auto guard = QPointer<QLabel>(label);
    QTimer::singleShot(statusNoticeAutoHide, label, [guard, generation] {
        if (!guard || guard->property(kStatusGeneration).toInt() != generation)
            return;
        setStatusLabel(guard, {});
    });
}

void applyStatus(QLabel *label, const StatusMessage &status)
{
    if (status.notice)
        setStatusNotice(label, status.text);
    else
        setStatusLabel(label, status.text, status.loading);
}

void clearStatusLabel(QLabel *label, const QString &text)
{
    if (!text.isEmpty() && label->text() == text)
        setStatusLabel(label, {});
}

int statusNoticeAutoHideMs()
{
    return statusNoticeAutoHide;
}

void setStatusNoticeAutoHideMs(int milliseconds)
{
    statusNoticeAutoHide = milliseconds;
}

} // namespace bx::ui
