#include "core/calendar/calendar_refusal.h"

namespace bx {

namespace {

QString withDetail(const QString &reason, const QString &portalMessage)
{
    const auto detail = portalMessage.trimmed();
    if (detail.isEmpty() || detail == reason)
        return reason;
    return reason + QStringLiteral(": ") + detail;
}

} // namespace

QString calendarRefusalText(const QString &code, const QString &portalMessage)
{
    using namespace calendar_refusal;
    const auto key = code.trimmed().toLatin1();
    // The user-busy message names the attendee: it is the useful part, kept after the reason.
    if (key == kUserBusy)
        return withDetail(QStringLiteral("Участник занят в это время"), portalMessage);
    if (key == kLocationBusy)
        return QStringLiteral("Переговорная занята в это время");
    if (key == kLocationBusyRecurrence)
        return QStringLiteral("Переговорная занята в одно из повторений события");
    if (key == kMaxAttendeesReached)
        return QStringLiteral("Слишком много участников для одного события");
    if (key == kAccessDenied)
        return QStringLiteral("Нет прав на изменение события");
    const auto message = portalMessage.trimmed();
    if (!message.isEmpty())
        return message;
    return QStringLiteral("Не удалось сохранить событие");
}

} // namespace bx
