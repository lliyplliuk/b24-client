#include "core/calendar/demo_calendar.h"

#include "core/calendar/calendar_refusal.h"

#include <QRegularExpression>
#include <QSet>
#include <QTimeZone>
#include <QTimer>

#include <algorithm>
#include <utility>

namespace bx {

namespace {

// Weeks of a demo series around the current one: last week and three ahead.
constexpr int kFirstSeriesWeek = -1;
constexpr int kLastSeriesWeek = 3;

CalendarAttendee attendee(const Person &person, AttendeeStatus status)
{
    return {person.id, person.name, status};
}

bool isHexColor(const QString &color)
{
    static const QRegularExpression pattern(QStringLiteral("^#[0-9a-fA-F]{6}$"));
    return pattern.match(color).hasMatch();
}

void setMyStatus(CalendarEvent &event, const QString &me, AttendeeStatus status)
{
    event.myStatus = status;
    for (auto &person : event.attendees)
        if (person.userId == me)
            person.status = status;
}

} // namespace

DemoCalendar::DemoCalendar(const QDate &today, const QVector<Person> &people, QObject *parent)
    : CalendarApi(parent), m_me(people.value(0).id)
{
    seed(today, people);
}

void DemoCalendar::seed(const QDate &today, const QVector<Person> &people)
{
    const Person me = people.value(0, {QStringLiteral("1"), QStringLiteral("Вы"), {}, {}});
    const Person colleague = people.value(1, me);
    const Person lead = people.value(2, colleague);
    m_me = me.id;
    m_people = people;

    const QString company = QStringLiteral("0");
    m_calendars = {
        {QStringLiteral("s-my"), QStringLiteral("Мой календарь"), QStringLiteral("#9dcf00"), QStringLiteral("user"),
         me.id, CalendarOwnership::Own, true, true},
        {QStringLiteral("s-work"), QStringLiteral("Рабочие встречи"), QStringLiteral("#2fc6f6"), QStringLiteral("user"),
         me.id, CalendarOwnership::Own, true, true},
        {QStringLiteral("s-colleague"), colleague.name, QStringLiteral("#f7a700"), QStringLiteral("user"), colleague.id,
         CalendarOwnership::Foreign, true, false},
        {QStringLiteral("s-company"), QStringLiteral("Календарь компании"), QStringLiteral("#a861ab"),
         QStringLiteral("company_calendar"), company, CalendarOwnership::Shared, true, false},
        {QStringLiteral("s-room-baikal"), QStringLiteral("Переговорная «Байкал»"), QStringLiteral("#ff5752"),
         QStringLiteral("location"), company, CalendarOwnership::Room, true, false},
    };

    const QDate monday = today.addDays(1 - today.dayOfWeek());
    const QString zone = QString::fromUtf8(QTimeZone::systemTimeZoneId());
    auto timed = [&](const QString &section, const QString &name, int day, QTime from, int minutes) {
        CalendarEvent event;
        event.id = nextEventId();
        event.sectionId = section;
        event.name = name;
        event.start = QDateTime(monday.addDays(day), from);
        event.end = event.start.addSecs(60 * minutes);
        event.timeZone = zone;
        event.endTimeZone = zone;
        event.organizerId = me.id;
        event.canEdit = true;
        return event;
    };
    auto allDay = [&](const QString &section, const QString &name, int firstDay, int lastDay) {
        auto event = timed(section, name, firstDay, QTime(0, 0), 0);
        event.allDay = true;
        event.end = QDateTime(monday.addDays(lastDay), QTime(0, 0));
        return event;
    };
    // Occurrences of a weekly series, as the portal returns them: one row per occurrence, same ID.
    auto weekly = [&](CalendarEvent event, const QVector<Qt::DayOfWeek> &days) {
        event.recurrence.frequency = RecurrenceFrequency::Weekly;
        for (auto day : days)
            event.recurrence.byDay.append({day, 0});
        const qint64 length = event.start.secsTo(event.end);
        const QTime from = event.start.time();
        for (int week = kFirstSeriesWeek; week <= kLastSeriesWeek; ++week) {
            for (auto day : days) {
                auto occurrence = event;
                occurrence.start = QDateTime(monday.addDays(7 * week + day - 1), from);
                occurrence.end = occurrence.start.addSecs(length);
                m_events.append(occurrence);
            }
        }
    };
    auto meeting = [&](CalendarEvent event, const Person &host, const QVector<CalendarAttendee> &others) {
        event.isMeeting = true;
        event.organizerId = host.id;
        event.attendees = {attendee(host, AttendeeStatus::Host)};
        event.attendees += others;
        for (const auto &person : event.attendees)
            event.attendeeCodes.append(QStringLiteral("U") + person.userId);
        const auto mine = std::find_if(event.attendees.begin(), event.attendees.end(),
                                       [&](const CalendarAttendee &a) { return a.userId == m_me; });
        event.myStatus = mine == event.attendees.end() ? AttendeeStatus::Unknown : mine->status;
        if (host.id != m_me) {
            // An invitation is the attendee's own copy of the organizer's event.
            event.parentId = event.id;
            event.id = nextEventId();
            event.canEdit = false;
        }
        return event;
    };

    auto standup = meeting(timed(QStringLiteral("s-work"), QStringLiteral("Планёрка"), 0, QTime(10, 0), 15), me,
                           {attendee(colleague, AttendeeStatus::Accepted), attendee(lead, AttendeeStatus::Accepted)});
    standup.reminders = {{CalendarReminder::Kind::Minutes, 5, {}, {}}};
    weekly(standup, {Qt::Monday, Qt::Wednesday, Qt::Friday});

    auto sync = meeting(timed(QStringLiteral("s-work"), QStringLiteral("Синхронизация с поддержкой"), 1,
                              QTime(12, 0), 30),
                        colleague, {attendee(me, AttendeeStatus::Pending), attendee(lead, AttendeeStatus::Accepted)});
    sync.location = QStringLiteral("Переговорная «Байкал»");
    sync.locationId = roomLocationId(QStringLiteral("s-room-baikal"));
    sync.meeting.allowInvite = true;
    sync.videoCallUrl = QUrl(QStringLiteral("https://demo.bitrix24.example/video/sync"));
    weekly(sync, {Qt::Tuesday, Qt::Thursday});

    auto demo = meeting(timed(QStringLiteral("s-work"), QStringLiteral("Демо клиенту"), 2, QTime(14, 0), 90), me,
                        {attendee(colleague, AttendeeStatus::Accepted), attendee(lead, AttendeeStatus::Declined)});
    demo.location = QStringLiteral("Переговорная «Енисей»");
    demo.description = QStringLiteral("[b]Повестка[/b]\n[list]\n[*]новый отчёт\n[*]сроки внедрения\n[/list]");
    demo.importance = EventImportance::High;
    demo.chatId = QStringLiteral("chat-demo");
    demo.reminders = {{CalendarReminder::Kind::Minutes, 15, {}, {}},
                      {CalendarReminder::Kind::DayBefore, 0, QTime(18, 0), {}}};
    m_events.append(demo);

    m_events.append(timed(QStringLiteral("s-my"), QStringLiteral("Обед с командой"), 2, QTime(15, 0), 60));

    auto interview = meeting(timed(QStringLiteral("s-work"), QStringLiteral("Интервью кандидата"), 0,
                                   QTime(16, 0), 60),
                             lead, {attendee(me, AttendeeStatus::Pending)});
    interview.attachments = {{QStringLiteral("f-1"), QStringLiteral("Резюме.pdf"),
                              QUrl(QStringLiteral("https://demo.bitrix24.example/disk/resume.pdf"))}};
    m_events.append(interview);

    auto contractor = timed(QStringLiteral("s-colleague"), QStringLiteral("Звонок с подрядчиком"), 0,
                            QTime(11, 0), 60);
    contractor.organizerId = colleague.id;
    contractor.isPrivate = true;
    contractor.accessibility = EventAccessibility::Absent;
    contractor.canEdit = false;
    m_events.append(contractor);

    m_events.append(allDay(QStringLiteral("s-my"), QStringLiteral("Командировка в Казань"), 3, 4));
    auto holiday = allDay(QStringLiteral("s-company"), QStringLiteral("День рождения компании"), 4, 4);
    holiday.canEdit = false;
    holiday.accessibility = EventAccessibility::Free;
    m_events.append(holiday);
}

QString DemoCalendar::requestCalendars()
{
    const auto request = nextRequestId();
    QTimer::singleShot(0, this, [this, request, calendars = m_calendars] { emit calendarsLoaded(request, calendars); });
    return request;
}

QString DemoCalendar::requestEvents(const CalendarRange &range)
{
    const auto request = nextRequestId();
    if (!range.isValid()) {
        QTimer::singleShot(0, this, [this, request] { emit loadFailed(request, QStringLiteral("Неверный диапазон дат")); });
        return request;
    }
    QVector<CalendarEvent> events;
    std::copy_if(m_events.begin(), m_events.end(), std::back_inserter(events),
                 [&](const CalendarEvent &event) { return range.overlaps(event); });
    std::stable_sort(events.begin(), events.end(),
                     [](const CalendarEvent &a, const CalendarEvent &b) { return a.start < b.start; });
    QTimer::singleShot(0, this, [this, request, range, events] { emit eventsLoaded(request, range, events); });
    return request;
}

QString DemoCalendar::respondToInvitation(const CalendarEvent &event, AttendeeStatus reply, RecurrenceScope scope)
{
    return finish(CalendarAction::RespondToInvitation, [&]() -> QString {
        if (reply != AttendeeStatus::Accepted && reply != AttendeeStatus::Declined && reply != AttendeeStatus::Pending)
            return QStringLiteral("Можно только принять, отклонить или ответить «возможно»");
        const auto found = reach(event, scope);
        if (found.isEmpty())
            return QStringLiteral("Событие не найдено");
        for (int index : found) {
            auto &occurrence = m_events[index];
            const bool invited = std::any_of(occurrence.attendees.begin(), occurrence.attendees.end(),
                                             [&](const CalendarAttendee &a) { return a.userId == m_me; });
            if (!occurrence.isMeeting || !invited)
                return QStringLiteral("Вы не приглашены на это событие");
        }
        for (int index : found)
            setMyStatus(m_events[index], m_me, reply);
        return {};
    });
}

QString DemoCalendar::createEvent(const CalendarEvent &draft)
{
    return finish(CalendarAction::Create, [&]() -> QString {
        const auto section = std::find_if(m_calendars.begin(), m_calendars.end(),
                                          [&](const CalendarSection &s) { return s.id == draft.sectionId; });
        if (section == m_calendars.end() || !section->canEdit)
            return QStringLiteral("Выберите свой календарь");
        if (!draft.start.isValid() || !draft.end.isValid() || draft.end < draft.start)
            return QStringLiteral("Неверное время события");
        if (roomBusy(draft, {}))
            return calendarRefusalText(QString::fromLatin1(calendar_refusal::kLocationBusy));
        // Every field of the draft is kept as it came (zones, reminders, room, meeting options…).
        auto event = draft;
        event.id = nextEventId();
        event.parentId.clear();
        event.organizerId = m_me;
        event.canEdit = true;
        event.isMeeting = !event.attendees.isEmpty();
        if (event.isMeeting)
            setMyStatus(event, m_me, AttendeeStatus::Host);
        m_events.append(event);
        return {};
    });
}

QString DemoCalendar::updateEvent(const CalendarEvent &occurrence, const CalendarEvent &changed, RecurrenceScope scope)
{
    return finish(CalendarAction::Update, [&] { return applyUpdate(occurrence, changed, scope); });
}

QString DemoCalendar::applyUpdate(const CalendarEvent &occurrence, const CalendarEvent &changed, RecurrenceScope scope)
{
    const auto found = reach(occurrence, scope);
    if (found.isEmpty())
        return QStringLiteral("Событие не найдено");
    if (!m_events[found.first()].canEdit)
        return QStringLiteral("Нет прав на изменение события");
    if (!changed.start.isValid() || !changed.end.isValid() || changed.end < changed.start)
        return QStringLiteral("Неверное время события");
    const bool recurring = m_events[found.first()].recurrence.isRecurring();
    // As on the portal, a change of the whole series puts the days changed on their own (exceptions)
    // back into the series: they move from their original place, and lose their own time.
    const bool reset = recurring && scope == RecurrenceScope::All;
    const auto base = [reset](const CalendarEvent &event) {
        return reset && !event.recurrenceId.isEmpty() && event.originalStart.isValid() ? event.originalStart
                                                                                       : event.start;
    };
    const auto editedNow = std::find_if(found.begin(), found.end(), [&](int index) {
        return m_events[index].instanceKey() == occurrence.instanceKey();
    });
    const auto &edited = editedNow != found.end() ? m_events[*editedNow] : occurrence;
    // Every reached occurrence moves by the same amount and gets the new length.
    const qint64 shift = base(edited).secsTo(changed.start);
    const qint64 length = changed.start.secsTo(changed.end);
    QVector<CalendarEvent> results;
    for (int index : found) {
        const auto old = m_events[index];
        auto updated = changed;
        updated.id = old.id;
        updated.parentId = old.parentId;
        updated.excludedDates = old.excludedDates;
        // "Only this" changes one day of a series: it becomes the series' exception (recurrenceId, as the
        // portal's), and the rule stays the series'. The whole series takes the exceptions back.
        if (recurring && scope == RecurrenceScope::This) {
            updated.recurrence = old.recurrence;
            updated.recurrenceId = old.seriesId();
        } else {
            updated.recurrenceId = reset ? QString() : old.recurrenceId;
        }
        // Answers belong to each occurrence; an edit keeps them for people who stay invited.
        updated.myStatus = old.myStatus;
        for (auto &person : updated.attendees) {
            const auto kept = std::find_if(old.attendees.begin(), old.attendees.end(),
                                           [&](const CalendarAttendee &a) { return a.userId == person.userId; });
            person.status = kept != old.attendees.end() ? kept->status : AttendeeStatus::Pending;
        }
        // A moved occurrence of a series remembers where it started in the series.
        updated.originalStart = old.originalStart.isValid() ? old.originalStart
                                : old.recurrence.isRecurring() ? old.start
                                                               : QDateTime();
        updated.start = base(old).addSecs(shift);
        updated.end = updated.start.addSecs(length);
        if (roomBusy(updated, occurrence.seriesId())) {
            return calendarRefusalText(QString::fromLatin1(found.size() > 1 ? calendar_refusal::kLocationBusyRecurrence
                                                                            : calendar_refusal::kLocationBusy));
        }
        results.append(updated);
    }
    // Nothing changes until every reached occurrence fits.
    for (int i = 0; i < found.size(); ++i)
        m_events[found[i]] = results[i];
    return {};
}

bool DemoCalendar::roomBusy(const CalendarEvent &event, const QString &ownSeries) const
{
    if (event.locationId.isEmpty() || event.allDay)
        return false;
    return std::any_of(m_events.begin(), m_events.end(), [&](const CalendarEvent &other) {
        return other.locationId == event.locationId && other.seriesId() != ownSeries && !other.allDay
               && other.start < event.end && event.start < other.end;
    });
}

QString DemoCalendar::deleteEvent(const CalendarEvent &occurrence, RecurrenceScope scope)
{
    return finish(CalendarAction::Delete, [&]() -> QString {
        auto found = reach(occurrence, scope);
        if (found.isEmpty())
            return QStringLiteral("Событие не найдено");
        if (!m_events[found.first()].canEdit)
            return QStringLiteral("Нет прав на удаление события");
        const auto series = occurrence.seriesId();
        const bool recurring = m_events[found.first()].recurrence.isRecurring();
        QVector<QDate> removedDates;
        for (int index : found)
            removedDates.append(m_events[index].start.date());
        for (int index : found)
            m_removed.append(m_events[index].identityKey());
        std::sort(found.begin(), found.end(), std::greater<>());
        for (int index : found)
            m_events.removeAt(index);
        // Removing single occurrences leaves the series and records them in its EXDATE.
        if (recurring && scope == RecurrenceScope::This) {
            for (auto &event : m_events)
                if (event.seriesId() == series)
                    event.excludedDates += removedDates;
        }
        return {};
    });
}

QString DemoCalendar::moveEvent(const CalendarEvent &occurrence, const QDateTime &start, const QDateTime &end,
                                RecurrenceScope scope)
{
    return finish(CalendarAction::Move, [&]() -> QString {
        const auto found = reach(occurrence, RecurrenceScope::This);
        if (found.isEmpty())
            return QStringLiteral("Событие не найдено");
        auto moved = m_events[found.first()];
        moved.start = start;
        moved.end = end;
        return applyUpdate(occurrence, moved, scope);
    });
}

QString DemoCalendar::setCalendarVisible(const QString &calendarId, bool visible)
{
    return finishCalendars(CalendarAction::SetCalendarVisible, [&]() -> QString {
        const auto section = std::find_if(m_calendars.begin(), m_calendars.end(),
                                          [&](const CalendarSection &s) { return s.id == calendarId; });
        if (section == m_calendars.end())
            return QStringLiteral("Календарь не найден");
        section->visible = visible;
        return {};
    });
}

QString DemoCalendar::trackUserCalendars(const QString &userId)
{
    return finishCalendars(CalendarAction::TrackUserCalendars, [&]() -> QString {
        const auto person = std::find_if(m_people.begin(), m_people.end(),
                                         [&](const Person &p) { return p.id == userId; });
        if (person == m_people.end() || userId == m_me)
            return QStringLiteral("Нет календаря этого сотрудника");
        const auto known = std::any_of(m_calendars.begin(), m_calendars.end(), [&](const CalendarSection &s) {
            return s.ownerId == userId && s.ownership == CalendarOwnership::Foreign;
        });
        if (!known)
            m_calendars.append({QStringLiteral("s-user-") + userId, person->name, QStringLiteral("#55d0e0"),
                                QStringLiteral("user"), userId, CalendarOwnership::Foreign, true, false});
        return {};
    });
}

QString DemoCalendar::untrackCalendar(const QString &calendarId)
{
    return finishCalendars(CalendarAction::UntrackCalendar, [&]() -> QString {
        const auto section = std::find_if(m_calendars.begin(), m_calendars.end(),
                                          [&](const CalendarSection &s) { return s.id == calendarId; });
        if (section == m_calendars.end() || section->ownership != CalendarOwnership::Foreign)
            return QStringLiteral("Можно убрать только чужой календарь");
        m_calendars.erase(section);
        m_events.erase(std::remove_if(m_events.begin(), m_events.end(),
                                      [&](const CalendarEvent &e) { return e.sectionId == calendarId; }),
                       m_events.end());
        return {};
    }, true);
}

QString DemoCalendar::createCalendar(const QString &name, const QString &color)
{
    return finishCalendars(CalendarAction::CreateCalendar, [&]() -> QString {
        if (name.trimmed().isEmpty())
            return QStringLiteral("Укажите название календаря");
        if (!isHexColor(color))
            return QStringLiteral("Неверный цвет календаря");
        m_calendars.append({QStringLiteral("s-new-%1").arg(++m_lastCalendarId), name.trimmed(), color,
                            QStringLiteral("user"), m_me, CalendarOwnership::Own, true, true});
        return {};
    });
}

QString DemoCalendar::updateCalendar(const QString &calendarId, const QString &name, const QString &color)
{
    return finishCalendars(CalendarAction::UpdateCalendar, [&]() -> QString {
        const auto section = std::find_if(m_calendars.begin(), m_calendars.end(),
                                          [&](const CalendarSection &s) { return s.id == calendarId; });
        if (section == m_calendars.end() || section->ownership != CalendarOwnership::Own)
            return QStringLiteral("Можно изменить только свой календарь");
        if (name.trimmed().isEmpty())
            return QStringLiteral("Укажите название календаря");
        if (!isHexColor(color))
            return QStringLiteral("Неверный цвет календаря");
        section->name = name.trimmed();
        section->color = color;
        return {};
    });
}

QString DemoCalendar::deleteCalendar(const QString &calendarId)
{
    return finishCalendars(
        CalendarAction::DeleteCalendar,
        [&]() -> QString {
            const auto section = std::find_if(m_calendars.begin(), m_calendars.end(),
                                              [&](const CalendarSection &s) { return s.id == calendarId; });
            if (section == m_calendars.end() || section->ownership != CalendarOwnership::Own)
                return QStringLiteral("Можно удалить только свой календарь");
            m_calendars.erase(section);
            for (const auto &event : std::as_const(m_events))
                if (event.sectionId == calendarId)
                    m_removed.append(event.identityKey());
            m_events.erase(std::remove_if(m_events.begin(), m_events.end(),
                                          [&](const CalendarEvent &e) { return e.sectionId == calendarId; }),
                           m_events.end());
            return {};
        },
        true);
}

QVector<int> DemoCalendar::reach(const CalendarEvent &occurrence, RecurrenceScope scope) const
{
    QVector<int> found;
    for (int i = 0; i < m_events.size(); ++i) {
        const auto &event = m_events[i];
        if (event.seriesId() != occurrence.seriesId())
            continue;
        const bool reached = scope == RecurrenceScope::All
                             || (scope == RecurrenceScope::ThisAndFollowing && event.start >= occurrence.start)
                             || event.instanceKey() == occurrence.instanceKey();
        if (reached)
            found.append(i);
    }
    return found;
}

QString DemoCalendar::finish(CalendarAction action, const std::function<QString()> &apply)
{
    const auto request = nextRequestId();
    const auto error = apply();
    const auto removed = std::exchange(m_removed, {});
    QTimer::singleShot(0, this, [this, request, action, error, removed] {
        if (!error.isEmpty()) {
            emit actionFailed(request, action, error);
            return;
        }
        if (!removed.isEmpty())
            emit eventsRemoved(removed);
        emit eventsChanged();
        publishInvitations();
        emit actionFinished(request, action);
    });
    return request;
}

QString DemoCalendar::finishCalendars(CalendarAction action, const std::function<QString()> &apply, bool withEvents)
{
    const auto request = nextRequestId();
    const auto error = apply();
    const auto removed = std::exchange(m_removed, {});
    QTimer::singleShot(0, this, [this, request, action, error, withEvents, removed] {
        if (!error.isEmpty()) {
            emit actionFailed(request, action, error);
            return;
        }
        if (!removed.isEmpty())
            emit eventsRemoved(removed);
        if (withEvents)
            emit eventsChanged();
        emit calendarsChanged();
        publishInvitations();
        emit actionFinished(request, action);
    });
    return request;
}

int DemoCalendar::countInvitations() const
{
    // The portal counts events, not occurrences: a series is one invitation.
    QSet<QString> series;
    for (const auto &event : m_events)
        if (event.isInvitation())
            series.insert(event.seriesId());
    return int(series.size());
}

void DemoCalendar::publishInvitations()
{
    const int count = countInvitations();
    if (count == m_invitations)
        return;
    m_invitations = count;
    emit invitationCountChanged(count);
}

void DemoCalendar::requestInvitationCount()
{
    QTimer::singleShot(0, this, [this] { publishInvitations(); });
}

void DemoCalendar::simulateIncomingChange(const QString &eventId, const QString &title)
{
    bool changed = false;
    for (auto &event : m_events) {
        if (event.id != eventId)
            continue;
        event.name = title;
        changed = true;
    }
    if (changed)
        emit eventsChanged();
}

void DemoCalendar::simulateIncomingInvitation(const QString &title, const QDateTime &start, const QDateTime &end)
{
    const auto host = std::find_if(m_people.begin(), m_people.end(), [&](const Person &p) { return p.id != m_me; });
    if (host == m_people.end())
        return;
    CalendarEvent event;
    event.id = nextEventId();
    event.parentId = nextEventId();
    event.sectionId = m_calendars.isEmpty() ? QString() : m_calendars.first().id;
    event.name = title;
    event.start = start;
    event.end = end;
    event.isMeeting = true;
    event.organizerId = host->id;
    event.attendees = {attendee(*host, AttendeeStatus::Host), attendee(Person{m_me, {}, {}, {}}, AttendeeStatus::Pending)};
    event.attendeeCodes = {QStringLiteral("U") + host->id, QStringLiteral("U") + m_me};
    event.myStatus = AttendeeStatus::Pending;
    event.canEdit = false;
    m_events.append(event);
    emit eventsChanged();
    publishInvitations();
}

QString DemoCalendar::nextEventId()
{
    return QStringLiteral("e-%1").arg(++m_lastEventId);
}

} // namespace bx
