#include "cloud_fixture.h"

#include "cloud/calendar/cloud_calendar.h"

#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>
#include <QTimeZone>

#include <algorithm>

using namespace bx;
using namespace cloud_test;

// The calendar's wire forms beyond the common ones of tst_cloud_calendar: row variants the portal may send
// (string RRULE, BYDAY forms, every reminder kind, rooms, unknown zones), every editEntry field an event
// can carry, the tracked calendars of colleagues, calendar settings, and how each read fails. Stubs are
// written by hand after calendar-live.md and the research; names and ids are made up. The user is 11.

namespace {

const QString kSectionsAction = QStringLiteral("calendar.api.calendarajax.getSectionList");
const QString kEntriesAction = QStringLiteral("calendar.api.calendarentryajax.loadEntries");
const QString kEditAction = QStringLiteral("calendar.api.calendarentryajax.editEntry");
const QString kGetTracking = QStringLiteral("calendar.api.calendarajax.getTrackingSections");
const QString kSetTracking = QStringLiteral("calendar.api.calendarajax.setTrackingSections");
const QString kEditSection = QStringLiteral("calendar.api.calendarajax.editCalendarSection");
const QString kDeleteSection = QStringLiteral("calendar.api.calendarajax.deleteCalendarSection");
const QString kPlanner = QStringLiteral("calendar.api.calendarajax.updatePlanner");
const QString kCounters = QStringLiteral("calendar.api.calendarajax.updateCounters");
const QString kChatMeeting = QStringLiteral("/rest/im.chat.calendar.prepare.json");
const QByteArray kRefused = R"({"status":"error","data":null,"errors":[{"code":"ACCESS_DENIED","message":"Нет доступа"}]})";

const QByteArray kSections = R"({"sections":[
 {"ID":"31","NAME":"Мой календарь","CAL_TYPE":"user","OWNER_ID":"11","COLOR":"#9dcf00","ACTIVE":"Y","PERM":{"add":true,"edit":true}},
 {"ID":"44","NAME":"Календарь коллеги","CAL_TYPE":"user","OWNER_ID":"22","COLOR":"#f7a700","ACTIVE":"Y","SUPERPOSED":1,"PERM":{"edit":0}},
 {"ID":"77","NAME":"Переговорная у окна","CAL_TYPE":"location","OWNER_ID":"0","ACTIVE":"Y","PERM":{}}
]})";

// Row variants: a weekly series in the string form with two weekdays, BYDAY as an object and as an array,
// a monthly series with an end date, every reminder type, a room, a zone the system does not know.
const QByteArray kVariantEntries = R"({"entries":[
 {"ID":1001,"PARENT_ID":1001,"NAME":"Строка правила","SECT_ID":31,"DATE_FROM":"30.11.2026 10:00:00",
  "DATE_TO":"30.11.2026 11:00:00","DT_SKIP_TIME":false,"TZ_FROM":"Europe/Moscow","RRULE":"FREQ=WEEKLY;INTERVAL=2;BYDAY=MO,FR;broken",
  "ACCESSIBILITY":"quest","IMPORTANCE":"low","LOCATION":"calendar_77_5","IS_MEETING":1,
  "REMIND":[{"type":"hour","count":2},{"type":"day","count":"1"},{"type":"daybefore","time":600},
            {"type":"date","value":"29.11.2026 18:30:00"},{"type":"date","value":"когда-нибудь"},{"type":"week"}],
  "permissions":{"edit":"Y"}},
 {"ID":"1002","PARENT_ID":"1002","NAME":"Объект дней","SECTION_ID":"31","DATE_FROM":"01.12.2026 08:00:00",
  "DATE_TO":"","DT_LENGTH":5400,"DT_SKIP_TIME":"N","TZ_FROM":"Mars/Olympus","TZ_OFFSET_FROM":"7200",
  "RRULE":{"FREQ":"MONTHLY","INTERVAL":"0","BYDAY":{"1":"","TU":"TU"},"UNTIL":"31.03.2027"},
  "ACCESSIBILITY":"absent","PRIVATE_EVENT":"Y","RECURRENCE_ID":"0","MEETING":{"OPEN":"Y","HIDE_GUESTS":true,"CHAT_ID":"0"}},
 {"ID":"1003","PARENT_ID":"1003","NAME":"Массив дней","SECTION_ID":"31","DATE_FROM":"02.12.2026",
  "DATE_TO":"01.12.2026","DT_LENGTH":172800,"DT_SKIP_TIME":"Y","TZ_FROM":"",
  "RRULE":{"FREQ":"YEARLY","BYDAY":["SA","1SU"]},"ORIGINAL_DATE_FROM":"02.12.2026","RECURRENCE_ID":"999"},
 {"ID":"","NAME":"Без номера","DATE_FROM":"30.11.2026 10:00:00"},
 {"ID":"1004","NAME":"Без даты","DATE_FROM":""}
],"userIndex":{}})";

