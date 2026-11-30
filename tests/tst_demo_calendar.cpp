#include "core/calendar/demo_calendar.h"
#include "core/calendar/calendar_refusal.h"

#include <QSet>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>

using namespace bx;

namespace {

const QDate kToday(2026, 11, 25); // Wednesday
const CalendarRange kWeek{QDate(2026, 11, 23), QDate(2026, 11, 30)};
const QString kMe = QStringLiteral("1");
const QVector<Person> kPeople{{kMe, QStringLiteral("Вы"), {}, {}},
                              {QStringLiteral("2"), QStringLiteral("Ирина"), {}, {}},
                              {QStringLiteral("3"), QStringLiteral("Олег"), {}, {}}};

QVector<CalendarEvent> load(DemoCalendar &calendar, const CalendarRange &range)
{
    QSignalSpy loaded(&calendar, &CalendarApi::eventsLoaded);
    const auto request = calendar.requestEvents(range);
    if (loaded.isEmpty() && !loaded.wait(1000))
        return {};
    if (loaded.first().value(0).toString() != request || loaded.first().value(1).value<CalendarRange>() != range)
        return {};
    return loaded.first().value(2).value<QVector<CalendarEvent>>();
}

QVector<CalendarSection> calendarsOf(DemoCalendar &calendar)
{
    QSignalSpy loaded(&calendar, &CalendarApi::calendarsLoaded);
    const auto request = calendar.requestCalendars();
    if (!loaded.wait(1000) || loaded.first().value(0).toString() != request)
        return {};
    return loaded.first().value(1).value<QVector<CalendarSection>>();
}

QVector<CalendarEvent> series(const QVector<CalendarEvent> &events, const QString &seriesId)
{
    QVector<CalendarEvent> result;
    std::copy_if(events.begin(), events.end(), std::back_inserter(result),
                 [&](const CalendarEvent &event) { return event.seriesId() == seriesId; });
    return result;
}

// A series with at least two occurrences in the week.
CalendarEvent firstRecurring(const QVector<CalendarEvent> &events)
{
    for (const auto &event : events)
        if (event.recurrence.isRecurring() && series(events, event.seriesId()).size() >= 2)
            return event;
    return {};
}

bool finished(QSignalSpy &spy, const QString &requestId, CalendarAction action)
{
    if (spy.isEmpty() && !spy.wait(1000))
        return false;
    return spy.first().value(0).toString() == requestId && spy.first().value(1).value<CalendarAction>() == action;
}

} // namespace

