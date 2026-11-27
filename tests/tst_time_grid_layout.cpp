#include "ui/universal/time_grid_layout.h"

#include <QTest>

using namespace bx::ui;
using namespace bx::ui::timegrid;

namespace {

const QTimeZone kUtc = QTimeZone::utc();
const QDate kMonday(2026, 11, 23);

QVector<QDate> week()
{
    QVector<QDate> days;
    for (int i = 0; i < 7; ++i)
        days.append(kMonday.addDays(i));
    return days;
}

TimeGridItem timed(const QString &key, int day, QTime from, int minutes)
{
    TimeGridItem item;
    item.key = key;
    item.start = QDateTime(kMonday.addDays(day), from, kUtc);
    item.end = item.start.addSecs(60 * minutes);
    return item;
}

TimeGridItem allDay(const QString &key, const QDate &first, const QDate &last)
{
    TimeGridItem item;
    item.key = key;
    item.allDay = true;
    item.firstDay = first;
    item.lastDay = last;
    return item;
}

TimedSegment segmentOf(const QVector<TimedSegment> &segments, int item, int day = -1)
{
    for (const auto &segment : segments)
        if (segment.item == item && (day < 0 || segment.day == day))
            return segment;
    return {};
}

} // namespace

class TimeGridLayoutTest final : public QObject {
    Q_OBJECT
private slots:
    void separateItemsTakeTheWholeColumn()
    {
        const auto segments = layoutTimed({timed("a", 0, QTime(9, 0), 60), timed("b", 0, QTime(10, 0), 30)},
                                          week(), kUtc);
        QCOMPARE(segments.size(), 2);
        const auto a = segmentOf(segments, 0);
        QCOMPARE(a.day, 0);
        QCOMPARE(a.startMinute, 9 * 60);
        QCOMPARE(a.endMinute, 10 * 60);
        QCOMPARE(a.columns, 1);
        QCOMPARE(segmentOf(segments, 1).columns, 1); // touching at 10:00 is not an overlap
    }

    void overlappingItemsShareTheColumn()
    {
        // a 9:00–11:00, b 9:30–10:00, c 10:15–10:45, d 11:00–12:00 (separate), e on Tuesday.
        const auto segments = layoutTimed({timed("a", 0, QTime(9, 0), 120), timed("b", 0, QTime(9, 30), 30),
                                           timed("c", 0, QTime(10, 15), 30), timed("d", 0, QTime(11, 0), 60),
                                           timed("e", 1, QTime(9, 0), 60)},
                                          week(), kUtc);
        QCOMPARE(segments.size(), 5);
        const auto a = segmentOf(segments, 0), b = segmentOf(segments, 1), c = segmentOf(segments, 2);
        QCOMPARE(a.columns, 2);
        QCOMPARE(b.columns, 2);
        QCOMPARE(c.columns, 2);
        QCOMPARE(a.column, 0);
        QCOMPARE(b.column, 1);
        QCOMPARE(c.column, 1); // b has ended: c reuses its column
        QCOMPARE(segmentOf(segments, 3).columns, 1);
        QCOMPARE(segmentOf(segments, 3).column, 0);
        QCOMPARE(segmentOf(segments, 4).day, 1);
        QCOMPARE(segmentOf(segments, 4).columns, 1);
    }

    void threeAtOnceGetThreeColumns()
    {
        const auto segments = layoutTimed({timed("a", 2, QTime(14, 0), 90), timed("b", 2, QTime(14, 0), 60),
                                           timed("c", 2, QTime(14, 30), 60)},
                                          week(), kUtc);
        QSet<int> columns;
        for (const auto &segment : segments) {
            QCOMPARE(segment.columns, 3);
            columns.insert(segment.column);
        }
        QCOMPARE(columns, (QSet<int>{0, 1, 2}));
        QCOMPARE(segmentOf(segments, 0).column, 0); // equal starts: the longer one is first
    }

    void zeroLengthItemsStillTakeRoom()
    {
        const auto segments = layoutTimed({timed("a", 0, QTime(9, 0), 0), timed("b", 0, QTime(9, 5), 30)},
                                          week(), kUtc);
        QCOMPARE(segmentOf(segments, 0).columns, 2);
        QCOMPARE(segmentOf(segments, 0).endMinute, 9 * 60 + kShortestMinutes);
    }