const CalendarRange kWeek{QDate(2026, 11, 29), QDate(2026, 12, 6), QTimeZone(QByteArrayLiteral("Europe/Moscow"))};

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
    calendar.requestEvents(range);
    if (loaded.isEmpty() && !loaded.wait())
        return {};
    return loaded.first().value(2).value<QVector<CalendarEvent>>();
}

const CalendarEvent *byId(const QVector<CalendarEvent> &events, const QString &id)
{
    const auto found = std::find_if(events.begin(), events.end(), [&](const CalendarEvent &e) { return e.id == id; });
    return found == events.end() ? nullptr : &*found;
}

QDateTime inMoscow(int year, int month, int day, int hour, int minute = 0)
{
    return QDateTime(QDate(year, month, day), QTime(hour, minute), QTimeZone(QByteArrayLiteral("Europe/Moscow")));
}

QStringList fieldValues(const Request &request, const QString &key)
{
    QStringList values;
    for (const auto &item : request.form.queryItems(QUrl::FullyDecoded)) {
        if (item.first == key)
            values.append(item.second);
    }
    return values;
}

} // namespace

class TestCloudCalendarWire : public CloudTestCase {
    Q_OBJECT

private slots:
    void decodesRowVariants();
    void sendsEveryFieldOfAnEvent();
    void turnsASeriesIntoOneEventAndBack();
    void tracksAndUntracksColleaguesCalendars();
    void changesAndDeletesCalendars();
    void readFailuresReachTheView();
    void editEntryRefusalsAreReadable();
    void busyReadsKindsAndRooms();
    void chatMeetingFromTheChatOnly();
    void pullOfSectionsCountersAndStatuses();
};

void TestCloudCalendarWire::decodesRowVariants()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kSectionsAction, ajaxResult(kSections));
    fixture.route(kEntriesAction, ajaxResult(kVariantEntries));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    const auto events = loadRange(*calendarOf(backend), kWeek);
    QCOMPARE(events.size(), 3);

    const auto *weekly = byId(events, QStringLiteral("1001"));
    QVERIFY(weekly);
    QCOMPARE(weekly->sectionId, QStringLiteral("31"));
    QCOMPARE(weekly->recurrence.frequency, RecurrenceFrequency::Weekly);
    QCOMPARE(weekly->recurrence.interval, 2);
    QCOMPARE(weekly->recurrence.byDay.size(), 2);
    QCOMPARE(weekly->recurrence.byDay.at(1).day, Qt::Friday);
    QCOMPARE(weekly->accessibility, EventAccessibility::Tentative);
    QCOMPARE(weekly->importance, EventImportance::Low);
    QCOMPARE(weekly->location, QStringLiteral("Переговорная у окна"));
    QVERIFY(!weekly->locationId.isEmpty());
    QVERIFY(weekly->isMeeting);
    QVERIFY(weekly->canEdit);
    QCOMPARE(weekly->reminders.size(), 4);
    QCOMPARE(weekly->reminders.at(0).kind, CalendarReminder::Kind::Hours);
    QCOMPARE(weekly->reminders.at(0).count, 2);
    QCOMPARE(weekly->reminders.at(1).kind, CalendarReminder::Kind::Days);
    QCOMPARE(weekly->reminders.at(2).kind, CalendarReminder::Kind::DayBefore);
    QCOMPARE(weekly->reminders.at(2).time, QTime(10, 0));
    QCOMPARE(weekly->reminders.at(3).kind, CalendarReminder::Kind::AtDate);
    QCOMPARE(weekly->reminders.at(3).moment, inMoscow(2026, 11, 29, 18, 30));

    const auto *monthly = byId(events, QStringLiteral("1002"));
    QVERIFY(monthly);
    // The zone is unknown: the row's own offset places the time; the missing end comes from the length.
    QCOMPARE(monthly->start.offsetFromUtc(), 7200);
    QCOMPARE(monthly->start.secsTo(monthly->end), 5400);
    QCOMPARE(monthly->recurrence.frequency, RecurrenceFrequency::Monthly);
    QCOMPARE(monthly->recurrence.interval, 1);
    QCOMPARE(monthly->recurrence.byDay.size(), 1);
    QCOMPARE(monthly->recurrence.byDay.first().day, Qt::Tuesday);
    QCOMPARE(monthly->recurrence.until.date(), QDate(2027, 3, 31));
    QCOMPARE(monthly->accessibility, EventAccessibility::Absent);
    QVERIFY(monthly->isPrivate);
    QVERIFY(monthly->recurrenceId.isEmpty());
    QVERIFY(monthly->meeting.open);
    QVERIFY(monthly->meeting.hideGuests);
    QVERIFY(monthly->chatId.isEmpty());

    const auto *yearly = byId(events, QStringLiteral("1003"));
    QVERIFY(yearly);
    QVERIFY(yearly->allDay);
    // DATE_TO before DATE_FROM: the length (two days) gives the last day.
    QCOMPARE(yearly->start.date(), QDate(2026, 12, 2));
    QCOMPARE(yearly->end.date(), QDate(2026, 12, 3));
    QCOMPARE(yearly->recurrence.byDay.size(), 2);
    QCOMPARE(yearly->recurrence.byDay.at(1).ordinal, 1);
    QCOMPARE(yearly->recurrenceId, QStringLiteral("999"));
    QCOMPARE(yearly->originalStart.date(), QDate(2026, 12, 2));
}

