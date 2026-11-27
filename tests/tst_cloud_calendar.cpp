#include "cloud_fixture.h"

#include "cloud/calendar/cloud_calendar.h"
#include "core/calendar/calendar_refusal.h"

#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>
#include <QTimeZone>

#include <algorithm>

using namespace bx;
using namespace cloud_test;

namespace {

const QString kSectionsAction = QStringLiteral("calendar.api.calendarajax.getSectionList");
const QString kEntriesAction = QStringLiteral("calendar.api.calendarentryajax.loadEntries");
const QString kEditAction = QStringLiteral("calendar.api.calendarentryajax.editEntry");
const QString kDeleteAction = QStringLiteral("calendar.api.calendarajax.deleteCalendarEntry");
const QString kExcludeAction = QStringLiteral("calendar.api.calendarajax.excludeRecursionDate");
const QString kStatusAction = QStringLiteral("calendar.api.calendarajax.setMeetingStatus");
const QString kCountersAction = QStringLiteral("calendar.api.calendarajax.updateCounters");
const QString kUntilAction = QStringLiteral("calendar.api.calendarajax.changeRecurciveEntryUntil");
const QString kEditSectionAction = QStringLiteral("calendar.api.calendarajax.editCalendarSection");
const QByteArray kSaved = R"({"reload":true,"entryId":1203,"eventList":[],"eventIdList":[1203]})";

QTimeZone moscow()
{
    return QTimeZone(QByteArrayLiteral("Europe/Moscow"));
}

QDateTime inMoscow(int year, int month, int day, int hour, int minute = 0)
{
    return QDateTime(QDate(year, month, day), QTime(hour, minute), moscow());
}

// Stubs written by hand after the shapes in calendar-live.md; names and ids are made up.
// The fixture's current user is 11.
const QByteArray kSections = R"({"sections":[
 {"ID":"31","NAME":"Мой календарь","CAL_TYPE":"user","OWNER_ID":"11","COLOR":"#9dcf00","TEXT_COLOR":null,
  "ACTIVE":"Y","EXTERNAL_TYPE":"local","IS_COLLAB":false,
  "PERM":{"view_time":true,"view_title":true,"view_full":true,"add":true,"edit":true,"edit_section":true,"access":true}},
 {"ID":"5","NAME":"Календарь компании","CAL_TYPE":"company_calendar","OWNER_ID":"0","COLOR":"#2fc6f6",
  "TEXT_COLOR":"#FFFFFF","ACTIVE":"Y","EXTERNAL_TYPE":"local","SUPERPOSED":true,
  "PERM":{"view_time":true,"view_title":true,"view_full":true,"add":false,"edit":false,"edit_section":false,"access":false}},
 {"ID":"44","NAME":"Календарь коллеги","CAL_TYPE":"user","OWNER_ID":"22","COLOR":"#f7a700","ACTIVE":"Y",
  "SUPERPOSED":true,"PERM":{"view_full":true,"add":false,"edit":false}},
 {"ID":"77","NAME":"Переговорная у окна","CAL_TYPE":"location","OWNER_ID":"0","COLOR":"#ff5752","ACTIVE":"Y",
  "PERM":{"add":false,"edit":false}},
 {"ID":"9","NAME":"Отключённый","CAL_TYPE":"user","OWNER_ID":"11","COLOR":"#000000","ACTIVE":"N","PERM":{}}
],"accessNames":{}})";

// A meeting copy of the user (series 900), two occurrences of a daily series of three with the middle one
// excluded (DATE_FROM_TS_UTC is the start of the series in both), an all-day yearly event, and a row of
// the portal's margin before the requested months.
const QByteArray kEntries = R"({"entries":[
 {"ID":"901","PARENT_ID":"900","NAME":"Планёрка","DESCRIPTION":"Обсудить план","SECTION_ID":"31","SECT_ID":"31",
  "CAL_TYPE":"user","OWNER_ID":"11","CREATED_BY":"22",
  "DATE_FROM":"30.11.2026 15:00:00","DATE_TO":"30.11.2026 16:00:00","DATE_FROM_TS_UTC":"1796040000",
  "DATE_TO_TS_UTC":"1796043600","DT_LENGTH":3600,"DT_SKIP_TIME":"N","TZ_FROM":"Europe/Moscow",
  "TZ_TO":"Europe/Moscow","TZ_OFFSET_FROM":"10800","TZ_OFFSET_TO":"10800","IS_MEETING":true,
  "MEETING_HOST":"22","MEETING_STATUS":"Q",
  "MEETING":{"NOTIFY":true,"MEETING_CREATOR":22,"REINVITE":false,"ALLOW_INVITE":true,"HIDE_GUESTS":false,
             "HOST_NAME":"Ирина","LANGUAGE_ID":"ru","MAIL_FROM":false,"CHAT_ID":455},
  "ATTENDEES_CODES":["U22","U11"],
  "ATTENDEE_LIST":[{"id":22,"entryId":"900","status":"H"},{"id":11,"entryId":"901","status":"Q"}],
  "RRULE":"","EXDATE":"","LOCATION":"У окна","COLOR":"","ACCESSIBILITY":"busy","IMPORTANCE":"high",
  "PRIVATE_EVENT":"","REMIND":[{"type":"min","count":15}],
  "permissions":{"edit":false,"edit_attendees":false,"edit_location":false}},
 {"ID":"950","PARENT_ID":"950","NAME":"Зарядка","SECTION_ID":"31","CAL_TYPE":"user","OWNER_ID":"11",
  "DATE_FROM":"30.11.2026 09:00:00","DATE_TO":"30.11.2026 09:30:00","~DATE_FROM":"30.11.2026 09:00:00",
  "DATE_FROM_TS_UTC":"1796018400","DATE_TO_TS_UTC":"2145992400","DT_LENGTH":1800,"DT_SKIP_TIME":"N",
  "TZ_FROM":"Europe/Moscow","TZ_TO":"Europe/Moscow","TZ_OFFSET_FROM":"10800","TZ_OFFSET_TO":"10800",
  "IS_MEETING":false,"MEETING_HOST":"11","MEETING_STATUS":"H","MEETING":{"NOTIFY":false,"CHAT_ID":0},
  "ATTENDEE_LIST":[{"id":11,"entryId":"950","status":"H"}],
  "RRULE":{"FREQ":"DAILY","COUNT":3,"INTERVAL":1,"UNTIL":"01.01.2038","~UNTIL":"","UNTIL_TS":2145916800},
  "EXDATE":"01.12.2026","RINDEX":0,"REMIND":[],"permissions":{"edit":true,"edit_attendees":true,"edit_location":true}},
 {"ID":"950","PARENT_ID":"950","NAME":"Зарядка","SECTION_ID":"31","CAL_TYPE":"user","OWNER_ID":"11",
  "DATE_FROM":"02.12.2026 09:00:00","DATE_TO":"02.12.2026 09:30:00","~DATE_FROM":"30.11.2026 09:00:00",
  "DATE_FROM_TS_UTC":"1796018400","DATE_TO_TS_UTC":"2145992400","DT_LENGTH":1800,"DT_SKIP_TIME":"N",
  "TZ_FROM":"Europe/Moscow","TZ_TO":"Europe/Moscow","TZ_OFFSET_FROM":"10800","TZ_OFFSET_TO":"10800",
  "IS_MEETING":false,"MEETING_HOST":"11","MEETING_STATUS":"H","MEETING":{"NOTIFY":false,"CHAT_ID":0},
  "ATTENDEE_LIST":[{"id":11,"entryId":"950","status":"H"}],
  "RRULE":{"FREQ":"DAILY","COUNT":3,"INTERVAL":1,"UNTIL":"01.01.2038","~UNTIL":"","UNTIL_TS":2145916800},
  "EXDATE":"01.12.2026","RINDEX":2,"REMIND":[],"permissions":{"edit":true,"edit_attendees":true,"edit_location":true}},
 {"ID":"970","PARENT_ID":"970","NAME":"День рождения","SECTION_ID":"31","CAL_TYPE":"user","OWNER_ID":"11",
  "DATE_FROM":"01.12.2026","DATE_TO":"01.12.2026","DT_LENGTH":86400,"DT_SKIP_TIME":"Y","TZ_FROM":"",
  "TZ_TO":"","TZ_OFFSET_FROM":"0","TZ_OFFSET_TO":"0","IS_DAYLIGHT_SAVING_TZ":"","IS_MEETING":false,
  "MEETING_STATUS":"H","MEETING":{"CHAT_ID":null},"ACCESSIBILITY":"free",
  "RRULE":{"FREQ":"YEARLY","INTERVAL":1,"UNTIL":"01.01.2038","~UNTIL":"","UNTIL_TS":2145916800},
  "EXDATE":"","RINDEX":0,"permissions":{"edit":false}},
 {"ID":"980","PARENT_ID":"980","NAME":"Запас портала","SECTION_ID":"31","CAL_TYPE":"user","OWNER_ID":"11",
  "DATE_FROM":"31.10.2026 10:00:00","DATE_TO":"31.10.2026 11:00:00","DT_LENGTH":3600,"DT_SKIP_TIME":"N",
  "TZ_FROM":"Europe/Moscow","TZ_TO":"Europe/Moscow","IS_MEETING":false,"MEETING_STATUS":"H","RRULE":""}
],"userIndex":{"22":{"ID":"22","DISPLAY_NAME":"Ирина Смирнова"},"11":{"ID":"11","DISPLAY_NAME":"Анна Смит"}},
"isBoundaryOfPastReached":false,"isBoundaryOfFutureReached":false})";

