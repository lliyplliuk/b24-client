#include "core/demo_backend.h"
#include "ui/history_list.h"
#include "ui/history_surface.h"
#include "ui/row_painter.h"
#include "ui/workspace_rows.h"

#include <QLabel>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTest>

using namespace bx;

class HistorySurfaceTest final : public QObject {
    Q_OBJECT

private slots:
    void pagesFollowTheActiveSurface_data()
    {
        QTest::addColumn<bool>("task");
        QTest::newRow("chat") << false;
        QTest::newRow("task card") << true;
    }

    void pagesFollowTheActiveSurface()
    {
        QFETCH(bool, task);
        DemoBackend backend;
        QWidget parent;
        QLabel status(&parent);
        ui::HistoryList history(&parent);
        ui::HistorySurface::View view{&history, QStringLiteral("chat42"),
                                      task ? QStringLiteral("7") : QStringLiteral("chat42"), true};
        ui::HistorySurface surface(&backend, task, [&view] { return view; }, &parent);
        QSignalSpy added(&surface, &ui::HistorySurface::olderPageAdded);
        QString cursor;
        history.setOnOlder([&](const QString &before) { cursor = before; });
        auto *button = history.olderButton(&parent)->findChild<QPushButton *>();
        QVERIFY(button);
        Message latest;
        latest.id = QStringLiteral("42");
        latest.text = QStringLiteral("latest");
        history.showHistory(view.pageScope, &status, {latest});
        button->click();
        QCOMPARE(cursor, latest.id);

        Message older;
        older.id = QStringLiteral("41");
        older.text = QStringLiteral("older");
        const auto deliver = [&](const QString &scope, bool taskPage) {
            emit backend.olderChatMessagesLoaded(scope, cursor, taskPage, {older}, false);
        };
        deliver(view.pageScope, !task);
        deliver(QStringLiteral("other"), task);
        view.active = false;
        deliver(view.pageScope, task);
        view.active = true;
        view.searching = true;
        deliver(view.pageScope, task);
        QCOMPARE(added.count(), 0);
        view.searching = false;
        deliver(view.pageScope, task);
        QCOMPARE(added.count(), 1);
        QVERIFY(history.focusOnMessage(older.id));
    }

    // The message the jump landed on is read only when the common rule of the visible
    // rows counts it: a bubble that shows only an edge is not on the screen.
    void jumpTargetFollowsTheCommonVisibilityRule()
    {
        ui::HistoryList history(nullptr);
        workspace::configureRows(&history, workspace::Row::Message);
        history.resize(420, 260);
        history.show();
        QLabel status;
        QVector<Message> messages;
        for (int index = 0; index < 40; ++index) {
            Message message;
            message.id = QStringLiteral("%1").arg(700 + index);
            message.text = QStringLiteral("Сообщение %1").arg(index);
            message.unread = index == 20;
            messages.append(message);
        }
        history.showHistory(QStringLiteral("chat42"), &status, messages);
        const auto target = QStringLiteral("720");
        QVERIFY(history.focusOnMessage(target));
        // The message is on the screen: it is read.
        QCOMPARE(history.visibleMessageIds().incoming, QStringList{target});

        // The feed moves so that only an edge of the bubble stays in the viewport.
        int row = 0;
        for (; row < history.count(); ++row) {
            if (history.item(row)->data(workspace::ReceiptMessageId).toString() == target)
                break;
        }
        QVERIFY(row < history.count());
        const auto *delegate = static_cast<const workspace::RowPainter *>(history.itemDelegate());
        const auto body = delegate->receiptArea(history.model()->index(row, 0),
                                                 history.visualItemRect(history.item(row)));
        QVERIFY(!body.isEmpty());
        const auto visible = history.viewport()->visibleRegion().boundingRect();
        const auto shift = body.bottom() - visible.top() - 2;
        QVERIFY(shift > 0);
        // The scroll value is a pixel offset: the feed moves up, the bubble leaves the
        // viewport except for its lower edge.
        history.verticalScrollBar()->setValue(history.verticalScrollBar()->value() + shift);
        const auto edge = delegate->receiptArea(history.model()->index(row, 0),
                                                history.visualItemRect(history.item(row)));
        const auto shown = edge.intersected(history.viewport()->visibleRegion().boundingRect()).height();
        QVERIFY(shown > 0);
        QVERIFY(shown < qMin(24, edge.height()));
        // The edge of the bubble is not on the screen: the message is not read.
        QVERIFY(history.visibleMessageIds().incoming.isEmpty());
    }

    void dialogEventsFollowCardReplacement()
    {
        DemoBackend backend;
        ui::HistoryList history(nullptr);
        ui::HistorySurface::View view{&history, QStringLiteral("chat42"), QStringLiteral("7"), true};
        ui::HistorySurface surface(&backend, true, [&view] { return view; }, this);
        QSignalSpy pins(&surface, &ui::HistorySurface::pinsChanged);
        QSignalSpy cleared(&surface, &ui::HistorySurface::historyCleared);
        emit backend.pinnedMessagesLoaded(view.pageScope, {});
        emit backend.pinnedMessagesLoaded(view.dialogId, {});
        QCOMPARE(pins.count(), 1);

        const auto oldDialog = view.dialogId;
        view = {};
        emit backend.pinnedMessagesLoaded(oldDialog, {});
        emit backend.chatHistoryRemoved({}, {}, 0);
        view = {&history, QStringLiteral("chat99"), QStringLiteral("9"), true};
        emit backend.pinnedMessagesLoaded(oldDialog, {});
        emit backend.chatHistoryRemoved(oldDialog, {}, 0);
        view.searching = true;
        emit backend.chatHistoryRemoved(view.dialogId, {}, 0);
        QCOMPARE(cleared.count(), 0);
        view.searching = false;
        emit backend.chatHistoryRemoved(view.dialogId, {}, 0);
        emit backend.pinnedMessagesLoaded(view.dialogId, {});
        QCOMPARE(pins.count(), 2);
        QCOMPARE(cleared.count(), 1);
    }
};

QTEST_MAIN(HistorySurfaceTest)
#include "tst_history_surface.moc"