    void itemCrossingMidnightIsSplitByDay()
    {
        const auto segments = layoutTimed({timed("night", 1, QTime(22, 0), 4 * 60)}, week(), kUtc);
        QCOMPARE(segments.size(), 2);
        const auto first = segmentOf(segments, 0, 1), second = segmentOf(segments, 0, 2);
        QCOMPARE(first.startMinute, 22 * 60);
        QCOMPARE(first.endMinute, kMinutesPerDay);
        QVERIFY(!first.continuesBefore);
        QVERIFY(first.continuesAfter);
        QCOMPARE(second.startMinute, 0);
        QCOMPARE(second.endMinute, 2 * 60);
        QVERIFY(second.continuesBefore);
        QVERIFY(!second.continuesAfter);
    }

    void timedItemsOutsideTheDaysAreDropped()
    {
        const auto days = QVector<QDate>{kMonday.addDays(2)};
        QVERIFY(layoutTimed({timed("mon", 0, QTime(9, 0), 60)}, days, kUtc).isEmpty());
        const auto segments = layoutTimed({timed("wed", 2, QTime(9, 0), 60)}, days, kUtc);
        QCOMPARE(segments.size(), 1);
        QCOMPARE(segments.first().day, 0);
    }

    void dayLongTimedItemsGoToTheStrip()
    {
        QVERIFY(belongsToAllDayStrip(allDay("a", kMonday, kMonday)));
        QVERIFY(!belongsToAllDayStrip(timed("t", 0, QTime(9, 0), 60)));
        QVERIFY(!belongsToAllDayStrip(timed("t", 0, QTime(22, 0), 23 * 60)));
        QVERIFY(belongsToAllDayStrip(timed("t", 0, QTime(9, 0), 24 * 60)));
        const auto long3 = timed("conf", 1, QTime(9, 0), 2 * 24 * 60 + 60);
        QVERIFY(layoutTimed({long3}, week(), kUtc).isEmpty());
        const auto spans = layoutAllDay({long3}, week(), kUtc);
        QCOMPARE(spans.size(), 1);
        QCOMPARE(spans.first().firstDay, 1);
        QCOMPARE(spans.first().lastDay, 3);
    }

    void allDayItemsTakeTheLowestFreeLane()
    {
        // trip Thu–Fri, holiday Fri, vacation Mon–Tue, meetup Tue: holiday under the trip, meetup under the vacation.
        const auto spans = layoutAllDay({allDay("trip", kMonday.addDays(3), kMonday.addDays(4)),
                                         allDay("holiday", kMonday.addDays(4), kMonday.addDays(4)),
                                         allDay("vacation", kMonday, kMonday.addDays(1)),
                                         allDay("meetup", kMonday.addDays(1), kMonday.addDays(1)),
                                         allDay("sat", kMonday.addDays(5), kMonday.addDays(5))},
                                        week(), kUtc);
        QCOMPARE(spans.size(), 5);
        QHash<int, AllDaySpan> byItem;
        for (const auto &span : spans)
            byItem.insert(span.item, span);
        QCOMPARE(byItem[0].firstDay, 3);
        QCOMPARE(byItem[0].lastDay, 4);
        QCOMPARE(byItem[2].lane, byItem[0].lane);  // vacation and trip do not meet
        QVERIFY(byItem[1].lane != byItem[0].lane);
        QVERIFY(byItem[3].lane != byItem[2].lane);
        QCOMPARE(byItem[4].lane, 0);
        QCOMPARE(laneCount(spans), 2);
    }