const QByteArray kCounters
    = R"({"counters":{"invitation":{"value":2,"color":"THEME","preset_id":"filter_calendar_meeting_status_q"}}})";

const CalendarRange kWeek{QDate(2026, 11, 29), QDate(2026, 12, 6), moscow()};

void routeCalendar(CloudFixture &fixture)
{
    fixture.route(kSectionsAction, ajaxResult(kSections));
    fixture.route(kEntriesAction, ajaxResult(kEntries));
}

CloudCalendar *calendarOf(CloudBackend &backend)
{
    return qobject_cast<CloudCalendar *>(backend.domains().get<CalendarApi>());
}

bool startBackend(CloudBackend &backend)
{
    QSignalSpy connected(&backend, &Backend::connectionChanged);
    backend.start();
    while (connected.isEmpty() || !connected.last().first().toBool()) {
        if (!connected.wait())
            return false;
    }
    return true;
}

QVector<CalendarEvent> loadRange(CalendarApi &calendar, const CalendarRange &range)
{
    QSignalSpy loaded(&calendar, &CalendarApi::eventsLoaded);
    const auto request = calendar.requestEvents(range);
    if (loaded.isEmpty() && !loaded.wait())
        return {};
    if (loaded.first().value(0).toString() != request || loaded.first().value(1).value<CalendarRange>() != range)
        return {};
    return loaded.first().value(2).value<QVector<CalendarEvent>>();
}

QVector<CalendarEvent> withId(const QVector<CalendarEvent> &events, const QString &id)
{
    QVector<CalendarEvent> result;
    std::copy_if(events.begin(), events.end(), std::back_inserter(result),
                 [&](const CalendarEvent &event) { return event.id == id; });
    std::sort(result.begin(), result.end(), [](const CalendarEvent &a, const CalendarEvent &b) { return a.start < b.start; });
    return result;
}

// The second occurrence (02.12) of the daily series 950, as the views hold it.
CalendarEvent seriesOccurrence()
{
    CalendarEvent event;
    event.id = QStringLiteral("950");
    event.parentId = QStringLiteral("950");
    event.sectionId = QStringLiteral("31");
    event.name = QStringLiteral("Зарядка");
    event.start = inMoscow(2026, 12, 2, 9);
    event.end = inMoscow(2026, 12, 2, 9, 30);
    event.timeZone = QStringLiteral("Europe/Moscow");
    event.endTimeZone = event.timeZone;
    event.recurrence.frequency = RecurrenceFrequency::Daily;
    event.recurrence.count = 3;
    event.organizerId = QStringLiteral("11");
    event.canEdit = true;
    return event;
}

CalendarEvent meetingInvitation()
{
    CalendarEvent event;
    event.id = QStringLiteral("901");
    event.parentId = QStringLiteral("900");
    event.sectionId = QStringLiteral("31");
    event.start = inMoscow(2026, 11, 30, 15);
    event.end = inMoscow(2026, 11, 30, 16);
    event.timeZone = QStringLiteral("Europe/Moscow");
    event.isMeeting = true;
    event.myStatus = AttendeeStatus::Pending;
    return event;
}

} // namespace

class TestCloudCalendar : public CloudTestCase {
    Q_OBJECT

private slots:
    void registersTheCalendarDomain();
    void decodesCalendarsFromSectionList();
    void loadsMonthsWithAnExclusiveMonthTo();
    void decodesOccurrencesFromDateFromInTheirZone();
    void createsAndEditsThroughEditEntry();
    void seriesEditsNameOneOccurrenceInDateFromAndCurrentDateFrom();
    void decodesExceptionsOfASeries();
    void refusalCodesBecomeCalendarRefusalText();
    void editEntryRepeatsOnceWithTheRenewedToken();
    void deletesOneOccurrenceTheSeriesOrASingleEvent();
    void thisAndFollowingFromTheFirstOccurrenceDeletesTheSeries();
    void calendarChangesCarryRequestUidAndDropTheirEchoes();
    void answersInvitationAndCountsInvitations();
    void accountChangeDropsPendingReadsAndHiddenCalendars();
    void pullRereadsAndDropsOwnEchoes();
    void decodesBusyFromUpdatePlannerWithTheWorkingDay();
    void preparesAMeetingFromAChat();
    void aMeetingFromAChatIsCreatedWithItsChatId();
    void portalCultureComesWithTheSessionAndGoesWithTheAccount();
    void plannerDatesFollowThePortalDateFormat();
};

void TestCloudCalendar::registersTheCalendarDomain()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    QVERIFY(calendarOf(backend));
    QCOMPARE(QString(calendarOf(backend)->domainId()), QStringLiteral("calendar"));
}

void TestCloudCalendar::decodesCalendarsFromSectionList()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);

    QSignalSpy loaded(calendar, &CalendarApi::calendarsLoaded);
    const auto request = calendar->requestCalendars();
    QTRY_COMPARE(loaded.size(), 1);
    QCOMPARE(loaded.first().value(0).toString(), request);

    const auto asked = fixture.requestsFor(kSectionsAction);
    QCOMPARE(asked.size(), 1);
    QCOMPARE(asked.first().field(QStringLiteral("type")), QStringLiteral("user"));
    QCOMPARE(asked.first().field(QStringLiteral("ownerId")), QStringLiteral("11"));
    QCOMPARE(asked.first().field(QStringLiteral("sessid")), QString::fromLatin1(fixtureCsrf));

    const auto sections = loaded.first().value(1).value<QVector<CalendarSection>>();
    QCOMPARE(sections.size(), 4); // the inactive one is left out
    QCOMPARE(sections.at(0).id, QStringLiteral("31"));
    QCOMPARE(sections.at(0).name, QStringLiteral("Мой календарь"));
    QCOMPARE(sections.at(0).color, QStringLiteral("#9dcf00"));
    QCOMPARE(sections.at(0).ownership, CalendarOwnership::Own);
    QVERIFY(sections.at(0).canEdit);
    QVERIFY(sections.at(0).visible);
    QCOMPARE(sections.at(1).calendarType, QStringLiteral("company_calendar"));
    QCOMPARE(sections.at(1).ownership, CalendarOwnership::Shared);
    QVERIFY(!sections.at(1).canEdit);
    QCOMPARE(sections.at(2).ownership, CalendarOwnership::Foreign);
    QCOMPARE(sections.at(2).ownerId, QStringLiteral("22"));
    QCOMPARE(sections.at(3).ownership, CalendarOwnership::Room);

    // Hiding is a choice of this session: the next read keeps it.
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);
    QSignalSpy changed(calendar, &CalendarApi::calendarsChanged);
    const auto hide = calendar->setCalendarVisible(QStringLiteral("5"), false);
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(finished.first().value(0).toString(), hide);
    QCOMPARE(finished.first().value(1).value<CalendarAction>(), CalendarAction::SetCalendarVisible);
    QCOMPARE(changed.size(), 1);
    calendar->requestCalendars();
    QTRY_COMPARE(loaded.size(), 2);
    const auto again = loaded.last().value(1).value<QVector<CalendarSection>>();
    QVERIFY(!again.at(1).visible);
    QVERIFY(again.at(0).visible);
}

