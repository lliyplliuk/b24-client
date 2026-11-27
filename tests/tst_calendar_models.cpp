#include "core/calendar/calendar_models.h"
#include "core/calendar/calendar_refusal.h"

#include <QTest>
#include <QTimeZone>

#include <ctime>

using namespace bx;

namespace {

CalendarEvent timed(const QString &id, const QString &parentId, const QDateTime &start, int minutes)
{
    CalendarEvent event;
    event.id = id;
    event.parentId = parentId;
    event.start = start;
    event.end = start.addSecs(60 * minutes);
    return event;
}

QDateTime utc(int day, int hour, int minute = 0)
{
    return QDateTime(QDate(2026, 11, day), QTime(hour, minute), Qt::UTC);
}

} // namespace

class CalendarModelsTest final : public QObject {
    Q_OBJECT
private slots:
    void seriesIdPrefersParent()
    {
        QCOMPARE(timed("901", "900", utc(27, 7), 30).seriesId(), QStringLiteral("900"));
        QCOMPARE(timed("900", {}, utc(27, 7), 30).seriesId(), QStringLiteral("900"));
    }

    void attendeeCopiesShareInstanceKey()
    {
        const auto organizer = timed("900", "900", utc(27, 7), 30);
        const auto attendee = timed("901", "900", utc(27, 7), 30);
        QCOMPARE(attendee.instanceKey(), organizer.instanceKey());
        QCOMPARE(attendee.instanceKey(), calendarInstanceKey(QStringLiteral("900"), utc(27, 7)));
    }

    void occurrencesOfOneSeriesDiffer()
    {
        const auto friday = timed("900", {}, utc(27, 7), 30);
        const auto previousFriday = timed("900", {}, utc(20, 7), 30); // same id, other start
        QVERIFY(friday.instanceKey() != previousFriday.instanceKey());
        QVERIFY(friday.instanceKey() != timed("900", {}, utc(27, 8), 30).instanceKey());
    }

    void instanceKeyIgnoresTheZoneTheStartIsWrittenIn()
    {
        const QDateTime moscow(QDate(2026, 11, 27), QTime(10, 0), QTimeZone("Europe/Moscow"));
        QCOMPARE(timed("900", {}, moscow, 30).instanceKey(), timed("900", {}, utc(27, 7), 30).instanceKey());
    }

    void allDayKeyUsesTheFloatingDate()
    {
        CalendarEvent tokyo;
        tokyo.id = QStringLiteral("700");
        tokyo.allDay = true;
        tokyo.start = QDateTime(QDate(2026, 11, 27), QTime(0, 0), QTimeZone("Asia/Tokyo"));
        tokyo.end = tokyo.start;
        auto losAngeles = tokyo;
        losAngeles.start = QDateTime(QDate(2026, 11, 27), QTime(0, 0), QTimeZone("America/Los_Angeles"));
        QCOMPARE(tokyo.instanceKey(), QStringLiteral("700@2026-11-27"));
        QCOMPARE(losAngeles.instanceKey(), tokyo.instanceKey());
        QCOMPARE(tokyo.instanceKey(), calendarInstanceKey(QStringLiteral("700"), QDate(2026, 11, 27)));
    }

    void allDayKeySurvivesAViewerZoneChange()
    {
        const QByteArray saved = qgetenv("TZ");
        qputenv("TZ", "Europe/Moscow");
        tzset();
        CalendarEvent holiday;
        holiday.id = QStringLiteral("701");
        holiday.allDay = true;
        holiday.start = QDateTime(QDate(2026, 11, 27), QTime(0, 0));
        holiday.end = holiday.start;
        const auto before = holiday.instanceKey();
        qputenv("TZ", "America/New_York");
        tzset();
        const auto after = holiday.instanceKey();
        const CalendarRange day{QDate(2026, 11, 27), QDate(2026, 11, 28)};
        const bool visible = day.overlaps(holiday);
        if (saved.isEmpty())
            qunsetenv("TZ");
        else
            qputenv("TZ", saved);
        tzset();
        QCOMPARE(after, before);
        QCOMPARE(after, QStringLiteral("701@2026-11-27"));
        QVERIFY(visible);
    }

