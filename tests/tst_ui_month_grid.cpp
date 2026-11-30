#include "ui/theme.h"
#include "ui/universal/month_grid.h"

#include <QAccessible>
#include <QApplication>
#include <QContextMenuEvent>
#include <QImage>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>
#include <QTimeZone>

using namespace bx;
using namespace bx::ui;

// MonthGrid on its own, as the user meets it: the painted month (today's mark, muted days, item lines,
// bars, «ещё N», the ghost of a move), the keyboard, the screen reader's list, a right click, a double
// click on an empty place and dragging an item to another day.

namespace {

const QTimeZone kZone(QByteArrayLiteral("Europe/Moscow"));
const QDate kToday(2026, 11, 19);

QVector<QDate> novemberWeeks()
{
    QVector<QDate> days;
    for (QDate day(2026, 10, 26); days.size() < 42; day = day.addDays(1))
        days.append(day);
    return days;
}

TimeGridItem timed(const QString &key, const QDate &day, int hour, bool movable = false, bool tentative = false)
{
    TimeGridItem item;
    item.key = key;
    item.title = QStringLiteral("Событие ") + key;
    item.start = QDateTime(day, QTime(hour, 0), kZone);
    item.end = item.start.addSecs(3600);
    item.movable = movable;
    item.tentative = tentative;
    if (!tentative)
        item.color = QColor(QStringLiteral("#2fc6f6"));
    return item;
}

TimeGridItem allDay(const QString &key, const QDate &first, const QDate &last)
{
    TimeGridItem item;
    item.key = key;
    item.title = QStringLiteral("Отпуск");
    item.allDay = true;
    item.firstDay = first;
    item.lastDay = last;
    item.start = first.startOfDay(kZone);
    item.end = last.addDays(1).startOfDay(kZone);
    return item;
}

struct Grid {
    MonthGrid widget;
    Grid()
    {
        widget.setNames(QLocale(QLocale::Russian));
        widget.setTimeFormat(QStringLiteral("HH:mm"));
        widget.setDays(novemberWeeks(), QDate(2026, 11, 1), kZone);
        widget.setNow(QDateTime(kToday, QTime(12, 0), kZone));
        QVector<TimeGridItem> items{allDay(QStringLiteral("trip"), QDate(2026, 11, 22), QDate(2026, 11, 25)),
                                    timed(QStringLiteral("move"), QDate(2026, 11, 10), 9, true),
                                    timed(QStringLiteral("maybe"), QDate(2026, 11, 11), 15, false, true)};
        for (int i = 0; i < 8; ++i)
            items.append(timed(QStringLiteral("busy%1").arg(i), kToday, 8 + i));
        widget.setItems(items);
        widget.resize(700, 560);
        widget.show();
    }
};

} // namespace

class TestUiMonthGrid : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { theme::installPalette(*qApp); }
    void paintsTodayItemsAndMore();
    void keyboardWalksStopsAndOpensThem();
    void screenReaderListsItemsOnceAndMoreLines();
    void rightClickAsksForTheItemMenu();
    void doubleClickOnAnEmptyPlaceCreatesAnAllDayItem();
    void draggingAMovableItemAsksToMoveItAndShowsAGhost();
    void escapeCancelsADrag();
};

void TestUiMonthGrid::paintsTodayItemsAndMore()
{
    Grid grid;
    const auto image = grid.widget.grab().toImage();
    QVERIFY(!image.isNull());
    QVERIFY(grid.widget.moreCount(kToday) > 0);
    // Today's number sits on an accent mark; a muted day of October has the page background.
    const auto today = grid.widget.dayRect(kToday);
    bool accent = false;
    for (int x = today.left(); x < today.left() + 40 && !accent; ++x) {
        for (int y = today.top(); y < today.top() + 20 && !accent; ++y)
            accent = image.pixelColor(x, y) == theme::palette().accent;
    }
    QVERIFY(accent);
    const auto october = grid.widget.dayRect(QDate(2026, 10, 27));
    QCOMPARE(image.pixelColor(october.center().x(), october.bottom() - 3), theme::palette().background);

    // Nothing to paint without days.
    MonthGrid empty;
    empty.resize(300, 300);
    QVERIFY(!empty.grab().isNull());
}

