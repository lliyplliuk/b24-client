#include "ui/calendar/calendar_grid_items.h"

#include "ui/theme.h"

namespace bx::ui {

namespace {

QString myAnswer(const CalendarEvent &event)
{
    if (!event.isMeeting)
        return {};
    switch (event.myStatus) {
    case AttendeeStatus::Pending: return QStringLiteral("приглашение без ответа");
    case AttendeeStatus::Accepted: return QStringLiteral("вы участвуете");
    case AttendeeStatus::Declined: return QStringLiteral("вы отказались");
    case AttendeeStatus::Host: return QStringLiteral("вы организатор");
    case AttendeeStatus::Unknown: return {};
    }
    return {};
}

} // namespace

QVector<TimeGridItem> calendarGridItems(const QVector<CalendarEvent> &events,
                                        const QVector<bx::CalendarSection> &calendars)
{
    QVector<TimeGridItem> items;
    items.reserve(events.size());
    for (const auto &event : events) {
        const bx::CalendarSection *calendar = nullptr;
        for (const auto &candidate : calendars)
            if (candidate.id == event.sectionId)
                calendar = &candidate;
        if (calendar && !calendar->visible)
            continue;
        TimeGridItem item;
        item.key = event.instanceKey();
        item.title = event.name;
        item.detail = event.location;
        item.allDay = event.allDay;
        item.start = event.start;
        item.end = event.end;
        if (event.allDay) {
            item.firstDay = event.start.date();
            item.lastDay = event.lastDay();
        }
        QColor color(event.color);
        if (!color.isValid() && calendar)
            color = QColor(calendar->color);
        item.color = color.isValid() ? color : theme::palette().accent;
        item.tentative = event.isInvitation();
        item.movable = event.canEdit; // only what the user may change is dragged
        QStringList description;
        if (calendar)
            description << QStringLiteral("календарь «%1»").arg(calendar->name);
        if (const auto answer = myAnswer(event); !answer.isEmpty())
            description << answer;
        item.description = description.join(QStringLiteral(", "));
        items.append(item);
    }
    return items;
}

} // namespace bx::ui