    void allDayEndIsTheLastDayInclusive()
    {
        CalendarEvent oneDay;
        oneDay.allDay = true;
        oneDay.start = QDateTime(QDate(2026, 11, 27), QTime(0, 0));
        oneDay.end = oneDay.start;
        QCOMPARE(oneDay.lastDay(), QDate(2026, 11, 27));
        QVERIFY(CalendarRange({QDate(2026, 11, 27), QDate(2026, 11, 28)}).overlaps(oneDay));
        QVERIFY(!CalendarRange({QDate(2026, 11, 28), QDate(2026, 11, 29)}).overlaps(oneDay));

        auto twoDays = oneDay;
        twoDays.end = QDateTime(QDate(2026, 11, 28), QTime(0, 0));
        QCOMPARE(twoDays.lastDay(), QDate(2026, 11, 28));
        QVERIFY(CalendarRange({QDate(2026, 11, 28), QDate(2026, 11, 29)}).overlaps(twoDays));

        QCOMPARE(timed("1", {}, QDateTime(QDate(2026, 11, 27), QTime(23, 0)), 60).lastDay(), QDate(2026, 11, 27));
        QCOMPARE(timed("1", {}, QDateTime(QDate(2026, 11, 27), QTime(23, 0)), 120).lastDay(), QDate(2026, 11, 28));
        QCOMPARE(timed("1", {}, QDateTime(QDate(2026, 11, 27), QTime(10, 0)), 0).lastDay(), QDate(2026, 11, 27));
    }

    void rangeFollowsDaylightSavingTransitions()
    {
        const QTimeZone berlin("Europe/Berlin");
        // 25 October 2026: clocks go back, the day lasts 25 hours.
        const CalendarRange autumn{QDate(2026, 10, 25), QDate(2026, 10, 26), berlin};
        QCOMPARE(autumn.startMoment().secsTo(autumn.endMoment()), qint64(25 * 3600));
        const QDateTime lateEvening(QDate(2026, 10, 25), QTime(22, 30), Qt::UTC); // 23:30 CET
        QVERIFY(autumn.overlaps(timed("1", {}, lateEvening, 30)));
        const QDateTime nextMidnight(QDate(2026, 10, 25), QTime(23, 0), Qt::UTC); // 00:00 CET on the 26th
        QVERIFY(!autumn.overlaps(timed("2", {}, nextMidnight, 30)));
        // 29 March 2026: clocks go forward, the day lasts 23 hours.
        const CalendarRange spring{QDate(2026, 3, 29), QDate(2026, 3, 30), berlin};
        QCOMPARE(spring.startMoment().secsTo(spring.endMoment()), qint64(23 * 3600));
        QVERIFY(!spring.overlaps(timed("3", {}, QDateTime(QDate(2026, 3, 29), QTime(22, 0), Qt::UTC), 30)));

        // Weekly 10:00 Berlin across the change: different UTC offsets, distinct and stable keys.
        const QDateTime before(QDate(2026, 10, 22), QTime(10, 0), berlin);
        const QDateTime after(QDate(2026, 10, 29), QTime(10, 0), berlin);
        QCOMPARE(before.secsTo(after), qint64(7 * 24 * 3600 + 3600));
        QVERIFY(timed("9", {}, before, 30).instanceKey() != timed("9", {}, after, 30).instanceKey());
        QCOMPARE(timed("9", {}, after, 30).instanceKey(),
                 calendarInstanceKey(QStringLiteral("9"), after.toUTC()));
        QVERIFY(!(autumn == CalendarRange({QDate(2026, 10, 25), QDate(2026, 10, 26)})));
    }

    void weekdayOccurrenceCodes()
    {
        QCOMPARE(weekdayOccurrenceFromCode(QStringLiteral("MO")), WeekdayOccurrence({Qt::Monday, 0}));
        QCOMPARE(weekdayOccurrenceFromCode(QStringLiteral("2MO")), WeekdayOccurrence({Qt::Monday, 2}));
        QCOMPARE(weekdayOccurrenceFromCode(QStringLiteral("-1FR")), WeekdayOccurrence({Qt::Friday, -1}));
        QCOMPARE(weekdayOccurrenceFromCode(QStringLiteral("+3su")), WeekdayOccurrence({Qt::Sunday, 3}));
        QVERIFY(!weekdayOccurrenceFromCode(QStringLiteral("XX")));
        QVERIFY(!weekdayOccurrenceFromCode(QStringLiteral("0MO")));
        QVERIFY(!weekdayOccurrenceFromCode(QStringLiteral("")));
        for (const auto &code : {QStringLiteral("TU"), QStringLiteral("2WE"), QStringLiteral("-1SA")})
            QCOMPARE(weekdayOccurrenceCode(*weekdayOccurrenceFromCode(code)), code);
    }

