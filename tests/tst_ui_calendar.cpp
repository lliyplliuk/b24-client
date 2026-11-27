#include "pilot_fixture.h"
#include "workspace_sections.h"

#include "core/calendar/demo_calendar.h"
#include "ui/calendar/calendar_panel.h"
#include "ui/calendar/calendar_section.h"
#include "ui/universal/time_grid.h"
#include "ui/workspace_theme.h"

#include <QAbstractButton>
#include <QAccessible>
#include <QAccessibleActionInterface>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>
#include <QVBoxLayout>

using namespace bx;
using namespace bx::test;

namespace {

const QDate kThursday(2026, 11, 26);

ui::CalendarCulture testCulture()
{
    ui::CalendarCulture culture;
    culture.firstDayOfWeek = Qt::Monday;
    culture.timeFormat = QStringLiteral("HH:mm");
    return culture;
}

ui::CalendarPanel::Clock fixedClock(const QTime &time = QTime(11, 20))
{
    return [time] { return QDateTime(kThursday, time); };
}

// Hand-written calendar domain: remembers every read and answers only when the test says so.
class StubCalendar final : public CalendarApi {
    Q_OBJECT
public:
    QString requestCalendars() override
    {
        calendarRequests.append(nextRequestId());
        return calendarRequests.last();
    }
    QString requestEvents(const CalendarRange &range) override
    {
        eventRequests.append(nextRequestId());
        ranges.append(range);
        return eventRequests.last();
    }
    QString respondToInvitation(const CalendarEvent &, AttendeeStatus, RecurrenceScope) override { return nextRequestId(); }
    QString createEvent(const CalendarEvent &) override { return nextRequestId(); }
    QString updateEvent(const CalendarEvent &, const CalendarEvent &, RecurrenceScope) override { return nextRequestId(); }
    QString deleteEvent(const CalendarEvent &, RecurrenceScope) override { return nextRequestId(); }
    QString moveEvent(const CalendarEvent &, const QDateTime &, const QDateTime &, RecurrenceScope) override
    {
        return nextRequestId();
    }
    QString setCalendarVisible(const QString &, bool) override { return nextRequestId(); }
    QString trackUserCalendars(const QString &) override { return nextRequestId(); }
    QString untrackCalendar(const QString &) override { return nextRequestId(); }

    QStringList calendarRequests;
    QStringList eventRequests;
    QVector<CalendarRange> ranges;
};

CalendarEvent occurrence(const QString &id, const QString &name, const QDate &day, QTime from, int minutes)
{
    CalendarEvent result;
    result.id = id;
    result.sectionId = QStringLiteral("s-my");
    result.name = name;
    result.start = QDateTime(day, from);
    result.end = result.start.addSecs(60 * minutes);
    return result;
}

template<typename Widget>
Widget *named(const QWidget *root, const QString &name)
{
    return findAccessible<Widget>(root, name);
}

} // namespace

class UiCalendarTest final : public PilotFixture {
    Q_OBJECT
private slots:
    void railShowsCalendarWithTheDemoDomain()
    {
        DemoBackend backend;
        QVERIFY(backend.domains().get<CalendarApi>());
        MainWindow window(&backend, workspaceSections());
        window.show();
        auto *rail = window.findChild<QListWidget *>(QStringLiteral("sections"));
        QVERIFY(rail);
        int row = -1;
        for (int i = 0; i < rail->count(); ++i)
            if (rail->item(i)->text() == QStringLiteral("Календарь"))
                row = i;
        QVERIFY(row >= 0);
        QCOMPARE(rail->item(row)->toolTip(), QStringLiteral("Календарь (Alt+%1)").arg(row + 1));
        QCOMPARE(rail->item(row)->data(ui::SectionGlyph).toInt(), int(ui::Glyph::Calendar));
        rail->setCurrentRow(row);
        auto *panel = window.findChild<ui::CalendarPanel *>();
        QVERIFY(panel);
        QTRY_VERIFY(!panel->events().isEmpty()); // the demo week is read on entering the section
        QVERIFY(!panel->hasError());
    }

