#include "core/calendar/calendar_busy.h"
#include "core/calendar/calendar_models.h"
#include "core/calendar/calendar_refusal.h"
#include "core/calendar/demo_calendar.h"

#include <QSignalSpy>
#include <QTest>

using namespace bx;

namespace {

const QDate kTuesday(2026, 11, 24);

QTimeZone moscow()
{
    return QTimeZone(QByteArrayLiteral("Europe/Moscow"));
}

QDateTime at(int hour, int minute = 0, const QDate &day = kTuesday)
{
    return QDateTime(day, QTime(hour, minute), moscow());
}

BusyRow person(const QString &id, const QString &name, const QVector<BusyInterval> &intervals)
{
    return {BusyOwner::Person, id, name, intervals};
}

BusyInterval busy(int fromHour, int toHour, BusyKind kind = BusyKind::Busy)
{
    return {at(fromHour), at(toHour), kind, {}};
}

// Ирина is busy 10–11 and away 14–15; Пётр is under question 10:30–12; the room is booked 16–17.
CalendarBusy sample()
{
    CalendarBusy result;
    result.rows = {person(QStringLiteral("2"), QStringLiteral("Ирина"), {busy(10, 11), busy(14, 15, BusyKind::Away)}),
                   person(QStringLiteral("3"), QStringLiteral("Пётр"),
                          {{at(10, 30), at(12), BusyKind::Tentative, QStringLiteral("Звонок")}}),
                   {BusyOwner::Room, roomLocationId(QStringLiteral("77")), QStringLiteral("Байкал"), {busy(16, 17)}}};
    return result;
}

// firstFreeSlot as a moment; invalid — none.
QDateTime freeAt(const CalendarBusy &busy, const QDateTime &from, const QDateTime &to, qint64 seconds,
                 const QTimeZone &zone)
{
    return firstFreeSlot(busy, from, to, seconds, zone).value_or(QDateTime());
}

} // namespace

class TestCalendarBusy : public QObject {
    Q_OBJECT

private slots:
    void conflictsAreTheRowsTakenInTheInterval()
    {
        const auto all = sample();
        QCOMPARE(busyConflicts(all, at(9), at(10)).size(), 0); // the end is exclusive
        const auto morning = busyConflicts(all, at(10, 15), at(10, 45));
        QCOMPARE(morning.size(), 2);
        QCOMPARE(morning.at(0).id, QStringLiteral("2"));
        QCOMPARE(morning.at(1).id, QStringLiteral("3")); // under question counts too
        QCOMPARE(busyConflicts(all, at(11), at(12)).size(), 1);
        QCOMPARE(busyConflicts(all, at(16, 30), at(18)).first().owner, BusyOwner::Room);
        QVERIFY(busyConflicts(all, at(12), at(12)).isEmpty()); // an empty interval takes nothing
    }

    void warningNamesTheBusyPeopleAndTheRoom()
    {
        const auto all = sample();
        QVERIFY(busyWarning(all, at(12), at(14)).isEmpty());
        QCOMPARE(busyWarning(all, at(10), at(11)),
                 calendarRefusalText(QString::fromLatin1(calendar_refusal::kUserBusy), QStringLiteral("Ирина, Пётр")));
        QCOMPARE(busyWarning(all, at(10), at(11)), QStringLiteral("Участник занят в это время: Ирина, Пётр"));
        QCOMPARE(busyWarning(all, at(16), at(17)), QStringLiteral("Переговорная занята в это время"));
        QCOMPARE(busyWarning(all, at(14, 30), at(16, 30)),
                 QStringLiteral("Участник занят в это время: Ирина\nПереговорная занята в это время"));
        // A person without a known name is named by the id.
        CalendarBusy unnamed;
        unnamed.rows = {person(QStringLiteral("8"), {}, {busy(9, 10)})};
        QCOMPARE(busyWarning(unnamed, at(9), at(10)), QStringLiteral("Участник занят в это время: 8"));
    }

    void firstFreeSlotSkipsEveryBusyInterval()
    {
        const auto all = sample();
        // An hour from 10:00: 10–11 Ирина, until 12 Пётр, so 12:00.
        QCOMPARE(freeAt(all, at(10), at(0, 0, kTuesday.addDays(1)), 3600, moscow()), at(12));
        // Two hours: 12–14 fits right up to Ирина's 14:00.
        QCOMPARE(freeAt(all, at(10), at(0, 0, kTuesday.addDays(1)), 2 * 3600, moscow()), at(12));
        // Three hours: after the room (17:00).
        QCOMPARE(freeAt(all, at(10), at(0, 0, kTuesday.addDays(1)), 3 * 3600, moscow()), at(17));
        // Free already at the start.
        QCOMPARE(freeAt(all, at(8), at(0, 0, kTuesday.addDays(1)), 1800, moscow()), at(8));
        // Not before the end of the range.
        QVERIFY(!firstFreeSlot(all, at(10), at(13), 2 * 3600, moscow()));
        QVERIFY(!firstFreeSlot(all, at(10), at(13), 0, moscow()));
    }

