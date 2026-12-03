#include "core/operations.h"
#include "pilot_fixture.h"
#include "ui/chat_panel.h"
#include "ui/workspace_directory.h"
#include "ui/workspace_row_style.h"

#include <QDebug>
#include <QGuiApplication>
#include <QScreen>
#include <QScrollBar>
#include <QTest>

using namespace bx;
using namespace bx::test;

// The list of the chats on a real screen: the pixels of the screen must show the new order
// right after a new message moves a chat up. Offscreen draws the widget again on every grab,
// so it cannot see a screen that kept the picture of the old order.
class ChatScreenTest : public PilotFixture {
    Q_OBJECT

private:
    struct Difference {
        int considered = 0;
        int different = 0;
    };

    // The pixels of the screen against a fresh render of the same rows. The text of a screen
    // and the text of a render differ in the antialiasing, so only a clear difference counts.
    static Difference compareWithScreen(QListWidget *rows)
    {
        Difference result;
        const auto screen = QGuiApplication::primaryScreen();
        if (!screen)
            return result;
        const QImage onScreen = screen->grabWindow(0).toImage();
        const QImage fresh = rows->viewport()->grab().toImage();
        const QPoint origin = rows->viewport()->mapToGlobal(QPoint(0, 0));
        for (int y = 0; y < fresh.height(); ++y) {
            for (int x = 0; x < fresh.width(); ++x) {
                const QColor drawn = fresh.pixelColor(x, y);
                if (drawn.alpha() == 0)
                    continue; // the row is transparent here: the screen has its own background
                ++result.considered;
                const QColor shown = onScreen.pixelColor(origin.x() + x, origin.y() + y);
                const int delta = qMax(qAbs(shown.red() - drawn.red()),
                                      qMax(qAbs(shown.green() - drawn.green()),
                                           qAbs(shown.blue() - drawn.blue())));
                if (delta > 90)
                    ++result.different;
            }
        }
        return result;
    }

    // The picture of the avatar of a row on the screen: the letters of the chat and the tone
    // of the circle tell which chat the row shows. The crop is the circle itself, so the
    // highlight of the hovered row does not touch it.
    static QImage screenOfRow(QListWidget *rows, int row)
    {
        const auto screen = QGuiApplication::primaryScreen();
        if (!screen)
            return {};
        const QImage onScreen = screen->grabWindow(0).toImage();
        const QRect rect = rows->visualItemRect(rows->item(row));
        const QPoint origin = rows->viewport()->mapToGlobal(QPoint(0, 0));
        return onScreen.copy(origin.x() + rect.left() + 11, origin.y() + rect.top() + 10, 36, 36);
    }

    static bool needsRealDisplay()
    {
        return qgetenv("QT_QPA_PLATFORM") != "offscreen";
    }

    static std::unique_ptr<FixtureBackend> chatBackend()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->demoMode = false;
        QVector<Chat> chats;
        const QStringList titles{QStringLiteral("Альфа"), QStringLiteral("Бета"), QStringLiteral("Вера"),
                                QStringLiteral("Гамма"), QStringLiteral("Дельта"), QStringLiteral("Ета"),
                                QStringLiteral("Жита"), QStringLiteral("Зета"), QStringLiteral("Ита"),
                                QStringLiteral("Кета"), QStringLiteral("Лампа"), QStringLiteral("Мир"),
                                QStringLiteral("Нова"), QStringLiteral("Один"), QStringLiteral("Пи"),
                                QStringLiteral("Рама"), QStringLiteral("Стол"), QStringLiteral("Тест"),
                                QStringLiteral("Утро"), QStringLiteral("Фон")};
        for (int i = 0; i < titles.size(); ++i) {
            Chat chat;
            chat.id = QStringLiteral("c-%1").arg(i + 1, 2, 10, QLatin1Char('0'));
            chat.title = titles.at(i);
            chat.lastMessage = QStringLiteral("Сообщение %1").arg(i + 1);
            chats.append(chat);
        }
        backend->chats = chats;
        return backend;
    }

    // A new message in the last chat: it becomes the most recent one and moves to the top.
    static QVector<Chat> withTheLastChatUp(FixtureBackend *backend)
    {
        Chat fresh = backend->chats.last();
        fresh.unread = 2;
        QVector<Chat> moved;
        moved.append(fresh);
        for (int i = 0; i < backend->chats.size() - 1; ++i)
            moved.append(backend->chats.at(i));
        return moved;
    }

