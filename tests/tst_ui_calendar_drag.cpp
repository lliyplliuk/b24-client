#include "core/calendar/demo_calendar.h"
#include "ui/calendar/calendar_panel.h"
#include "ui/calendar/recurrence_scope_choice.h"
#include "ui/universal/month_grid.h"
#include "ui/universal/time_grid.h"
#include "ui/universal/time_grid_canvas.h"

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>

using namespace bx;

namespace {

const QDate kThursday(2026, 11, 26); // the week Mon 23 … Sun 29: Thursday is day 3
constexpr int kThursdayColumn = 3;

ui::CalendarCulture testCulture()
{
    ui::CalendarCulture culture;
    culture.firstDayOfWeek = Qt::Monday;
    culture.timeFormat = QStringLiteral("HH:mm");
    return culture;
}

ui::CalendarPanel::Clock fixedClock()
{
    return [] { return QDateTime(kThursday, QTime(8, 0)); };
}

// Records reads and actions; the test answers them.
class StubCalendar final : public CalendarApi {
public:
    QString requestCalendars() override { return nextRequestId(); }
    QString requestEvents(const CalendarRange &range) override
    {
        ranges.append(range);
        eventRequests.append(nextRequestId());
        return eventRequests.last();
    }
    QString respondToInvitation(const CalendarEvent &, AttendeeStatus, RecurrenceScope) override { return nextRequestId(); }
    QString createEvent(const CalendarEvent &) override { return nextRequestId(); }
    QString updateEvent(const CalendarEvent &, const CalendarEvent &, RecurrenceScope) override { return nextRequestId(); }
    QString deleteEvent(const CalendarEvent &event, RecurrenceScope scope) override
    {
        deletes.append({event, {}, {}, scope});
        return lastAction = nextRequestId();
    }
    QString moveEvent(const CalendarEvent &event, const QDateTime &start, const QDateTime &end,
                      RecurrenceScope scope) override
    {
        moves.append({event, start, end, scope});
        return lastAction = nextRequestId();
    }
    QString setCalendarVisible(const QString &, bool) override { return nextRequestId(); }
    QString trackUserCalendars(const QString &) override { return nextRequestId(); }
    QString untrackCalendar(const QString &) override { return nextRequestId(); }

    struct Action {
        CalendarEvent event;
        QDateTime start;
        QDateTime end;
        RecurrenceScope scope;
    };
    QVector<Action> moves;
    QVector<Action> deletes;
    QString lastAction;
    QStringList eventRequests;
    QVector<CalendarRange> ranges;
};

CalendarEvent occurrence(const QString &id, const QDate &day, QTime from, int minutes, bool canEdit = true)
{
    CalendarEvent result;
    result.id = id;
    result.sectionId = QStringLiteral("s-my");
    result.name = QStringLiteral("Событие ") + id;
    result.start = QDateTime(day, from);
    result.end = result.start.addSecs(60 * minutes);
    result.canEdit = canEdit;
    return result;
}

CalendarEvent recurring(CalendarEvent event)
{
    event.recurrence.frequency = RecurrenceFrequency::Weekly;
    event.recurrence.byDay = {{Qt::Thursday, 0}};
    return event;
}

void mouse(QWidget *widget, QEvent::Type type, const QPoint &pos, Qt::MouseButton button, Qt::MouseButtons buttons)
{
    QMouseEvent event(type, QPointF(pos), QPointF(widget->mapToGlobal(pos)), button, buttons, Qt::NoModifier);
    QApplication::sendEvent(widget, &event);
}

// Press at from, move past the drag distance and on to `to`, keep the button down.
void dragTo(QWidget *widget, const QPoint &from, const QPoint &to)
{
    mouse(widget, QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
    mouse(widget, QEvent::MouseMove, from + (to - from) / 2, Qt::NoButton, Qt::LeftButton);
    mouse(widget, QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
}

void release(QWidget *widget, const QPoint &at)
{
    mouse(widget, QEvent::MouseButtonRelease, at, Qt::LeftButton, Qt::NoButton);
}

void drop(QWidget *widget, const QPoint &from, const QPoint &to)
{
    dragTo(widget, from, to);
    release(widget, to);
}

QPushButton *button(const QWidget &parent, const QString &name)
{
    return parent.findChild<QPushButton *>(name);
}

QAction *menuAction(ui::CalendarPanel &panel, const QString &text)
{
    if (!panel.itemMenu())
        return nullptr;
    for (auto *action : panel.itemMenu()->actions())
        if (action->text() == text)
            return action;
    return nullptr;
}

// A week panel over the stub with the given events read.
struct Week {
    StubCalendar api;
    ui::CalendarPanel panel{&api, testCulture(), nullptr, fixedClock()};

    explicit Week(const QVector<CalendarEvent> &events)
    {
        panel.resize(1000, 700);
        panel.show();
        (void)QTest::qWaitForWindowExposed(&panel); // each test checks what it relies on
        panel.reload();
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), events);
    }
    ui::TimeGrid *grid() const { return panel.grid(); }
    ui::TimeGridCanvas *canvas() const { return panel.grid()->findChild<ui::TimeGridCanvas *>(); }
    QPoint at(int day, const QTime &time) const { return canvas()->pointAt(day, time); }
    void answerRead(const QVector<CalendarEvent> &events)
    {
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), events);
    }
};

} // namespace

