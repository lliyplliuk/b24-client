#include "pilot_fixture.h"

#include "ui/board_column.h"
#include "ui/board_drag_list.h"
#include "ui/board_widget.h"

#include <QMimeData>

#include <QDrag>
#include <QElapsedTimer>
#include <QTimer>

using namespace bx;
using namespace bx::test;

// Dragging a card on the kanban board without a platform drag (the offscreen platform has none: QDrag
// returns at once, as when the user lets go outside any column): the card is picked up with the left
// button and nothing is moved. A column offered a card while no drag of this board is under way does
// not light up and refuses it. The whole drag — highlight, drop, move request — needs a real display and
// pointer: tst_ui_projects kanbanNativeDragMovesOnlyBetweenRealColumns (X11 and xdotool).

namespace {

struct Board {
    std::unique_ptr<FixtureBackend> backend{makeFixture()};
    MainWindow window{backend.get(), bx::test::workspaceSections()};
    BoardWidget *board = nullptr;
    QListWidget *source = nullptr;
    QListWidget *target = nullptr;
    QListWidget *synthetic = nullptr;

    bool open()
    {
        backend->stages.append({QStringLiteral("synthetic"), QStringLiteral("Без этапа"), {}});
        window.resize(1080, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        if (!QTest::qWaitForWindowExposed(&window))
            return false;
        QTest::keyClick(&window, Qt::Key_2, Qt::AltModifier);
        board = window.findChild<BoardWidget *>();
        if (!board)
            return false;
        source = findAccessible<QListWidget>(board, QStringLiteral("В работе"));
        target = findAccessible<QListWidget>(board, QStringLiteral("Готово"));
        synthetic = findAccessible<QListWidget>(board, QStringLiteral("Без этапа"));
        return source && target && synthetic && source->count() > 0;
    }

    bool dragStarted = false;

    // Presses on the first card, moves far enough to start the drag; inside the drag loop moves over
    // `over` (a point of `onto`) and releases there.
    void drag(QWidget *onto, const QPoint &over)
    {
        auto *viewport = source->viewport();
        const auto from = source->visualItemRect(source->item(0)).center();
        const auto move = [](QWidget *widget, const QPoint &point, Qt::MouseButtons buttons) {
            QMouseEvent event(QEvent::MouseMove, QPointF(point), QPointF(widget->mapToGlobal(point)), Qt::NoButton,
                              buttons, Qt::NoModifier);
            QApplication::sendEvent(widget, &event);
        };
        QTimer::singleShot(50, onto, [this, onto, over, move] {
            dragStarted = source->findChild<QDrag *>() != nullptr;
            move(onto, over - QPoint(3, 0), Qt::LeftButton);
            move(onto, over, Qt::LeftButton);
            QTimer::singleShot(50, onto, [onto, over, move] {
                move(onto, over, Qt::LeftButton);
                QMouseEvent release(QEvent::MouseButtonRelease, QPointF(over), QPointF(onto->mapToGlobal(over)),
                                    Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(onto, &release);
            });
        });
        QTest::mousePress(viewport, Qt::LeftButton, {}, from);
        move(viewport, from + QPoint(QApplication::startDragDistance() + 10, 0), Qt::LeftButton);
        move(viewport, from + QPoint(QApplication::startDragDistance() + 20, 2), Qt::LeftButton);
        QTest::qWait(250);
    }
};

} // namespace

class UiBoardDragTest : public PilotFixture {
    Q_OBJECT

private slots:
    void aDragThatEndsAtOnceMovesNothing();
    void columnsRefuseCardsOutsideADrag();
};

void UiBoardDragTest::aDragThatEndsAtOnceMovesNothing()
{
    Board board;
    QVERIFY(board.open());
    board.drag(board.target->viewport(), board.target->viewport()->rect().center());
    QVERIFY(board.backend->movedTask.isEmpty());
    QVERIFY(!board.window.findChild<QDialog *>(QStringLiteral("taskCardDialog")));
    // A right-button gesture never picks a card up.
    auto *viewport = board.source->viewport();
    const auto from = board.source->visualItemRect(board.source->item(0)).center();
    QTest::mousePress(viewport, Qt::RightButton, {}, from);
    QMouseEvent away(QEvent::MouseMove, QPointF(from + QPoint(40, 0)), QPointF(viewport->mapToGlobal(from + QPoint(40, 0))),
                     Qt::NoButton, Qt::RightButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &away);
    QTest::mouseRelease(viewport, Qt::RightButton, {}, from + QPoint(40, 0));
    QVERIFY(board.backend->movedTask.isEmpty());
}

void UiBoardDragTest::columnsRefuseCardsOutsideADrag()
{
    Board board;
    QVERIFY(board.open());
    auto *source = dynamic_cast<BoardDragList *>(board.source);
    QVERIFY(source);
    BoardColumn *column = nullptr;
    for (auto *candidate : board.board->findChildren<BoardColumn *>()) {
        if (candidate->list() == board.target)
            column = candidate;
    }
    QVERIFY(column);
    QVERIFY(!source->retireIfDragging());
    QMimeData mime;
    mime.setData(QByteArrayLiteral("application/x-bitrix24-client-kanban-task"), QByteArrayLiteral("501"));
    const QPoint at = column->rect().center();
    QDragEnterEvent enter(at, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(column, &enter);
    QVERIFY(!enter.isAccepted());
    QDragMoveEvent move(at, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(column, &move);
    QVERIFY(!move.isAccepted());
    QDropEvent drop(QPointF(at), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(column, &drop);
    QVERIFY(!drop.isAccepted());
    QDragLeaveEvent leave;
    QApplication::sendEvent(column, &leave);
    QVERIFY(board.backend->movedTask.isEmpty());
    QVERIFY(!column->grab().isNull());
}

QTEST_MAIN(UiBoardDragTest)
#include "tst_ui_board_drag.moc"