class DemoCalendarTest final : public QObject {
    Q_OBJECT
private slots:
    void calendarsHaveDistinctColoursAndOwners()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto calendars = calendarsOf(calendar);
        QVERIFY(calendars.size() >= 3);
        QSet<QString> colours;
        QSet<int> owners;
        for (const auto &section : calendars) {
            QVERIFY(!section.id.isEmpty());
            QVERIFY(!section.name.isEmpty());
            colours.insert(section.color);
            owners.insert(int(section.ownership));
        }
        QCOMPARE(colours.size(), calendars.size());
        QVERIFY(owners.contains(int(CalendarOwnership::Own)));
        QVERIFY(owners.contains(int(CalendarOwnership::Foreign)));
        QVERIFY(owners.contains(int(CalendarOwnership::Shared)));
        QVERIFY(owners.contains(int(CalendarOwnership::Room)));
    }

    void weekHasEveryKindOfEvent()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto events = load(calendar, kWeek);
        QVERIFY(events.size() >= 6);

        QSet<QString> keys;
        for (const auto &event : events) {
            QVERIFY(kWeek.overlaps(event));
            QVERIFY(!event.sectionId.isEmpty());
            QVERIFY(event.end >= event.start);
            keys.insert(event.instanceKey());
        }
        QCOMPARE(keys.size(), events.size());
        QVERIFY(std::is_sorted(events.begin(), events.end(),
                               [](const CalendarEvent &a, const CalendarEvent &b) { return a.start < b.start; }));

        QVERIFY(std::any_of(events.begin(), events.end(), [](const CalendarEvent &e) { return e.allDay; }));
        QVERIFY(std::any_of(events.begin(), events.end(), [](const CalendarEvent &e) { return e.isInvitation(); }));
        QVERIFY(!firstRecurring(events).id.isEmpty());

        bool overlapping = false;
        for (int i = 0; i < events.size(); ++i)
            for (int j = i + 1; j < events.size(); ++j)
                overlapping |= !events[i].allDay && !events[j].allDay && events[i].start < events[j].end
                               && events[j].start < events[i].end;
        QVERIFY(overlapping);
    }

    void rangeFiltersEvents()
    {
        DemoCalendar calendar(kToday, kPeople);
        const CalendarRange today{kToday, kToday.addDays(1)};
        const auto events = load(calendar, today);
        QVERIFY(!events.isEmpty());
        for (const auto &event : events)
            QVERIFY(today.overlaps(event));
        QVERIFY(load(calendar, {QDate(2030, 1, 1), QDate(2030, 2, 1)}).isEmpty());
    }

    void acceptingOneOccurrenceLeavesTheOthersPending()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto events = load(calendar, kWeek);
        CalendarEvent invitation;
        for (const auto &event : events)
            if (event.isInvitation() && series(events, event.seriesId()).size() >= 2)
                invitation = event;
        QVERIFY2(!invitation.id.isEmpty(), "demo needs a recurring invitation");

        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        QSignalSpy changed(&calendar, &CalendarApi::eventsChanged);
        const auto request = calendar.respondToInvitation(invitation, AttendeeStatus::Accepted, RecurrenceScope::This);
        QVERIFY(!request.isEmpty());
        QVERIFY(finished(done, request, CalendarAction::RespondToInvitation));
        QCOMPARE(changed.count(), 1);

        for (const auto &event : series(load(calendar, kWeek), invitation.seriesId())) {
            const bool same = event.instanceKey() == invitation.instanceKey();
            QCOMPARE(event.myStatus, same ? AttendeeStatus::Accepted : AttendeeStatus::Pending);
            const auto me = std::find_if(event.attendees.begin(), event.attendees.end(),
                                         [](const CalendarAttendee &a) { return a.userId == kMe; });
            QVERIFY(me != event.attendees.end());
            QCOMPARE(me->status, event.myStatus);
        }
    }

    void decliningAllOccurrences()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto events = load(calendar, kWeek);
        const auto invitation = *std::find_if(events.begin(), events.end(),
                                              [](const CalendarEvent &e) { return e.isInvitation(); });
        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        const auto request = calendar.respondToInvitation(invitation, AttendeeStatus::Declined, RecurrenceScope::All);
        QVERIFY(finished(done, request, CalendarAction::RespondToInvitation));
        for (const auto &event : series(load(calendar, {kWeek.from.addDays(-60), kWeek.to.addDays(60)}),
                                        invitation.seriesId()))
            QCOMPARE(event.myStatus, AttendeeStatus::Declined);
    }

    void invitationCountFollowsAnswersAndIncomingInvitations()
    {
        DemoCalendar calendar(kToday, kPeople);
        QSignalSpy counted(&calendar, &CalendarApi::invitationCountChanged);
        calendar.requestInvitationCount();
        QVERIFY(counted.wait(1000));
        const int initial = counted.last().first().toInt();
        QVERIFY(initial > 0);
        QCOMPARE(calendar.invitationCount(), initial);

        // An answer takes the invitation out of the count.
        const auto events = load(calendar, kWeek);
        const auto invitation = *std::find_if(events.begin(), events.end(),
                                              [](const CalendarEvent &e) { return e.isInvitation(); });
        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        const auto request = calendar.respondToInvitation(invitation, AttendeeStatus::Accepted, RecurrenceScope::All);
        QVERIFY(finished(done, request, CalendarAction::RespondToInvitation));
        QCOMPARE(calendar.invitationCount(), initial - 1);
        QCOMPARE(counted.last().first().toInt(), initial - 1);

        // A new invitation arrives without any action of the user.
        QSignalSpy changed(&calendar, &CalendarApi::eventsChanged);
        const auto start = QDateTime(kToday.addDays(1), QTime(16, 0));
        calendar.simulateIncomingInvitation(QStringLiteral("Новая встреча"), start, start.addSecs(1800));
        QCOMPARE(changed.size(), 1);
        QCOMPARE(calendar.invitationCount(), initial);
    }

    void incomingChangeRenamesTheEventAndSignals()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto events = load(calendar, kWeek);
        const auto event = events.first();
        QSignalSpy changed(&calendar, &CalendarApi::eventsChanged);
        calendar.simulateIncomingChange(QStringLiteral("no-such-id"), QStringLiteral("x"));
        QCOMPARE(changed.size(), 0);
        calendar.simulateIncomingChange(event.id, QStringLiteral("Перенесено коллегой"));
        QCOMPARE(changed.size(), 1);
        const auto reread = load(calendar, kWeek);
        QVERIFY(std::any_of(reread.begin(), reread.end(), [&](const CalendarEvent &e) {
            return e.id == event.id && e.name == QStringLiteral("Перенесено коллегой");
        }));
    }

    void createdEventAppearsWithNewId()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto before = load(calendar, kWeek);
        CalendarEvent draft;
        draft.id = QStringLiteral("ignored");
        draft.sectionId = before.first().sectionId;
        draft.name = QStringLiteral("Созвон");
        draft.start = QDateTime(kToday, QTime(16, 0));
        draft.end = QDateTime(kToday, QTime(17, 0));

        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        QSignalSpy changed(&calendar, &CalendarApi::eventsChanged);
        const auto request = calendar.createEvent(draft);
        QVERIFY(finished(done, request, CalendarAction::Create));
        QCOMPARE(changed.count(), 1);

        const auto after = load(calendar, kWeek);
        QCOMPARE(after.size(), before.size() + 1);
        const auto created = std::find_if(after.begin(), after.end(),
                                          [](const CalendarEvent &e) { return e.name == QStringLiteral("Созвон"); });
        QVERIFY(created != after.end());
        QVERIFY(created->id != QStringLiteral("ignored"));
        QVERIFY(!created->id.isEmpty());
        QCOMPARE(created->start, draft.start);
    }

    void createdEventKeepsEveryFieldOfTheForm()
    {
        DemoCalendar calendar(kToday, kPeople);
        CalendarEvent draft;
        draft.sectionId = QStringLiteral("s-work");
        draft.name = QStringLiteral("Разбор релиза");
        draft.start = QDateTime(kToday, QTime(16, 0), QTimeZone("Europe/Moscow"));
        draft.end = QDateTime(kToday, QTime(18, 0), QTimeZone("Asia/Yekaterinburg"));
        draft.timeZone = QStringLiteral("Europe/Moscow");
        draft.endTimeZone = QStringLiteral("Asia/Yekaterinburg");
        draft.color = QStringLiteral("#ff5752");
        draft.location = QStringLiteral("Переговорная «Байкал»");
        draft.locationId = roomLocationId(QStringLiteral("s-room-baikal"));
        draft.attendees = {{QStringLiteral("2"), QStringLiteral("Ирина"), AttendeeStatus::Pending}};
        draft.attendeeCodes = {QStringLiteral("U2"), QStringLiteral("DR12")};
        draft.reminders = {{CalendarReminder::Kind::Hours, 2, {}, {}}, {CalendarReminder::Kind::Days, 1, {}, {}}};
        draft.importance = EventImportance::High;
        draft.isPrivate = true;
        draft.meeting.notify = false;
        draft.meeting.hideGuests = true;
        draft.meeting.allowInvite = true;
        draft.description = QStringLiteral("[b]План[/b]");

        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        QVERIFY(finished(done, calendar.createEvent(draft), CalendarAction::Create));
        const auto after = load(calendar, kWeek);
        const auto created = std::find_if(after.begin(), after.end(),
                                          [](const CalendarEvent &e) { return e.name == QStringLiteral("Разбор релиза"); });
        QVERIFY(created != after.end());
        QCOMPARE(created->start, draft.start);
        QCOMPARE(created->end, draft.end);
        QCOMPARE(created->timeZone, draft.timeZone);
        QCOMPARE(created->endTimeZone, draft.endTimeZone);
        QCOMPARE(created->color, draft.color);
        QCOMPARE(created->location, draft.location);
        QCOMPARE(created->locationId, draft.locationId);
        QCOMPARE(created->attendeeCodes, draft.attendeeCodes);
        QCOMPARE(created->attendees.size(), 1);
        QVERIFY(created->isMeeting);
        QCOMPARE(created->reminders, draft.reminders);
        QCOMPARE(created->importance, EventImportance::High);
        QVERIFY(created->isPrivate);
        QCOMPARE(created->meeting, draft.meeting);
        QCOMPARE(created->description, draft.description);
    }

    void aBusyRoomRefusesTheEvent()
    {
        DemoCalendar calendar(kToday, kPeople);
        // The demo's support sync takes «Байкал» on Tuesdays and Thursdays at 12:00 for half an hour.
        const auto week = load(calendar, kWeek);
        const auto sync = std::find_if(week.begin(), week.end(), [](const CalendarEvent &e) {
            return e.locationId == roomLocationId(QStringLiteral("s-room-baikal"));
        });
        QVERIFY(sync != week.end());
        CalendarEvent draft;
        draft.sectionId = QStringLiteral("s-my");
        draft.name = QStringLiteral("Своя встреча");
        draft.start = sync->start.addSecs(15 * 60);
        draft.end = draft.start.addSecs(3600);
        draft.location = QStringLiteral("Переговорная «Байкал»");
        draft.locationId = sync->locationId;

        QSignalSpy failed(&calendar, &CalendarApi::actionFailed);
        QSignalSpy changed(&calendar, &CalendarApi::eventsChanged);
        const auto request = calendar.createEvent(draft);
        QVERIFY(failed.wait(1000));
        QCOMPARE(failed.first().value(0).toString(), request);
        QCOMPARE(failed.first().value(2).toString(),
                 calendarRefusalText(QString::fromLatin1(calendar_refusal::kLocationBusy)));
        QCOMPARE(changed.count(), 0);

        // Another time, or no room: accepted.
        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        draft.start = sync->end;
        draft.end = draft.start.addSecs(3600);
        QVERIFY(finished(done, calendar.createEvent(draft), CalendarAction::Create));
    }

    void creatingWithoutCalendarFails()
    {
        DemoCalendar calendar(kToday, kPeople);
        CalendarEvent draft;
        draft.name = QStringLiteral("Без календаря");
        draft.start = QDateTime(kToday, QTime(16, 0));
        draft.end = draft.start.addSecs(3600);
        QSignalSpy failed(&calendar, &CalendarApi::actionFailed);
        QSignalSpy changed(&calendar, &CalendarApi::eventsChanged);
        const auto request = calendar.createEvent(draft);
        QVERIFY(failed.wait(1000));
        QCOMPARE(failed.first().value(0).toString(), request);
        QCOMPARE(failed.first().value(1).value<CalendarAction>(), CalendarAction::Create);
        QVERIFY(!failed.first().value(2).toString().isEmpty());
        QCOMPARE(changed.count(), 0);
    }

    void updatingThisAndFollowingKeepsEarlierOccurrences()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto wide = CalendarRange{kWeek.from.addDays(-60), kWeek.to.addDays(60)};
        const auto recurring = series(load(calendar, wide), firstRecurring(load(calendar, kWeek)).seriesId());
        QVERIFY(recurring.size() >= 3);
        const auto pivot = recurring.at(1);
        auto changed = pivot;
        changed.name = QStringLiteral("Новое название");

        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        const auto request = calendar.updateEvent(pivot, changed, RecurrenceScope::ThisAndFollowing);
        QVERIFY(finished(done, request, CalendarAction::Update));

        for (const auto &event : series(load(calendar, wide), pivot.seriesId()))
            QCOMPARE(event.name == QStringLiteral("Новое название"), event.start >= pivot.start);
    }

    void updatingAllShiftsEveryOccurrenceByTheSameAmount()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto wide = CalendarRange{kWeek.from.addDays(-60), kWeek.to.addDays(60)};
        const auto recurring = series(load(calendar, wide), firstRecurring(load(calendar, kWeek)).seriesId());
        auto changed = recurring.at(1);
        changed.start = changed.start.addSecs(3600);
        changed.end = changed.end.addSecs(7200);

        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        QVERIFY(finished(done, calendar.updateEvent(recurring.at(1), changed, RecurrenceScope::All),
                         CalendarAction::Update));
        const auto after = series(load(calendar, wide), changed.seriesId());
        QCOMPARE(after.size(), recurring.size());
        for (int i = 0; i < after.size(); ++i) {
            QCOMPARE(after[i].start, recurring[i].start.addSecs(3600));
            QCOMPARE(after[i].end, recurring[i].end.addSecs(7200));
        }
    }

    void deletingOneOccurrenceOrTheSeries()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto wide = CalendarRange{kWeek.from.addDays(-60), kWeek.to.addDays(60)};
        const auto recurring = series(load(calendar, wide), firstRecurring(load(calendar, kWeek)).seriesId());

        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        QSignalSpy removed(&calendar, &CalendarApi::eventsRemoved);
        QVERIFY(finished(done, calendar.deleteEvent(recurring.first(), RecurrenceScope::This), CalendarAction::Delete));
        QCOMPARE(removed.count(), 1);
        QCOMPARE(removed.first().value(0).toStringList(), QStringList{recurring.first().identityKey()});
        auto after = series(load(calendar, wide), recurring.first().seriesId());
        QCOMPARE(after.size(), recurring.size() - 1);
        QVERIFY(std::none_of(after.begin(), after.end(), [&](const CalendarEvent &e) {
            return e.instanceKey() == recurring.first().instanceKey();
        }));

        done.clear();
        QVERIFY(finished(done, calendar.deleteEvent(after.first(), RecurrenceScope::All), CalendarAction::Delete));
        QVERIFY(series(load(calendar, wide), recurring.first().seriesId()).isEmpty());
    }

    void deletingUnknownEventFails()
    {
        DemoCalendar calendar(kToday, kPeople);
        CalendarEvent ghost;
        ghost.id = QStringLiteral("nope");
        ghost.start = QDateTime(kToday, QTime(9, 0));
        QSignalSpy failed(&calendar, &CalendarApi::actionFailed);
        const auto request = calendar.deleteEvent(ghost, RecurrenceScope::All);
        QVERIFY(failed.wait(1000));
        QCOMPARE(failed.first().value(0).toString(), request);
        QCOMPARE(failed.first().value(1).value<CalendarAction>(), CalendarAction::Delete);
    }

    void movingOneOccurrence()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto wide = CalendarRange{kWeek.from.addDays(-60), kWeek.to.addDays(60)};
        const auto recurring = series(load(calendar, wide), firstRecurring(load(calendar, kWeek)).seriesId());
        const auto target = recurring.at(1);
        const auto start = target.start.addSecs(1800);
        const auto end = target.end.addSecs(3600);

        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        QVERIFY(finished(done, calendar.moveEvent(target, start, end, RecurrenceScope::This), CalendarAction::Move));
        const auto after = series(load(calendar, wide), target.seriesId());
        QCOMPARE(after.size(), recurring.size());
        for (int i = 0; i < after.size(); ++i) {
            QCOMPARE(after[i].start, i == 1 ? start : recurring[i].start);
            QCOMPARE(after[i].end, i == 1 ? end : recurring[i].end);
            QCOMPARE(after[i].originalStart.isValid(), i == 1);
            QCOMPARE(after[i].identityKey(), recurring[i].identityKey()); // a move keeps the identity
        }
        QCOMPARE(after[1].originalStart, target.start);
    }

    void changingOneOccurrenceMakesAnExceptionThatTheWholeSeriesResets()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto wide = CalendarRange{kWeek.from.addDays(-60), kWeek.to.addDays(60)};
        const auto recurring = series(load(calendar, wide), firstRecurring(load(calendar, kWeek)).seriesId());
        QVERIFY(recurring.size() >= 3);
        QVERIFY(!seriesHasExceptions(recurring.first(), recurring));

        // «Только это»: the occurrence moves on its own and becomes the series' exception; a rule sent
        // with it does not change the series.
        auto changed = recurring.at(1);
        changed.start = changed.start.addSecs(3600);
        changed.end = changed.end.addSecs(3600);
        changed.recurrence.frequency = RecurrenceFrequency::Daily;
        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        QVERIFY(finished(done, calendar.updateEvent(recurring.at(1), changed, RecurrenceScope::This),
                         CalendarAction::Update));
        auto after = series(load(calendar, wide), recurring.first().seriesId());
        QCOMPARE(after.size(), recurring.size());
        QCOMPARE(after.at(1).recurrenceId, recurring.first().seriesId());
        QCOMPARE(after.at(1).recurrence, recurring.at(1).recurrence);
        QCOMPARE(after.at(1).start, recurring.at(1).start.addSecs(3600));
        QCOMPARE(after.at(1).identityKey(), recurring.at(1).identityKey());
        QVERIFY(after.at(0).recurrenceId.isEmpty());
        QVERIFY(seriesHasExceptions(after.first(), after));

        // «Все» from another occurrence, half an hour later: every occurrence, the exception included,
        // is half an hour after its original place; the exception is gone.
        auto all = after.at(2);
        all.start = all.start.addSecs(1800);
        all.end = all.end.addSecs(1800);
        done.clear();
        QVERIFY(finished(done, calendar.updateEvent(after.at(2), all, RecurrenceScope::All), CalendarAction::Update));
        after = series(load(calendar, wide), recurring.first().seriesId());
        QCOMPARE(after.size(), recurring.size());
        for (int i = 0; i < after.size(); ++i) {
            QCOMPARE(after[i].start, recurring[i].start.addSecs(1800));
            QVERIFY(after[i].recurrenceId.isEmpty());
        }
        QVERIFY(!seriesHasExceptions(after.first(), after));
    }

    void deletingThisAndFollowingKeepsEarlierOccurrences()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto wide = CalendarRange{kWeek.from.addDays(-60), kWeek.to.addDays(60)};
        const auto recurring = series(load(calendar, wide), firstRecurring(load(calendar, kWeek)).seriesId());
        QVERIFY(recurring.size() >= 3);
        const auto pivot = recurring.at(1);
        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        QSignalSpy removed(&calendar, &CalendarApi::eventsRemoved);
        QVERIFY(finished(done, calendar.deleteEvent(pivot, RecurrenceScope::ThisAndFollowing), CalendarAction::Delete));
        const auto after = series(load(calendar, wide), pivot.seriesId());
        QCOMPARE(after.size(), 1);
        QCOMPARE(after.first().instanceKey(), recurring.first().instanceKey());
        QCOMPARE(removed.count(), 1);
        QCOMPARE(removed.first().value(0).toStringList().size(), recurring.size() - 1);
        QVERIFY(removed.first().value(0).toStringList().contains(pivot.identityKey()));
    }

    void movingTheWholeSeries()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto wide = CalendarRange{kWeek.from.addDays(-60), kWeek.to.addDays(60)};
        const auto recurring = series(load(calendar, wide), firstRecurring(load(calendar, kWeek)).seriesId());
        const auto target = recurring.at(1);
        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        QVERIFY(finished(done, calendar.moveEvent(target, target.start.addSecs(1800), target.end.addSecs(3600),
                                                  RecurrenceScope::All),
                         CalendarAction::Move));
        const auto after = series(load(calendar, wide), target.seriesId());
        QCOMPARE(after.size(), recurring.size());
        for (int i = 0; i < after.size(); ++i) {
            QCOMPARE(after[i].start, recurring[i].start.addSecs(1800));
            QCOMPARE(after[i].end, recurring[i].end.addSecs(3600));
        }
    }

    void invalidRangeFailsTheRead()
    {
        DemoCalendar calendar(kToday, kPeople);
        QSignalSpy failed(&calendar, &CalendarApi::loadFailed);
        QSignalSpy loaded(&calendar, &CalendarApi::eventsLoaded);
        const auto request = calendar.requestEvents({kToday, kToday});
        QVERIFY(!request.isEmpty());
        QVERIFY(failed.wait(1000));
        QCOMPARE(failed.first().value(0).toString(), request);
        QVERIFY(!failed.first().value(1).toString().isEmpty());
        QCOMPARE(loaded.count(), 0);
    }

    void staleReadIsIdentifiedByRequestId()
    {
        DemoCalendar calendar(kToday, kPeople);
        const CalendarRange oldRange{kWeek.from.addDays(-7), kWeek.from};
        QString latest;
        QVector<CalendarEvent> shown;
        CalendarRange shownRange;
        int dropped = 0;
        connect(&calendar, &CalendarApi::eventsLoaded, this,
                [&](const QString &request, const CalendarRange &range, const QVector<CalendarEvent> &events) {
                    if (request != latest) {
                        ++dropped;
                        return;
                    }
                    shownRange = range;
                    shown = events;
                });
        QSignalSpy loaded(&calendar, &CalendarApi::eventsLoaded);
        const auto first = calendar.requestEvents(oldRange);
        latest = calendar.requestEvents(kWeek);
        QVERIFY(first != latest);
        QTRY_COMPARE_WITH_TIMEOUT(loaded.count(), 2, 1000);
        QCOMPARE(dropped, 1);
        QCOMPARE(shownRange, kWeek);
        QCOMPARE(shown, load(calendar, kWeek));
    }

    void updatingKeepsEveryOccurrencesAnswers()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto wide = CalendarRange{kWeek.from.addDays(-60), kWeek.to.addDays(60)};
        const auto recurring = series(load(calendar, wide), firstRecurring(load(calendar, kWeek)).seriesId());
        QVERIFY(recurring.first().isMeeting);
        for (auto scope : {RecurrenceScope::ThisAndFollowing, RecurrenceScope::All}) {
            auto changed = recurring.at(1);
            changed.name = QStringLiteral("Планёрка (новая)");
            for (auto &person : changed.attendees)
                person.status = AttendeeStatus::Pending; // an editor need not send answers
            changed.myStatus = AttendeeStatus::Unknown;
            QSignalSpy done(&calendar, &CalendarApi::actionFinished);
            QVERIFY(finished(done, calendar.updateEvent(recurring.at(1), changed, scope), CalendarAction::Update));
            const auto after = series(load(calendar, wide), changed.seriesId());
            QCOMPARE(after.size(), recurring.size());
            for (int i = 0; i < after.size(); ++i) {
                QCOMPARE(after[i].myStatus, recurring[i].myStatus);
                QCOMPARE(after[i].attendees, recurring[i].attendees);
            }
        }
    }

    void excludedDatesRoundTrip()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto wide = CalendarRange{kWeek.from.addDays(-60), kWeek.to.addDays(60)};
        const auto recurring = series(load(calendar, wide), firstRecurring(load(calendar, kWeek)).seriesId());
        const auto removed = recurring.at(2);
        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        QVERIFY(finished(done, calendar.deleteEvent(removed, RecurrenceScope::This), CalendarAction::Delete));
        const auto after = series(load(calendar, wide), removed.seriesId());
        QCOMPARE(after.size(), recurring.size() - 1);
        for (const auto &event : after)
            QCOMPARE(event.excludedDates, QVector<QDate>{removed.start.date()});

        CalendarEvent draft;
        draft.sectionId = QStringLiteral("s-my");
        draft.name = QStringLiteral("С исключениями");
        draft.start = QDateTime(kToday, QTime(8, 0));
        draft.end = draft.start.addSecs(1800);
        draft.recurrence.frequency = RecurrenceFrequency::Daily;
        draft.excludedDates = {kToday.addDays(1), kToday.addDays(3)};
        draft.endTimeZone = QStringLiteral("Asia/Tokyo");
        done.clear();
        QVERIFY(finished(done, calendar.createEvent(draft), CalendarAction::Create));
        const auto events = load(calendar, kWeek);
        const auto created = std::find_if(events.begin(), events.end(),
                                          [](const CalendarEvent &e) { return e.name == QStringLiteral("С исключениями"); });
        QVERIFY(created != events.end());
        QCOMPARE(created->excludedDates, draft.excludedDates);
        QCOMPARE(created->endTimeZone, draft.endTimeZone);
    }

    void hidingACalendar()
    {
        DemoCalendar calendar(kToday, kPeople);
        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        QSignalSpy changed(&calendar, &CalendarApi::calendarsChanged);
        QVERIFY(finished(done, calendar.setCalendarVisible(QStringLiteral("s-my"), false),
                         CalendarAction::SetCalendarVisible));
        QCOMPARE(changed.count(), 1);
        for (const auto &section : calendarsOf(calendar))
            QCOMPARE(section.visible, section.id != QStringLiteral("s-my"));

        QSignalSpy failed(&calendar, &CalendarApi::actionFailed);
        calendar.setCalendarVisible(QStringLiteral("nope"), false);
        QVERIFY(failed.wait(1000));
    }

    void trackingAnotherPersonsCalendar()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto before = calendarsOf(calendar);
        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        QVERIFY(finished(done, calendar.trackUserCalendars(QStringLiteral("3")), CalendarAction::TrackUserCalendars));
        auto after = calendarsOf(calendar);
        QCOMPARE(after.size(), before.size() + 1);
        const auto tracked = std::find_if(after.begin(), after.end(), [](const CalendarSection &s) {
            return s.ownerId == QStringLiteral("3") && s.ownership == CalendarOwnership::Foreign;
        });
        QVERIFY(tracked != after.end());

        done.clear();
        QVERIFY(finished(done, calendar.untrackCalendar(tracked->id), CalendarAction::UntrackCalendar));
        QCOMPARE(calendarsOf(calendar), before);

        QSignalSpy failed(&calendar, &CalendarApi::actionFailed);
        calendar.untrackCalendar(QStringLiteral("s-my")); // own calendars are not tracked
        QVERIFY(failed.wait(1000));
        calendar.trackUserCalendars(QStringLiteral("404"));
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 2, 1000);
    }

    void ownCalendarsAreCreatedChangedAndDeleted()
    {
        DemoCalendar calendar(kToday, kPeople);
        const auto before = calendarsOf(calendar);
        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        QVERIFY(finished(done, calendar.createCalendar(QStringLiteral("  Семья "), QStringLiteral("#215c70")),
                         CalendarAction::CreateCalendar));
        auto after = calendarsOf(calendar);
        QCOMPARE(after.size(), before.size() + 1);
        const auto created = after.last();
        QCOMPARE(created.name, QStringLiteral("Семья"));
        QCOMPARE(created.ownership, CalendarOwnership::Own);
        QVERIFY(created.canEdit && created.visible);

        done.clear();
        QVERIFY(finished(done, calendar.updateCalendar(created.id, QStringLiteral("Дом"), QStringLiteral("#aa4c58")),
                         CalendarAction::UpdateCalendar));
        const auto changed = calendarsOf(calendar).last();
        QCOMPARE(changed.name, QStringLiteral("Дом"));
        QCOMPARE(changed.color, QStringLiteral("#aa4c58"));

        done.clear();
        QVERIFY(finished(done, calendar.deleteCalendar(created.id), CalendarAction::DeleteCalendar));
        QCOMPARE(calendarsOf(calendar), before);
    }

    void deletingACalendarTakesItsEvents()
    {
        DemoCalendar calendar(kToday, kPeople);
        QSignalSpy removed(&calendar, &CalendarApi::eventsRemoved);
        QSignalSpy done(&calendar, &CalendarApi::actionFinished);
        const auto events = load(calendar, kWeek);
        QVERIFY(std::any_of(events.begin(), events.end(),
                            [](const CalendarEvent &e) { return e.sectionId == QStringLiteral("s-work"); }));
        QVERIFY(finished(done, calendar.deleteCalendar(QStringLiteral("s-work")), CalendarAction::DeleteCalendar));
        QVERIFY(!removed.isEmpty());
        for (const auto &event : load(calendar, kWeek))
            QVERIFY(event.sectionId != QStringLiteral("s-work"));
    }

    void ownCalendarActionsFail()
    {
        DemoCalendar calendar(kToday, kPeople);
        QSignalSpy failed(&calendar, &CalendarApi::actionFailed);
        calendar.createCalendar(QStringLiteral("  "), QStringLiteral("#215c70"));
        calendar.createCalendar(QStringLiteral("Имя"), QStringLiteral("не цвет"));
        calendar.updateCalendar(QStringLiteral("s-company"), QStringLiteral("Чужое"), QStringLiteral("#215c70"));
        calendar.updateCalendar(QStringLiteral("s-my"), QString(), QStringLiteral("#215c70"));
        calendar.deleteCalendar(QStringLiteral("s-colleague"));
        calendar.deleteCalendar(QStringLiteral("nope"));
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 6, 2000);
        QCOMPARE(calendarsOf(calendar).size(), 5);
    }

    void requestIdsAreUnique()
    {
        DemoCalendar calendar(kToday, kPeople);
        CalendarEvent ghost;
        ghost.id = QStringLiteral("nope");
        const auto first = calendar.deleteEvent(ghost, RecurrenceScope::This);
        const auto second = calendar.deleteEvent(ghost, RecurrenceScope::This);
        QVERIFY(!first.isEmpty());
        QVERIFY(first != second);
    }

    // The demo refuses what the portal refuses, with the same kind of reason, and keeps nothing.
    void refusesWhatThePortalRefuses()
    {
        DemoCalendar calendar(kToday, kPeople);
        QSignalSpy failed(&calendar, &CalendarApi::actionFailed);
        const auto events = load(calendar, kWeek);
        QVERIFY(!events.isEmpty());
        const auto reason = [&failed]() {
            if (failed.isEmpty() && !failed.wait(1000))
                return QString();
            return failed.takeFirst().value(2).toString();
        };
        CalendarEvent missing;
        missing.id = QStringLiteral("404");
        missing.start = QDateTime(kToday.startOfDay());
        missing.end = missing.start.addSecs(3600);

        calendar.respondToInvitation(events.first(), AttendeeStatus::Unknown, RecurrenceScope::This);
        QCOMPARE(reason(), QStringLiteral("Можно только принять, отклонить или ответить «возможно»"));
        calendar.respondToInvitation(missing, AttendeeStatus::Accepted, RecurrenceScope::This);
        QCOMPARE(reason(), QStringLiteral("Событие не найдено"));
        const auto own = std::find_if(events.begin(), events.end(), [](const CalendarEvent &e) { return e.canEdit && !e.isMeeting; });
        QVERIFY(own != events.end());
        calendar.respondToInvitation(*own, AttendeeStatus::Accepted, RecurrenceScope::This);
        QCOMPARE(reason(), QStringLiteral("Вы не приглашены на это событие"));

        CalendarEvent draft = *own;
        draft.end = draft.start.addSecs(-60);
        calendar.createEvent(draft);
        QCOMPARE(reason(), QStringLiteral("Неверное время события"));
        calendar.updateEvent(missing, missing, RecurrenceScope::All);
        QCOMPARE(reason(), QStringLiteral("Событие не найдено"));
        calendar.updateEvent(*own, draft, RecurrenceScope::All);
        QCOMPARE(reason(), QStringLiteral("Неверное время события"));
        const auto foreign = std::find_if(events.begin(), events.end(), [](const CalendarEvent &e) { return !e.canEdit; });
        if (foreign != events.end()) {
            calendar.updateEvent(*foreign, *foreign, RecurrenceScope::All);
            QCOMPARE(reason(), QStringLiteral("Нет прав на изменение события"));
            calendar.deleteEvent(*foreign, RecurrenceScope::All);
            QCOMPARE(reason(), QStringLiteral("Нет прав на удаление события"));
        }
        calendar.moveEvent(missing, missing.start, missing.end, RecurrenceScope::All);
        QCOMPARE(reason(), QStringLiteral("Событие не найдено"));

        const auto sections = calendarsOf(calendar);
        const auto ownCalendar = std::find_if(sections.begin(), sections.end(),
                                              [](const CalendarSection &s) { return s.ownership == CalendarOwnership::Own; });
        QVERIFY(ownCalendar != sections.end());
        calendar.updateCalendar(ownCalendar->id, QStringLiteral("Личный"), QStringLiteral("not-a-colour"));
        QCOMPARE(reason(), QStringLiteral("Неверный цвет календаря"));

        // The planner: a range that is not one; the own event of the form is not busy for itself.
        QSignalSpy readFailed(&calendar, &CalendarApi::loadFailed);
        calendar.requestBusy(CalendarBusyQuery{});
        QTRY_COMPARE(readFailed.size(), 1);
        CalendarBusyQuery query;
        query.userIds = {kMe};
        query.from = QDateTime(kWeek.from.startOfDay());
        query.to = QDateTime(kWeek.to.startOfDay());
        query.eventId = own->id;
        QSignalSpy busy(&calendar, &CalendarApi::busyLoaded);
        calendar.requestBusy(query);
        QTRY_COMPARE(busy.size(), 1);
        query.eventId = QStringLiteral("404");
        calendar.requestBusy(query);
        QTRY_COMPARE(busy.size(), 2);
        calendar.prepareChatMeeting(QStringLiteral("  "));
        QTRY_COMPARE(readFailed.size(), 2);
        QCOMPARE(readFailed.last().value(1).toString(), QStringLiteral("Чат не выбран"));
    }
};

QTEST_GUILESS_MAIN(DemoCalendarTest)
#include "tst_demo_calendar.moc"
