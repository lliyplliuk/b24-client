#include "core/portal_culture.h"
#include "ui/calendar/calendar_grid_items.h"
#include "ui/calendar/calendar_period.h"
#include "ui/theme.h"

#include <QTest>

using namespace bx;
using namespace bx::ui;

namespace {

CalendarCulture culture(Qt::DayOfWeek first = Qt::Monday)
{
    CalendarCulture result;
    result.firstDayOfWeek = first;
    return result;
}

const QDate kThursday(2026, 11, 26);

} // namespace

class CalendarViewModelTest final : public QObject {
    Q_OBJECT
private slots:
    void weekStartsOnTheCultureFirstDay()
    {
        const CalendarPeriod monday(CalendarViewMode::Week, kThursday, culture());
        QCOMPARE(monday.first(), QDate(2026, 11, 23));
        QCOMPARE(monday.days().size(), 7);
        QCOMPARE(monday.days().last(), QDate(2026, 11, 29));
        QCOMPARE(monday.range().from, QDate(2026, 11, 23));
        QCOMPARE(monday.range().to, QDate(2026, 11, 30));

        const CalendarPeriod sunday(CalendarViewMode::Week, kThursday, culture(Qt::Sunday));
        QCOMPARE(sunday.first(), QDate(2026, 11, 22));
        QCOMPARE(sunday.range().to, QDate(2026, 11, 29));
        // The first day itself starts its own week.
        QCOMPARE(CalendarPeriod(CalendarViewMode::Week, QDate(2026, 11, 22), culture(Qt::Sunday)).first(),
                 QDate(2026, 11, 22));
        QCOMPARE(CalendarPeriod(CalendarViewMode::Week, QDate(2026, 11, 29), culture()).first(),
                 QDate(2026, 11, 23));
    }

    void dayIsOneDay()
    {
        const CalendarPeriod day(CalendarViewMode::Day, kThursday, culture());
        QCOMPARE(day.days(), QVector<QDate>{kThursday});
        QCOMPARE(day.range().from, kThursday);
        QCOMPARE(day.range().to, kThursday.addDays(1));
        QVERIFY(day.contains(kThursday));
        QVERIFY(!day.contains(kThursday.addDays(1)));
    }

    void navigationMovesByThePeriod()
    {
        const CalendarPeriod week(CalendarViewMode::Week, kThursday, culture());
        QCOMPARE(week.next().first(), QDate(2026, 11, 30));
        QCOMPARE(week.previous().first(), QDate(2026, 11, 16));
        QCOMPARE(week.next().previous(), week);
        const CalendarPeriod day(CalendarViewMode::Day, kThursday, culture());
        QCOMPARE(day.next().first(), QDate(2026, 11, 27));
        QCOMPARE(day.previous().first(), QDate(2026, 11, 25));
        QCOMPARE(week.at(QDate(2027, 1, 1)).first(), QDate(2026, 12, 28));
    }

    void switchingModeKeepsTheAnchor()
    {
        // Week of 23 Nov seen from Thursday: the day view opens on Thursday, back to the same week.
        const CalendarPeriod week(CalendarViewMode::Week, kThursday, culture());
        const auto day = week.withMode(CalendarViewMode::Day);
        QCOMPARE(day.first(), kThursday);
        QCOMPARE(day.withMode(CalendarViewMode::Week).first(), QDate(2026, 11, 23));
        // After moving the week, the day view opens on the same weekday of the new week.
        QCOMPARE(week.next().withMode(CalendarViewMode::Day).first(), kThursday.addDays(7));
    }

    void titleNamesThePeriod()
    {
        QCOMPARE(CalendarPeriod(CalendarViewMode::Day, kThursday, culture()).title(),
                 QStringLiteral("четверг, 26 ноября 2026"));
        QCOMPARE(CalendarPeriod(CalendarViewMode::Week, kThursday, culture()).title(),
                 QStringLiteral("23 – 29 ноября 2026"));
        QCOMPARE(CalendarPeriod(CalendarViewMode::Week, QDate(2026, 12, 2), culture()).title(),
                 QStringLiteral("30 ноября – 6 декабря 2026"));
        QCOMPARE(CalendarPeriod(CalendarViewMode::Week, QDate(2026, 12, 31), culture()).title(),
                 QStringLiteral("28 декабря 2026 – 3 января 2027"));
    }

