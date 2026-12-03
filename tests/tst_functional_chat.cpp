// Scenario tests of the chat workspace: what the user does and sees, end to end through
// MainWindow, CloudBackend, HTTP and pull, with the portal played by a local stub.
// Scenario numbers follow the functional test plan (1 incoming, 2 read, 3 feed position,
// 4 message actions, 5 switching, window activity and network).

#include "functional_world.h"
#include "key_text.h"
#include "preview_cache_isolation.h"
#include "ui/forward_dialog.h"

#include <QMessageBox>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTemporaryDir>

using namespace bx;
using namespace functional;

class FunctionalChatTest final : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        m_settings = std::make_unique<QTemporaryDir>();
        QVERIFY(m_settings->isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings->path());
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_settings->path());
        // Every test starts with an empty cache of the previews: the pictures of the other tests
        // are not read.
        test_isolation::useEmptyPreviewCache();
    }

    // 1. Incoming message into the open chat: shown, the feed stays at the bottom,
    // the chat is read on the portal and no counter remains.
    void s1_incomingIntoOpenChat()
    {
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
        QTRY_VERIFY(ws.atBottom());

        const auto id = world.receive(91, QStringLiteral("Входящее в открытый чат"));
        QTRY_VERIFY(ws.messageRow(id));
        QTRY_VERIFY(ws.atBottom());
        ws.deliverRead();
        QTRY_VERIFY(!world.reads.isEmpty());
        QCOMPARE(world.reads.last().first, 91);
        QVERIFY(world.reads.last().second.contains(QString::number(id)));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 0);
        QTRY_COMPARE(ws.railCount(), 0);
    }

    // 1. Incoming message into another chat: its counter and the Chats badge grow,
    // the open history does not change.
    void s1_incomingIntoOtherChat()
    {
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
        const auto before = ws.shownIds();

        const auto id = world.receive(92, QStringLiteral("Входящее в другой чат"));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat92")), 1);
        QTRY_COMPARE(ws.railCount(), 1);
        QCOMPARE(ws.shownIds(), before);
        QVERIFY(!ws.messageRow(id));
        QVERIFY(world.reads.isEmpty() || world.reads.last().first != 92);
        QTRY_COMPARE(ws.attention->unread(), 1);

        world.receive(92, QStringLiteral("Ещё одно сообщение в тот же чат"));
        QTRY_COMPARE(ws.railCount(), 2);
        QCOMPARE(ws.attention->unread(), 1);
    }

    // 1. Incoming message while the window is minimized or hidden (main.cpp marks the workspace
    // invisible and in the background): the desktop popup goes out, the chat list counts the
    // message, nothing is read; after restoring the history shows it and it is read.
    void s1_incomingWhileWindowAway_data()
    {
        QTest::addColumn<bool>("hide");
        QTest::newRow("minimized") << false;
        QTest::newRow("hidden") << true;
    }
    void s1_incomingWhileWindowAway()
    {
        QFETCH(bool, hide);
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
        ws.deliverRead();
        QSignalSpy popups(ws.backend.get(), &CloudBackend::notificationReceived);
        const auto readsBefore = world.reads.size();

        if (hide)
            ws.window->hide();
        else
            ws.window->showMinimized();
        ws.activity(false);
        const auto id = world.receive(91, QStringLiteral("Пока окно свёрнуто"));
        QVERIFY(world.fixture.waitForPullDelivery());
        QTRY_COMPARE(popups.size(), 1);
        QVERIFY(popups.first().first().value<Notification>().text.contains(QStringLiteral("Пока окно свёрнуто")));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 1);
        QCOMPARE(world.reads.size(), readsBefore);

        ws.window->showNormal();
        QApplication::setActiveWindow(ws.window.get());
        ws.activity(true);
        QTRY_VERIFY(ws.messageRow(id));
        QTRY_VERIFY(ws.atBottom());
        ws.deliverRead();
        QTRY_VERIFY(world.reads.size() > readsBefore);
        QVERIFY(world.reads.last().second.contains(QString::number(id)));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 0);
    }

    // 1. A muted chat: its notifications are off. An incoming message shows in the list, but it
    // does not ring and the counters of the portal do not count it. Unmuting brings both back.
    void s1_mutedChatDoesNotRing()
    {
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        const auto openMenu = [&ws]() -> QMenu * {
            auto *list = ws.chatList();
            auto *row = ws.chatRow(QStringLiteral("chat91"));
            if (!list || !row)
                return nullptr;
            emit list->customContextMenuRequested(list->visualItemRect(row).center());
            return qobject_cast<QMenu *>(QApplication::activePopupWidget());
        };
        const auto menuAction = [&openMenu](const QString &text) -> QAction * {
            auto *menu = openMenu();
            if (!menu)
                return nullptr;
            for (auto *action : menu->actions())
                if (action->text() == text)
                    return action;
            return nullptr;
        };
        const auto muteFromMenu = [&menuAction](const QString &text) -> bool {
            auto *action = menuAction(text);
            if (!action)
                return false;
            action->trigger();
            return true;
        };
        QVERIFY(muteFromMenu(QStringLiteral("Выключить уведомления")));
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91"))->data(workspace::ChatMuted).toBool());
        QTRY_VERIFY(world.chats[91].muted);

        QSignalSpy popups(ws.backend.get(), &CloudBackend::notificationReceived);
        ws.window->hide();
        ws.activity(false);
        world.receive(91, QStringLiteral("Сообщение в заглушённый чат"));
        QVERIFY(world.fixture.waitForPullDelivery());
        // The badge of the row grows, but the chat does not ring and the counters skip it.
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 1);
        QCOMPARE(popups.size(), 0);
        QTRY_COMPARE(ws.attention->unread(), 0);
        QTRY_COMPARE(ws.railCount(), 0);
        ws.window->showNormal();
        QApplication::setActiveWindow(ws.window.get());
        ws.activity(true);

        // The client has answered the portal: the change of the chat is free again.
        QTRY_VERIFY_WITH_TIMEOUT([&] {
            auto *action = menuAction(QStringLiteral("Включить уведомления"));
            return action && action->isEnabled();
        }(), 5000);
        QVERIFY(muteFromMenu(QStringLiteral("Включить уведомления")));
        QTRY_VERIFY(!ws.chatRow(QStringLiteral("chat91"))->data(workspace::ChatMuted).toBool());
        QTRY_VERIFY(!world.chats[91].muted);
        ws.window->hide();
        ws.activity(false);
        world.receive(91, QStringLiteral("Сообщение в чат с уведомлениями"));
        QVERIFY(world.fixture.waitForPullDelivery());
        // The chat rings again and the counters count it.
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 2);
        QTRY_COMPARE(popups.size(), 1);
        QVERIFY(popups.first().first().value<Notification>().text.contains(QStringLiteral("уведомлениями")));
        QTRY_COMPARE(ws.attention->unread(), 1);
        QTRY_COMPARE(ws.railCount(), 2);
    }

    // 2. Opening a chat with unread messages reads them on the portal and clears its counter.
    void s2_openingUnreadChatReadsIt()
    {
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
        const auto first = world.receive(92, QStringLiteral("Первое"));
        const auto second = world.receive(92, QStringLiteral("Второе"));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat92")), 2);
        QTRY_COMPARE(ws.railCount(), 2);

        ws.openChat(QStringLiteral("chat92"));
        QTRY_VERIFY(ws.messageRow(second));
        QVERIFY(ws.messageRow(first));
        QCOMPARE(ws.title()->text(), QStringLiteral("Поддержка"));
        ws.deliverRead();
        QTRY_VERIFY(!world.reads.isEmpty() && world.reads.last().first == 92);
        QVERIFY(world.reads.last().second.contains(QString::number(second)));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat92")), 0);
        QTRY_COMPARE(ws.railCount(), 0);
    }

    // 2. Unread messages written before the start are counted in the list and on the Chats badge.
    void s2_startupShowsUnreadCounts()
    {
        ChatWorld world;
        world.add(92, ChatWorld::colleague, QStringLiteral("Пока клиент был закрыт"));
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat92")));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat92")), 1);
        QTRY_COMPARE(ws.railCount(), 1);
    }

    void dockMatchesOrdinaryUnreadBadgeWithTaskChats()
    {
        ChatWorld world;
        world.fixture.messengerPage = R"HTML(<script>
            BX.Messenger.v2.Application.Launch('messenger', {"currentUser":{"id":11},"counters":[
                {"chatId":92,"counter":0},{"chatId":93,"counter":4,"type":"tasksTask"}]});
            </script>)HTML";
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_COMPARE(ws.backend->unreadChatCount().value_or(-1), 4);
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
        world.receive(92, QStringLiteral("Сообщение в обычном чате"));
        QTRY_COMPARE(ws.backend->unreadChatCount().value_or(-1), 5);
        auto *badge = ws.window->findChild<QLabel *>(QStringLiteral("chatScopeUnreadBadge"));
        QVERIFY(badge);
        QTRY_COMPARE(badge->text(), QStringLiteral("1"));
        QCOMPARE(ws.attention->unread(), badge->text().toInt());
    }

    // 2. My message is read by the colleagues: the line under it names the first viewer and
    // counts the rest, as the portal sees them.
    void s2_viewersLineUnderMyMessage()
    {
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
        // Nobody read the message yet: the line has nothing to say.
        QVERIFY(ws.viewersLine().isEmpty());

        ws.input()->setFocus();
        typeText(ws.input(), QStringLiteral("Отчёт готов"));
        QTest::keyClick(ws.input(), Qt::Key_Return);
        QTRY_COMPARE(world.chats[91].messages.last().text, QStringLiteral("Отчёт готов"));
        const auto own = world.chats[91].messages.last().id;
        QTRY_VERIFY(ws.messageRow(own));
        QVERIFY(ws.viewersLine().isEmpty());

        // The colleagues read the message: the line counts the reader and names it.
        world.readByColleague(91);
        QTRY_VERIFY(world.fixture.waitForPullDelivery());
        QTRY_COMPARE(ws.viewersLine(), QStringLiteral("✓✓ Просмотрено: Мария"));
    }

    // 3. The feed stays at the bottom for an incoming and an own message.
    void s3_feedStaysAtBottom()
    {
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
        QTRY_VERIFY(ws.atBottom());

        world.receive(91, QStringLiteral("Входящее"));
        QTRY_COMPARE(ws.shownIds().size(), 26);
        QTRY_VERIFY(ws.atBottom());

        ws.input()->setFocus();
        typeText(ws.input(), QStringLiteral("Своё сообщение"));
        QTest::keyClick(ws.input(), Qt::Key_Return);
        QTRY_COMPARE(world.chats[91].messages.last().text, QStringLiteral("Своё сообщение"));
        const auto own = world.chats[91].messages.last().id;
        QTRY_VERIFY(ws.messageRow(own));
        QTRY_VERIFY(ws.atBottom());

    }

    // 3. A photo preview that arrives after the history is shown makes its row taller; the feed
    // stays at the bottom. Previews load only over https, which the local portal stub does not
    // serve, so this step runs the same MainWindow over the scripted pilot backend.
    void s3_photoPreviewKeepsBottom()
    {
        std::unique_ptr<bx::test::FixtureBackend> backend(bx::test::makeFixture());
        backend->holdMessageImages = true;
        backend->messages.clear();
        for (int i = 0; i < 30; ++i) {
            Message message;
            message.id = QString::number(1000 + i);
            message.text = QStringLiteral("Сообщение %1").arg(i);
            backend->messages.append(message);
        }
        MessageFile file;
        file.id = QStringLiteral("800");
        file.name = QStringLiteral("Фото.png");
        file.isImage = true;
        file.size = 8611;
        file.downloadUrl = QUrl(QStringLiteral("https://example.bitrix24.ru/disk/downloadFile/800/"));
        file.previewUrl = QUrl(QStringLiteral("https://example.bitrix24.ru/disk/showFile/800/"));
        Message photo;
        photo.id = QStringLiteral("2000");
        photo.files = {file};
        backend->messages.append(photo);

        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(1000, 640);
        window.show();
        QApplication::setActiveWindow(&window);
        auto *history = bx::test::findAccessible<QListWidget>(&window, QStringLiteral("Сообщения чата"));
        QVERIFY(history);
        QTRY_VERIFY(history->count() >= 31);
        auto *bar = history->verticalScrollBar();
        QTRY_COMPARE(bar->value(), bar->maximum());
        QTRY_COMPARE(backend->imageRequests.count(file.previewUrl), 1);
        auto *row = history->item(history->count() - 1);
        QCOMPARE(row->data(workspace::ReceiptMessageId).toString(), photo.id);
        const auto height = history->visualItemRect(row).height();

        QImage image(320, 480, QImage::Format_RGB32);
        image.fill(Qt::darkCyan);
        QByteArray png;
        QBuffer buffer(&png);
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        QVERIFY(image.save(&buffer, "PNG"));
        emit backend->messageImageLoaded(file.previewUrl, png);
        QTRY_VERIFY(history->visualItemRect(row).height() > height);
        QTRY_COMPARE(bar->value(), bar->maximum());
        QTest::qWait(200);
        QCOMPARE(bar->value(), bar->maximum());
    }

    // 3. Scrolling to the top loads the older page; the message the user was looking at stays in place.
    void s3_olderPageKeepsViewport()
    {
        ChatWorld world;
        for (int i = 0; i < 40; ++i)
            world.chats[91].messages.prepend({600 - i, ChatWorld::colleague, QStringLiteral("Старое %1").arg(i)});
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
        QTRY_VERIFY(ws.atBottom());
        QVERIFY(!ws.shownIds().contains(QStringLiteral("705")));
        auto *list = ws.history();
        const auto oldest = ws.shownIds().constFirst();
        list->verticalScrollBar()->setValue(0);
        const QPointF inside(list->viewport()->width() / 2.0, 20.0);
        QWheelEvent wheel(inside, list->viewport()->mapToGlobal(inside), {}, QPoint(0, 120), Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(list->viewport(), &wheel);
        QTRY_VERIFY_WITH_TIMEOUT(ws.shownIds().contains(QStringLiteral("705")), 10000);
        auto *anchor = ws.messageRow(oldest.toLongLong());
        QVERIFY(anchor);
        const auto rect = list->visualItemRect(anchor);
        QVERIFY2(rect.bottom() >= 0 && rect.top() < list->viewport()->height(),
                 "the message that was on top before the older page must stay on screen");
        QVERIFY(list->verticalScrollBar()->value() > 0);
        QTest::qWait(300);
        QCOMPARE(list->visualItemRect(anchor).top(), rect.top());
    }

    // 3. A user who scrolled up keeps the position when messages arrive.
    void s3_scrolledUpKeepsPosition()
    {
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
        QTRY_VERIFY(ws.atBottom());
        auto *list = ws.history();
        auto *bar = list->verticalScrollBar();
        QVERIFY(bar->maximum() > 0);
        bar->setValue(bar->maximum() / 3);
        const auto topRow = [list] {
            return list->itemAt(QPoint(list->viewport()->width() / 2, 4))->data(workspace::ReceiptMessageId).toString();
        };
        const auto anchor = topRow();
        const auto offset = list->visualItemRect(list->itemAt(QPoint(list->viewport()->width() / 2, 4))).top();

        const auto id = world.receive(91, QStringLiteral("Не сдвигай меня"));
        QTRY_VERIFY(ws.messageRow(id));
        QCOMPARE(topRow(), anchor);
        QCOMPARE(list->visualItemRect(list->itemAt(QPoint(list->viewport()->width() / 2, 4))).top(), offset);
        QVERIFY(!ws.atBottom());
    }

    // 4. Sending, replying with a quote, editing, reacting and deleting through the message menu.
    void s4_messageActions()
    {
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));

        // send
        ws.input()->setFocus();
        typeText(ws.input(), QStringLiteral("Привет всем"));
        QTest::keyClick(ws.input(), Qt::Key_Return);
        QTRY_COMPARE(world.chats[91].messages.last().text, QStringLiteral("Привет всем"));
        const auto sent = world.chats[91].messages.last().id;
        QTRY_VERIFY(ws.messageRow(sent));
        QVERIFY(ws.input()->toPlainText().isEmpty());

        // reply (quote) to the colleague's message 729
        auto *menu = ws.messageMenu(729);
        QVERIFY(menu);
        auto *reply = Workspace::action(menu, QStringLiteral("Ответить"));
        QVERIFY(reply);
        menu->setActiveAction(reply);
        QTest::keyClick(menu, Qt::Key_Return);
        auto *strip = bx::test::findAccessible<QLabel>(ws.window.get(), QStringLiteral("Цитата в черновике"));
        QTRY_VERIFY(strip && strip->isVisible());
        typeText(ws.input(), QStringLiteral("Отвечаю"));
        QTest::keyClick(ws.input(), Qt::Key_Return);
        QTRY_COMPARE(world.chats[91].messages.last().text, QStringLiteral("Отвечаю"));
        QCOMPARE(world.chats[91].messages.last().replyId, 729);
        const auto answer = world.chats[91].messages.last().id;
        QTRY_VERIFY(ws.messageRow(answer));
        QTRY_VERIFY(!ws.messageRow(answer)->data(workspace::ReplyPreview).toString().isEmpty());
        QVERIFY(!strip->isVisible());

        // edit own message
        menu = ws.messageMenu(sent);
        QVERIFY(menu);
        auto *edit = Workspace::action(menu, QStringLiteral("Редактировать…"));
        QVERIFY(edit);
        edit->trigger();
        menu->hide();
        QTRY_COMPARE(ws.input()->toPlainText(), QStringLiteral("Привет всем"));
        ws.input()->selectAll();
        typeText(ws.input(), QStringLiteral("Привет, команда"));
        QTest::keyClick(ws.input(), Qt::Key_Return);
        QTRY_COMPARE(world.find(sent)->text, QStringLiteral("Привет, команда"));
        QTRY_COMPARE(ws.messageRow(sent)->data(workspace::Detail).toString(), QStringLiteral("Привет, команда"));

        // reaction
        menu = ws.messageMenu(729);
        QVERIFY(menu);
        auto *reactions = Workspace::action(menu, QStringLiteral("Реакция"));
        QVERIFY(reactions && reactions->menu());
        reactions->menu()->actions().first()->trigger();
        menu->hide();
        QTRY_COMPARE(world.reactions.size(), 1);
        QVERIFY(world.reactions.first().startsWith(QStringLiteral("729:")));

        // delete own message after confirmation
        menu = ws.messageMenu(sent);
        QVERIFY(menu);
        auto *remove = Workspace::action(menu, QStringLiteral("Удалить…"));
        QVERIFY(remove);
        remove->trigger();
        menu->hide();
        QMessageBox *confirm = nullptr;
        QTRY_VERIFY((confirm = ws.window->findChild<QMessageBox *>(QStringLiteral("messageDeleteConfirmation"))));
        confirm->button(QMessageBox::Yes)->click();
        QTRY_VERIFY(!world.find(sent));
        QTRY_VERIFY(!ws.messageRow(sent));
    }

    // 4. Forwarding: open the dialog from the message menu, pick the recipient, OK. The client
    // must not crash, the message reaches the other chat and the user sees it there.
    void s4_forward_data()
    {
        QTest::addColumn<bool>("refreshWhileOpen");
        QTest::newRow("quiet") << false;
        QTest::newRow("message arrives while the dialog is open") << true;
    }
    void s4_forward()
    {
        QFETCH(bool, refreshWhileOpen);
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
        const auto messagesBefore = world.chats[92].messages.size();

        auto *menu = ws.messageMenu(729);
        QVERIFY(menu);
        auto *forward = Workspace::action(menu, QStringLiteral("Переслать…"));
        QVERIFY(forward);
        menu->setActiveAction(forward);
        QTest::keyClick(menu, Qt::Key_Return);
        // The choice of the recipient is window-modal and opens without a nested event loop.
        ui::ForwardDialog *dialog = nullptr;
        QTRY_VERIFY((dialog = ws.window->findChild<ui::ForwardDialog *>(QStringLiteral("forwardMessageDialog")))
                    && dialog->isVisible());
        auto *rows = bx::test::findAccessible<QListWidget>(dialog, QStringLiteral("Чаты для пересылки"));
        auto *search = bx::test::findAccessible<QLineEdit>(dialog, QStringLiteral("Поиск чата для пересылки"));
        QVERIFY(rows && search);
        QTRY_COMPARE(rows->count(), 2);
        if (refreshWhileOpen) {
            const auto id = world.receive(91, QStringLiteral("Пока выбираю получателя"));
            QTRY_VERIFY(ws.messageRow(id));
            world.receive(92, QStringLiteral("И в получателе"));
            QTest::qWait(600);
            QVERIFY(dialog->isVisible());
        }
        // The chat of the colleague is marked in the list, as the assignee of a task.
        int support = -1;
        for (int row = 0; row < rows->count(); ++row) {
            if (rows->item(row)->data(Qt::AccessibleTextRole).toString().startsWith(QStringLiteral("Поддержка")))
                support = row;
        }
        QVERIFY(support >= 0);
        QTest::mouseClick(rows->viewport(), Qt::LeftButton, Qt::NoModifier,
                          rows->visualItemRect(rows->item(support)).center());
        search->setFocus();
        QTest::keyClick(search, Qt::Key_Return);
        QTRY_VERIFY(!dialog->isVisible());
        const auto forwarded = [&world]() -> const WorldMessage * {
            for (const auto &message : world.chats[92].messages) {
                if (message.forward.value(QStringLiteral("id")).toString() == QLatin1String("729"))
                    return &message;
            }
            return nullptr;
        };
        QTRY_VERIFY(forwarded());
        QCOMPARE(world.chats[92].messages.size(), messagesBefore + (refreshWhileOpen ? 2 : 1));
        QCOMPARE(forwarded()->text, world.find(729)->text);
        const auto copy = forwarded()->id;

        ws.openChat(QStringLiteral("chat92"));
        QTRY_VERIFY(ws.messageRow(copy));
        QVERIFY(!ws.messageRow(copy)->data(workspace::ForwardByline).toString().isEmpty());
    }

    // 5. Switching chats back and forth keeps each history and counter right.
    void s5_switchingChats()
    {
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
        for (int round = 0; round < 3; ++round) {
            ws.openChat(QStringLiteral("chat92"));
            QTRY_COMPARE(ws.title()->text(), QStringLiteral("Поддержка"));
            QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("801")));
            QVERIFY(!ws.shownIds().contains(QStringLiteral("730")));
            ws.openChat(QStringLiteral("chat91"));
            QTRY_COMPARE(ws.title()->text(), QStringLiteral("Команда"));
            QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
            QVERIFY(!ws.shownIds().contains(QStringLiteral("801")));
            QTRY_VERIFY(ws.atBottom());
        }
        const auto id = world.receive(92, QStringLiteral("Пока открыт другой"));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat92")), 1);
        ws.openChat(QStringLiteral("chat92"));
        QTRY_VERIFY(ws.messageRow(id));
        ws.deliverRead();
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat92")), 0);
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
        QCOMPARE(ws.chatCount(QStringLiteral("chat92")), 0);
        QCOMPARE(ws.railCount(), 0);
    }

    // 5. Minimize and restore with nothing new: the same history, still at the bottom, counters zero.
    void s5_minimizeAndRestore()
    {
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
        QTRY_VERIFY(ws.atBottom());
        const auto shown = ws.shownIds();
        for (int round = 0; round < 2; ++round) {
            ws.window->showMinimized();
            ws.activity(false);
            QTest::qWait(50);
            ws.window->showNormal();
            QApplication::setActiveWindow(ws.window.get());
            ws.activity(true);
            QTRY_COMPARE(ws.shownIds(), shown);
            QTRY_VERIFY(ws.atBottom());
            QCOMPARE(ws.chatCount(QStringLiteral("chat91")), 0);
            QCOMPARE(ws.railCount(), 0);
        }
    }

    // 5. The pull connection drops; messages written meanwhile appear after it comes back,
    // in the open history and as a counter of the other chat.
    void s5_networkLossAndReturn_data()
    {
        QTest::addColumn<bool>("soonAfterCounters");
        QTest::newRow("long after the last counter load") << false;
        QTest::newRow("within 15 s of the last counter load") << true;
    }
    void s5_networkLossAndReturn()
    {
        QFETCH(bool, soonAfterCounters);
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
        QSignalSpy connection(ws.backend.get(), &Backend::connectionChanged);
        const auto sockets = world.fixture.socketRequests.size();
        if (!soonAfterCounters)
            CloudTestAccess::expireChatBadgeCooldown(*ws.backend);
        world.fixture.closePull();
        const auto missedHere = world.add(91, ChatWorld::colleague, QStringLiteral("Пока не было сети")).id;
        world.add(92, ChatWorld::colleague, QStringLiteral("И здесь тоже"));
        QTRY_VERIFY_WITH_TIMEOUT(world.fixture.socketRequests.size() > sockets, 15000);
        QTRY_VERIFY_WITH_TIMEOUT(ws.messageRow(missedHere), 10000);
        QTRY_COMPARE_WITH_TIMEOUT(ws.chatCount(QStringLiteral("chat92")), 1, 10000);
        QTRY_VERIFY(ws.atBottom());
        ws.deliverRead();
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 0);
        QTRY_COMPARE(ws.railCount(), 1);
    }

    // 2. The user follows the notification into the open chat: the jump to the newest
    // message must not pause the read of the visible message. The badge of the chat and
    // the separator above the unread message go away.
    void s2_jumpIntoOpenChatReadsTheVisibleMessage()
    {
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        ws.holdVisibleRead();
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));
        QTRY_VERIFY(ws.atBottom());

        const auto id = world.receive(91, QStringLiteral("Пожалуйста"));
        QTRY_VERIFY(ws.messageRow(id));
        QVERIFY(ws.hasUnreadDivider());
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 1);

        // The notification is clicked: the client jumps to the message in the open chat.
        QVERIFY(ws.panel());
        ws.panel()->openLinkedChat({NotificationTargetKind::Chat, QStringLiteral("chat91"),
                                    QString::number(id), {}, {}});
        ws.deliverVisibleRead();

        // The visible message is read on the portal: the badge and the separator are gone.
        QTRY_VERIFY(!world.reads.isEmpty());
        QCOMPARE(world.reads.last().first, 91);
        QVERIFY(world.reads.last().second.contains(QString::number(id)));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 0);
        QTRY_VERIFY(!ws.hasUnreadDivider());
    }

    // 2. A jump to an older message keeps the pause: the newer messages that are not on
    // the screen stay unread.
    void s2_jumpToOlderMessageKeepsTheTailUnread()
    {
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        ws.holdVisibleRead();
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));

        const auto first = world.receive(91, QStringLiteral("Первое"));
        const auto second = world.receive(91, QStringLiteral("Второе"));
        QTRY_VERIFY(ws.messageRow(second));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 2);

        // The notification points to an old message of the same chat.
        QVERIFY(ws.panel());
        const auto oldest = ws.shownIds().first();
        QVERIFY(!oldest.isEmpty());
        ws.panel()->openLinkedChat({NotificationTargetKind::Chat, QStringLiteral("chat91"),
                                    oldest, {}, {}});
        QVERIFY(!ws.atBottom());
        ws.deliverVisibleRead();

        // The unseen tail is not read.
        QVERIFY(world.reads.isEmpty() || !world.reads.last().second.contains(QString::number(second)));
        QVERIFY(world.reads.isEmpty() || !world.reads.last().second.contains(QString::number(first)));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 2);
        QVERIFY(ws.hasUnreadDivider());
    }

    // 2. A jump to an old unread message reads that message: it is on the screen, and the
    // newer messages that are not on the screen stay unread.
    void s2_jumpToOldUnreadMessageReadsIt()
    {
        ChatWorld world;
        // The oldest message of the feed is unread: the jump to it reads it.
        world.chats[91].readThrough = 705;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        ws.holdVisibleRead();
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));

        const auto oldest = ws.shownIds().first();
        QVERIFY(!oldest.isEmpty());
        QVERIFY(oldest.toLongLong() > world.chats[91].readThrough);
        const auto unreadBefore = ws.chatCount(QStringLiteral("chat91"));
        QVERIFY(unreadBefore > 0);

        ws.panel()->openLinkedChat({NotificationTargetKind::Chat, QStringLiteral("chat91"),
                                    oldest, {}, {}});
        QVERIFY(!ws.atBottom());
        // The feed settles after the jump: the read is delivered until the store reads the
        // message we jumped to. The instant of the delivery is not what the test is about.
        QTRY_VERIFY_WITH_TIMEOUT([&] {
            ws.deliverVisibleRead();
            return !world.reads.isEmpty();
        }(), 5000);

        // The message we jumped to is read, the unseen tail is not.
        QVERIFY(world.reads.last().second.contains(oldest));
        QVERIFY(!world.reads.last().second.contains(QStringLiteral("730")));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), unreadBefore - 1);
        QVERIFY(ws.hasUnreadDivider());
    }

    // 2. The portal refuses the read: the ids are not lost, the next trigger of the read
    // sends them again and the badge goes away.
    void s2_failedReadIsRepeatedOnTheNextTrigger()
    {
        ChatWorld world;
        int attempts = 0;
        world.fixture.route(QStringLiteral("im.v2.Chat.Message.read"),
            [&world, &attempts](const cloud_test::Request &request) {
                const int id = request.field(QStringLiteral("chatId")).toInt();
                QStringList ids;
                for (int index = 0;; ++index) {
                    const auto value = request.field(QStringLiteral("ids[%1]").arg(index));
                    if (value.isEmpty())
                        break;
                    ids.append(value);
                }
                world.reads.append({id, ids});
                if (++attempts == 1)
                    return QByteArray(R"({"status":"error","errors":[{"code":"ACCESS_DENIED"}]})");
                for (const auto &value : ids)
                    world.chats[id].readThrough = std::max(world.chats[id].readThrough, value.toLongLong());
                return cloud_test::ajaxResult(QJsonDocument(QJsonObject{
                    {QStringLiteral("chatId"), id},
                    {QStringLiteral("lastId"), world.chats[id].readThrough},
                    {QStringLiteral("counter"), world.unread(id)}}).toJson(QJsonDocument::Compact));
            });
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        ws.holdVisibleRead();
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));

        const auto id = world.receive(91, QStringLiteral("Пожалуйста"));
        QTRY_VERIFY(ws.messageRow(id));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 1);

        // The first read fails on the portal, and its answer comes late: the ids of the
        // failed read must not be lost while the answer is on the way.
        world.fixture.hold(QStringLiteral("im.v2.Chat.Message.read"));
        ws.deliverVisibleRead();
        QTRY_VERIFY(attempts >= 1);
        QVERIFY(world.fixture.isHeld(QStringLiteral("im.v2.Chat.Message.read")));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 1);

        // The answer of the portal arrives: the ids of the failed read wait for the next
        // trigger of the read.
        world.fixture.release(QStringLiteral("im.v2.Chat.Message.read"));
        QTRY_VERIFY(!CloudTestAccess::pendingReadIds(*ws.backend, QStringLiteral("chat91")).isEmpty());

        // The message leaves the screen: the feed is scrolled up.
        ws.scrollHistoryUp();
        ws.deliverVisibleRead();
        QTRY_VERIFY(attempts >= 2);
        // The repeated read carries the id of the failed read.
        QVERIFY(world.reads.last().second.contains(QString::number(id)));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 0);
    }

    // 3. The focus of the window arrives before the client knows that the window is in
    // the foreground: the read of the visible messages goes out when the foreground is
    // known.
    void s2_foregroundSchedulesTheVisibleRead()
    {
        ChatWorld world;
        QVERIFY(world.fixture.start());
        Workspace ws(world);
        QVERIFY(ws.start());
        ws.holdVisibleRead();
        QTRY_VERIFY(ws.chatRow(QStringLiteral("chat91")));
        ws.openChat(QStringLiteral("chat91"));
        QTRY_VERIFY(ws.shownIds().contains(QStringLiteral("730")));

        const auto id = world.receive(91, QStringLiteral("Пожалуйста"));
        QTRY_VERIFY(ws.messageRow(id));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 1);

        // The window goes to the background: the read of the visible message is dropped.
        ws.activity(false);
        // The portal does not answer the history reload: the read of the visible
        // messages must not wait for it.
        world.fixture.route(QStringLiteral("im.v2.Chat.load"),
                            cloud_test::ajaxResult(R"({"status":"error","errors":[{"code":"ACCESS_DENIED"}]})"));
        ws.releaseVisibleRead();

        // The window takes the focus, but the client does not know yet that it is in the
        // foreground: the planned read is dropped.
        ws.input()->setFocus(Qt::OtherFocusReason);
        ws.history()->setFocus(Qt::OtherFocusReason);
        QTest::qWait(400);
        QVERIFY(world.reads.isEmpty());
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 1);

        // The client learns that the window is in the foreground: the read of the visible
        // messages is planned right away, without waiting for the history reload.
        ws.activity(true);
        QVERIFY(ws.readTimer()->isActive());
        QTRY_VERIFY(!world.reads.isEmpty());
        QCOMPARE(world.reads.last().first, 91);
        QVERIFY(world.reads.last().second.contains(QString::number(id)));
        QTRY_COMPARE(ws.chatCount(QStringLiteral("chat91")), 0);
    }

private:
    std::unique_ptr<QTemporaryDir> m_settings;
};

QTEST_MAIN(FunctionalChatTest)
#include "tst_functional_chat.moc"