    // Clocks forward in Berlin on 2026-03-29 at 02:00 (to 03:00): a 23-hour day.
    void springForwardDayUsesWallClockMinutes()
    {
        const QTimeZone berlin("Europe/Berlin");
        QVERIFY(berlin.isValid());
        const QDate day(2026, 3, 29);
        auto at = [&](int hour, int minute) { return QDateTime(day, QTime(hour, minute), berlin); };
        TimeGridItem before, across, after, late;
        before.start = at(0, 30), before.end = at(1, 30);
        across.start = at(1, 30), across.end = at(3, 30); // one real hour
        after.start = at(10, 0), after.end = at(11, 0);
        late.start = at(23, 0), late.end = QDateTime(day.addDays(1), QTime(0, 0), berlin);
        const auto segments = layoutTimed({before, across, after, late}, {day}, berlin);
        QCOMPARE(segments.size(), 4);
        QCOMPARE(segmentOf(segments, 0).startMinute, 30);
        QCOMPARE(segmentOf(segments, 0).endMinute, 90);
        QCOMPARE(segmentOf(segments, 1).startMinute, 90);
        QCOMPARE(segmentOf(segments, 1).endMinute, 210);  // drawn up to the 03:30 line
        QCOMPARE(segmentOf(segments, 2).startMinute, 600); // on the 10:00 line, not 11:00
        QCOMPARE(segmentOf(segments, 2).endMinute, 660);
        QCOMPARE(segmentOf(segments, 3).startMinute, 23 * 60);
        QCOMPARE(segmentOf(segments, 3).endMinute, kMinutesPerDay);
        QCOMPARE(wallMinute(at(10, 0), berlin), 600); // the now-line at 10:00
    }

    // Clocks back in Berlin on 2026-10-25 at 03:00 (to 02:00): a 25-hour day, 02:00–03:00 twice.
    void fallBackDayKeepsTheRepeatedHour()
    {
        const QTimeZone berlin("Europe/Berlin");
        const QDate day(2026, 10, 25);
        const auto utc = [](int hour, int minute) { return QDateTime(QDate(2026, 10, 25), QTime(hour, minute), QTimeZone::utc()); };
        TimeGridItem before, firstPass, secondPass, across, after, late;
        before.start = utc(22, 0).addDays(-1), before.end = utc(23, 0).addDays(-1); // 00:00–01:00 CEST
        firstPass.start = utc(0, 30), firstPass.end = utc(0, 50);   // 02:30–02:50 CEST
        secondPass.start = utc(1, 15), secondPass.end = utc(1, 45); // 02:15–02:45 CET
        across.start = utc(0, 30), across.end = utc(1, 30);         // 02:30 CEST – 02:30 CET, one hour
        after.start = utc(9, 0), after.end = utc(10, 0);            // 10:00–11:00 CET
        late.start = utc(22, 0), late.end = utc(23, 0);             // 23:00–24:00 CET
        const auto segments = layoutTimed({before, firstPass, secondPass, across, after, late}, {day}, berlin);
        QCOMPARE(segments.size(), 6);
        QCOMPARE(segmentOf(segments, 0).startMinute, 0);
        QCOMPARE(segmentOf(segments, 0).endMinute, 60);
        QCOMPARE(segmentOf(segments, 1).startMinute, 150);
        QCOMPARE(segmentOf(segments, 1).endMinute, 170);
        QCOMPARE(segmentOf(segments, 2).startMinute, 135);
        QCOMPARE(segmentOf(segments, 2).endMinute, 165);
        QCOMPARE(segmentOf(segments, 3).startMinute, 150);
        QCOMPARE(segmentOf(segments, 3).endMinute, 210); // the real hour, not zero
        QVERIFY(segmentOf(segments, 2).columns > 1);     // both passes visible side by side
        QCOMPARE(segmentOf(segments, 4).startMinute, 600);
        QCOMPARE(segmentOf(segments, 4).endMinute, 660);
        QCOMPARE(segmentOf(segments, 5).startMinute, 23 * 60);
        QCOMPARE(segmentOf(segments, 5).endMinute, kMinutesPerDay);
        QCOMPARE(wallMinute(utc(9, 0), berlin), 600);    // the now-line at 10:00 CET
        QCOMPARE(wallMinute(utc(0, 40), berlin), 160);   // and at 02:40 of the first pass
    }

    void multiDaySpansAreClippedToTheDays()
    {
        const auto spans = layoutAllDay({allDay("long", kMonday.addDays(-3), kMonday.addDays(9)),
                                         allDay("gone", kMonday.addDays(-5), kMonday.addDays(-1))},
                                        week(), kUtc);
        QCOMPARE(spans.size(), 1);
        QCOMPARE(spans.first().firstDay, 0);
        QCOMPARE(spans.first().lastDay, 6);
        QVERIFY(spans.first().continuesBefore);
        QVERIFY(spans.first().continuesAfter);
        QCOMPARE(laneCount({}), 0);
    }
};

QTEST_GUILESS_MAIN(TimeGridLayoutTest)
#include "tst_time_grid_layout.moc"