void TestUiMonthGrid::keyboardWalksStopsAndOpensThem()
{
    Grid grid;
    QSignalSpy items(&grid.widget, &MonthGrid::itemActivated);
    QSignalSpy days(&grid.widget, &MonthGrid::dayActivated);
    grid.widget.setFocus(Qt::TabFocusReason);
    QApplication::setActiveWindow(&grid.widget);
    QTRY_VERIFY(grid.widget.hasFocus());
    // The first stop of today.
    QVERIFY(grid.widget.currentKey().startsWith(QStringLiteral("busy")));
    const auto first = grid.widget.currentKey();
    QTest::keyClick(&grid.widget, Qt::Key_Down);
    QVERIFY(grid.widget.currentKey() != first);
    QTest::keyClick(&grid.widget, Qt::Key_Up);
    QCOMPARE(grid.widget.currentKey(), first);
    QTest::keyClick(&grid.widget, Qt::Key_Right);
    QTest::keyClick(&grid.widget, Qt::Key_Left);
    QTest::keyClick(&grid.widget, Qt::Key_Return);
    QCOMPARE(items.size() + days.size(), 1);

    // Down until «ещё N» of today: Enter opens the day.
    for (int i = 0; i < 12 && !grid.widget.currentKey().isEmpty(); ++i)
        QTest::keyClick(&grid.widget, Qt::Key_Down);
    if (grid.widget.currentKey().isEmpty()) {
        QTest::keyClick(&grid.widget, Qt::Key_Space);
        QCOMPARE(days.size(), 1);
        QCOMPARE(days.last().first().toDate(), kToday);
    }
    QTest::keyClick(&grid.widget, Qt::Key_Escape); // no drag: passed on
    QTest::keyClick(&grid.widget, Qt::Key_A);

    // The items change: the keyboard keeps the item it was on.
    QTest::keyClick(&grid.widget, Qt::Key_Up);
    const auto kept = grid.widget.currentKey();
    auto changed = grid.widget.state().items;
    changed.append(timed(QStringLiteral("late"), QDate(2026, 11, 30), 18));
    grid.widget.setItems(changed);
    QCOMPARE(grid.widget.currentKey(), kept);
    QVERIFY(!grid.widget.grab().isNull()); // the focus frame is painted

    grid.widget.clearFocus();
    QVERIFY(!grid.widget.state().focused);
}

void TestUiMonthGrid::screenReaderListsItemsOnceAndMoreLines()
{
    Grid grid;
    const int count = grid.widget.accessibleCount();
    QVERIFY(count > 3);
    QStringList names;
    for (int i = 0; i < count; ++i) {
        names.append(grid.widget.accessibleName(i));
        QVERIFY(!grid.widget.accessibleDescription(i).isEmpty());
        QVERIFY(grid.widget.accessibleRect(i).isValid());
    }
    QCOMPARE(names.count(QStringLiteral("Отпуск")), 1); // a bar over several days is one item
    QVERIFY(std::any_of(names.cbegin(), names.cend(), [](const QString &name) { return name.startsWith(QStringLiteral("ещё ")); }));
    const int more = int(names.indexOf(QRegularExpression(QStringLiteral("ещё .*"))));
    QVERIFY(grid.widget.accessibleDescription(more).endsWith(QStringLiteral(", открыть день")));
    QVERIFY(grid.widget.accessibleName(count).isEmpty());
    QVERIFY(grid.widget.accessibleDescription(-1).isEmpty());
    QVERIFY(!grid.widget.accessibleRect(count).isValid());
    QCOMPARE(grid.widget.accessibleCurrent(), -1);

    QSignalSpy days(&grid.widget, &MonthGrid::dayActivated);
    QSignalSpy items(&grid.widget, &MonthGrid::itemActivated);
    grid.widget.accessibleActivate(more);
    QCOMPARE(days.size(), 1);
    grid.widget.accessibleActivate(0);
    QCOMPARE(items.size(), 1);
    grid.widget.accessibleActivate(count); // out of range: nothing
    QCOMPARE(days.size() + items.size(), 2);

    // With a screen reader on, moving the keyboard announces the current position.
    QAccessible::setActive(true);
    grid.widget.setFocus(Qt::TabFocusReason);
    QApplication::setActiveWindow(&grid.widget);
    QTRY_VERIFY(grid.widget.hasFocus());
    QTest::keyClick(&grid.widget, Qt::Key_Down);
    QVERIFY(grid.widget.accessibleCurrent() >= 0);
    QAccessible::setActive(false);
}