void TestCloudCalendar::loadsMonthsWithAnExclusiveMonthTo()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);

    // A range inside November asks 11 -> 12: month_to is not included.
    const CalendarRange november{QDate(2026, 11, 1), QDate(2026, 12, 1), moscow()};
    const auto events = loadRange(*calendar, november);
    QVERIFY(!events.isEmpty());
    auto asked = fixture.requestsFor(kEntriesAction);
    QCOMPARE(asked.size(), 1);
    QCOMPARE(asked.last().field(QStringLiteral("type")), QStringLiteral("user"));
    QCOMPARE(asked.last().field(QStringLiteral("ownerId")), QStringLiteral("11"));
    QCOMPARE(asked.last().field(QStringLiteral("month_from")), QStringLiteral("11"));
    QCOMPARE(asked.last().field(QStringLiteral("year_from")), QStringLiteral("2026"));
    QCOMPARE(asked.last().field(QStringLiteral("month_to")), QStringLiteral("12"));
    QCOMPARE(asked.last().field(QStringLiteral("year_to")), QStringLiteral("2026"));
    QStringList sections;
    for (const auto &item : asked.last().form.queryItems(QUrl::FullyDecoded)) {
        if (item.first == QStringLiteral("active_sect[]"))
            sections.append(item.second);
    }
    QCOMPARE(sections, (QStringList{QStringLiteral("31"), QStringLiteral("5"), QStringLiteral("44"), QStringLiteral("77")}));
    // The portal's margin (31.10) and December rows stay out of the range.
    QVERIFY(withId(events, QStringLiteral("980")).isEmpty());
    QVERIFY(withId(events, QStringLiteral("970")).isEmpty());
    QCOMPARE(withId(events, QStringLiteral("950")).size(), 1);

    // A week across the month boundary asks up to the month after December: 11 -> 1 of the next year.
    QVERIFY(!loadRange(*calendar, kWeek).isEmpty());
    asked = fixture.requestsFor(kEntriesAction);
    QCOMPARE(asked.size(), 2);
    QCOMPARE(asked.last().field(QStringLiteral("month_from")), QStringLiteral("11"));
    QCOMPARE(asked.last().field(QStringLiteral("year_from")), QStringLiteral("2026"));
    QCOMPARE(asked.last().field(QStringLiteral("month_to")), QStringLiteral("1"));
    QCOMPARE(asked.last().field(QStringLiteral("year_to")), QStringLiteral("2027"));
    // The calendars were read once, before the first range.
    QCOMPARE(fixture.requestsFor(kSectionsAction).size(), 1);

    // An empty range fails without a request.
    QSignalSpy failed(calendar, &CalendarApi::loadFailed);
    const auto bad = calendar->requestEvents({QDate(2026, 12, 6), QDate(2026, 12, 6), moscow()});
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.first().value(0).toString(), bad);
    QCOMPARE(fixture.requestsFor(kEntriesAction).size(), 2);
}

void TestCloudCalendar::decodesOccurrencesFromDateFromInTheirZone()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    const auto events = loadRange(*calendarOf(backend), kWeek);
    QCOMPARE(events.size(), 4);

    const auto meetings = withId(events, QStringLiteral("901"));
    QCOMPARE(meetings.size(), 1);
    const auto &meeting = meetings.first();
    QCOMPARE(meeting.parentId, QStringLiteral("900"));
    QCOMPARE(meeting.seriesId(), QStringLiteral("900"));
    QCOMPARE(meeting.sectionId, QStringLiteral("31"));
    QCOMPARE(meeting.name, QStringLiteral("Планёрка"));
    QCOMPARE(meeting.description, QStringLiteral("Обсудить план"));
    QCOMPARE(meeting.start, inMoscow(2026, 11, 30, 15));
    QCOMPARE(meeting.end, inMoscow(2026, 11, 30, 16));
    QCOMPARE(meeting.timeZone, QStringLiteral("Europe/Moscow"));
    QVERIFY(!meeting.allDay);
    QVERIFY(meeting.isMeeting);
    QVERIFY(meeting.isInvitation());
    QCOMPARE(meeting.organizerId, QStringLiteral("22"));
    QCOMPARE(meeting.myStatus, AttendeeStatus::Pending);
    QCOMPARE(meeting.chatId, QStringLiteral("455"));
    QVERIFY(meeting.meeting.allowInvite);
    QCOMPARE(meeting.attendeeCodes, (QStringList{QStringLiteral("U22"), QStringLiteral("U11")}));
    QCOMPARE(meeting.attendees.size(), 2);
    QCOMPARE(meeting.attendees.at(0).userId, QStringLiteral("22"));
    QCOMPARE(meeting.attendees.at(0).name, QStringLiteral("Ирина Смирнова"));
    QCOMPARE(meeting.attendees.at(0).status, AttendeeStatus::Host);
    QCOMPARE(meeting.attendees.at(1).status, AttendeeStatus::Pending);
    QCOMPARE(meeting.importance, EventImportance::High);
    QCOMPARE(meeting.accessibility, EventAccessibility::Busy);
    QCOMPARE(meeting.location, QStringLiteral("У окна"));
    QCOMPARE(meeting.reminders.size(), 1);
    QCOMPARE(meeting.reminders.first().kind, CalendarReminder::Kind::Minutes);
    QCOMPARE(meeting.reminders.first().count, 15);
    QVERIFY(!meeting.canEdit);
    QVERIFY(!meeting.recurrence.isRecurring());
    // The portal has no separate video call field: nothing is made up.
    QVERIFY(meeting.videoCallUrl.isEmpty());

    // Occurrences of a series: the same ID, the start from DATE_FROM (not the series' DATE_FROM_TS_UTC).
    const auto daily = withId(events, QStringLiteral("950"));
    QCOMPARE(daily.size(), 2);
    QCOMPARE(daily.at(0).start, inMoscow(2026, 11, 30, 9));
    QCOMPARE(daily.at(0).end, inMoscow(2026, 11, 30, 9, 30));
    QCOMPARE(daily.at(1).start, inMoscow(2026, 12, 2, 9));
    QCOMPARE(daily.at(1).end, inMoscow(2026, 12, 2, 9, 30));
    QVERIFY(daily.at(0).instanceKey() != daily.at(1).instanceKey());
    QVERIFY(daily.at(0).identityKey() != daily.at(1).identityKey());
    QCOMPARE(daily.at(0).occurrenceIndex, 0); // RINDEX
    QCOMPARE(daily.at(1).occurrenceIndex, 2);
    QCOMPARE(meeting.occurrenceIndex, -1);
    QCOMPARE(daily.at(1).recurrence.frequency, RecurrenceFrequency::Daily);
    QCOMPARE(daily.at(1).recurrence.interval, 1);
    QCOMPARE(daily.at(1).recurrence.count, 3);
    QVERIFY(!daily.at(1).recurrence.until.isValid()); // UNTIL 01.01.2038 is "no end"
    QCOMPARE(daily.at(1).excludedDates, (QVector<QDate>{QDate(2026, 12, 1)}));
    QVERIFY(!daily.at(1).isMeeting);
    QCOMPARE(daily.at(1).myStatus, AttendeeStatus::Host);
    QVERIFY(daily.at(1).chatId.isEmpty()); // CHAT_ID 0
    QVERIFY(daily.at(1).canEdit);

    const auto birthdays = withId(events, QStringLiteral("970"));
    QCOMPARE(birthdays.size(), 1);
    QVERIFY(birthdays.first().allDay);
    QCOMPARE(birthdays.first().start.date(), QDate(2026, 12, 1));
    QCOMPARE(birthdays.first().end.date(), QDate(2026, 12, 1));
    QCOMPARE(birthdays.first().accessibility, EventAccessibility::Free);
    QCOMPARE(birthdays.first().recurrence.frequency, RecurrenceFrequency::Yearly);
    QVERIFY(!birthdays.first().recurrence.until.isValid());
    QVERIFY(birthdays.first().chatId.isEmpty()); // CHAT_ID null
}