void TestCloudCalendarWire::sendsEveryFieldOfAnEvent()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kSectionsAction, ajaxResult(kSections));
    fixture.route(kEditAction, ajaxResult(R"({"entryId":"1203","eventIdList":["1203"]})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy calendars(calendar, &CalendarApi::calendarsLoaded);
    calendar->requestCalendars();
    QTRY_COMPARE(calendars.size(), 1);
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);

    // An all-day private meeting in a room, with every kind of reminder, a weekly rule with an end date,
    // all employees and a department invited.
    CalendarEvent draft;
    draft.name = QStringLiteral("Выездной день");
    draft.allDay = true;
    draft.start = QDateTime(QDate(2026, 12, 3), QTime(0, 0));
    draft.end = QDateTime(QDate(2026, 12, 3), QTime(0, 0));
    draft.isPrivate = true;
    draft.color = QStringLiteral("#ff5752");
    draft.locationId = QStringLiteral("calendar_77");
    draft.accessibility = EventAccessibility::Absent;
    draft.importance = EventImportance::High;
    draft.reminders = {{CalendarReminder::Kind::Hours, 1, {}, {}},
                       {CalendarReminder::Kind::Days, 2, {}, {}},
                       {CalendarReminder::Kind::DayBefore, 0, QTime(9, 30), {}},
                       {CalendarReminder::Kind::DayBefore, 0, QTime(), {}},
                       {CalendarReminder::Kind::AtDate, 0, {}, inMoscow(2026, 12, 1, 18)}};
    draft.recurrence.frequency = RecurrenceFrequency::Weekly;
    draft.recurrence.byDay = {{Qt::Thursday, 0}};
    draft.recurrence.until = QDateTime(QDate(2027, 2, 25), QTime(23, 59));
    draft.attendeeCodes = {QStringLiteral("UA"), QStringLiteral("DR5"), QStringLiteral("U22"), QStringLiteral("DRx"),
                           QStringLiteral("UA")};
    draft.meeting.reinvite = true;
    draft.meeting.allowInvite = true;
    draft.meeting.hideGuests = true;
    draft.chatId = QStringLiteral("455");
    calendar->createEvent(draft);
    QTRY_COMPARE(finished.size(), 1);

    const auto sent = fixture.requestsFor(kEditAction).last();
    QCOMPARE(sent.field(QStringLiteral("section")), QStringLiteral("31")); // the own editable calendar
    QCOMPARE(sent.field(QStringLiteral("date_from")), QStringLiteral("03.12.2026"));
    QCOMPARE(sent.field(QStringLiteral("date_to")), QStringLiteral("03.12.2026"));
    QCOMPARE(sent.field(QStringLiteral("skip_time")), QStringLiteral("Y"));
    QCOMPARE(sent.field(QStringLiteral("private_event")), QStringLiteral("Y"));
    QCOMPARE(sent.field(QStringLiteral("color")), QStringLiteral("#ff5752"));
    QCOMPARE(sent.field(QStringLiteral("location")), QStringLiteral("calendar_77"));
    QCOMPARE(sent.field(QStringLiteral("accessibility")), QStringLiteral("absent"));
    QCOMPARE(sent.field(QStringLiteral("importance")), QStringLiteral("high"));
    QCOMPARE(sent.field(QStringLiteral("reminder[0][type]")), QStringLiteral("hour"));
    QCOMPARE(sent.field(QStringLiteral("reminder[1][type]")), QStringLiteral("day"));
    QCOMPARE(sent.field(QStringLiteral("reminder[2][type]")), QStringLiteral("daybefore"));
    QCOMPARE(sent.field(QStringLiteral("reminder[2][before]")), QStringLiteral("1"));
    QCOMPARE(sent.field(QStringLiteral("reminder[2][time]")), QStringLiteral("570"));
    QCOMPARE(sent.field(QStringLiteral("reminder[3][time]")), QStringLiteral("0"));
    QCOMPARE(sent.field(QStringLiteral("reminder[4][type]")), QStringLiteral("date"));
    QVERIFY(sent.field(QStringLiteral("reminder[4][value]")).startsWith(QStringLiteral("01.12.2026")));
    QCOMPARE(sent.field(QStringLiteral("EVENT_RRULE[FREQ]")), QStringLiteral("WEEKLY"));
    QCOMPARE(fieldValues(sent, QStringLiteral("EVENT_RRULE[BYDAY][]")), QStringList{QStringLiteral("TH")});
    QCOMPARE(sent.field(QStringLiteral("EVENT_RRULE[UNTIL]")), QStringLiteral("25.02.2027"));
    QCOMPARE(sent.field(QStringLiteral("rrule_endson")), QStringLiteral("until"));
    QCOMPARE(sent.field(QStringLiteral("attendeesEntityList[0][entityId]")), QStringLiteral("meta-user"));
    QCOMPARE(sent.field(QStringLiteral("attendeesEntityList[0][id]")), QStringLiteral("all-users"));
    QCOMPARE(sent.field(QStringLiteral("attendeesEntityList[1][entityId]")), QStringLiteral("department"));
    QCOMPARE(sent.field(QStringLiteral("attendeesEntityList[1][id]")), QStringLiteral("5"));
    QCOMPARE(sent.field(QStringLiteral("attendeesEntityList[2][id]")), QStringLiteral("22"));
    QVERIFY(!sent.form.hasQueryItem(QStringLiteral("attendeesEntityList[3][id]")));
    QCOMPARE(sent.field(QStringLiteral("meeting_reinvite")), QStringLiteral("Y"));
    QCOMPARE(sent.field(QStringLiteral("allow_invite")), QStringLiteral("Y"));
    QCOMPARE(sent.field(QStringLiteral("hide_guests")), QStringLiteral("Y"));
    QCOMPARE(sent.field(QStringLiteral("chat_id")), QStringLiteral("455"));

    // Without codes the attendees list is used; a series without an end is "never".
    CalendarEvent plain;
    plain.name = QStringLiteral("Обед");
    plain.start = inMoscow(2026, 12, 4, 13);
    plain.end = inMoscow(2026, 12, 4, 14);
    plain.location = QStringLiteral("Кафе");
    plain.attendees = {{QStringLiteral("33"), {}, AttendeeStatus::Pending}};
    plain.recurrence.frequency = RecurrenceFrequency::Daily;
    calendar->createEvent(plain);
    QTRY_COMPARE(finished.size(), 2);
    const auto second = fixture.requestsFor(kEditAction).last();
    QCOMPARE(second.field(QStringLiteral("location")), QStringLiteral("Кафе"));
    QCOMPARE(second.field(QStringLiteral("attendeesEntityList[0][id]")), QStringLiteral("33"));
    QCOMPARE(second.field(QStringLiteral("rrule_endson")), QStringLiteral("never"));
    QVERIFY(!second.form.hasQueryItem(QStringLiteral("chat_id")));
}