    void recurrenceRuleCarriesMonthlyAndYearlyParts()
    {
        RecurrenceRule rule;
        rule.frequency = RecurrenceFrequency::Yearly;
        rule.byMonth = {3};
        rule.byDay = {{Qt::Sunday, -1}};
        rule.until = QDateTime(QDate(2030, 1, 1), QTime(0, 0), Qt::UTC);
        auto other = rule;
        QCOMPARE(other, rule);
        other.byMonthDay = {15};
        QVERIFY(!(other == rule));
    }

    void attendeeStatusCodes()
    {
        QCOMPARE(attendeeStatusFromCode(QStringLiteral("Y")), AttendeeStatus::Accepted);
        QCOMPARE(attendeeStatusFromCode(QStringLiteral("N")), AttendeeStatus::Declined);
        QCOMPARE(attendeeStatusFromCode(QStringLiteral("Q")), AttendeeStatus::Pending);
        QCOMPARE(attendeeStatusFromCode(QStringLiteral("H")), AttendeeStatus::Host);
        QCOMPARE(attendeeStatusFromCode(QStringLiteral("y")), AttendeeStatus::Accepted);
        QCOMPARE(attendeeStatusFromCode(QStringLiteral("?")), AttendeeStatus::Unknown);
        for (auto status : {AttendeeStatus::Accepted, AttendeeStatus::Declined, AttendeeStatus::Pending, AttendeeStatus::Host})
            QCOMPARE(attendeeStatusFromCode(attendeeStatusCode(status)), status);
        QVERIFY(attendeeStatusCode(AttendeeStatus::Unknown).isEmpty());
    }

    void invitationIsAPendingMeeting()
    {
        auto event = timed("901", "900", utc(27, 7), 30);
        event.myStatus = AttendeeStatus::Pending;
        QVERIFY(!event.isInvitation());
        event.isMeeting = true;
        QVERIFY(event.isInvitation());
        event.myStatus = AttendeeStatus::Accepted;
        QVERIFY(!event.isInvitation());
    }

    void rangeOverlapsTimedEvents()
    {
        const CalendarRange thursday{QDate(2026, 11, 26), QDate(2026, 11, 27)};
        QVERIFY(thursday.isValid());
        QVERIFY(!CalendarRange({QDate(2026, 11, 27), QDate(2026, 11, 27)}).isValid());

        const QDateTime local(QDate(2026, 11, 26), QTime(10, 0));
        QVERIFY(thursday.overlaps(timed("1", {}, local, 60)));
        // Ends exactly at midnight: belongs to Thursday only.
        const QDateTime evening(QDate(2026, 11, 26), QTime(23, 0));
        QVERIFY(thursday.overlaps(timed("2", {}, evening, 60)));
        QVERIFY(!CalendarRange({QDate(2026, 11, 27), QDate(2026, 11, 28)}).overlaps(timed("2", {}, evening, 60)));
        // Starts the day before and runs into Thursday.
        QVERIFY(thursday.overlaps(timed("3", {}, QDateTime(QDate(2026, 11, 25), QTime(22, 0)), 180)));
        QVERIFY(!thursday.overlaps(timed("4", {}, QDateTime(QDate(2026, 11, 27), QTime(0, 0)), 30)));
        // A zero-length event at the start of the range is in it.
        QVERIFY(thursday.overlaps(timed("5", {}, QDateTime(QDate(2026, 11, 26), QTime(0, 0)), 0)));
    }

    void rangeOverlapsAllDayEventsIncludingTheirEndDay()
    {
        CalendarEvent trip;
        trip.id = QStringLiteral("7");
        trip.allDay = true;
        trip.start = QDateTime(QDate(2026, 11, 24), QTime(0, 0));
        trip.end = QDateTime(QDate(2026, 11, 26), QTime(0, 0));
        QVERIFY(CalendarRange({QDate(2026, 11, 26), QDate(2026, 11, 27)}).overlaps(trip));
        QVERIFY(CalendarRange({QDate(2026, 11, 20), QDate(2026, 11, 25)}).overlaps(trip));
        QVERIFY(!CalendarRange({QDate(2026, 11, 27), QDate(2026, 11, 28)}).overlaps(trip));
        QVERIFY(!CalendarRange({QDate(2026, 11, 20), QDate(2026, 11, 24)}).overlaps(trip));
    }