void TestCloudCalendar::createsAndEditsThroughEditEntry()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    fixture.route(kEditAction, ajaxResult(R"({"reload":true,"entryId":1203,"eventList":[],"eventIdList":[1203]})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);
    QSignalSpy changed(calendar, &CalendarApi::eventsChanged);

    CalendarEvent draft;
    draft.sectionId = QStringLiteral("31");
    draft.name = QStringLiteral("Созвон");
    draft.start = inMoscow(2026, 11, 29, 10);
    draft.end = inMoscow(2026, 11, 29, 11);
    draft.timeZone = QStringLiteral("Europe/Moscow");
    draft.reminders = {{CalendarReminder::Kind::Minutes, 15, {}, {}}};
    draft.recurrence.frequency = RecurrenceFrequency::Daily;
    draft.recurrence.count = 3;
    const auto create = calendar->createEvent(draft);
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(finished.first().value(0).toString(), create);
    QCOMPARE(finished.first().value(1).value<CalendarAction>(), CalendarAction::Create);
    QCOMPARE(changed.size(), 1);

    auto saved = fixture.requestsFor(kEditAction);
    QCOMPARE(saved.size(), 1);
    const auto &created = saved.first();
    QCOMPARE(created.field(QStringLiteral("sessid")), QString::fromLatin1(fixtureCsrf));
    QCOMPARE(created.field(QStringLiteral("id")), QStringLiteral("0"));
    QCOMPARE(created.field(QStringLiteral("section")), QStringLiteral("31"));
    QCOMPARE(created.field(QStringLiteral("name")), QStringLiteral("Созвон"));
    QCOMPARE(created.field(QStringLiteral("date_from")), QStringLiteral("29.11.2026"));
    QCOMPARE(created.field(QStringLiteral("date_to")), QStringLiteral("29.11.2026"));
    QCOMPARE(created.field(QStringLiteral("time_from")), QStringLiteral("10:00"));
    QCOMPARE(created.field(QStringLiteral("time_to")), QStringLiteral("11:00"));
    QCOMPARE(created.field(QStringLiteral("skip_time")), QStringLiteral("N"));
    QCOMPARE(created.field(QStringLiteral("tz_from")), QStringLiteral("Europe/Moscow"));
    QCOMPARE(created.field(QStringLiteral("tz_to")), QStringLiteral("Europe/Moscow"));
    QCOMPARE(created.field(QStringLiteral("accessibility")), QStringLiteral("busy"));
    QCOMPARE(created.field(QStringLiteral("importance")), QStringLiteral("normal"));
    QCOMPARE(created.field(QStringLiteral("reminder[0][type]")), QStringLiteral("min"));
    QCOMPARE(created.field(QStringLiteral("reminder[0][count]")), QStringLiteral("15"));
    QCOMPARE(created.field(QStringLiteral("attendeesEntityList[0][entityId]")), QStringLiteral("user"));
    QCOMPARE(created.field(QStringLiteral("attendeesEntityList[0][id]")), QStringLiteral("11"));
    QCOMPARE(created.field(QStringLiteral("meeting_host")), QStringLiteral("11"));
    QCOMPARE(created.field(QStringLiteral("EVENT_RRULE[FREQ]")), QStringLiteral("DAILY"));
    QCOMPARE(created.field(QStringLiteral("EVENT_RRULE[INTERVAL]")), QStringLiteral("1"));
    QCOMPARE(created.field(QStringLiteral("EVENT_RRULE[COUNT]")), QStringLiteral("3"));
    QCOMPARE(created.field(QStringLiteral("rrule_endson")), QStringLiteral("count"));
    QVERIFY(created.field(QStringLiteral("requestUid")).toLongLong() > 0);
    QVERIFY(!created.form.hasQueryItem(QStringLiteral("rec_edit_mode")));

    // "Only this" occurrence of a series: rec_edit_mode and the occurrence date.
    const auto occurrence = seriesOccurrence();
    auto renamed = occurrence;
    renamed.name = QStringLiteral("Зарядка утром");
    const auto update = calendar->updateEvent(occurrence, renamed, RecurrenceScope::This);
    QTRY_COMPARE(finished.size(), 2);
    QCOMPARE(finished.last().value(0).toString(), update);
    QCOMPARE(finished.last().value(1).value<CalendarAction>(), CalendarAction::Update);
    saved = fixture.requestsFor(kEditAction);
    QCOMPARE(saved.size(), 2);
    QCOMPARE(saved.last().field(QStringLiteral("id")), QStringLiteral("950"));
    QCOMPARE(saved.last().field(QStringLiteral("name")), QStringLiteral("Зарядка утром"));
    QCOMPARE(saved.last().field(QStringLiteral("date_from")), QStringLiteral("02.12.2026"));
    QCOMPARE(saved.last().field(QStringLiteral("time_from")), QStringLiteral("09:00"));
    QCOMPARE(saved.last().field(QStringLiteral("rec_edit_mode")), QStringLiteral("this"));
    QCOMPARE(saved.last().field(QStringLiteral("current_date_from")), QStringLiteral("02.12.2026"));
    QVERIFY(saved.last().field(QStringLiteral("requestUid")) != created.field(QStringLiteral("requestUid")));

    // A move is the same edit with the new time.
    const auto move = calendar->moveEvent(occurrence, inMoscow(2026, 12, 2, 10), inMoscow(2026, 12, 2, 10, 30),
                                          RecurrenceScope::All);
    QTRY_COMPARE(finished.size(), 3);
    QCOMPARE(finished.last().value(0).toString(), move);
    QCOMPARE(finished.last().value(1).value<CalendarAction>(), CalendarAction::Move);
    saved = fixture.requestsFor(kEditAction);
    QCOMPARE(saved.last().field(QStringLiteral("time_from")), QStringLiteral("10:00"));
    QCOMPARE(saved.last().field(QStringLiteral("time_to")), QStringLiteral("10:30"));
    QCOMPARE(saved.last().field(QStringLiteral("rec_edit_mode")), QStringLiteral("all"));
    QCOMPARE(saved.last().field(QStringLiteral("current_date_from")), QStringLiteral("02.12.2026"));
    QVERIFY(!saved.last().form.hasQueryItem(QStringLiteral("EVENT_RRULE[FREQ]"))); // the rule did not change
    QCOMPARE(changed.size(), 3);
}

// calendar-live.md, «Повторы — проверено вживую»: date_from and current_date_from describe the same
// occurrence; EVENT_RRULE only for a changed rule and never for "only this".
void TestCloudCalendar::seriesEditsNameOneOccurrenceInDateFromAndCurrentDateFrom()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    fixture.route(kEditAction, ajaxResult(R"({"reload":true,"entryId":950,"eventList":[],"eventIdList":[950]})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);
    QSignalSpy changed(calendar, &CalendarApi::eventsChanged);
    const auto occurrence = seriesOccurrence(); // 02.12, 09:00; the series starts 30.11

    const auto edit = [&](const CalendarEvent &to, RecurrenceScope scope) {
        const auto before = finished.size();
        calendar->updateEvent(occurrence, to, scope);
        if (!QTest::qWaitFor([&] { return finished.size() == before + 1; }))
            return Request{};
        return fixture.requestsFor(kEditAction).last();
    };
    // Neither forbidden combination: a date without current_date_from, or the series start with it.
    const auto checkOccurrence = [](const Request &sent) {
        return sent.form.hasQueryItem(QStringLiteral("current_date_from"))
            && sent.field(QStringLiteral("current_date_from")) == QStringLiteral("02.12.2026")
            && sent.field(QStringLiteral("date_from")) != QStringLiteral("30.11.2026");
    };

    // A. The whole series from the third occurrence, new time.
    auto later = occurrence;
    later.start = inMoscow(2026, 12, 2, 10);
    later.end = inMoscow(2026, 12, 2, 10, 30);
    auto sent = edit(later, RecurrenceScope::All);
    QCOMPARE(sent.field(QStringLiteral("rec_edit_mode")), QStringLiteral("all"));
    QCOMPARE(sent.field(QStringLiteral("date_from")), QStringLiteral("02.12.2026"));
    QCOMPARE(sent.field(QStringLiteral("time_from")), QStringLiteral("10:00"));
    QVERIFY(checkOccurrence(sent));
    QVERIFY(!sent.form.hasQueryItem(QStringLiteral("EVENT_RRULE[FREQ]")));
    QVERIFY(!sent.form.hasQueryItem(QStringLiteral("rrule_endson")));

    // A changed rule goes along with the whole-series edit.
    auto longer = later;
    longer.recurrence.count = 5;
    sent = edit(longer, RecurrenceScope::All);
    QVERIFY(checkOccurrence(sent));
    QCOMPARE(sent.field(QStringLiteral("EVENT_RRULE[FREQ]")), QStringLiteral("DAILY"));
    QCOMPARE(sent.field(QStringLiteral("EVENT_RRULE[COUNT]")), QStringLiteral("5"));

    // B. Only this occurrence: an exception; the rule is never sent, even a changed one.
    sent = edit(longer, RecurrenceScope::This);
    QCOMPARE(sent.field(QStringLiteral("rec_edit_mode")), QStringLiteral("this"));
    QVERIFY(checkOccurrence(sent));
    QVERIFY(!sent.form.hasQueryItem(QStringLiteral("EVENT_RRULE[FREQ]")));

    // C. This and following: one editEntry with rec_edit_mode=next, then the range is read again
    // (the answer does not name the new series).
    const auto reads = changed.size();
    sent = edit(later, RecurrenceScope::ThisAndFollowing);
    QCOMPARE(sent.field(QStringLiteral("rec_edit_mode")), QStringLiteral("next"));
    QVERIFY(checkOccurrence(sent));
    QVERIFY(!sent.form.hasQueryItem(QStringLiteral("EVENT_RRULE[FREQ]")));
    QCOMPARE(changed.size(), reads + 1);
    QCOMPARE(fixture.requestsFor(kEditAction).size(), 4);
    QVERIFY(fixture.requestsFor(kUntilAction).isEmpty());

    // A moved occurrence keeps its original date in current_date_from.
    auto moved = occurrence;
    moved.originalStart = inMoscow(2026, 12, 2, 9);
    moved.start = inMoscow(2026, 12, 3, 9);
    moved.end = inMoscow(2026, 12, 3, 9, 30);
    calendar->updateEvent(moved, moved, RecurrenceScope::All);
    QTRY_COMPARE(finished.size(), 5);
    sent = fixture.requestsFor(kEditAction).last();
    QCOMPARE(sent.field(QStringLiteral("current_date_from")), QStringLiteral("02.12.2026"));
    QCOMPARE(sent.field(QStringLiteral("date_from")), QStringLiteral("03.12.2026"));
}

void TestCloudCalendar::decodesExceptionsOfASeries()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kSectionsAction, ajaxResult(kSections));
    // The series 950 with 01.12 in EXDATE, and its exception: own ID, RECURRENCE_ID, ORIGINAL_DATE_FROM.
    fixture.route(kEntriesAction, ajaxResult(R"({"entries":[
     {"ID":"950","PARENT_ID":"950","NAME":"Зарядка","SECTION_ID":"31","DATE_FROM":"30.11.2026 09:00:00",
      "DATE_TO":"30.11.2026 09:30:00","DT_SKIP_TIME":"N","TZ_FROM":"Europe/Moscow","TZ_TO":"Europe/Moscow",
      "RRULE":{"FREQ":"DAILY","COUNT":3,"INTERVAL":1,"UNTIL":"01.01.2038"},"EXDATE":"01.12.2026","RINDEX":0,
      "RECURRENCE_ID":null,"ORIGINAL_DATE_FROM":null},
     {"ID":"1301","PARENT_ID":"1301","NAME":"Зарядка позже","SECTION_ID":"31","DATE_FROM":"01.12.2026 12:00:00",
      "DATE_TO":"01.12.2026 12:30:00","DT_SKIP_TIME":"N","TZ_FROM":"Europe/Moscow","TZ_TO":"Europe/Moscow",
      "RRULE":"","EXDATE":"","RECURRENCE_ID":"950","ORIGINAL_DATE_FROM":"01.12.2026 09:00:00"}
    ],"userIndex":{}})"));
    // "Only this" answers with the series in entryId and the exception as a string in eventIdList.
    fixture.route(kEditAction, ajaxResult(R"({"reload":true,"entryId":950,"eventList":[],"eventIdList":[950,"1301"]})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    const auto events = loadRange(*calendar, kWeek);
    QCOMPARE(events.size(), 2);

    const auto exceptions = withId(events, QStringLiteral("1301"));
    QCOMPARE(exceptions.size(), 1);
    const auto &exception = exceptions.first();
    QCOMPARE(exception.recurrenceId, QStringLiteral("950"));
    QCOMPARE(exception.originalStart, inMoscow(2026, 12, 1, 9));
    QCOMPARE(exception.start, inMoscow(2026, 12, 1, 12));
    QVERIFY(!exception.recurrence.isRecurring());
    QCOMPARE(exception.occurrenceIndex, -1);
    const auto series = withId(events, QStringLiteral("950")).first();
    QVERIFY(series.recurrenceId.isEmpty());
    QVERIFY(!series.originalStart.isValid());
    QCOMPARE(series.excludedDates, (QVector<QDate>{QDate(2026, 12, 1)}));

    QSignalSpy finished(calendar, &CalendarApi::actionFinished);
    QSignalSpy failed(calendar, &CalendarApi::actionFailed);
    auto changed = series;
    changed.name = QStringLiteral("Зарядка утром");
    calendar->updateEvent(series, changed, RecurrenceScope::This);
    QTRY_COMPARE(finished.size(), 1);
    QVERIFY(failed.isEmpty());

    // An answer that names no saved event is not a confirmation.
    fixture.route(kEditAction, ajaxResult(R"({"reload":true,"entryId":0,"eventList":[],"eventIdList":[]})"));
    calendar->updateEvent(series, changed, RecurrenceScope::This);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(finished.size(), 1);
}

void TestCloudCalendar::refusalCodesBecomeCalendarRefusalText()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    fixture.route(kEditAction, QByteArray(R"({"status":"error","data":null,"errors":[
        {"message":"Ирина Смирнова занята в это время","code":"edit_entry_user_busy","customData":null}]})"));
    fixture.route(kDeleteAction, QByteArray(R"({"status":"error","data":null,"errors":[
        {"message":"Не удалось удалить","code":"delete_entry_error","customData":null}]})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy failed(calendar, &CalendarApi::actionFailed);
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);
    QSignalSpy changed(calendar, &CalendarApi::eventsChanged);

    auto draft = meetingInvitation();
    draft.id.clear();
    draft.name = QStringLiteral("Встреча");
    const auto create = calendar->createEvent(draft);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.first().value(0).toString(), create);
    QCOMPARE(failed.first().value(1).value<CalendarAction>(), CalendarAction::Create);
    QCOMPARE(failed.first().value(2).toString(),
             calendarRefusalText(QStringLiteral("edit_entry_user_busy"), QStringLiteral("Ирина Смирнова занята в это время")));

    // Other refusals end in actionFailed of their action; a change is never repeated on its own.
    const auto remove = calendar->deleteEvent(meetingInvitation(), RecurrenceScope::All);
    QTRY_COMPARE(failed.size(), 2);
    QCOMPARE(failed.last().value(0).toString(), remove);
    QCOMPARE(failed.last().value(1).value<CalendarAction>(), CalendarAction::Delete);
    QVERIFY(!failed.last().value(2).toString().isEmpty());
    QCOMPARE(fixture.requestsFor(kEditAction).size(), 1);
    QCOMPARE(fixture.requestsFor(kDeleteAction).size(), 1);
    QVERIFY(finished.isEmpty());
    QVERIFY(changed.isEmpty());

    // An invalid draft is refused without a request.
    auto backwards = draft;
    backwards.end = backwards.start.addSecs(-60);
    calendar->createEvent(backwards);
    QTRY_COMPARE(failed.size(), 3);
    QCOMPARE(fixture.requestsFor(kEditAction).size(), 1);
}