private slots:
    // A new message moves a chat from under the visible area up: the rows on the screen show
    // the new order and not the picture of the old one.
    void chatListFollowsTheNewOrderOnScreen()
    {
        if (!needsRealDisplay())
            QSKIP("The pixels of a real screen are needed");
        auto backend = chatBackend();
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        emit backend->connectionChanged(true);
        auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QTRY_VERIFY(rows && rows->count() == 20);
        rows->verticalScrollBar()->setValue(280);
        QTest::qWait(300);

        const int row = rows->indexAt(QPoint(4, 3)).row();
        const QImage before = screenOfRow(rows, row);
        QVERIFY(!before.isNull());

        emit backend->recentChatsLoaded(withTheLastChatUp(backend.get()));
        QTRY_COMPARE(rows->item(0)->data(workspace::Id).toString(), QStringLiteral("c-20"));
        QTest::qWait(400);

        // The picture of the row on the screen is the picture of the chat of the new order:
        // the owner sees the chat that moved up, not the chat that was there before.
        const QImage after = screenOfRow(rows, row);
        QVERIFY(!after.isNull());
        QVERIFY2(after != before, "The row on the screen kept the picture of the old order");
        const auto fresh = rows->viewport()->grab().toImage();
        const QRect rect = rows->visualItemRect(rows->item(row));
        const QImage drawn = fresh.copy(rect.left() + 11, rect.top() + 10, 36, 36);
        QVERIFY2(drawn != before, "The picture on the screen is not the picture of the row");
    }

    // The owner hovers a row: the picture of the row must not change, the row already shows
    // the chat of the new order.
    void hoveredRowKeepsItsPicture()
    {
        if (!needsRealDisplay())
            QSKIP("The pixels of a real screen are needed");
        auto backend = chatBackend();
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        emit backend->connectionChanged(true);
        auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QTRY_VERIFY(rows && rows->count() == 20);
        rows->verticalScrollBar()->setValue(280);
        QTest::qWait(300);

        emit backend->recentChatsLoaded(withTheLastChatUp(backend.get()));
        QTRY_COMPARE(rows->item(0)->data(workspace::Id).toString(), QStringLiteral("c-20"));
        QTest::qWait(400);

        const int row = rows->indexAt(QPoint(4, 3)).row();
        const QImage before = screenOfRow(rows, row);
        QVERIFY(!before.isNull());
        // The owner moves the mouse over the row: the row is drawn again.
        QTest::mouseMove(rows->viewport(), rows->visualItemRect(rows->item(row)).center());
        QTest::qWait(400);
        const QImage after = screenOfRow(rows, row);
        QVERIFY(!after.isNull());
        QCOMPARE(after, before);
    }

    // The same while another window holds the focus: the list of the chats still follows the
    // new order.
    void chatListFollowsTheNewOrderWithoutFocus()
    {
        if (!needsRealDisplay())
            QSKIP("The pixels of a real screen are needed");
        auto backend = chatBackend();
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        emit backend->connectionChanged(true);
        auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QTRY_VERIFY(rows && rows->count() == 20);
        rows->verticalScrollBar()->setValue(280);
        QTest::qWait(300);

        QWidget other;
        other.resize(200, 100);
        other.show();
        other.raise();
        other.activateWindow();
        QTest::qWait(300);

        emit backend->recentChatsLoaded(withTheLastChatUp(backend.get()));
        QTRY_COMPARE(rows->item(0)->data(workspace::Id).toString(), QStringLiteral("c-20"));
        QTest::qWait(400);

        const int row = rows->indexAt(QPoint(4, 3)).row();
        const QImage before = screenOfRow(rows, row);
        QTest::mouseMove(rows->viewport(), rows->visualItemRect(rows->item(row)).center());
        QTest::qWait(400);
        QCOMPARE(screenOfRow(rows, row), before);
    }

    // The list of the chats keeps the place of the owner when the chat under the visible area
    // moves up: the scroll stays at the end of the list and the chat at the top of the screen
    // stays the same.
    void chatListKeepsThePlaceOfTheOwnerAtTheBottom()
    {
        auto backend = chatBackend();
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        emit backend->connectionChanged(true);
        auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QTRY_VERIFY(rows && rows->count() == 20);
        QTest::qWait(100);

        // The owner scrolls to the bottom of the list.
        auto *scroll = rows->verticalScrollBar();
        scroll->setValue(scroll->maximum());
        QTest::qWait(100);
        const QString top = rows->item(rows->indexAt(QPoint(4, 3)).row())->data(workspace::Id).toString();
        QVERIFY(!top.isEmpty());

        // A new message in the last chat: it moves to the top of the list.
        emit backend->recentChatsLoaded(withTheLastChatUp(backend.get()));
        QTRY_COMPARE(rows->item(0)->data(workspace::Id).toString(), QStringLiteral("c-20"));
        QTest::qWait(100);

        // The owner stays at the end of the list: the scroll is at its maximum.
        QCOMPARE(scroll->value(), scroll->maximum());
        // The chat that moved up is not at the end of the list any more, and the chat the owner
        // was reading is still on the screen.
        const QString after = rows->item(rows->indexAt(QPoint(4, 3)).row())->data(workspace::Id).toString();
        QVERIFY(after != top);
        bool visible = false;
        for (int row = 0; row < rows->count(); ++row) {
            if (rows->item(row)->data(workspace::Id).toString() == top
                && rows->visualItemRect(rows->item(row)).intersects(rows->viewport()->rect()))
                visible = true;
        }
        QVERIFY2(visible, "The chat the owner was reading left the screen");
    }
};

QTEST_MAIN(ChatScreenTest)
#include "tst_ui_chat_screen.moc"