class TstCalendarDrag : public QObject {
    Q_OBJECT
private slots:
    void dragMovesAnEventToAnotherDayAndTime()
    {
        const auto event = occurrence(QStringLiteral("1"), kThursday, QTime(10, 0), 60);
        Week week({event});
        QVERIFY(QTest::qWaitForWindowExposed(&week.panel));
        auto *canvas = week.canvas();
        QVERIFY(canvas);
        // Thursday 10:30 → Friday 12:30: a day on, two hours later.
        const auto from = week.at(kThursdayColumn, QTime(10, 30));
        const auto to = week.at(kThursdayColumn + 1, QTime(12, 30));
        dragTo(canvas, from, to);
        QVERIFY(week.grid()->isDragging());
        QCOMPARE(week.grid()->ghost().start, QDateTime(kThursday.addDays(1), QTime(12, 0)));
        QVERIFY(week.api.moves.isEmpty()); // nothing is sent before the release
        release(canvas, to);

        QCOMPARE(week.api.moves.size(), 1);
        const auto &move = week.api.moves.first();
        QCOMPARE(move.event.id, event.id);
        QCOMPARE(move.scope, RecurrenceScope::This);
        QCOMPARE(move.start, QDateTime(kThursday.addDays(1), QTime(12, 0)));
        QCOMPARE(move.end, QDateTime(kThursday.addDays(1), QTime(13, 0)));
        // While the request is under way the ghost shows the new place; the item is still at the old one.
        QVERIFY(week.grid()->isMovePending());
        QCOMPARE(week.grid()->ghost().end, move.end);
        QCOMPARE(week.grid()->state().items.first().start, event.start);
        QVERIFY(week.panel.prompt()->isHidden()); // a single event asks nothing

        // Done: the ghost stays until the event is read back at its new place.
        const int reads = int(week.api.eventRequests.size());
        emit week.api.actionFinished(week.api.lastAction, CalendarAction::Move);
        QVERIFY(week.grid()->isMovePending());
        QCOMPARE(week.api.eventRequests.size(), reads + 1);
        auto moved = event;
        moved.start = move.start;
        moved.end = move.end;
        week.answerRead({moved});
        QVERIFY(!week.grid()->isMovePending());
        QCOMPARE(week.grid()->state().items.first().start, move.start);
    }

    void stepIsTheGridsHalfHour()
    {
        const auto event = occurrence(QStringLiteral("1"), kThursday, QTime(10, 0), 60);
        Week week({event});
        auto *canvas = week.canvas();
        // 10:30 → 10:50 is twenty minutes: the nearest step is half an hour.
        drop(canvas, week.at(kThursdayColumn, QTime(10, 30)), week.at(kThursdayColumn, QTime(10, 50)));
        QCOMPARE(week.api.moves.size(), 1);
        QCOMPARE(week.api.moves.first().start, QDateTime(kThursday, QTime(10, 30)));
        QCOMPARE(week.api.moves.first().end, QDateTime(kThursday, QTime(11, 30)));
    }