void TestCloudCalendar::editEntryRepeatsOnceWithTheRenewedToken()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    const QByteArray renewed(32, 'c');
    fixture.route(kEditAction, [renewed](const Request &request) {
        if (request.field(QStringLiteral("sessid")) != QString::fromLatin1(renewed))
            return invalidCsrf(renewed);
        return ajaxResult(kSaved);
    });
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);
    QSignalSpy failed(calendar, &CalendarApi::actionFailed);

    auto draft = meetingInvitation();
    draft.id.clear();
    draft.name = QStringLiteral("Встреча");
    calendar->createEvent(draft);
    QTRY_COMPARE(finished.size(), 1);
    QVERIFY(failed.isEmpty());
    auto saved = fixture.requestsFor(kEditAction);
    QCOMPARE(saved.size(), 2);
    QCOMPARE(saved.at(0).field(QStringLiteral("sessid")), QString::fromLatin1(fixtureCsrf));
    QCOMPARE(saved.at(0).headers.value("x-bitrix-csrf-token"), fixtureCsrf);
    QCOMPARE(saved.at(1).field(QStringLiteral("sessid")), QString::fromLatin1(renewed));
    QCOMPARE(saved.at(1).headers.value("x-bitrix-csrf-token"), renewed);
    QCOMPARE(saved.at(1).field(QStringLiteral("name")), saved.at(0).field(QStringLiteral("name")));
    QCOMPARE(saved.at(1).field(QStringLiteral("requestUid")), saved.at(0).field(QStringLiteral("requestUid")));

    // The repeat is made once: a refusal of the repeat reaches the caller.
    fixture.route(kEditAction, [](const Request &) { return invalidCsrf(QByteArray(32, 'd')); });
    calendar->createEvent(draft);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(fixture.requestsFor(kEditAction).size(), 4);
    QCOMPARE(finished.size(), 1);
}