void TestCloudCalendarWire::turnsASeriesIntoOneEventAndBack()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kSectionsAction, ajaxResult(kSections));
    fixture.route(kEditAction, ajaxResult(R"({"entryId":1001,"eventIdList":[]})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);

    CalendarEvent series;
    series.id = QStringLiteral("1001");
    series.sectionId = QStringLiteral("31");
    series.name = QStringLiteral("Планёрка");
    series.start = inMoscow(2026, 11, 30, 10);
    series.end = inMoscow(2026, 11, 30, 11);
    series.timeZone = QStringLiteral("Europe/Moscow");
    series.recurrence.frequency = RecurrenceFrequency::Weekly;
    auto single = series;
    single.recurrence = RecurrenceRule{};
    calendar->updateEvent(series, single, RecurrenceScope::All);
    QTRY_COMPARE(finished.size(), 1);
    auto sent = fixture.requestsFor(kEditAction).last();
    QCOMPARE(sent.field(QStringLiteral("EVENT_RRULE[FREQ]")), QStringLiteral("NONE"));
    QCOMPARE(sent.field(QStringLiteral("rec_edit_mode")), QStringLiteral("all"));

    // A single event without a zone of its own is written in the system zone.
    auto floating = single;
    floating.id = QStringLiteral("1005");
    floating.timeZone.clear();
    calendar->updateEvent(floating, floating, RecurrenceScope::All);
    QTRY_COMPARE(finished.size(), 2);
    sent = fixture.requestsFor(kEditAction).last();
    QCOMPARE(sent.field(QStringLiteral("tz_from")), QString::fromUtf8(QTimeZone::systemTimeZoneId()));
    QVERIFY(!sent.form.hasQueryItem(QStringLiteral("EVENT_RRULE[FREQ]")));
}

void TestCloudCalendarWire::tracksAndUntracksColleaguesCalendars()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kSectionsAction, ajaxResult(kSections));
    fixture.route(kGetTracking, [](const Request &request) -> QByteArray {
        if (request.field(QStringLiteral("userIdList[]")) == QLatin1String("23"))
            return ajaxResult(R"({"sections":[{"ID":"44"}]})"); // already shown
        if (request.field(QStringLiteral("userIdList[]")) == QLatin1String("24"))
            return kRefused;
        return ajaxResult(R"({"sections":[{"ID":"55"},{"ID":""},{"ID":"44"}]})");
    });
    fixture.route(kSetTracking, ajaxResult("true"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);
    QSignalSpy failed(calendar, &CalendarApi::actionFailed);
    QSignalSpy changed(calendar, &CalendarApi::calendarsChanged);

    calendar->trackUserCalendars(QStringLiteral("  "));
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.last().value(2).toString(), QStringLiteral("Выберите сотрудника"));

    // The calendars are not read yet: they are read first, then the colleague's are added to the shown ones.
    const auto track = calendar->trackUserCalendars(QStringLiteral("22"));
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(finished.last().value(0).toString(), track);
    QCOMPARE(finished.last().value(1).value<CalendarAction>(), CalendarAction::TrackUserCalendars);
    QCOMPARE(fieldValues(fixture.requestsFor(kSetTracking).last(), QStringLiteral("sections[]")),
             (QStringList{QStringLiteral("44"), QStringLiteral("55")}));
    QVERIFY(!changed.isEmpty());

    calendar->trackUserCalendars(QStringLiteral("23"));
    QTRY_COMPARE(failed.size(), 2);
    QCOMPARE(failed.last().value(2).toString(), QStringLiteral("Календари сотрудника недоступны или уже добавлены"));
    calendar->trackUserCalendars(QStringLiteral("24"));
    QTRY_COMPARE(failed.size(), 3);

    calendar->untrackCalendar(QStringLiteral("31"));
    QTRY_COMPARE(failed.size(), 4);
    QCOMPARE(failed.last().value(2).toString(), QStringLiteral("Календарь не добавлен к вашим"));
    const auto untrack = calendar->untrackCalendar(QStringLiteral("44"));
    QTRY_COMPARE(finished.size(), 2);
    QCOMPARE(finished.last().value(0).toString(), untrack);
    QCOMPARE(fieldValues(fixture.requestsFor(kSetTracking).last(), QStringLiteral("sections[]")), QStringList{});
    QVERIFY(!fixture.requestsFor(kSetTracking).last().field(QStringLiteral("requestUid")).isEmpty());
}