    void bottomEdgeChangesOnlyTheEnd()
    {
        const auto event = occurrence(QStringLiteral("1"), kThursday, QTime(10, 0), 60);
        Week week({event});
        auto *canvas = week.canvas();
        const auto edge = week.at(kThursdayColumn, QTime(10, 57));
        QVERIFY(canvas->onResizeEdge(0, edge));
        QVERIFY(!canvas->onResizeEdge(0, week.at(kThursdayColumn, QTime(10, 30))));
        drop(canvas, edge, edge + QPoint(0, week.at(0, QTime(1, 0)).y() - week.at(0, QTime(0, 0)).y()));
        QCOMPARE(week.api.moves.size(), 1);
        QCOMPARE(week.api.moves.first().start, event.start);
        QCOMPARE(week.api.moves.first().end, QDateTime(kThursday, QTime(12, 0)));
        emit week.api.actionFailed(week.api.lastAction, CalendarAction::Move, QStringLiteral("x"));

        // Far above the start: the event keeps one step.
        const auto top = week.at(kThursdayColumn, QTime(6, 0));
        drop(canvas, edge, QPoint(edge.x(), top.y()));
        QCOMPARE(week.api.moves.size(), 2);
        QCOMPARE(week.api.moves.last().end, QDateTime(kThursday, QTime(10, 30)));
    }

    void escapeCancelsTheDrag()
    {
        const auto event = occurrence(QStringLiteral("1"), kThursday, QTime(10, 0), 60);
        Week week({event});
        QSignalSpy opened(&week.panel, &ui::CalendarPanel::eventOpenRequested);
        auto *canvas = week.canvas();
        const auto from = week.at(kThursdayColumn, QTime(10, 30));
        const auto to = week.at(kThursdayColumn, QTime(14, 30));
        dragTo(canvas, from, to);
        QVERIFY(week.grid()->isDragging());
        QTest::keyClick(week.grid(), Qt::Key_Escape);
        QVERIFY(!week.grid()->isDragging());
        QVERIFY(week.grid()->ghost().key.isEmpty());
        release(canvas, to);
        QVERIFY(week.api.moves.isEmpty());
        QCOMPARE(opened.size(), 0);

        // The canvas takes Esc too.
        dragTo(canvas, from, to);
        QTest::keyClick(canvas, Qt::Key_Escape);
        release(canvas, to);
        QVERIFY(week.api.moves.isEmpty());
        QVERIFY(!week.grid()->isMovePending());
    }

    void aFailedMovePutsTheEventBackAndSaysWhy()
    {
        const auto event = occurrence(QStringLiteral("1"), kThursday, QTime(10, 0), 60);
        Week week({event});
        drop(week.canvas(), week.at(kThursdayColumn, QTime(10, 30)), week.at(kThursdayColumn, QTime(15, 30)));
        QVERIFY(week.grid()->isMovePending());
        emit week.api.actionFailed(QStringLiteral("other"), CalendarAction::Move, QStringLiteral("чужая"));
        QVERIFY(week.grid()->isMovePending());
        emit week.api.actionFailed(week.api.lastAction, CalendarAction::Move, QStringLiteral("Переговорная занята"));
        QVERIFY(!week.grid()->isMovePending());
        QCOMPARE(week.grid()->state().items.first().start, event.start);
        auto *error = week.panel.findChild<QLabel *>(QStringLiteral("calendarPromptError"));
        QVERIFY(error);
        QVERIFY(error->text().contains(QStringLiteral("Переговорная занята")));
        QVERIFY(week.panel.prompt()->isVisible());
        button(week.panel, QStringLiteral("calendarPromptClose"))->click();
        QVERIFY(week.panel.prompt()->isHidden());
    }

    void onlyEventsTheUserMayChangeAreDragged()
    {
        const auto foreign = occurrence(QStringLiteral("1"), kThursday, QTime(10, 0), 60, false);
        Week week({foreign});
        QVERIFY(!week.grid()->state().items.first().movable);
        drop(week.canvas(), week.at(kThursdayColumn, QTime(10, 30)), week.at(kThursdayColumn, QTime(15, 30)));
        QVERIFY(week.api.moves.isEmpty());
        QVERIFY(!week.grid()->isMovePending());
    }