void TestCloudCalendar::deletesOneOccurrenceTheSeriesOrASingleEvent()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    fixture.route(kExcludeAction, ajaxResult("[]"));
    fixture.route(kDeleteAction, ajaxResult(R"({"result":true})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    const auto events = loadRange(*calendar, kWeek);
    const auto daily = withId(events, QStringLiteral("950"));
    QCOMPARE(daily.size(), 2);
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);
    QSignalSpy removed(calendar, &CalendarApi::eventsRemoved);
    QSignalSpy changed(calendar, &CalendarApi::eventsChanged);

    // "Only this occurrence" is excludeRecursionDate with the occurrence date.
    const auto one = calendar->deleteEvent(daily.at(1), RecurrenceScope::This);
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(finished.first().value(0).toString(), one);
    QCOMPARE(finished.first().value(1).value<CalendarAction>(), CalendarAction::Delete);
    const auto excluded = fixture.requestsFor(kExcludeAction);
    QCOMPARE(excluded.size(), 1);
    QCOMPARE(excluded.first().field(QStringLiteral("entryId")), QStringLiteral("950"));
    QCOMPARE(excluded.first().field(QStringLiteral("excludeDate")), QStringLiteral("02.12.2026"));
    QCOMPARE(removed.size(), 1);
    QCOMPARE(removed.first().value(0).toStringList(), QStringList{daily.at(1).identityKey()});
    QCOMPARE(changed.size(), 1);
    QVERIFY(fixture.requestsFor(kDeleteAction).isEmpty());

    // The whole series: recursionMode=all; every occurrence the views saw is removed.
    calendar->deleteEvent(daily.at(0), RecurrenceScope::All);
    QTRY_COMPARE(finished.size(), 2);
    auto deleted = fixture.requestsFor(kDeleteAction);
    QCOMPARE(deleted.size(), 1);
    QCOMPARE(deleted.first().field(QStringLiteral("entryId")), QStringLiteral("950"));
    QCOMPARE(deleted.first().field(QStringLiteral("recursionMode")), QStringLiteral("all"));
    QVERIFY(deleted.first().field(QStringLiteral("requestUid")).toLongLong() > 0);
    QCOMPARE(removed.size(), 2);
    const auto seriesKeys = removed.last().value(0).toStringList();
    QVERIFY(seriesKeys.contains(daily.at(0).identityKey()));

    // A single event: an empty recursionMode.
    const auto single = withId(events, QStringLiteral("901")).first();
    calendar->deleteEvent(single, RecurrenceScope::This);
    QTRY_COMPARE(finished.size(), 3);
    deleted = fixture.requestsFor(kDeleteAction);
    QCOMPARE(deleted.size(), 2);
    QCOMPARE(deleted.last().field(QStringLiteral("entryId")), QStringLiteral("901"));
    QVERIFY(deleted.last().form.hasQueryItem(QStringLiteral("recursionMode")));
    QVERIFY(deleted.last().field(QStringLiteral("recursionMode")).isEmpty());
    QCOMPARE(removed.last().value(0).toStringList(), QStringList{single.identityKey()});
    QCOMPARE(fixture.requestsFor(kExcludeAction).size(), 1);
}

void TestCloudCalendar::thisAndFollowingFromTheFirstOccurrenceDeletesTheSeries()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    fixture.route(kDeleteAction, ajaxResult(R"({"result":true})"));
    fixture.route(kUntilAction, ajaxResult(R"({"result":true})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);

    // From the first occurrence (RINDEX 0) nothing stays before it: the whole series goes.
    auto first = seriesOccurrence();
    first.start = inMoscow(2026, 11, 30, 9);
    first.end = inMoscow(2026, 11, 30, 9, 30);
    first.occurrenceIndex = 0;
    calendar->deleteEvent(first, RecurrenceScope::ThisAndFollowing);
    QTRY_COMPARE(finished.size(), 1);
    const auto deleted = fixture.requestsFor(kDeleteAction);
    QCOMPARE(deleted.size(), 1);
    QCOMPARE(deleted.first().field(QStringLiteral("entryId")), QStringLiteral("950"));
    QCOMPARE(deleted.first().field(QStringLiteral("recursionMode")), QStringLiteral("all"));
    QVERIFY(fixture.requestsFor(kUntilAction).isEmpty());

    // From a later occurrence the series ends the day before it.
    auto later = seriesOccurrence();
    later.occurrenceIndex = 2;
    calendar->deleteEvent(later, RecurrenceScope::ThisAndFollowing);
    QTRY_COMPARE(finished.size(), 2);
    const auto shortened = fixture.requestsFor(kUntilAction);
    QCOMPARE(shortened.size(), 1);
    QCOMPARE(shortened.first().field(QStringLiteral("entryId")), QStringLiteral("950"));
    QCOMPARE(shortened.first().field(QStringLiteral("untilDate")), QStringLiteral("01.12.2026"));
    QCOMPARE(fixture.requestsFor(kDeleteAction).size(), 1);
}

void TestCloudCalendar::calendarChangesCarryRequestUidAndDropTheirEchoes()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    fixture.route(kEditSectionAction, ajaxResult(R"({"section":{"ID":"32"}})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);
    QSignalSpy calendars(calendar, &CalendarApi::calendarsChanged);

    calendar->createCalendar(QStringLiteral("Отпуск"), QStringLiteral("#ff5752"));
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(finished.first().value(1).value<CalendarAction>(), CalendarAction::CreateCalendar);
    QCOMPARE(calendars.size(), 1);
    const auto created = fixture.requestsFor(kEditSectionAction);
    QCOMPARE(created.size(), 1);
    QCOMPARE(created.first().field(QStringLiteral("name")), QStringLiteral("Отпуск"));
    QCOMPARE(created.first().field(QStringLiteral("ownerId")), QStringLiteral("11"));
    const auto uid = created.first().field(QStringLiteral("requestUid")).toLongLong();
    QVERIFY(uid > 0);

    fixture.pushIm(QStringLiteral("sect-1"), QStringLiteral("edit_section"),
                   {{"fields", QJsonObject{{"ID", "32"}}}, {"requestUid", uid}}, 0, QStringLiteral("calendar"));
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(calendars.size(), 1);
}

void TestCloudCalendar::answersInvitationAndCountsInvitations()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    fixture.route(kStatusAction, ajaxResult(kCounters));
    fixture.route(kCountersAction, ajaxResult(
        R"({"counters":{"invitation":{"value":0,"color":"THEME","preset_id":"filter_calendar_meeting_status_q"}}})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);
    QSignalSpy counted(calendar, &CloudCalendar::invitationCountChanged);

    const auto reply = calendar->respondToInvitation(meetingInvitation(), AttendeeStatus::Accepted, RecurrenceScope::This);
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(finished.first().value(0).toString(), reply);
    QCOMPARE(finished.first().value(1).value<CalendarAction>(), CalendarAction::RespondToInvitation);
    const auto answered = fixture.requestsFor(kStatusAction);
    QCOMPARE(answered.size(), 1);
    QCOMPARE(answered.first().field(QStringLiteral("entryId")), QStringLiteral("901"));
    QCOMPARE(answered.first().field(QStringLiteral("entryParentId")), QStringLiteral("900"));
    QCOMPARE(answered.first().field(QStringLiteral("status")), QStringLiteral("Y"));
    QCOMPARE(answered.first().field(QStringLiteral("recursionMode")), QStringLiteral("this"));
    QCOMPARE(answered.first().field(QStringLiteral("currentDateFrom")), QStringLiteral("30.11.2026"));
    QCOMPARE(counted.size(), 1);
    QCOMPARE(counted.first().value(0).toInt(), 2);
    QCOMPARE(calendar->invitationCount(), 2);

    calendar->requestInvitationCount();
    QTRY_COMPARE(counted.size(), 2);
    QCOMPARE(counted.last().value(0).toInt(), 0);
    const auto asked = fixture.requestsFor(kCountersAction);
    QCOMPARE(asked.size(), 1);
    QCOMPARE(asked.first().field(QStringLiteral("type")), QStringLiteral("user"));
    QCOMPARE(asked.first().field(QStringLiteral("ownerId")), QStringLiteral("11"));

    // "Host" is not an answer: refused without a request.
    QSignalSpy failed(calendar, &CalendarApi::actionFailed);
    calendar->respondToInvitation(meetingInvitation(), AttendeeStatus::Host, RecurrenceScope::All);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(fixture.requestsFor(kStatusAction).size(), 1);
}

void TestCloudCalendar::accountChangeDropsPendingReadsAndHiddenCalendars()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy sections(calendar, &CalendarApi::calendarsLoaded);
    calendar->requestCalendars();
    QTRY_COMPARE(sections.size(), 1);
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);
    calendar->setCalendarVisible(QStringLiteral("31"), false);
    QTRY_COMPARE(finished.size(), 1);

    fixture.route(kCountersAction, ajaxResult(R"({"counters":{"invitation":{"value":3}}})"));
    QSignalSpy counted(calendar, &CloudCalendar::invitationCountChanged);
    calendar->requestInvitationCount();
    QTRY_COMPARE(counted.size(), 1);
    QCOMPARE(counted.first().value(0).toInt(), 3);

    QSignalSpy loaded(calendar, &CalendarApi::eventsLoaded);
    fixture.hold(kEntriesAction);
    calendar->requestEvents(kWeek);
    QTRY_VERIFY(fixture.isHeld(kEntriesAction));
    CloudTestAccess::resetAccount(backend);
    fixture.release(kEntriesAction);
    QTRY_VERIFY(!CloudTestAccess::pendingReplyForRoute(backend, kEntriesAction));
    QCOMPARE(loaded.size(), 0);
    // The old account's invitation badge clears.
    QCOMPARE(counted.size(), 2);
    QCOMPARE(counted.last().value(0).toInt(), 0);
    QCOMPARE(calendar->invitationCount(), 0);

    // The new account reads its calendars again, with nothing hidden.
    calendar->requestCalendars();
    QTRY_COMPARE(sections.size(), 2);
    QCOMPARE(fixture.requestsFor(kSectionsAction).size(), 2);
    const auto fresh = sections.last().value(1).value<QVector<CalendarSection>>();
    QVERIFY(!fresh.isEmpty());
    QVERIFY(fresh.first().visible);
}

void TestCloudCalendar::pullRereadsAndDropsOwnEchoes()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    fixture.route(kEditAction, ajaxResult(R"({"reload":true,"entryId":1203,"eventList":[],"eventIdList":[1203]})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    const auto daily = withId(loadRange(*calendar, kWeek), QStringLiteral("950"));
    QCOMPARE(daily.size(), 2);
    QSignalSpy changed(calendar, &CalendarApi::eventsChanged);
    QSignalSpy removed(calendar, &CalendarApi::eventsRemoved);
    QSignalSpy calendars(calendar, &CalendarApi::calendarsChanged);
    QSignalSpy counted(calendar, &CloudCalendar::invitationCountChanged);
    const auto calendarModule = QStringLiteral("calendar");

    // Someone else's edit: the views read their range again.
    fixture.pushIm(QStringLiteral("cal-1"), QStringLiteral("edit_event"),
                   {{"fields", QJsonObject{{"ID", "901"}, {"PARENT_ID", "900"}}}, {"requestUid", 7}}, 0, calendarModule);
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(changed.size(), 1);

    // An own change is re-read by the action itself; its echo is dropped.
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);
    auto renamed = daily.at(0);
    renamed.name = QStringLiteral("Новое имя");
    calendar->updateEvent(daily.at(0), renamed, RecurrenceScope::All);
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(changed.size(), 2);
    const auto uid = fixture.requestsFor(kEditAction).last().field(QStringLiteral("requestUid")).toLongLong();
    QVERIFY(uid > 0);
    fixture.pushIm(QStringLiteral("cal-2"), QStringLiteral("edit_event"),
                   {{"fields", QJsonObject{{"ID", "950"}}}, {"requestUid", uid}, {"newEvent", false}}, 0, calendarModule);
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(changed.size(), 2);

    // A deleted series takes every occurrence the views saw.
    const QJsonObject row{{"ID", "950"}, {"PARENT_ID", "950"}, {"DATE_FROM", "30.11.2026 09:00:00"},
                          {"DATE_TO", "30.11.2026 09:30:00"}, {"DT_SKIP_TIME", "N"}, {"TZ_FROM", "Europe/Moscow"},
                          {"TZ_TO", "Europe/Moscow"},
                          {"RRULE", QJsonObject{{"FREQ", "DAILY"}, {"COUNT", 3}, {"INTERVAL", 1}}}};
    fixture.pushIm(QStringLiteral("cal-3"), QStringLiteral("delete_event"), {{"fields", row}, {"requestUid", 8}}, 0,
                   calendarModule);
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(removed.size(), 1);
    const auto keys = removed.first().value(0).toStringList();
    QVERIFY(keys.contains(daily.at(0).identityKey()));
    QVERIFY(keys.contains(daily.at(1).identityKey()));
    QCOMPARE(changed.size(), 3);

    // Calendars and the invitation counter.
    fixture.pushIm(QStringLiteral("cal-4"), QStringLiteral("edit_section"), {{"fields", QJsonObject{{"ID", "31"}}}}, 0,
                   calendarModule);
    fixture.pushIm(QStringLiteral("cal-5"), QStringLiteral("update_user_counters"),
                   {{"counters", QJsonObject{{"invitation", QJsonObject{{"value", 4}}}}}}, 0, calendarModule);
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(calendars.size(), 1);
    QCOMPARE(counted.size(), 1);
    QCOMPARE(counted.first().value(0).toInt(), 4);
    QCOMPARE(changed.size(), 3);
}

namespace {

const QString kPlannerAction = QStringLiteral("calendar.api.calendarajax.updatePlanner");
const QString kSettingsPath = QStringLiteral("/rest/calendar.settings.get.json");
const QString kChatMeetingPath = QStringLiteral("/rest/im.chat.calendar.prepare.json");

// Shapes after calendar_planner.php (research §1 #10), not taken from a live portal: two people (one
// busy at 10, then on vacation), the room booked at 15, the portal's planner limit reached.
const QByteArray kPlanner = R"({"users":[],"entries":[
 {"type":"user","id":"22","name":"Ирина Смирнова","status":"h","timezoneName":"Europe/Moscow"},
 {"type":"user","id":"11","name":"Анна Смит","status":""},
 {"type":"room","id":"room_77","roomId":"77","name":"Переговорная у окна"}],
 "accessibility":{
  "22":[{"name":"Планёрка","dateFrom":"24.11.2026 10:00","dateTo":"24.11.2026 11:00","isFullDay":false,"isVacation":false},
        {"name":"Отпуск","dateFrom":"25.11.2026","dateTo":"27.11.2026","isFullDay":true,"isVacation":true}],
  "11":[],
  "room_77":[{"id":"5","name":"Бронь","dateFrom":"24.11.2026 15:00","dateTo":"24.11.2026 16:00"}]},
 "plannerLimitExceeded":true,"maxPlannerUsers":"2","plannerPeopleCount":3})";