    void monthShowsWholeWeeksOfTheMonth()
    {
        // November 2026 starts on Sunday: Monday weeks take 6 rows (26 Oct – 6 Dec).
        const CalendarPeriod monday(CalendarViewMode::Month, kThursday, culture());
        QCOMPARE(monday.first(), QDate(2026, 10, 26));
        QCOMPARE(monday.days().size(), 42);
        QCOMPARE(monday.days().last(), QDate(2026, 12, 6));
        QCOMPARE(monday.range().from, QDate(2026, 10, 26));
        QCOMPARE(monday.range().to, QDate(2026, 12, 7));
        QCOMPARE(monday.monthStart(), QDate(2026, 11, 1));
        // Sunday weeks: the 1st opens the first row, 5 rows (1 Nov – 5 Dec).
        const CalendarPeriod sunday(CalendarViewMode::Month, kThursday, culture(Qt::Sunday));
        QCOMPARE(sunday.first(), QDate(2026, 11, 1));
        QCOMPARE(sunday.days().size(), 35);
        QCOMPARE(sunday.days().last(), QDate(2026, 12, 5));
        // December 2026 starts on Tuesday: 5 Monday weeks (30 Nov – 3 Jan).
        const CalendarPeriod december(CalendarViewMode::Month, QDate(2026, 12, 31), culture());
        QCOMPARE(december.first(), QDate(2026, 11, 30));
        QCOMPARE(december.days().size(), 35);
        QCOMPARE(december.days().last(), QDate(2027, 1, 3));
        QVERIFY(december.contains(QDate(2027, 1, 3)));
    }

    void monthNavigatesByMonths()
    {
        const CalendarPeriod month(CalendarViewMode::Month, QDate(2026, 1, 31), culture());
        QCOMPARE(month.next().monthStart(), QDate(2026, 2, 1));
        QCOMPARE(month.next().next().monthStart(), QDate(2026, 3, 1));
        QCOMPARE(month.previous().monthStart(), QDate(2025, 12, 1));
        QCOMPARE(month.title(), QStringLiteral("январь 2026"));
        // A day of a neighbouring month shown in the grid opens its own week and day.
        QCOMPARE(month.withMode(CalendarViewMode::Day).first(), QDate(2026, 1, 31));
    }

    void listReadsTheMonthRange()
    {
        // The list reads in portions of the month view's range.
        const CalendarPeriod list(CalendarViewMode::List, kThursday, culture());
        const CalendarPeriod month(CalendarViewMode::Month, kThursday, culture());
        QCOMPARE(list.range().from, month.range().from);
        QCOMPARE(list.range().to, month.range().to);
        QCOMPARE(list.title(), month.title());
        QCOMPARE(list.next().monthStart(), QDate(2026, 12, 1));
        QCOMPARE(list.previous().monthStart(), QDate(2026, 10, 1));
    }

    void viewModeHasAStableName()
    {
        for (const auto mode : {CalendarViewMode::Day, CalendarViewMode::Week, CalendarViewMode::Month,
                                CalendarViewMode::List})
        {
            const auto restored = calendarViewMode(calendarViewModeName(mode));
            QVERIFY(restored.has_value());
            QCOMPARE(*restored, mode);
        }
        QCOMPARE(calendarViewModeName(CalendarViewMode::Month), QStringLiteral("month"));
        QVERIFY(!calendarViewMode(QStringLiteral("unknown")));
    }

    void systemCultureIsTheSinglePlace()
    {
        const auto system = CalendarCulture::system();
        QCOMPARE(system.firstDayOfWeek, QLocale::system().firstDayOfWeek());
        QCOMPARE(system.timeFormat, QLocale::system().timeFormat(QLocale::ShortFormat));
    }

    void portalCultureSetsTheFirstDayOfTheMonthGrid()
    {
        PortalCulture portal;
        portal.firstDay = Qt::Sunday;
        portal.zone = QTimeZone(3 * 3600);
        portal.workdayStart = QTime(8, 30);
        const auto sunday = CalendarCulture::from(portal);
        QCOMPARE(sunday.firstDayOfWeek, Qt::Sunday);
        QCOMPARE(sunday.zone, QTimeZone(3 * 3600));
        QCOMPARE(sunday.workdayStart, QTime(8, 30));
        // November 2026 starts on Sunday: its first week row starts on the 1st with a Sunday culture and on
        // Monday 26 October with a Monday one.
        const QDate november(2026, 11, 12);
        const CalendarPeriod bySunday(CalendarViewMode::Month, november, sunday);
        QCOMPARE(bySunday.days().first(), QDate(2026, 11, 1));
        portal.firstDay = Qt::Monday;
        const CalendarPeriod byMonday(CalendarViewMode::Month, november, CalendarCulture::from(portal));
        QCOMPARE(byMonday.days().first(), QDate(2026, 10, 26));
        // A period moves to the culture the portal sent without losing its mode and anchor.
        const auto moved = byMonday.withCulture(sunday);
        QCOMPARE(moved.mode(), CalendarViewMode::Month);
        QCOMPARE(moved.anchor(), november);
        QCOMPARE(moved.days().first(), QDate(2026, 11, 1));
    }