    void aClickStillOpensAMovableEvent()
    {
        const auto event = occurrence(QStringLiteral("1"), kThursday, QTime(10, 0), 60);
        Week week({event});
        QSignalSpy opened(&week.panel, &ui::CalendarPanel::eventOpenRequested);
        const auto at = week.at(kThursdayColumn, QTime(10, 30));
        mouse(week.canvas(), QEvent::MouseButtonPress, at, Qt::LeftButton, Qt::LeftButton);
        release(week.canvas(), at);
        QCOMPARE(opened.size(), 1);
        QVERIFY(week.api.moves.isEmpty());
    }

    void aRecurringEventAsksTheScopeAfterTheRelease_data()
    {
        QTest::addColumn<QString>("choice");
        QTest::addColumn<int>("scope");
        QTest::newRow("this") << QStringLiteral("calendarMoveScopeThis") << int(RecurrenceScope::This);
        QTest::newRow("this and following") << QStringLiteral("calendarMoveScopeFollowing")
                                            << int(RecurrenceScope::ThisAndFollowing);
        QTest::newRow("all") << QStringLiteral("calendarMoveScopeAll") << int(RecurrenceScope::All);
    }

    void aRecurringEventAsksTheScopeAfterTheRelease()
    {
        QFETCH(QString, choice);
        QFETCH(int, scope);
        const auto event = recurring(occurrence(QStringLiteral("1"), kThursday, QTime(10, 0), 60));
        Week week({event});
        drop(week.canvas(), week.at(kThursdayColumn, QTime(10, 30)), week.at(kThursdayColumn, QTime(11, 30)));
        QVERIFY(week.api.moves.isEmpty()); // the choice comes first
        QVERIFY(week.panel.prompt()->isVisible());
        QVERIFY(week.grid()->isMovePending()); // the ghost waits with it
        auto *warning = week.panel.findChild<QLabel *>(QStringLiteral("calendarMoveScopeWarning"));
        QVERIFY(warning && warning->isHidden()); // the series has no changed days
        button(week.panel, choice)->click();
        QCOMPARE(week.api.moves.size(), 1);
        QCOMPARE(int(week.api.moves.first().scope), scope);
        QCOMPARE(week.api.moves.first().start, QDateTime(kThursday, QTime(11, 0)));
        QVERIFY(week.panel.prompt()->isHidden());
        QVERIFY(week.grid()->isMovePending());
    }

    void cancellingTheScopePutsTheEventBack()
    {
        const auto event = recurring(occurrence(QStringLiteral("1"), kThursday, QTime(10, 0), 60));
        Week week({event});
        drop(week.canvas(), week.at(kThursdayColumn, QTime(10, 30)), week.at(kThursdayColumn, QTime(11, 30)));
        button(week.panel, QStringLiteral("calendarMoveScopeCancel"))->click();
        QVERIFY(week.api.moves.isEmpty());
        QVERIFY(!week.grid()->isMovePending());
        QVERIFY(week.panel.prompt()->isHidden());
    }

    void movingAllOfASeriesWithChangedDaysWarns()
    {
        const auto event = recurring(occurrence(QStringLiteral("1"), kThursday, QTime(10, 0), 60));
        auto exception = occurrence(QStringLiteral("2"), kThursday.addDays(1), QTime(16, 0), 60);
        exception.recurrenceId = event.id;
        Week week({event, exception});
        drop(week.canvas(), week.at(kThursdayColumn, QTime(10, 30)), week.at(kThursdayColumn, QTime(11, 30)));
        auto *warning = week.panel.findChild<QLabel *>(QStringLiteral("calendarMoveScopeWarning"));
        QVERIFY(warning && warning->isVisible());
        QCOMPARE(warning->text(), ui::RecurrenceScopeChoice::exceptionsWarning());
    }