CalendarBusyQuery tuesdayQuery()
{
    CalendarBusyQuery query;
    query.userIds = {QStringLiteral("22"), QStringLiteral("11")};
    query.roomId = QStringLiteral("calendar_77");
    query.from = inMoscow(2026, 11, 24, 0);
    query.to = inMoscow(2026, 11, 25, 0);
    query.zone = QStringLiteral("Europe/Moscow");
    return query;
}

} // namespace

void TestCloudCalendar::decodesBusyFromUpdatePlannerWithTheWorkingDay()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    fixture.route(kPlannerAction, ajaxResult(kPlanner));
    fixture.route(kSettingsPath, QByteArray(R"({"result":{"work_time_start":"9","work_time_end":"18.30","week_start":"MO"}})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);

    QSignalSpy loaded(calendar, &CalendarApi::busyLoaded);
    const auto request = calendar->requestBusy(tuesdayQuery());
    QTRY_COMPARE(loaded.size(), 1);
    QCOMPARE(loaded.first().value(0).toString(), request);

    const auto asked = fixture.requestsFor(kPlannerAction);
    QCOMPARE(asked.size(), 1);
    const auto &planner = asked.first();
    QCOMPARE(planner.field(QStringLiteral("entryId")), QStringLiteral("0"));
    QCOMPARE(planner.field(QStringLiteral("dateFrom")), QStringLiteral("24.11.2026"));
    QCOMPARE(planner.field(QStringLiteral("dateTo")), QStringLiteral("25.11.2026"));
    QCOMPARE(planner.field(QStringLiteral("timezone")), QStringLiteral("Europe/Moscow"));
    QCOMPARE(planner.field(QStringLiteral("attendeesProvided")), QStringLiteral("Y"));
    QCOMPARE(planner.field(QStringLiteral("entityList[0][entityId]")), QStringLiteral("user"));
    QCOMPARE(planner.field(QStringLiteral("entityList[0][id]")), QStringLiteral("22"));
    QCOMPARE(planner.field(QStringLiteral("entityList[1][id]")), QStringLiteral("11"));
    QCOMPARE(planner.field(QStringLiteral("location")), QStringLiteral("calendar_77"));

    const auto busy = loaded.first().value(1).value<CalendarBusy>();
    QCOMPARE(busy.rows.size(), 3);
    QCOMPARE(busy.rows.at(0).owner, BusyOwner::Person);
    QCOMPARE(busy.rows.at(0).id, QStringLiteral("22"));
    QCOMPARE(busy.rows.at(0).name, QStringLiteral("Ирина Смирнова"));
    QCOMPARE(busy.rows.at(0).intervals.size(), 2);
    const auto &meeting = busy.rows.at(0).intervals.at(0);
    QCOMPARE(meeting.start, inMoscow(2026, 11, 24, 10));
    QCOMPARE(meeting.end, inMoscow(2026, 11, 24, 11));
    QCOMPARE(meeting.kind, BusyKind::Busy);
    QCOMPARE(meeting.title, QStringLiteral("Планёрка"));
    // A full-day row names its last day: the vacation takes 25–27 November whole.
    const auto &vacation = busy.rows.at(0).intervals.at(1);
    QCOMPARE(vacation.kind, BusyKind::Absence);
    QCOMPARE(vacation.start, inMoscow(2026, 11, 25, 0));
    QCOMPARE(vacation.end, inMoscow(2026, 11, 28, 0));
    QCOMPARE(busy.rows.at(1).id, QStringLiteral("11"));
    QVERIFY(busy.rows.at(1).intervals.isEmpty());
    // The room's line carries the location the form chose, not the portal's own key.
    QCOMPARE(busy.rows.at(2).owner, BusyOwner::Room);
    QCOMPARE(busy.rows.at(2).id, QStringLiteral("calendar_77"));
    QCOMPARE(busy.rows.at(2).name, QStringLiteral("Переговорная у окна"));
    QCOMPARE(busy.rows.at(2).intervals.size(), 1);
    QCOMPARE(busy.rows.at(2).intervals.first().start, inMoscow(2026, 11, 24, 15));
    // The portal's planner limit and working day, as it sent them.
    QVERIFY(busy.limitExceeded);
    QCOMPARE(busy.maxPlannerUsers, 2);
    QCOMPARE(busy.workDayStart, QTime(9, 0));
    QCOMPARE(busy.workDayEnd, QTime(18, 30));
    QCOMPARE(busyWarning(busy, inMoscow(2026, 11, 24, 10, 30), inMoscow(2026, 11, 24, 15, 30)),
             QStringLiteral("Участник занят в это время: Ирина Смирнова\nПереговорная занята в это время"));

    // The settings are read once per account; an edited event is skipped by its id.
    auto edited = tuesdayQuery();
    edited.eventId = QStringLiteral("901");
    calendar->requestBusy(edited);
    QTRY_COMPARE(loaded.size(), 2);
    QCOMPARE(fixture.requestsFor(kSettingsPath).size(), 1);
    QCOMPARE(fixture.requestsFor(kPlannerAction).last().field(QStringLiteral("entryId")), QStringLiteral("901"));

    // A range that is not one fails without a request.
    QSignalSpy failed(calendar, &CalendarApi::loadFailed);
    const auto bad = calendar->requestBusy({});
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.first().value(0).toString(), bad);
    QCOMPARE(fixture.requestsFor(kPlannerAction).size(), 2);
}