    void unknownPortalKeepsTheClientDefaults()
    {
        const auto defaults = CalendarCulture::from(PortalCulture());
        QVERIFY(defaults == CalendarCulture::system());
        QCOMPARE(defaults.workdayStart, QTime(9, 0));
        QVERIFY(!defaults.zone.isValid());
    }

    void eventsBecomeGridItems()
    {
        const QVector<bx::CalendarSection> calendars{
            {QStringLiteral("s-my"), QStringLiteral("Мой"), QStringLiteral("#9dcf00"), QStringLiteral("user"),
             QStringLiteral("1"), CalendarOwnership::Own, true, true},
            {QStringLiteral("s-hidden"), QStringLiteral("Скрытый"), QStringLiteral("#ff5752"), QStringLiteral("user"),
             QStringLiteral("1"), CalendarOwnership::Own, false, true},
        };
        CalendarEvent plain;
        plain.id = QStringLiteral("10");
        plain.sectionId = QStringLiteral("s-my");
        plain.name = QStringLiteral("Обед");
        plain.location = QStringLiteral("Кафе");
        plain.start = QDateTime(kThursday, QTime(13, 0));
        plain.end = plain.start.addSecs(3600);

        auto own = plain;
        own.id = QStringLiteral("11");
        own.color = QStringLiteral("#2fc6f6");

        auto invitation = plain;
        invitation.id = QStringLiteral("12");
        invitation.isMeeting = true;
        invitation.myStatus = AttendeeStatus::Pending;

        auto hidden = plain;
        hidden.id = QStringLiteral("13");
        hidden.sectionId = QStringLiteral("s-hidden");

        auto unknown = plain;
        unknown.id = QStringLiteral("14");
        unknown.sectionId = QStringLiteral("s-other");

        CalendarEvent trip;
        trip.id = QStringLiteral("15");
        trip.sectionId = QStringLiteral("s-my");
        trip.name = QStringLiteral("Командировка");
        trip.allDay = true;
        trip.start = QDateTime(kThursday, QTime(0, 0));
        trip.end = QDateTime(kThursday.addDays(1), QTime(0, 0));

        const auto items = calendarGridItems({plain, own, invitation, hidden, unknown, trip}, calendars);
        QCOMPARE(items.size(), 5);
        QCOMPARE(items.at(0).key, plain.instanceKey());
        QCOMPARE(items.at(0).title, QStringLiteral("Обед"));
        QCOMPARE(items.at(0).detail, QStringLiteral("Кафе"));
        QCOMPARE(items.at(0).color, QColor(QStringLiteral("#9dcf00")));
        QCOMPARE(items.at(0).start, plain.start);
        QCOMPARE(items.at(0).end, plain.end);
        QVERIFY(!items.at(0).allDay);
        QVERIFY(!items.at(0).tentative);
        QCOMPARE(items.at(1).color, QColor(QStringLiteral("#2fc6f6")));
        QVERIFY(items.at(2).tentative);
        QCOMPARE(items.at(0).description, QStringLiteral("календарь «Мой»"));
        QCOMPARE(items.at(2).description, QStringLiteral("календарь «Мой», приглашение без ответа"));
        QVERIFY(items.at(3).description.isEmpty());
        QCOMPARE(items.at(3).key, unknown.instanceKey());
        QCOMPARE(items.at(3).color, theme::palette().accent);
        QVERIFY(items.at(4).allDay);
        QCOMPARE(items.at(4).firstDay, kThursday);
        QCOMPARE(items.at(4).lastDay, kThursday.addDays(1));
    }
};

QTEST_GUILESS_MAIN(CalendarViewModelTest)
#include "tst_calendar_view_model.moc"