    void monthDragMovesToAnotherDayKeepingTheTime()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        panel.setViewMode(ui::CalendarViewMode::Month);
        panel.reload();
        const auto timed = occurrence(QStringLiteral("1"), kThursday, QTime(10, 0), 60);
        auto trip = occurrence(QStringLiteral("2"), QDate(2026, 11, 17), QTime(0, 0), 0);
        trip.allDay = true;
        trip.end = QDateTime(QDate(2026, 11, 18), QTime(0, 0));
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {timed, trip});
        auto *month = panel.monthGrid();

        const auto from = month->itemRect(timed.instanceKey()).center();
        const auto to = month->dayRect(QDate(2026, 11, 28)).center();
        dragTo(month, from, to);
        QVERIFY(month->isDragging());
        QCOMPARE(month->ghostDay(), QDate(2026, 11, 28));
        release(month, to);
        QCOMPARE(api.moves.size(), 1);
        QCOMPARE(api.moves.first().start, QDateTime(QDate(2026, 11, 28), QTime(10, 0)));
        QCOMPARE(api.moves.first().end, QDateTime(QDate(2026, 11, 28), QTime(11, 0)));
        QVERIFY(month->isMovePending());
        emit api.actionFailed(api.lastAction, CalendarAction::Move, QStringLiteral("Нет связи"));
        QVERIFY(!month->isMovePending());

        // An all-day event moves by whole days, from the day it was taken on.
        const auto bar = month->itemRect(trip.instanceKey());
        drop(month, QPoint(bar.left() + 4, bar.center().y()), month->dayRect(QDate(2026, 11, 20)).center());
        QCOMPARE(api.moves.size(), 2);
        QCOMPARE(api.moves.last().start.date(), QDate(2026, 11, 20));
        QCOMPARE(api.moves.last().end.date(), QDate(2026, 11, 21));

        // Esc cancels a month drag as well.
        emit api.actionFailed(api.lastAction, CalendarAction::Move, QStringLiteral("x"));
        dragTo(month, from, to);
        QTest::keyClick(month, Qt::Key_Escape);
        release(month, to);
        QCOMPARE(api.moves.size(), 2);
        QVERIFY(!month->isMovePending());
    }

    void menuDeletesASingleEventAfterAConfirmation()
    {
        const auto event = occurrence(QStringLiteral("1"), kThursday, QTime(10, 0), 60);
        Week week({event});
        const auto at = week.at(kThursdayColumn, QTime(10, 30));
        QContextMenuEvent request(QContextMenuEvent::Mouse, at, week.canvas()->mapToGlobal(at));
        QApplication::sendEvent(week.canvas(), &request);
        QVERIFY(week.panel.itemMenu());
        QVERIFY(menuAction(week.panel, QStringLiteral("Открыть")));
        QSignalSpy edit(&week.panel, &ui::CalendarPanel::eventEditRequested);
        menuAction(week.panel, QStringLiteral("Изменить"))->trigger();
        QCOMPARE(edit.size(), 1);
        QCOMPARE(edit.first().first().value<CalendarEvent>().id, event.id);

        menuAction(week.panel, QStringLiteral("Удалить"))->trigger();
        QVERIFY(week.api.deletes.isEmpty()); // asks first
        QVERIFY(week.panel.prompt()->isVisible());
        QVERIFY(!button(week.panel, QStringLiteral("calendarDeleteScopeThis")));
        button(week.panel, QStringLiteral("calendarDeleteScopeConfirm"))->click();
        QCOMPARE(week.api.deletes.size(), 1);
        QCOMPARE(week.api.deletes.first().event.id, event.id);
        QCOMPARE(week.api.deletes.first().scope, RecurrenceScope::This);
        QCOMPARE(week.panel.findChild<QLabel *>(QStringLiteral("calendarPromptStatus"))->text(),
                 QStringLiteral("Удаляется…"));
        emit week.api.actionFinished(week.api.lastAction, CalendarAction::Delete);
        QVERIFY(week.panel.prompt()->isHidden());
    }

    void menuDeletesARecurringEventInTheChosenScope_data()
    {
        QTest::addColumn<QString>("choice");
        QTest::addColumn<int>("scope");
        QTest::newRow("this") << QStringLiteral("calendarDeleteScopeThis") << int(RecurrenceScope::This);
        QTest::newRow("this and following") << QStringLiteral("calendarDeleteScopeFollowing")
                                            << int(RecurrenceScope::ThisAndFollowing);
        QTest::newRow("all") << QStringLiteral("calendarDeleteScopeAll") << int(RecurrenceScope::All);
    }

    void menuDeletesARecurringEventInTheChosenScope()
    {
        QFETCH(QString, choice);
        QFETCH(int, scope);
        const auto event = recurring(occurrence(QStringLiteral("1"), kThursday, QTime(10, 0), 60));
        Week week({event});
        const auto at = week.at(kThursdayColumn, QTime(10, 30));
        QContextMenuEvent request(QContextMenuEvent::Mouse, at, week.canvas()->mapToGlobal(at));
        QApplication::sendEvent(week.canvas(), &request);
        menuAction(week.panel, QStringLiteral("Удалить"))->trigger();
        QVERIFY(!button(week.panel, QStringLiteral("calendarDeleteScopeConfirm")));
        button(week.panel, choice)->click();
        QCOMPARE(week.api.deletes.size(), 1);
        QCOMPARE(int(week.api.deletes.first().scope), scope);

        emit week.api.actionFailed(week.api.lastAction, CalendarAction::Delete, QStringLiteral("Нет прав"));
        auto *error = week.panel.findChild<QLabel *>(QStringLiteral("calendarPromptError"));
        QVERIFY(error && error->text().contains(QStringLiteral("Нет прав")));
    }

    void menuOfAnEventTheUserCannotChangeOnlyOpens()
    {
        const auto foreign = occurrence(QStringLiteral("1"), kThursday, QTime(10, 0), 60, false);
        Week week({foreign});
        QSignalSpy opened(&week.panel, &ui::CalendarPanel::eventOpenRequested);
        const auto at = week.at(kThursdayColumn, QTime(10, 30));
        QContextMenuEvent request(QContextMenuEvent::Mouse, at, week.canvas()->mapToGlobal(at));
        QApplication::sendEvent(week.canvas(), &request);
        QVERIFY(week.panel.itemMenu());
        QCOMPARE(week.panel.itemMenu()->actions().size(), 1);
        QVERIFY(!menuAction(week.panel, QStringLiteral("Удалить")));
        menuAction(week.panel, QStringLiteral("Открыть"))->trigger();
        QCOMPARE(opened.size(), 1);
    }

    void demoCalendarTakesTheMove()
    {
        const QVector<Person> people{{QStringLiteral("1"), QStringLiteral("Вы"), {}, {}},
                                     {QStringLiteral("2"), QStringLiteral("Ирина"), {}, {}},
                                     {QStringLiteral("3"), QStringLiteral("Олег"), {}, {}}};
        DemoCalendar demo(kThursday, people);
        ui::CalendarPanel panel(&demo, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        panel.reload();
        QTRY_VERIFY(!panel.events().isEmpty());
        // «Обед с командой»: Wednesday 15:00, an hour, in the user's own calendar.
        const auto lunch = std::find_if(panel.events().cbegin(), panel.events().cend(), [](const CalendarEvent &e) {
            return e.name == QStringLiteral("Обед с командой");
        });
        QVERIFY(lunch != panel.events().cend());
        const auto event = *lunch;
        QVERIFY(event.canEdit);
        auto *canvas = panel.grid()->findChild<ui::TimeGridCanvas *>();
        const int column = int(panel.grid()->state().days.indexOf(event.start.date()));
        QVERIFY(column >= 0);
        // The lunch overlaps another event of that afternoon, so it sits in its own lane of the day, not in the
        // middle of the column: press inside its rectangle.
        const auto &state = panel.grid()->state();
        QPoint from = canvas->pointAt(column, QTime(15, 30));
        for (const auto &segment : state.segments)
            if (state.items.at(segment.item).start == event.start && segment.day == column)
                from.setX(int(canvas->segmentRect(segment).center().x()));
        QPoint to = canvas->pointAt(column, QTime(17, 30));
        to.setX(from.x());
        drop(canvas, from, to);
        QVERIFY(panel.grid()->isMovePending());
        QTRY_VERIFY(!panel.grid()->isMovePending());
        const auto moved = std::find_if(panel.events().cbegin(), panel.events().cend(), [&](const CalendarEvent &e) {
            return e.id == event.id;
        });
        QVERIFY(moved != panel.events().cend());
        QCOMPARE(moved->start, event.start.addSecs(2 * 3600));
        QCOMPARE(moved->end, event.end.addSecs(2 * 3600));
    }
};

QTEST_MAIN(TstCalendarDrag)
#include "tst_ui_calendar_drag.moc"