    void refusalCodesReadAsPlainReasons()
    {
        QCOMPARE(calendarRefusalText(QStringLiteral("edit_entry_location_busy"), QStringLiteral("LOCATION_BUSY")),
                 QStringLiteral("Переговорная занята в это время"));
        QCOMPARE(calendarRefusalText(QStringLiteral("edit_entry_location_busy_recurrence")),
                 QStringLiteral("Переговорная занята в одно из повторений события"));
        QCOMPARE(calendarRefusalText(QStringLiteral("edit_entry_max_attendees_reached")),
                 QStringLiteral("Слишком много участников для одного события"));
        QCOMPARE(calendarRefusalText(QStringLiteral("edit_entry_access_denied")),
                 QStringLiteral("Нет прав на изменение события"));
        // The busy attendee is named by the portal's message: it follows the reason.
        QCOMPARE(calendarRefusalText(QStringLiteral("edit_entry_user_busy"), QStringLiteral("Ирина Петрова")),
                 QStringLiteral("Участник занят в это время: Ирина Петрова"));
        QCOMPARE(calendarRefusalText(QStringLiteral("edit_entry_user_busy")), QStringLiteral("Участник занят в это время"));
        // Unknown codes: the portal's message, or a general text.
        QCOMPARE(calendarRefusalText(QStringLiteral("edit_entry_save"), QStringLiteral("Ошибка сохранения")),
                 QStringLiteral("Ошибка сохранения"));
        QCOMPARE(calendarRefusalText(QStringLiteral("something_new")), QStringLiteral("Не удалось сохранить событие"));
        QCOMPARE(calendarRefusalText({}), QStringLiteral("Не удалось сохранить событие"));
    }

    void roomLocationIdNamesTheRoomCalendar()
    {
        QCOMPARE(roomLocationId(QStringLiteral("4")), QStringLiteral("calendar_4"));
    }

    void seriesExceptionsComeFromExdateOrLoadedExceptions()
    {
        auto occurrence = timed(QStringLiteral("900"), {}, utc(27, 7), 30);
        occurrence.recurrence.frequency = RecurrenceFrequency::Daily;
        auto sibling = timed(QStringLiteral("900"), {}, utc(28, 7), 30);
        sibling.recurrence = occurrence.recurrence;
        auto other = timed(QStringLiteral("777"), {}, utc(27, 9), 30);
        QVERIFY(!seriesHasExceptions(occurrence, {occurrence, sibling, other}));

        // EXDATE of the occurrence itself, or of another loaded occurrence of the series.
        auto excluded = occurrence;
        excluded.excludedDates = {QDate(2026, 11, 29)};
        QVERIFY(seriesHasExceptions(excluded, {}));
        auto excludedSibling = sibling;
        excludedSibling.excludedDates = {QDate(2026, 11, 29)};
        QVERIFY(seriesHasExceptions(occurrence, {occurrence, excludedSibling}));

        // An exception: an event of its own whose RECURRENCE_ID is the series.
        auto exception = timed(QStringLiteral("901"), {}, utc(29, 12), 30);
        exception.recurrenceId = QStringLiteral("900");
        exception.originalStart = utc(29, 7);
        QVERIFY(seriesHasExceptions(occurrence, {occurrence, exception}));
        // An attendee's copy names the series by PARENT_ID.
        auto copy = timed(QStringLiteral("950"), QStringLiteral("900"), utc(27, 7), 30);
        copy.recurrence = occurrence.recurrence;
        QVERIFY(seriesHasExceptions(copy, {exception}));
        // Another series' exception does not count.
        exception.recurrenceId = QStringLiteral("777");
        QVERIFY(!seriesHasExceptions(occurrence, {occurrence, exception}));

        // An event that does not repeat has no exceptions.
        auto single = timed(QStringLiteral("900"), {}, utc(27, 7), 30);
        single.excludedDates = {QDate(2026, 11, 29)};
        QVERIFY(!seriesHasExceptions(single, {exception}));
    }
};

QTEST_GUILESS_MAIN(CalendarModelsTest)
#include "tst_calendar_models.moc"