void TestCloudCalendar::preparesAMeetingFromAChat()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    fixture.route(kChatMeetingPath, QByteArray(R"({"result":{"params":{"sliderId":"calendar:slider-1","createChatId":"91",
        "type":"user","ownerId":11,"participantsEntityList":[{"id":11,"entityId":"user"},{"id":22,"entityId":"user"},
        {"id":"7","entityId":"department"}],"entryDescription":"Из чата «Проект»"}}})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy prepared(calendar, &CalendarApi::chatMeetingPrepared);

    const auto request = calendar->prepareChatMeeting(QStringLiteral("chat91"));
    QTRY_COMPARE(prepared.size(), 1);
    QCOMPARE(prepared.first().value(0).toString(), request);
    const auto asked = fixture.requestsFor(kChatMeetingPath);
    QCOMPARE(asked.size(), 1);
    QCOMPARE(asked.first().field(QStringLiteral("CHAT_ID")), QStringLiteral("91"));
    const auto meeting = prepared.first().value(1).value<ChatMeetingDraft>();
    QCOMPARE(meeting.chatId, QStringLiteral("91"));
    QCOMPARE(meeting.attendees.size(), 2); // people only
    QCOMPARE(meeting.attendees.at(0).userId, QStringLiteral("11"));
    QCOMPARE(meeting.attendees.at(1).userId, QStringLiteral("22"));
    QCOMPARE(meeting.description, QStringLiteral("Из чата «Проект»"));

    // A private dialog: that person, no chat link, nothing asked.
    const auto direct = calendar->prepareChatMeeting(QStringLiteral("22"));
    QTRY_COMPARE(prepared.size(), 2);
    QCOMPARE(prepared.last().value(0).toString(), direct);
    const auto personal = prepared.last().value(1).value<ChatMeetingDraft>();
    QVERIFY(personal.chatId.isEmpty());
    QCOMPARE(personal.attendees.size(), 1);
    QCOMPARE(personal.attendees.first().userId, QStringLiteral("22"));
    QCOMPARE(fixture.requestsFor(kChatMeetingPath).size(), 1);

    // Anything else is not a chat of the portal.
    QSignalSpy failed(calendar, &CalendarApi::loadFailed);
    const auto bad = calendar->prepareChatMeeting(QStringLiteral("task-chat"));
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.first().value(0).toString(), bad);
}

void TestCloudCalendar::aMeetingFromAChatIsCreatedWithItsChatId()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    fixture.route(kEditAction, ajaxResult(kSaved));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);

    CalendarEvent draft;
    draft.sectionId = QStringLiteral("31");
    draft.name = QStringLiteral("Встреча по проекту");
    draft.start = inMoscow(2026, 11, 29, 10);
    draft.end = inMoscow(2026, 11, 29, 11);
    draft.timeZone = QStringLiteral("Europe/Moscow");
    draft.chatId = QStringLiteral("91");
    draft.attendees = {{QStringLiteral("11"), {}, AttendeeStatus::Pending}, {QStringLiteral("22"), {}, AttendeeStatus::Pending}};
    draft.attendeeCodes = {QStringLiteral("U11"), QStringLiteral("U22")};
    draft.isMeeting = true;
    calendar->createEvent(draft);
    QTRY_COMPARE(finished.size(), 1);
    auto saved = fixture.requestsFor(kEditAction);
    QCOMPARE(saved.size(), 1);
    QCOMPARE(saved.first().field(QStringLiteral("chat_id")), QStringLiteral("91"));
    QCOMPARE(saved.first().field(QStringLiteral("attendeesEntityList[1][id]")), QStringLiteral("22"));

    // An existing event's chat is its own meeting chat: an edit never sends it back.
    auto existing = meetingInvitation();
    existing.chatId = QStringLiteral("455");
    auto renamed = existing;
    renamed.name = QStringLiteral("Планёрка у окна");
    calendar->updateEvent(existing, renamed, RecurrenceScope::This);
    QTRY_COMPARE(finished.size(), 2);
    saved = fixture.requestsFor(kEditAction);
    QCOMPARE(saved.size(), 2);
    QVERIFY(!saved.last().form.hasQueryItem(QStringLiteral("chat_id")));
}

void TestCloudCalendar::portalCultureComesWithTheSessionAndGoesWithTheAccount()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    fixture.route(kSettingsPath, QByteArray(R"({"result":{"FORMAT_DATE":"DD/MM/YYYY","week_start":"SU","timezone":"Europe/Moscow",
        "work_time_start":"8","work_time_end":"17.30"}})"));
    CloudBackend backend(fixture.session(), true);
    // Nothing is known of the portal yet: the hardcoded values the client always had.
    QCOMPARE(backend.portalCulture(), PortalCulture());
    QSignalSpy changed(&backend, &Backend::portalCultureChanged);
    QVERIFY(startBackend(backend));
    QTRY_COMPARE(changed.size(), 1);
    const auto culture = backend.portalCulture();
    QCOMPARE(culture.dateFormat, QStringLiteral("dd/MM/yyyy"));
    QCOMPARE(culture.firstDayOfWeek(), Qt::Sunday);
    QCOMPARE(culture.zone, moscow());
    QCOMPARE(culture.workdayStart, QTime(8, 0));
    QCOMPARE(culture.workdayEnd, QTime(17, 30));
    QCOMPARE(fixture.requestsFor(kSettingsPath).size(), 1);

    CloudTestAccess::resetAccount(backend);
    QCOMPARE(backend.portalCulture(), PortalCulture());
    QCOMPARE(changed.size(), 2);
}

void TestCloudCalendar::plannerDatesFollowThePortalDateFormat()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    routeCalendar(fixture);
    fixture.route(kPlannerAction, ajaxResult(kPlanner));
    fixture.route(kSettingsPath, QByteArray(R"({"result":{"FORMAT_DATE":"MM/DD/YYYY"}})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    calendar->requestBusy(tuesdayQuery());
    QTRY_COMPARE(fixture.requestsFor(kPlannerAction).size(), 1);
    const auto asked = fixture.requestsFor(kPlannerAction);
    const auto &planner = asked.first();
    QCOMPARE(planner.field(QStringLiteral("dateFrom")), QStringLiteral("11/24/2026"));
    QCOMPARE(planner.field(QStringLiteral("dateTo")), QStringLiteral("11/25/2026"));
}

QTEST_GUILESS_MAIN(TestCloudCalendar)
#include "tst_cloud_calendar.moc"