    void firstFreeSlotKeepsToTheWorkingDay()
    {
        auto all = sample();
        all.workDayStart = QTime(9, 0);
        all.workDayEnd = QTime(18, 0);
        QVERIFY(all.hasWorkDay());
        const auto dayAfter = at(0, 0, kTuesday.addDays(2));
        // From midnight: the working day starts at 9.
        QCOMPARE(freeAt(all, at(0), dayAfter, 3600, moscow()), at(9));
        // Three hours do not fit after 17:00 (the day ends at 18): the next morning.
        QCOMPARE(freeAt(all, at(10), dayAfter, 3 * 3600, moscow()), at(9, 0, kTuesday.addDays(1)));
        // Within one day only: nothing.
        QVERIFY(!firstFreeSlot(all, at(10), at(0, 0, kTuesday.addDays(1)), 3 * 3600, moscow()));
        // Longer than the working day: never.
        QVERIFY(!firstFreeSlot(all, at(0), dayAfter, 10 * 3600, moscow()));
        // Without a working day the evening is free.
        all.workDayEnd = QTime();
        QVERIFY(!all.hasWorkDay());
        QCOMPARE(freeAt(all, at(10), at(0, 0, kTuesday.addDays(1)), 3 * 3600, moscow()), at(17));
    }

    void bandsAreFractionsOfTheShownSpan()
    {
        // The span 9–19: ten hours.
        const auto bands = busyBands({busy(10, 11), busy(8, 9, BusyKind::Absence), busy(18, 20, BusyKind::Away)},
                                     at(9), at(19));
        QCOMPARE(bands.size(), 2); // 8–9 is outside
        QCOMPARE(bands.at(0).from, 0.1);
        QCOMPARE(bands.at(0).to, 0.2);
        QCOMPARE(bands.at(0).kind, BusyKind::Busy);
        QCOMPARE(bands.at(1).from, 0.9);
        QCOMPARE(bands.at(1).to, 1.0); // clipped at the span's end
        QCOMPARE(bands.at(1).kind, BusyKind::Away);
        const auto meeting = busyBand(at(14), at(16), at(9), at(19));
        QVERIFY(meeting);
        QCOMPARE(meeting->from, 0.5);
        QCOMPARE(meeting->to, 0.7);
        QVERIFY(!busyBand(at(19), at(20), at(9), at(19)));
        QVERIFY(!busyBand(at(10), at(11), at(19), at(9))); // a reversed span shows nothing
    }

    void demoCalendarAnswersBusyFromItsEvents()
    {
        const QVector<Person> people{{QStringLiteral("1"), QStringLiteral("Вы"), {}, {}},
                                     {QStringLiteral("2"), QStringLiteral("Ирина"), {}, {}},
                                     {QStringLiteral("3"), QStringLiteral("Пётр"), {}, {}}};
        DemoCalendar calendar(kTuesday, people);
        QSignalSpy loaded(&calendar, &CalendarApi::busyLoaded);
        // The Monday of the demo week: the standup at 10:00 of all three.
        const QDate monday(2026, 11, 23);
        CalendarBusyQuery query;
        query.userIds = {QStringLiteral("1"), QStringLiteral("2")};
        query.roomId = QStringLiteral("calendar_s-room-baikal");
        query.from = monday.startOfDay();
        query.to = monday.addDays(1).startOfDay();
        const auto request = calendar.requestBusy(query);
        QTRY_COMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first().at(0).toString(), request);
        const auto result = loaded.first().at(1).value<CalendarBusy>();
        QVERIFY(result.hasWorkDay());
        QCOMPARE(result.rows.size(), 3);
        QCOMPARE(result.rows.at(0).name, QStringLiteral("Вы"));
        QCOMPARE(result.rows.at(1).name, QStringLiteral("Ирина"));
        QCOMPARE(result.rows.at(2).owner, BusyOwner::Room);
        QCOMPARE(result.rows.at(2).name, QStringLiteral("Переговорная «Байкал»"));
        const auto standup = QDateTime(monday, QTime(10, 0));
        QVERIFY(!busyConflicts(result, standup, standup.addSecs(15 * 60)).isEmpty());
        // Every interval lies in the asked day.
        for (const auto &row : result.rows)
            for (const auto &interval : row.intervals)
                QVERIFY(interval.start < query.to && query.from < interval.end);

        // A bad range fails.
        QSignalSpy failed(&calendar, &CalendarApi::loadFailed);
        const auto bad = calendar.requestBusy({});
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(failed.first().at(0).toString(), bad);
    }

    void demoCalendarPreparesAMeetingWithItsPeople()
    {
        const QVector<Person> people{{QStringLiteral("1"), QStringLiteral("Вы"), {}, {}},
                                     {QStringLiteral("2"), QStringLiteral("Ирина"), {}, {}}};
        DemoCalendar calendar(kTuesday, people);
        QSignalSpy prepared(&calendar, &CalendarApi::chatMeetingPrepared);
        const auto request = calendar.prepareChatMeeting(QStringLiteral("c-1"));
        QTRY_COMPARE(prepared.size(), 1);
        QCOMPARE(prepared.first().at(0).toString(), request);
        const auto meeting = prepared.first().at(1).value<ChatMeetingDraft>();
        QCOMPARE(meeting.chatId, QStringLiteral("c-1"));
        QCOMPARE(meeting.attendees.size(), 2);
        QCOMPARE(meeting.attendees.at(1).userId, QStringLiteral("2"));
        QCOMPARE(meeting.attendees.at(1).name, QStringLiteral("Ирина"));
    }
};

QTEST_GUILESS_MAIN(TestCalendarBusy)
#include "tst_calendar_busy.moc"
