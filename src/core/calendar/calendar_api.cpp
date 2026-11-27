#include "core/calendar/calendar_api.h"

namespace bx {

CalendarApi::CalendarApi(QObject *parent) : DomainApi(parent) {}

CalendarApi::~CalendarApi() = default;

QString CalendarApi::nextRequestId()
{
    return QStringLiteral("calendar-%1").arg(++m_lastRequest);
}

} // namespace bx