    void noCalendarSectionWithoutTheDomain()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        QVERIFY(!backend->domains().get<CalendarApi>());
        const auto offered = workspaceSections().availableFor(*backend);
        QCOMPARE(offered.indexOf(QStringLiteral("calendar")), -1);
        QVERIFY(workspaceSections().indexOf(QStringLiteral("calendar")) >= 0);
        MainWindow window(backend.get(), workspaceSections());
        window.show();
        QVERIFY(!window.findChild<ui::CalendarPanel *>());
    }

    void readsTheVisibleWeekAndNavigates()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        panel.reload();
        QCOMPARE(api.calendarRequests.size(), 1);
        QCOMPARE(api.eventRequests.size(), 1);
        QCOMPARE(api.ranges.last().from, QDate(2026, 11, 23));
        QCOMPARE(api.ranges.last().to, QDate(2026, 11, 30));
        auto *title = named<QLabel>(&panel, QStringLiteral("Период"));
        QVERIFY(title);
        QCOMPARE(title->text(), QStringLiteral("23 – 29 ноября 2026"));

        named<QAbstractButton>(&panel, QStringLiteral("Вперёд"))->click();
        QCOMPARE(api.ranges.last().from, QDate(2026, 11, 30));
        QCOMPARE(api.calendarRequests.size(), 1); // calendars are not read again on navigation
        named<QAbstractButton>(&panel, QStringLiteral("Назад"))->click();
        named<QAbstractButton>(&panel, QStringLiteral("Назад"))->click();
        QCOMPARE(api.ranges.last().from, QDate(2026, 11, 16));
        named<QAbstractButton>(&panel, QStringLiteral("Сегодня"))->click();
        QCOMPARE(api.ranges.last().from, QDate(2026, 11, 23));

        named<QAbstractButton>(&panel, QStringLiteral("День"))->click();
        QCOMPARE(panel.period().mode(), ui::CalendarViewMode::Day);
        QCOMPARE(api.ranges.last().from, kThursday);
        QCOMPARE(api.ranges.last().to, kThursday.addDays(1));
        QCOMPARE(panel.grid()->state().days.size(), 1);
        QCOMPARE(title->text(), QStringLiteral("четверг, 26 ноября 2026"));
        named<QAbstractButton>(&panel, QStringLiteral("Неделя"))->click();
        QCOMPARE(panel.grid()->state().days.size(), 7);
    }

    void showsLoadedEventsAndAnEmptyState()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        panel.reload();
        auto *empty = panel.findChild<QLabel *>(QStringLiteral("calendarEmpty"));
        QVERIFY(empty);
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {});
        QVERIFY(empty->isVisible());
        QCOMPARE(empty->text(), QStringLiteral("На этой неделе событий нет"));
        QVERIFY(panel.grid()->isVisible()); // a double click on the grid still creates an event

        named<QAbstractButton>(&panel, QStringLiteral("Вперёд"))->click();
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(),
                              {occurrence("1", "Планёрка", QDate(2026, 12, 1), QTime(10, 0), 30)});
        QVERIFY(!empty->isVisible());
        QCOMPARE(panel.events().size(), 1);
        QCOMPARE(panel.grid()->state().items.size(), 1);
    }

    void staleAnswerIsIgnored()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.show();
        panel.reload();
        const auto oldRequest = api.eventRequests.last();
        const auto oldRange = api.ranges.last();
        named<QAbstractButton>(&panel, QStringLiteral("Вперёд"))->click();
        const auto newRequest = api.eventRequests.last();
        QVERIFY(oldRequest != newRequest);

        emit api.eventsLoaded(newRequest, api.ranges.last(),
                              {occurrence("2", "Новая", QDate(2026, 12, 2), QTime(9, 0), 60)});
        emit api.eventsLoaded(oldRequest, oldRange, {occurrence("1", "Старая", kThursday, QTime(9, 0), 60)});
        emit api.loadFailed(oldRequest, QStringLiteral("Сеть недоступна"));
        QCOMPARE(panel.events().size(), 1);
        QCOMPARE(panel.events().first().name, QStringLiteral("Новая"));
        QVERIFY(!panel.hasError());
    }

    void failedReadShowsTheReasonAndRetries()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.show();
        panel.reload();
        emit api.loadFailed(api.eventRequests.last(), QStringLiteral("Портал недоступен"));
        QVERIFY(panel.hasError());
        QVERIFY(panel.errorText().contains(QStringLiteral("Портал недоступен")));
        QVERIFY(!panel.grid()->isVisible());
        auto *retry = named<QPushButton>(&panel, QStringLiteral("Повторить"));
        QVERIFY(retry && retry->isVisible());

        const int reads = api.eventRequests.size();
        retry->click();
        QCOMPARE(api.eventRequests.size(), reads + 1);
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(),
                              {occurrence("1", "Планёрка", kThursday, QTime(10, 0), 30)});
        QVERIFY(!panel.hasError());
        QVERIFY(panel.grid()->isVisible());
    }

    void failedCalendarsReadIsAnErrorToo()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.show();
        panel.reload();
        emit api.loadFailed(api.calendarRequests.last(), QStringLiteral("Нет доступа"));
        QVERIFY(panel.hasError());
        named<QPushButton>(&panel, QStringLiteral("Повторить"))->click();
        QCOMPARE(api.calendarRequests.size(), 2);
    }

    void laterSuccessReplacesTheError()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.show();
        panel.reload();
        emit api.loadFailed(api.eventRequests.last(), QStringLiteral("Портал недоступен"));
        QVERIFY(panel.hasError());
        // Another week: read afresh, the grid is back while it loads and after it answers.
        named<QAbstractButton>(&panel, QStringLiteral("Вперёд"))->click();
        QVERIFY(!panel.hasError());
        emit api.loadFailed(api.eventRequests.last(), QStringLiteral("Портал недоступен"));
        QVERIFY(panel.hasError());
        // Someone changed events: the new read succeeds, the error goes.
        emit api.eventsChanged();
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {});
        QVERIFY(!panel.hasError());
        QVERIFY(panel.grid()->isVisible());
    }

    void keyboardMovesBetweenEventsAndOpensThem()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        QApplication::setActiveWindow(&panel);
        QVERIFY(QTest::qWaitForWindowActive(&panel));
        panel.reload();
        const auto mon = occurrence("1", "Пн утро", QDate(2026, 11, 23), QTime(9, 0), 60);
        const auto thuMorning = occurrence("2", "Чт утро", kThursday, QTime(9, 0), 60);
        const auto thuNoon = occurrence("3", "Чт полдень", kThursday, QTime(12, 0), 60);
        const auto fri = occurrence("4", "Пт", QDate(2026, 11, 27), QTime(12, 30), 30);
        auto trip = occurrence("5", "Командировка", kThursday, QTime(0, 0), 0);
        trip.allDay = true;
        trip.end = QDateTime(QDate(2026, 11, 27), QTime(0, 0));
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {mon, thuMorning, thuNoon, fri, trip});
        auto *grid = panel.grid();
        QVERIFY(grid->focusPolicy() & Qt::TabFocus);

        // Tab from the last toolbar button enters the grid, on today's first item (the trip on top).
        named<QAbstractButton>(&panel, QStringLiteral("Неделя"))->setFocus();
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
        QVERIFY(grid->hasFocus());
        QCOMPARE(grid->currentKey(), trip.instanceKey());
        QTest::keyClick(grid, Qt::Key_Down);
        QCOMPARE(grid->currentKey(), thuMorning.instanceKey());
        QTest::keyClick(grid, Qt::Key_Down);
        QCOMPARE(grid->currentKey(), thuNoon.instanceKey());
        QTest::keyClick(grid, Qt::Key_Down); // the last of the day: stays
        QCOMPARE(grid->currentKey(), thuNoon.instanceKey());
        QTest::keyClick(grid, Qt::Key_Right); // Friday, the closest in time
        QCOMPARE(grid->currentKey(), fri.instanceKey());
        QTest::keyClick(grid, Qt::Key_Up); // the trip goes on on Friday
        QCOMPARE(grid->currentKey(), trip.instanceKey());
        QTest::keyClick(grid, Qt::Key_Left);
        QTest::keyClick(grid, Qt::Key_Left); // Wednesday is empty: on to Monday
        QCOMPARE(grid->currentKey(), mon.instanceKey());

        QSignalSpy opened(&panel, &ui::CalendarPanel::eventOpenRequested);
        QTest::keyClick(grid, Qt::Key_Return);
        QTest::keyClick(grid, Qt::Key_Space);
        QCOMPARE(opened.size(), 2);
        QCOMPARE(opened.first().first().value<CalendarEvent>().id, QStringLiteral("1"));
        QVERIFY(grid->state().focused);
        QCOMPARE(grid->state().currentItem(), 0);
    }

    void eventsAreAccessibleChildren()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        panel.reload();
        bx::CalendarSection calendar{QStringLiteral("s-my"), QStringLiteral("Рабочие встречи"), QStringLiteral("#2fc6f6"),
                                     QStringLiteral("user"), QStringLiteral("1"), CalendarOwnership::Own, true, true};
        emit api.calendarsLoaded(api.calendarRequests.last(), {calendar});
        auto interview = occurrence("3", "Интервью", kThursday, QTime(16, 0), 60);
        interview.isMeeting = true;
        interview.myStatus = AttendeeStatus::Pending;
        auto trip = occurrence("5", "Командировка", kThursday, QTime(0, 0), 0);
        trip.allDay = true;
        trip.end = QDateTime(kThursday, QTime(0, 0));
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {interview, trip});

        auto *grid = panel.grid();
        auto *iface = QAccessible::queryAccessibleInterface(grid);
        QVERIFY(iface);
        QCOMPARE(iface->role(), QAccessible::List);
        QCOMPARE(iface->childCount(), 2);
        auto *first = iface->child(0); // keyboard order: the all-day strip first
        QCOMPARE(first->text(QAccessible::Name), QStringLiteral("Командировка"));
        QCOMPARE(first->text(QAccessible::Description),
                 QStringLiteral("четверг, 26 ноября, весь день, календарь «Рабочие встречи»"));
        auto *second = iface->child(1);
        QCOMPARE(second->text(QAccessible::Name), QStringLiteral("Интервью"));
        QCOMPARE(second->text(QAccessible::Description),
                 QStringLiteral("четверг, 26 ноября, 16:00 – 17:00, календарь «Рабочие встречи», приглашение без ответа"));
        QCOMPARE(second->role(), QAccessible::ListItem);
        QCOMPARE(iface->indexOfChild(second), 1);
        QCOMPARE(second->parent(), iface);
        QSignalSpy opened(&panel, &ui::CalendarPanel::eventOpenRequested);
        second->actionInterface()->doAction(QAccessibleActionInterface::pressAction());
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.first().first().value<CalendarEvent>().id, QStringLiteral("3"));
    }

    void minuteTimerRunsOnlyInAVisibleWindow()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubCalendar api;
        backend->domains().add(&api);
        QWidget window;
        auto *layout = new QVBoxLayout(&window);
        ui::CalendarSection section(ui::SectionContext{backend.get(), false, &window, nullptr});
        layout->addWidget(section.widget());
        auto *panel = section.panel();
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        section.windowStateChanged();
        QVERIFY(!panel->clockRunning()); // not the active section
        section.activate();
        QVERIFY(panel->clockRunning());
        window.hide();
        section.windowStateChanged();
        QVERIFY(!panel->clockRunning());
        window.show();
        section.windowStateChanged();
        QVERIFY(panel->clockRunning());
        window.showMinimized();
        QTRY_VERIFY(window.isMinimized());
        section.windowStateChanged();
        QVERIFY(!panel->clockRunning());
        window.showNormal();
        section.windowStateChanged();
        QVERIFY(panel->clockRunning());
        section.deactivate();
        QVERIFY(!panel->clockRunning());
    }

    void calendarColourAndHiddenCalendars()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.show();
        panel.reload();
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(),
                              {occurrence("1", "Планёрка", kThursday, QTime(10, 0), 30)});
        bx::CalendarSection calendar{QStringLiteral("s-my"), QStringLiteral("Мой"), QStringLiteral("#9dcf00"),
                                     QStringLiteral("user"), QStringLiteral("1"), CalendarOwnership::Own, true, true};
        emit api.calendarsLoaded(api.calendarRequests.last(), {calendar});
        QCOMPARE(panel.grid()->state().items.first().color, QColor(QStringLiteral("#9dcf00")));
        emit api.calendarsChanged();
        QCOMPARE(api.calendarRequests.size(), 2);
        calendar.visible = false;
        emit api.calendarsLoaded(api.calendarRequests.last(), {calendar});
        QVERIFY(panel.grid()->state().items.isEmpty());
        emit api.eventsChanged();
        QCOMPARE(api.eventRequests.size(), 2);
    }

    void clickOpensAndDoubleClickCreates()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        panel.reload();
        const auto planning = occurrence("1", "Планёрка", kThursday, QTime(10, 0), 60);
        auto trip = occurrence("2", "Командировка", kThursday, QTime(0, 0), 0);
        trip.allDay = true;
        trip.end = QDateTime(kThursday.addDays(1), QTime(0, 0));
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {planning, trip});

        QSignalSpy opened(&panel, &ui::CalendarPanel::eventOpenRequested);
        QSignalSpy created(&panel, &ui::CalendarPanel::eventCreateRequested);
        auto *grid = panel.grid();
        grid->scrollToTime(QTime(9, 0));
        const auto rect = grid->itemRect(planning.instanceKey());
        QVERIFY(!rect.isEmpty());
        auto *target = grid->childAt(rect.center());
        QVERIFY(target);
        QTest::mouseClick(target, Qt::LeftButton, {}, target->mapFrom(grid, rect.center()));
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.first().first().value<CalendarEvent>().id, QStringLiteral("1"));

        const auto tripRect = grid->itemRect(trip.instanceKey());
        QVERIFY(!tripRect.isEmpty());
        target = grid->childAt(tripRect.center());
        QTest::mouseClick(target, Qt::LeftButton, {}, target->mapFrom(grid, tripRect.center()));
        QCOMPARE(opened.size(), 2);
        QCOMPARE(opened.last().first().value<CalendarEvent>().id, QStringLiteral("2"));

        // Tuesday 14:00 is empty.
        const auto empty = grid->pointAt(1, QTime(14, 10));
        target = grid->childAt(empty);
        QTest::mouseDClick(target, Qt::LeftButton, {}, target->mapFrom(grid, empty));
        QCOMPARE(created.size(), 1);
        QCOMPARE(created.first().at(0).toDateTime(), QDateTime(QDate(2026, 11, 24), QTime(14, 0)));
        QCOMPARE(created.first().at(1).toBool(), false);

        const auto allDay = grid->allDayPointAt(2);
        target = grid->childAt(allDay);
        QTest::mouseDClick(target, Qt::LeftButton, {}, target->mapFrom(grid, allDay));
        QCOMPARE(created.size(), 2);
        QCOMPARE(created.last().at(0).toDateTime().date(), QDate(2026, 11, 25));
        QCOMPARE(created.last().at(1).toBool(), true);
        QCOMPARE(opened.size(), 2);
    }

    void gridMarksNowAndUnansweredInvitations()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock(QTime(11, 20)));
        panel.show();
        panel.reload();
        auto invitation = occurrence("3", "Интервью", kThursday, QTime(16, 0), 60);
        invitation.isMeeting = true;
        invitation.myStatus = AttendeeStatus::Pending;
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {invitation});
        QCOMPARE(panel.grid()->state().now, QDateTime(kThursday, QTime(11, 20)));
        QVERIFY(panel.grid()->state().items.first().tentative);
    }

    void sectionReadsOnEntryAndResetsWithTheAccount()
    {
        // DemoBackend already has a calendar; the fixture backend has none, so the stub is the domain.
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubCalendar api;
        backend->domains().add(&api);
        QWidget parent;
        auto section = std::make_unique<ui::CalendarSection>(ui::SectionContext{backend.get(), false, &parent, nullptr});
        QCOMPARE(section->widget()->parentWidget(), &parent);
        QCOMPARE(section->panel()->parentWidget(), section->widget());
        QVERIFY(api.eventRequests.isEmpty()); // nothing is read until the section is shown
        section->refresh(ui::SectionRefresh::Shown);
        QCOMPARE(api.eventRequests.size(), 1);
        QCOMPARE(api.calendarRequests.size(), 1);
        section->refresh(ui::SectionRefresh::Full);
        QCOMPARE(api.calendarRequests.size(), 2);
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(),
                              {occurrence("1", "Планёрка", QDate::currentDate(), QTime(10, 0), 30)});
        QCOMPARE(section->panel()->events().size(), 1);
        section->resetAccount(true);
        QVERIFY(section->panel()->events().isEmpty());
        ui::SectionFailure failure;
        QVERIFY(!section->handleFailure(failure));
    }

    // With BX_SHOT_DIR set, saves the demo week (DemoCalendar, a fixed Thursday) as calendar-week.png.
    void grabsTheDemoWeek()
    {
        const auto dir = qEnvironmentVariable("BX_SHOT_DIR");
        if (dir.isEmpty())
            QSKIP("BX_SHOT_DIR is not set");
        QDir().mkpath(dir);
        const QVector<Person> demoPeople{{QStringLiteral("1"), QStringLiteral("Алексей Морозов"), {}, {}},
                                         {QStringLiteral("2"), QStringLiteral("Мария Соколова"), {}, {}},
                                         {QStringLiteral("3"), QStringLiteral("Илья Петров"), {}, {}}};
        DemoCalendar api(kThursday, demoPeople);
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock(QTime(11, 20)));
        panel.setStyleSheet(workspace::styleSheet());
        panel.resize(1180, 760);
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        panel.reload();
        QTRY_VERIFY(!panel.events().isEmpty());
        QTest::qWait(100);
        QVERIFY(panel.grab().save(QStringLiteral("%1/calendar-week.png").arg(dir)));
        named<QAbstractButton>(&panel, QStringLiteral("День"))->click();
        QTRY_VERIFY(!panel.events().isEmpty());
        QTest::qWait(100);
        QVERIFY(panel.grab().save(QStringLiteral("%1/calendar-day.png").arg(dir)));
    }
};

QTEST_MAIN(UiCalendarTest)
#include "tst_ui_calendar.moc"
