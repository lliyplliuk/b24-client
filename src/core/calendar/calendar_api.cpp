#include "core/calendar/calendar_api.h"

#include <QTimer>

namespace bx {

CalendarApi::CalendarApi(QObject *parent) : DomainApi(parent) {}

CalendarApi::~CalendarApi() = default;

QString CalendarApi::nextRequestId()
{
    return QStringLiteral("calendar-%1").arg(++m_lastRequest);
}

QString CalendarApi::failLater(CalendarAction action, const QString &detail)
{
    const auto request = nextRequestId();
    QTimer::singleShot(0, this, [this, request, action, detail] { emit actionFailed(request, action, detail); });
    return request;
}

QString CalendarApi::failReadLater(const QString &detail)
{
    const auto request = nextRequestId();
    QTimer::singleShot(0, this, [this, request, detail] { emit loadFailed(request, detail); });
    return request;
}

void CalendarApi::requestInvitationCount() {}

QString CalendarApi::requestBusy(const CalendarBusyQuery &)
{
    return failReadLater(QStringLiteral("Занятость участников не поддерживается"));
}

QString CalendarApi::prepareChatMeeting(const QString &)
{
    return failReadLater(QStringLiteral("Встреча из чата не поддерживается"));
}

void CalendarApi::invitationAnsweredElsewhere()
{
    requestInvitationCount();
    emit eventsChanged();
}

QString CalendarApi::createCalendar(const QString &, const QString &)
{
    return failLater(CalendarAction::CreateCalendar, QStringLiteral("Создание календарей не поддерживается"));
}

QString CalendarApi::updateCalendar(const QString &, const QString &, const QString &)
{
    return failLater(CalendarAction::UpdateCalendar, QStringLiteral("Изменение календарей не поддерживается"));
}

QString CalendarApi::deleteCalendar(const QString &)
{
    return failLater(CalendarAction::DeleteCalendar, QStringLiteral("Удаление календарей не поддерживается"));
}

} // namespace bx