void TestCloudCalendarWire::changesAndDeletesCalendars()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kSectionsAction, ajaxResult(kSections));
    fixture.route(kEntriesAction, ajaxResult(kVariantEntries));
    fixture.route(kEditSection, ajaxResult("{}"));
    fixture.route(kDeleteSection, ajaxResult("true"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QCOMPARE(loadRange(*calendar, kWeek).size(), 3);
    QSignalSpy finished(calendar, &CalendarApi::actionFinished);
    QSignalSpy failed(calendar, &CalendarApi::actionFailed);
    QSignalSpy removed(calendar, &CalendarApi::eventsRemoved);

    calendar->updateCalendar(QStringLiteral("99"), QStringLiteral("Имя"), QString());
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.last().value(2).toString(), QStringLiteral("Календарь не найден"));
    calendar->updateCalendar(QStringLiteral("31"), QStringLiteral("  "), QString());
    QTRY_COMPARE(failed.size(), 2);
    QCOMPARE(failed.last().value(2).toString(), QStringLiteral("Введите название календаря"));

    calendar->updateCalendar(QStringLiteral("31"), QStringLiteral(" Личный "), QStringLiteral("#000000"));
    QTRY_COMPARE(finished.size(), 1);
    auto sent = fixture.requestsFor(kEditSection).last();
    QCOMPARE(sent.field(QStringLiteral("name")), QStringLiteral("Личный"));
    QVERIFY(!sent.form.hasQueryItem(QStringLiteral("customization")));
    // A colleague's calendar changes only how it looks here.
    calendar->updateCalendar(QStringLiteral("44"), QStringLiteral("Коллега"), QStringLiteral("#111111"));
    QTRY_COMPARE(finished.size(), 2);
    QCOMPARE(fixture.requestsFor(kEditSection).last().field(QStringLiteral("customization")), QStringLiteral("Y"));

    calendar->deleteCalendar(QStringLiteral("99"));
    QTRY_COMPARE(failed.size(), 3);
    calendar->deleteCalendar(QStringLiteral("31"));
    QTRY_COMPARE(finished.size(), 3);
    QCOMPARE(removed.size(), 1);
    QCOMPARE(removed.first().first().toStringList().size(), 3); // every loaded event of the calendar
    calendar->deleteCalendar(QStringLiteral("44")); // nothing of it was loaded
    QTRY_COMPARE(finished.size(), 4);
    QCOMPARE(removed.size(), 1);
}

