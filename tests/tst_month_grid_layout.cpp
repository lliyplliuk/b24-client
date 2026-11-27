#include "ui/universal/month_grid_layout.h"

#include <QTest>

using namespace bx::ui;
using namespace bx::ui::monthgrid;

namespace {

const QTimeZone kUtc = QTimeZone::utc();
const QDate kFirst(2026, 10, 26); // Monday: the first cell of November 2026

QVector<QDate> weeks(int count)
{
    QVector<QDate> days;
    for (int i = 0; i < count * 7; ++i)
        days.append(kFirst.addDays(i));
    return days;
}

TimeGridItem timed(const QString &key, const QDate &day, QTime from, int minutes = 60)
{
    TimeGridItem item;
    item.key = key;
    item.start = QDateTime(day, from, kUtc);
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

QVector<MonthEntry> entriesOf(const MonthLayout &layout, int item)
{
    QVector<MonthEntry> result;
    for (const auto &entry : layout.entries)
        if (entry.item == item)
            result.append(entry);
    return result;
}

int dayIndex(const QDate &date)
{
    return int(kFirst.daysTo(date));
}

} // namespace

class MonthGridLayoutTest final : public QObject {
    Q_OBJECT
private slots:
    void timedItemsLineUpInTheirDayByStart()
    {
        const QDate thursday(2026, 11, 26);
        const auto layout = layoutMonth({timed("late", thursday, QTime(15, 0)), timed("early", thursday, QTime(9, 0))},
                                        weeks(6), kUtc, 4);
        QCOMPARE(layout.more.size(), 42);
        const auto early = entriesOf(layout, 1), late = entriesOf(layout, 0);
        QCOMPARE(early.size(), 1);
        QCOMPARE(late.size(), 1);
        QCOMPARE(early.first().firstDay, dayIndex(thursday));
        QCOMPARE(early.first().lastDay, dayIndex(thursday));
        QVERIFY(!early.first().span);
        QCOMPARE(early.first().row, 0);
        QCOMPARE(late.first().row, 1);
        QCOMPARE(layout.more.at(dayIndex(thursday)), 0);
    }

    void spansComeFirstAndBreakAtTheWeekEdge()
    {
        // Saturday 28 Nov – Tuesday 1 Dec: two pieces, the second continues the first.
        const QDate saturday(2026, 11, 28);
        const auto layout = layoutMonth({timed("meeting", saturday, QTime(10, 0)),
                                         allDay("trip", saturday, QDate(2026, 12, 1))},
                                        weeks(6), kUtc, 4);
        const auto trip = entriesOf(layout, 1);
        QCOMPARE(trip.size(), 2);
        QVERIFY(trip.at(0).span);
        QCOMPARE(trip.at(0).firstDay, dayIndex(saturday));
        QCOMPARE(trip.at(0).lastDay, dayIndex(QDate(2026, 11, 29)));
        QVERIFY(!trip.at(0).continuesBefore);
        QVERIFY(trip.at(0).continuesAfter);
        QCOMPARE(trip.at(1).firstDay, dayIndex(QDate(2026, 11, 30)));
        QCOMPARE(trip.at(1).lastDay, dayIndex(QDate(2026, 12, 1)));
        QVERIFY(trip.at(1).continuesBefore);
        QVERIFY(!trip.at(1).continuesAfter);
        QCOMPARE(trip.at(0).row, 0);
        // The timed item of that Saturday goes under the bar.
        QCOMPARE(entriesOf(layout, 0).first().row, 1);
    }

    void dayLongTimedItemIsABar()
    {
        const QDate monday(2026, 11, 23);
        auto conference = timed("conference", monday, QTime(9, 0), 2 * 24 * 60);
        const auto layout = layoutMonth({conference}, weeks(6), kUtc, 4);
        const auto entries = entriesOf(layout, 0);
        QCOMPARE(entries.size(), 1);
        QVERIFY(entries.first().span);
        QCOMPARE(entries.first().lastDay, dayIndex(monday.addDays(2)));
    }

    void overflowLeavesTheLastLineForMore()
    {
        const QDate busy(2026, 11, 26), full(2026, 11, 25);
        QVector<TimeGridItem> items;
        for (int i = 0; i < 5; ++i)
            items.append(timed(QStringLiteral("b%1").arg(i), busy, QTime(8 + i, 0)));
        for (int i = 0; i < 3; ++i)
            items.append(timed(QStringLiteral("f%1").arg(i), full, QTime(8 + i, 0)));
        const auto layout = layoutMonth(items, weeks(6), kUtc, 3);
        // Five on a three-line day: two are drawn, the third line says «ещё 3».
        QCOMPARE(layout.more.at(dayIndex(busy)), 3);
        int drawn = 0;
        for (const auto &entry : layout.entries)
            if (entry.firstDay == dayIndex(busy)) {
                ++drawn;
                QVERIFY(entry.row < 2);
            }
        QCOMPARE(drawn, 2);
        // Exactly three fit without «ещё».
        QCOMPARE(layout.more.at(dayIndex(full)), 0);
        for (int i = 5; i < 8; ++i)
            QCOMPARE(entriesOf(layout, i).size(), 1);
    }

    void aBarIsCutWhereItsLaneIsHidden()
    {
        // Two bars over Mon–Wed; Tuesday also has two timed items. Two lines per cell: on Tuesday
        // the second bar and the timed items become «ещё 3», the second bar stays on Mon and Wed.
        const QDate monday(2026, 11, 23), tuesday(2026, 11, 24), wednesday(2026, 11, 25);
        const auto layout = layoutMonth({allDay("a", monday, wednesday), allDay("b", monday, wednesday),
                                         timed("t1", tuesday, QTime(9, 0)), timed("t2", tuesday, QTime(10, 0))},
                                        weeks(6), kUtc, 2);
        QCOMPARE(layout.more.at(dayIndex(tuesday)), 3);
        QCOMPARE(layout.more.at(dayIndex(monday)), 0);
        const auto first = entriesOf(layout, 0);
        QCOMPARE(first.size(), 1);
        QCOMPARE(first.first().firstDay, dayIndex(monday));
        QCOMPARE(first.first().lastDay, dayIndex(wednesday));
        const auto second = entriesOf(layout, 1);
        QCOMPARE(second.size(), 2);
        QCOMPARE(second.at(0).lastDay, dayIndex(monday));
        QVERIFY(second.at(0).continuesAfter);
        QCOMPARE(second.at(1).firstDay, dayIndex(wednesday));
        QVERIFY(second.at(1).continuesBefore);
        QVERIFY(entriesOf(layout, 2).isEmpty());
        QVERIFY(entriesOf(layout, 3).isEmpty());
    }

    void itemsOutsideTheDaysAreDropped()
    {
        const auto layout = layoutMonth({timed("before", kFirst.addDays(-1), QTime(10, 0)),
                                         timed("after", kFirst.addDays(42), QTime(10, 0))},
                                        weeks(6), kUtc, 4);
        QVERIFY(layout.entries.isEmpty());
    }
};

QTEST_GUILESS_MAIN(MonthGridLayoutTest)
#include "tst_month_grid_layout.moc"