void TestUiMonthGrid::rightClickAsksForTheItemMenu()
{
    Grid grid;
    QSignalSpy menu(&grid.widget, &MonthGrid::itemMenuRequested);
    const auto rect = grid.widget.itemRect(QStringLiteral("maybe"));
    QVERIFY(rect.isValid());
    QContextMenuEvent onItem(QContextMenuEvent::Mouse, rect.center(), grid.widget.mapToGlobal(rect.center()));
    QApplication::sendEvent(&grid.widget, &onItem);
    QCOMPARE(menu.size(), 1);
    QCOMPARE(menu.first().first().toString(), QStringLiteral("maybe"));
    const auto empty = grid.widget.dayRect(QDate(2026, 11, 3)).center() + QPoint(0, 20);
    QContextMenuEvent elsewhere(QContextMenuEvent::Mouse, empty, grid.widget.mapToGlobal(empty));
    QApplication::sendEvent(&grid.widget, &elsewhere);
    QCOMPARE(menu.size(), 1);
}

void TestUiMonthGrid::doubleClickOnAnEmptyPlaceCreatesAnAllDayItem()
{
    Grid grid;
    QSignalSpy create(&grid.widget, &MonthGrid::createRequested);
    QSignalSpy days(&grid.widget, &MonthGrid::dayActivated);
    const auto cell = grid.widget.dayRect(QDate(2026, 11, 3));
    QTest::mouseDClick(&grid.widget, Qt::LeftButton, {}, QPoint(cell.center().x(), cell.bottom() - 4));
    QCOMPARE(create.size(), 1);
    QCOMPARE(create.first().at(0).toDateTime(), QDate(2026, 11, 3).startOfDay(kZone));
    QVERIFY(create.first().at(1).toBool());
    // On an item nothing is created.
    QTest::mouseDClick(&grid.widget, Qt::LeftButton, {}, grid.widget.itemRect(QStringLiteral("maybe")).center());
    QCOMPARE(create.size(), 1);
    // A click on a day number opens the day.
    QTest::mouseClick(&grid.widget, Qt::LeftButton, {}, QPoint(cell.left() + 6, cell.top() + 6));
    QCOMPARE(days.size(), 1);
    // A right press is not a click.
    QTest::mouseClick(&grid.widget, Qt::RightButton, {}, cell.center());
    QCOMPARE(days.size(), 1);
}