void TestCloudCalendarWire::readFailuresReachTheView()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kSectionsAction, ajaxResult(R"({"sections":{}})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy failed(calendar, &CalendarApi::loadFailed);
    QSignalSpy shape(&backend, &Backend::failed);

    calendar->requestCalendars();
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.last().value(1).toString(), QStringLiteral("Портал вернул календари в другом формате"));
    QVERIFY(!shape.isEmpty());

    fixture.route(kSectionsAction, kRefused);
    calendar->requestEvents(kWeek);
    QTRY_COMPARE(failed.size(), 2);

    calendar->requestEvents(CalendarRange{});
    QTRY_COMPARE(failed.size(), 3);
    QCOMPARE(failed.last().value(1).toString(), QStringLiteral("Неверный диапазон дат"));

    fixture.route(kSectionsAction, ajaxResult(kSections));
    fixture.route(kEntriesAction, ajaxResult(R"({"entries":{}})"));
    calendar->requestEvents(kWeek);
    QTRY_COMPARE(failed.size(), 4);
    QCOMPARE(failed.last().value(1).toString(), QStringLiteral("Портал вернул события календаря в другом формате"));
    fixture.route(kEntriesAction, kRefused);
    calendar->requestEvents(kWeek);
    QTRY_COMPARE(failed.size(), 5);
}

void TestCloudCalendarWire::editEntryRefusalsAreReadable()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kSectionsAction, ajaxResult(kSections));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy failed(calendar, &CalendarApi::actionFailed);

    CalendarEvent draft;
    draft.sectionId = QStringLiteral("31");
    draft.name = QStringLiteral("Встреча");
    draft.start = inMoscow(2026, 12, 4, 10);
    draft.end = inMoscow(2026, 12, 4, 9); // ends before it starts
    calendar->createEvent(draft);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.last().value(2).toString(), QStringLiteral("Укажите корректные дату и время события"));
    QVERIFY(fixture.requestsFor(kEditAction).isEmpty());
    draft.end = inMoscow(2026, 12, 4, 11);

    // Not JSON: the HTTP status is named.
    fixture.route(kEditAction, QByteArray("<html>oops</html>"));
    calendar->createEvent(draft);
    QTRY_COMPARE(failed.size(), 2);
    QVERIFY(failed.last().value(2).toString().startsWith(QStringLiteral("Портал отклонил действие или вернул другой формат")));

    // Success without the saved event's id.
    fixture.route(kEditAction, ajaxResult(R"({"entryId":0,"eventIdList":["0",""]})"));
    QSignalSpy shape(&backend, &Backend::failed);
    calendar->createEvent(draft);
    QTRY_COMPARE(failed.size(), 3);
    QVERIFY(failed.last().value(2).toString().startsWith(QStringLiteral("Портал не подтвердил сохранение события")));

    CalendarEvent missing;
    calendar->deleteEvent(missing, RecurrenceScope::All);
    QTRY_COMPARE(failed.size(), 4);
    QCOMPARE(failed.last().value(2).toString(), QStringLiteral("Событие не найдено"));
}

void TestCloudCalendarWire::busyReadsKindsAndRooms()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kPlanner, ajaxResult(R"({"entries":[{"type":"user","id":"11","name":"Анна"},
        {"type":"room","id":"room_77","name":"Переговорная"},{"type":"group","id":"5"},{"type":"user","id":""}],
        "accessibility":{"11":[{"dateFrom":"04.12.2026 10:00","dateTo":"04.12.2026 11:00","accessibility":"quest","name":"Созвон"},
                               {"dateFrom":"04.12.2026 12:00","dateTo":"04.12.2026 13:00","accessibility":"absent"},
                               {"dateFrom":"04.12.2026 09:00","dateTo":"04.12.2026 09:30","accessibility":"tentative"},
                               {"dateFrom":"04.12.2026 15:00","dateTo":"04.12.2026 14:00"},
                               {"dateFrom":"","dateTo":""}],
                         "room_77":[{"dateFrom":"04.12.2026","dateTo":"04.12.2026","isFullDay":true}]},
        "plannerLimitExceeded":false,"maxPlannerUsers":"25"})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy loaded(calendar, &CalendarApi::busyLoaded);
    QSignalSpy failed(calendar, &CalendarApi::loadFailed);

    CalendarBusyQuery query;
    query.userIds = {QStringLiteral("11")};
    query.from = inMoscow(2026, 12, 4, 0);
    query.to = inMoscow(2026, 12, 4, 18);
    query.zone = QStringLiteral("Europe/Moscow");
    query.eventId = QStringLiteral("1001");
    calendar->requestBusy(query);
    QTRY_COMPARE(loaded.size(), 1);
    const auto busy = loaded.first().value(1).value<CalendarBusy>();
    QCOMPARE(busy.maxPlannerUsers, 25);
    QCOMPARE(busy.rows.size(), 2);
    QCOMPARE(busy.rows.at(0).intervals.size(), 3);
    QCOMPARE(busy.rows.at(0).intervals.at(0).kind, BusyKind::Tentative); // sorted: 09:00 first
    QCOMPARE(busy.rows.at(0).intervals.at(1).kind, BusyKind::Tentative);
    QCOMPARE(busy.rows.at(0).intervals.at(2).kind, BusyKind::Away);
    QCOMPARE(busy.rows.at(1).owner, BusyOwner::Room);
    QCOMPARE(busy.rows.at(1).id, QStringLiteral("room_77")); // no room chosen by the form: the portal's key
    QCOMPARE(busy.rows.at(1).intervals.size(), 1);
    const auto sent = fixture.requestsFor(kPlanner).last();
    QCOMPARE(sent.field(QStringLiteral("entryId")), QStringLiteral("1001"));
    QCOMPARE(sent.field(QStringLiteral("dateTo")), QStringLiteral("05.12.2026"));

    // The form chose a room; the range ends at midnight.
    query.roomId = QStringLiteral("calendar_77");
    query.to = inMoscow(2026, 12, 5, 0);
    calendar->requestBusy(query);
    QTRY_COMPARE(loaded.size(), 2);
    QCOMPARE(loaded.last().value(1).value<CalendarBusy>().rows.at(1).id, QStringLiteral("calendar_77"));
    QCOMPARE(fixture.requestsFor(kPlanner).last().field(QStringLiteral("location")), QStringLiteral("calendar_77"));
    QCOMPARE(fixture.requestsFor(kPlanner).last().field(QStringLiteral("dateTo")), QStringLiteral("05.12.2026"));

    fixture.route(kPlanner, ajaxResult(R"({"entries":{}})"));
    calendar->requestBusy(query);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.last().value(1).toString(), QStringLiteral("Портал вернул занятость в другом формате"));
    fixture.route(kPlanner, kRefused);
    calendar->requestBusy(query);
    QTRY_COMPARE(failed.size(), 2);
    calendar->requestBusy(CalendarBusyQuery{});
    QTRY_COMPARE(failed.size(), 3);
    QCOMPARE(failed.last().value(1).toString(), QStringLiteral("Неверный диапазон дат"));
}