void TestUiMonthGrid::draggingAMovableItemAsksToMoveItAndShowsAGhost()
{
    Grid grid;
    QSignalSpy move(&grid.widget, &MonthGrid::itemMoveRequested);
    QSignalSpy opened(&grid.widget, &MonthGrid::itemActivated);
    const auto from = grid.widget.itemRect(QStringLiteral("move")).center();
    const auto target = grid.widget.dayRect(QDate(2026, 11, 12));
    const QPoint to(target.center().x(), target.bottom() - 4);
    QTest::mousePress(&grid.widget, Qt::LeftButton, {}, from);
    QMouseEvent step(QEvent::MouseMove, QPointF(from + QPoint(30, 0)), grid.widget.mapToGlobal(QPointF(from + QPoint(30, 0))),
                     Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&grid.widget, &step);
    QMouseEvent there(QEvent::MouseMove, QPointF(to), grid.widget.mapToGlobal(QPointF(to)), Qt::NoButton, Qt::LeftButton,
                      Qt::NoModifier);
    QApplication::sendEvent(&grid.widget, &there);
    QVERIFY(grid.widget.isDragging());
    QCOMPARE(grid.widget.ghostDay(), QDate(2026, 11, 12));
    QVERIFY(!grid.widget.grab().isNull()); // the dragged item's ghost is painted
    // The items are replaced mid-drag: the drag follows the item by its key.
    grid.widget.setItems(grid.widget.state().items);
    QVERIFY(grid.widget.isDragging());
    QTest::mouseRelease(&grid.widget, Qt::LeftButton, {}, to);
    QCOMPARE(move.size(), 1);
    QCOMPARE(move.first().at(0).toString(), QStringLiteral("move"));
    QCOMPARE(move.first().at(1).toDateTime(), QDateTime(QDate(2026, 11, 12), QTime(9, 0), kZone));
    QVERIFY(opened.isEmpty());
    QVERIFY(grid.widget.isMovePending());
    QVERIFY(!grid.widget.grab().isNull()); // the ghost stays until the owner answers
    grid.widget.endMove();
    QVERIFY(!grid.widget.isMovePending());

    // An item that is not movable only opens; a hover shows the pointing hand.
    const auto fixed = grid.widget.itemRect(QStringLiteral("maybe")).center();
    QTest::mouseMove(&grid.widget, fixed);
    QCOMPARE(grid.widget.cursor().shape(), Qt::PointingHandCursor);
    QTest::mousePress(&grid.widget, Qt::LeftButton, {}, fixed);
    QMouseEvent away(QEvent::MouseMove, QPointF(to), grid.widget.mapToGlobal(QPointF(to)), Qt::NoButton, Qt::LeftButton,
                     Qt::NoModifier);
    QApplication::sendEvent(&grid.widget, &away);
    QVERIFY(!grid.widget.isDragging());
    QTest::mouseRelease(&grid.widget, Qt::LeftButton, {}, fixed);
    QCOMPARE(opened.size(), 1);

    // A drag that ends on its own day asks nothing.
    const auto again = grid.widget.itemRect(QStringLiteral("move")).center();
    QTest::mousePress(&grid.widget, Qt::LeftButton, {}, again);
    QMouseEvent wobble(QEvent::MouseMove, QPointF(again + QPoint(25, 0)), grid.widget.mapToGlobal(QPointF(again + QPoint(25, 0))),
                       Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&grid.widget, &wobble);
    QTest::mouseRelease(&grid.widget, Qt::LeftButton, {}, again);
    QCOMPARE(move.size(), 1);

    // The dragged item disappears mid-drag: the drag stops.
    QTest::mousePress(&grid.widget, Qt::LeftButton, {}, again);
    grid.widget.setItems({});
    QVERIFY(!grid.widget.isDragging());
    QTest::mouseRelease(&grid.widget, Qt::LeftButton, {}, again);
}

void TestUiMonthGrid::escapeCancelsADrag()
{
    Grid grid;
    QSignalSpy move(&grid.widget, &MonthGrid::itemMoveRequested);
    const auto from = grid.widget.itemRect(QStringLiteral("move")).center();
    const auto to = grid.widget.dayRect(QDate(2026, 11, 13)).center();
    QTest::mousePress(&grid.widget, Qt::LeftButton, {}, from);
    QMouseEvent there(QEvent::MouseMove, QPointF(to), grid.widget.mapToGlobal(QPointF(to)), Qt::NoButton, Qt::LeftButton,
                      Qt::NoModifier);
    QApplication::sendEvent(&grid.widget, &there);
    QVERIFY(grid.widget.isDragging());
    // During a drag the right button asks for no menu.
    QSignalSpy menu(&grid.widget, &MonthGrid::itemMenuRequested);
    QContextMenuEvent context(QContextMenuEvent::Mouse, from, grid.widget.mapToGlobal(from));
    QApplication::sendEvent(&grid.widget, &context);
    QVERIFY(menu.isEmpty());
    QTest::keyClick(&grid.widget, Qt::Key_Escape);
    QVERIFY(!grid.widget.isDragging());
    QTest::mouseRelease(&grid.widget, Qt::LeftButton, {}, to);
    QVERIFY(move.isEmpty());
    grid.widget.cancelDrag(); // nothing to cancel
}

QTEST_MAIN(TestUiMonthGrid)
#include "tst_ui_month_grid.moc"