void TestCloudCalendarWire::chatMeetingFromTheChatOnly()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kChatMeeting, QByteArray(R"({"result":{"createChatId":0,"participantsEntityList":[
        {"id":"22","entityId":"user"},{"id":"22","entityId":"user"},{"id":"5","entityId":"department"},{"id":""}],
        "entryDescription":"Из чата"}})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy prepared(calendar, &CalendarApi::chatMeetingPrepared);
    QSignalSpy failed(calendar, &CalendarApi::loadFailed);

    calendar->prepareChatMeeting(QStringLiteral("chat91"));
    QTRY_COMPARE(prepared.size(), 1);
    const auto meeting = prepared.first().value(1).value<ChatMeetingDraft>();
    QCOMPARE(meeting.chatId, QStringLiteral("91")); // no chat of its own: the chat itself
    QCOMPARE(meeting.attendees.size(), 1);
    QCOMPARE(meeting.description, QStringLiteral("Из чата"));

    calendar->prepareChatMeeting(QStringLiteral("22"));
    QTRY_COMPARE(prepared.size(), 2);
    QCOMPARE(prepared.last().value(1).value<ChatMeetingDraft>().attendees.first().userId, QStringLiteral("22"));

    calendar->prepareChatMeeting(QStringLiteral("sg5"));
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.last().value(1).toString(), QStringLiteral("Встречу можно создать только из чата портала"));

    fixture.route(kChatMeeting, QByteArray(R"({"result":"нет"})"));
    calendar->prepareChatMeeting(QStringLiteral("chat91"));
    QTRY_COMPARE(failed.size(), 2);
    QCOMPARE(failed.last().value(1).toString(), QStringLiteral("Портал вернул данные встречи в другом формате"));
    fixture.route(kChatMeeting, QByteArray(R"({"error":"ACCESS_DENIED","error_description":"Нет доступа"})"));
    calendar->prepareChatMeeting(QStringLiteral("chat91"));
    QTRY_COMPARE(failed.size(), 3);
}

void TestCloudCalendarWire::pullOfSectionsCountersAndStatuses()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kSectionsAction, ajaxResult(kSections));
    fixture.route(kCounters, ajaxResult(R"({"counters":{"invitation":{"value":4}}})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = calendarOf(backend);
    QSignalSpy calendars(calendar, &CalendarApi::calendarsLoaded);
    calendar->requestCalendars(); // learns the current user
    QTRY_COMPARE(calendars.size(), 1);
    QSignalSpy changed(calendar, &CalendarApi::eventsChanged);
    QSignalSpy sections(calendar, &CalendarApi::calendarsChanged);
    QSignalSpy counted(calendar, &CloudCalendar::invitationCountChanged);
    const auto module = QStringLiteral("calendar");

    // The user answered an invitation elsewhere: the events and the invitation count are read again.
    fixture.pushIm(QStringLiteral("c1"), QStringLiteral("set_meeting_status"),
                   {{"fields", QJsonObject{{"USER_ID", "11"}}}}, 0, module);
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(changed.size(), 1);
    QTRY_COMPARE(counted.size(), 1);
    QCOMPARE(counted.last().first().toInt(), 4);

    fixture.pushIm(QStringLiteral("c2"), QStringLiteral("delete_section"), {{"fields", QJsonObject{}}}, 0, module);
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(sections.size(), 1);
    QCOMPARE(changed.size(), 2);

    // A counter change without its value: the count is asked.
    fixture.route(kCounters, ajaxResult(R"({"counters":{"invitation":{"value":1}}})"));
    fixture.pushIm(QStringLiteral("c3"), QStringLiteral("update_user_counters"), {{"counters", QJsonObject{}}}, 0, module);
    QVERIFY(fixture.waitForPullDelivery());
    QTRY_COMPARE(counted.size(), 2);
    QCOMPARE(counted.last().first().toInt(), 1);
}

QTEST_MAIN(TestCloudCalendarWire)
#include "tst_cloud_calendar_wire.moc"
