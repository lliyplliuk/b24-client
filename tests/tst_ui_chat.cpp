#include <QContextMenuEvent>
#include <QInputDialog>
#include <QPainter>
#include <QPointer>
#include <QTimer>
#include <QToolButton>
#include "core/operations.h"
#include "ui/chat_view_bar.h"
#include "pilot_fixture.h"
#include "ui/chat_panel.h"
#include "ui/choice_chips.h"
#include "ui/forward_dialog.h"
#include "ui/forward_row_delegate.h"
#include "ui/row_painter.h"
#include "ui/workspace_directory.h"
#include "ui/workspace_row_style.h"

using namespace bx;
using namespace bx::test;

// The spy of the rows of a list: it remembers how many times a row was drawn and with which
// title. The rows of the chat list are drawn by the shared painter, the spy only watches.
class PaintSpy final : public QStyledItemDelegate {
public:
    explicit PaintSpy(QListWidget *view, workspace::Row style)
        : QStyledItemDelegate(view), m_painter(new workspace::RowPainter(view, style))
    {
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        ++paintCount;
        if (index.row() == 0)
            ++topRowPaints; // the rounds of the drawing of the list
        lastTitle.insert(index.row(), index.data(workspace::Title).toString());
        m_painter->paint(painter, option, index);
    }

    mutable int paintCount = 0;
    mutable int topRowPaints = 0;
    mutable QHash<int, QString> lastTitle;

private:
    workspace::RowPainter *m_painter;
};

class UiChatTest : public PilotFixture {
    Q_OBJECT

private slots:
    // The menu of a row of the chat list turns the notifications of the chat off and on again.
    void chatRowMenuMutesTheChat()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->demoMode = false;
        backend->chats.first().id = QStringLiteral("chat91");
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        emit backend->connectionChanged(true);
        auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QTRY_VERIFY(rows && rows->count() > 0);
        const auto menuAction = [&rows](const QString &text) -> QAction * {
            emit rows->customContextMenuRequested(rows->visualItemRect(rows->item(0)).center());
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if (!menu)
                return nullptr;
            for (auto *action : menu->actions())
                if (action->text() == text)
                    return action;
            return nullptr;
        };
        auto *mute = menuAction(QStringLiteral("Выключить уведомления"));
        QVERIFY(mute);
        mute->trigger();
        QCOMPARE(backend->muteTarget, QStringLiteral("chat91"));
        QVERIFY(backend->muteValue);
        // The row answers at once: the chat is muted in the list.
        QTRY_VERIFY(rows->item(0)->data(workspace::ChatMuted).toBool());
        // The portal confirms the change: the next action is free again.
        emit backend->chatMuteChanged(QStringLiteral("chat91"), true);
        // The menu names the other action now.
        auto *unmute = menuAction(QStringLiteral("Включить уведомления"));
        QVERIFY(unmute);
        QVERIFY(unmute->isEnabled());
        unmute->trigger();
        QCOMPARE(backend->muteTarget, QStringLiteral("chat91"));
        QVERIFY(!backend->muteValue);
        QTRY_VERIFY(!rows->item(0)->data(workspace::ChatMuted).toBool());
    }

    // A refused change puts the old state of the row back and shows the reason.
    void refusedChatMutePutsTheRowBack()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->demoMode = false;
        backend->chats.first().id = QStringLiteral("chat91");
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        emit backend->connectionChanged(true);
        auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QTRY_VERIFY(rows && rows->count() > 0);
        emit rows->customContextMenuRequested(rows->visualItemRect(rows->item(0)).center());
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(menu);
        QAction *mute = nullptr;
        for (auto *action : menu->actions())
            if (action->text() == QStringLiteral("Выключить уведомления"))
                mute = action;
        QVERIFY(mute);
        mute->trigger();
        QTRY_VERIFY(rows->item(0)->data(workspace::ChatMuted).toBool());
        emit backend->failed(operationKey(OperationKind::ChatMute, QStringLiteral("chat91")),
                             QStringLiteral("Портал не отключил уведомления чата"));
        QTRY_VERIFY(!rows->item(0)->data(workspace::ChatMuted).toBool());
    }

    // The context menu of a message of the open chat has the same item: one action, two surfaces.
    // The header of the open chat has no own button of the chat actions.
    void openChatMessageMenuMutesTheChat()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->demoMode = false;
        backend->chats.first().id = QStringLiteral("chat91");
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        emit backend->connectionChanged(true);
        auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QTRY_VERIFY(rows && rows->count() > 0);
        QVERIFY(!findAccessible<QPushButton>(&window, QStringLiteral("Действия чата")));
        QTest::mouseClick(rows->viewport(), Qt::LeftButton, Qt::NoModifier,
                          rows->visualItemRect(rows->item(0)).center());
        auto *messages = findAccessible<QListWidget>(&window, QStringLiteral("Сообщения чата"));
        QVERIFY(messages);
        QTRY_VERIFY(messages->count() > 0);
        const auto point = messages->visualItemRect(messages->item(0)).center();
        const auto global = messages->viewport()->mapToGlobal(point);
        QContextMenuEvent event(QContextMenuEvent::Mouse, point, global);
        QApplication::sendEvent(messages->viewport(), &event);
        auto *menu = window.findChild<QMenu *>(QStringLiteral("messageContextMenu"));
        QVERIFY(menu);
        QAction *mute = nullptr;
        for (auto *action : menu->actions())
            if (action->text() == QStringLiteral("Выключить уведомления"))
                mute = action;
        QVERIFY(mute);
        QVERIFY(mute->isEnabled());
        mute->trigger();
        QCOMPARE(backend->muteTarget, QStringLiteral("chat91"));
        QVERIFY(backend->muteValue);
        QTRY_VERIFY(rows->item(0)->data(workspace::ChatMuted).toBool());
    }

    void chatMemberPromptOpensAfterTheDirectoryMenuIsGone()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->demoMode = false;
        backend->accountScope = QStringLiteral("fixture/account");
        backend->chats.first().id = QStringLiteral("chat91");
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        emit backend->connectionChanged(true);
        auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QTRY_VERIFY(rows && rows->count() > 0);
        emit rows->customContextMenuRequested(rows->visualItemRect(rows->item(0)).center());
        const QPointer<QMenu> menu(qobject_cast<QMenu *>(QApplication::activePopupWidget()));
        QVERIFY(menu);
        QAction *add = nullptr;
        for (auto *action : menu->actions())
            if (action->text() == QStringLiteral("Добавить участника"))
                add = action;
        QVERIFY(add);
        const auto prompt = [&window]() -> QInputDialog * {
            for (auto *dialog : window.findChildren<QInputDialog *>())
                if (dialog->isVisible() && dialog->windowTitle() == QStringLiteral("Добавить участника"))
                    return dialog;
            return nullptr;
        };
        // The menu deletes itself once hidden: a prompt with its own event loop inside the menu activation
        // let that deletion run while QMenu was still on the stack.
        bool shownInsideMenu = false;
        bool returned = false;
        QTimer guard;
        guard.setInterval(10);
        connect(&guard, &QTimer::timeout, &window, [&] {
            if (auto *dialog = prompt(); dialog && !returned) {
                shownInsideMenu = true;
                dialog->reject();
            }
        });
        guard.start();
        menu->setActiveAction(add);
        QTest::keyClick(menu, Qt::Key_Return);
        returned = true;
        guard.stop();
        QVERIFY2(!shownInsideMenu, "the member prompt ran its own event loop inside the menu activation");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QTRY_VERIFY(menu.isNull());
        QTRY_VERIFY(prompt());
        auto *dialog = prompt();
        QVERIFY(backend->chatMemberChanges.isEmpty());
        QCOMPARE(dialog->windowModality(), Qt::WindowModal);
        dialog->setTextValue(QStringLiteral(" 42 "));
        dialog->accept();
        QCOMPARE(backend->chatMemberChanges,
                 (QList<QStringList>{{QStringLiteral("chat91"), QStringLiteral("42"), QStringLiteral("add")}}));
    }

    void newChatOpensSelectedPeople_data()
    {
        QTest::addColumn<bool>("existing");
        QTest::addColumn<bool>("group");
        QTest::addColumn<QString>("groupName");
        QTest::addColumn<bool>("failure");
        QTest::newRow("empty-personal") << false << false << QString() << false;
        QTest::newRow("existing-personal") << true << false << QString() << false;
        QTest::newRow("untitled-group") << false << true << QString() << false;
        QTest::newRow("group-error") << false << true << QStringLiteral("Команда") << true;
    }

    void newChatOpensSelectedPeople()
    {
        QFETCH(bool, existing);
        QFETCH(bool, group);
        QFETCH(QString, groupName);
        QFETCH(bool, failure);
        struct BackendWithCreation : FixtureBackend {
            QStringList members;
            QString title;
            int calls = 0;
            void createGroupChat(const QString &name, const QStringList &ids) override
            {
                members = ids;
                title = name;
                ++calls;
            }
        } backend;
        backend.people = {{QStringLiteral("42"), QStringLiteral("Ирина"), {}, {}},
                          {QStringLiteral("37"), QStringLiteral("Иван"), {}, {}}};
        if (existing)
            backend.chats = {{QStringLiteral("42"), QStringLiteral("Ирина")}};
        MainWindow window(&backend, bx::test::workspaceSections());
        window.show();
        auto *panel = window.findChild<ChatPanel *>();
        auto *button = findAccessible<QPushButton>(&window, QStringLiteral("Новый чат"));
        QVERIFY(panel && button && button->isVisible());
        if (group) {
            auto *sections = window.findChild<QListWidget *>(QStringLiteral("sections"));
            QVERIFY(sections);
            QApplication::setActiveWindow(&window);
            sections->setFocus();
            QTest::keyClick(sections, Qt::Key_N, Qt::ControlModifier);
        } else if (existing) {
            auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
            QVERIFY(rows && rows->currentItem());
            emit rows->customContextMenuRequested(rows->visualItemRect(rows->currentItem()).center());
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            QVERIFY(menu);
            auto *action = menu->actions().first();
            QCOMPARE(action->text(), QStringLiteral("Новый чат"));
            menu->close();
            action->trigger();
        } else {
            button->click();
        }
        QTRY_VERIFY(QApplication::activeModalWidget());
        auto *dialog = QApplication::activeModalWidget();
        auto *list = findAccessible<QListWidget>(dialog, QStringLiteral("Найденные сотрудники"));
        auto *title = findAccessible<QLineEdit>(dialog, QStringLiteral("Название группы"));
        auto *submit = findAccessible<QPushButton>(dialog, QStringLiteral("Открыть чат"));
        QVERIFY(list && title && submit);
        QVERIFY(!submit->isEnabled());
        QTRY_COMPARE(list->count(), 2);
        const auto selectPerson = [list](int row) {
            QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(list->item(row)).center());
        };
        selectPerson(0);
        QVERIFY(!title->isVisible());
        QVERIFY(submit->isEnabled());
        if (group) {
            selectPerson(1);
            QVERIFY(title->isVisible());
            title->setText(groupName);
        }
        submit->click();
        if (group) {
            QCOMPARE(backend.calls, 1);
            QCOMPARE(backend.members, QStringList({QStringLiteral("42"), QStringLiteral("37")}));
            QCOMPARE(backend.title, groupName);
            button->click();
            QVERIFY(!button->isEnabled());
            if (failure) {
                QSignalSpy status(panel, &ChatPanel::statusChanged);
                const auto reason = QStringLiteral("Нет доступа к созданию чатов");
                emit backend.failed(operationKey(OperationKind::CreateChat), reason);
                QVERIFY(!status.isEmpty());
                QCOMPARE(status.last().first().toString(), reason);
                QVERIFY(button->isEnabled());
                QVERIFY(panel->currentDialog().isEmpty());
                return;
            }
            emit backend.groupChatCreated(QStringLiteral("chat501"));
        }
        const auto id = group ? QStringLiteral("chat501") : QStringLiteral("42");
        QCOMPARE(panel->currentDialog(), id);
        QVERIFY(backend.chatRefreshCalls.contains(id));
        QVERIFY(panel->composer()->isVisible());
        QCOMPARE(backend.calls, group ? 1 : 0);
        if (!group) {
            auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
            QVERIFY(rows);
            QCOMPARE(rows->count(), 1);
            QCOMPARE(rows->currentItem()->data(workspace::Id).toString(), id);
            auto *input = panel->composer()->input();
            input->setPlainText(QStringLiteral("Привет"));
            QTest::keyClick(input, Qt::Key_Return);
            QCOMPARE(backend.sentChat, QStringLiteral("Привет"));
        }
    }

    void viewSelectorButtonShowsOnlyItsTitle_data()
    {
        QTest::addColumn<int>("view");
        QTest::newRow("all") << int(ui::ChatViewBar::All);
        QTest::newRow("personal") << int(ui::ChatViewBar::Personal);
        QTest::newRow("groups") << int(ui::ChatViewBar::Groups);
        QTest::newRow("tasks") << int(ui::ChatViewBar::Tasks);
    }

    // The button face is its title only: no icon, no default action, and nothing drawn in the gap between
    // the words (a stray chevron once landed on the space when a ":disabled::menu-indicator" rule was misordered).
    void viewSelectorButtonShowsOnlyItsTitle()
    {
        QFETCH(int, view);
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(1280, 800);
        window.show();
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        QVERIFY(tabs);
        tabs->setState(view, false);
        tabs->resize(320, tabs->height());
        auto *button = tabs->viewButton();
        QVERIFY(button->icon().isNull());
        QVERIFY(!button->defaultAction());
        QCOMPARE(button->text(), tabs->viewTitle(view));
        const QImage image = button->grab().toImage().convertToFormat(QImage::Format_RGB32);
        const QString dir = qEnvironmentVariable("BX_SELECT_CHECK_DIR");
        if (!dir.isEmpty())
            image.save(QStringLiteral("%1/view%2.png").arg(dir).arg(view));
        if (!button->text().contains(QLatin1Char(' ')))
            return;
        // Ink columns inside the label (left of the chevron); the widest empty run between them is the word gap.
        const QRgb background = image.pixel(image.width() / 2, 3);
        QList<bool> ink;
        for (int x = 8; x < image.width() - 28; ++x) {
            bool any = false;
            for (int y = 6; y < image.height() - 6 && !any; ++y)
                any = qAbs(qGray(image.pixel(x, y)) - qGray(background)) > 40;
            ink << any;
        }
        const int first = ink.indexOf(true), last = ink.lastIndexOf(true);
        QVERIFY(first >= 0 && last > first);
        int gap = 0, run = 0;
        for (int i = first; i <= last; ++i) {
            run = ink[i] ? 0 : run + 1;
            gap = qMax(gap, run);
        }
        QVERIFY2(gap >= button->fontMetrics().horizontalAdvance(QLatin1Char(' ')),
                 qPrintable(QStringLiteral("word gap %1px is filled").arg(gap)));
    }

    void newChatShortcutSwitchesFromProjects()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.show();
        auto *sections = findAccessible<QListWidget>(&window, QStringLiteral("Разделы"));
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        QVERIFY(sections && tabs);
        tabs->setState(ui::ChatViewBar::Groups, true);
        sections->setCurrentRow(1);
        auto *projects = findAccessible<QListWidget>(&window, QStringLiteral("Проекты"));
        QVERIFY(projects && projects->isVisible());
        QApplication::setActiveWindow(&window);
        projects->setFocus();
        QTest::keyClick(projects, Qt::Key_N, Qt::ControlModifier);
        QCOMPARE(sections->currentRow(), 0);
        QCOMPARE(tabs->view(), int(ui::ChatViewBar::All));
        QVERIFY(tabs->unreadOnly()); // Ctrl+N keeps the user's unread filter
        tabs->setState(ui::ChatViewBar::All, false);
        QTRY_VERIFY(QApplication::activeModalWidget());
        QCOMPARE(QApplication::activeModalWidget()->windowTitle(), QStringLiteral("Новый чат"));
    }

    void accountChangeCancelsNewChat_data()
    {
        QTest::addColumn<bool>("submitted");
        QTest::newRow("dialog-open") << false;
        QTest::newRow("creation-pending") << true;
    }

    void accountChangeCancelsNewChat()
    {
        QFETCH(bool, submitted);
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->accountScope = QStringLiteral("fixture/old-chat-account");
        backend->people = {{QStringLiteral("42"), QStringLiteral("Ирина"), {}, {}},
                           {QStringLiteral("37"), QStringLiteral("Иван"), {}, {}}};
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.show();
        auto *panel = window.findChild<ChatPanel *>();
        auto *button = findAccessible<QPushButton>(&window, QStringLiteral("Новый чат"));
        QVERIFY(panel && button);
        button->click();
        QTRY_VERIFY(QApplication::activeModalWidget());
        QPointer<QWidget> dialog = QApplication::activeModalWidget();
        if (submitted) {
            auto *list = findAccessible<QListWidget>(dialog, QStringLiteral("Найденные сотрудники"));
            QVERIFY(list);
            QTRY_COMPARE(list->count(), 2);
            for (int row = 0; row < list->count(); ++row)
                QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(list->item(row)).center());
            auto *create = findAccessible<QPushButton>(dialog, QStringLiteral("Создать чат"));
            QVERIFY(create && create->isEnabled());
            create->click();
            QVERIFY(!button->isEnabled());
        }
        backend->accountScope = QStringLiteral("fixture/new-chat-account");
        emit backend->accountScopeChanged();
        QVERIFY(!dialog || !dialog->isVisible());
        QVERIFY(button->isEnabled());
        if (submitted) {
            const auto dialogBefore = panel->currentDialog();
            QSignalSpy status(panel, &ChatPanel::statusChanged);
            backend->chatRefreshCalls.clear();
            emit backend->groupChatCreated(QStringLiteral("chat501"));
            QVERIFY(status.isEmpty());
            QVERIFY(backend->chatRefreshCalls.isEmpty());
            QCOMPARE(panel->currentDialog(), dialogBefore);
            QVERIFY(panel->currentDialog() != QStringLiteral("chat501"));
        }
    }

    void directoryFiltersWorkOnLoadedRows()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        Chat person, group;
        person.id = QStringLiteral("42");
        person.kind = QStringLiteral("im");
        person.title = QStringLiteral("Анна");
        person.markedUnread = true;
        group.id = QStringLiteral("chat52");
        group.title = QStringLiteral("Команда");
        backend->chats = {person, group};
        Chat task;
        task.id = QStringLiteral("chat99");
        task.taskId = QStringLiteral("15");
        task.taskChat = true;
        task.markedUnread = true;
        backend->chats.append(task); // Legacy portals also return tasks in the ordinary section.
        backend->taskChats = {task};
        backend->provideTaskBadges = true;
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.show();
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QVERIFY(tabs && rows);
        QCOMPARE(tabs->viewCount(), 4);
        QCOMPARE(tabs->viewTitle(0), QStringLiteral("Все чаты"));
        QCOMPARE(tabs->viewButton()->text(), QStringLiteral("Все чаты"));
        QVERIFY(tabs->viewButton()->toolTip().isEmpty()); // the visible title is the whole label
        QCOMPARE(rows->count(), 2);
        const auto requests = backend->chatRefreshCalls.count(QStringLiteral("directory"));
        tabs->setState(ui::ChatViewBar::All, true);
        QCOMPARE(rows->count(), 1);
        QCOMPARE(rows->item(0)->data(workspace::Id).toString(), person.id);
        for (int tab : {1, 2}) {
            tabs->setState(tab, false);
            QCOMPARE(rows->count(), 1);
            QCOMPARE(rows->item(0)->data(workspace::Id).toString(), tab == 2 ? group.id : person.id);
        }
        // The unread filter stays on top of every view.
        tabs->setState(ui::ChatViewBar::Groups, true);
        QCOMPARE(rows->count(), 1);
        QVERIFY(rows->item(0)->data(workspace::Id).toString().isEmpty());
        tabs->setState(ui::ChatViewBar::Personal, true);
        QCOMPARE(rows->count(), 1);
        QCOMPARE(rows->item(0)->data(workspace::Id).toString(), person.id);
        tabs->setState(ui::ChatViewBar::Personal, false);
        emit backend->chatFoldersLoaded({{QStringLiteral("both"), QStringLiteral("Работа"), {person.id, task.id}}});
        tabs->setState(ui::ChatViewBar::FirstFolder, false);
        QCOMPARE(rows->count(), 1);
        QCOMPARE(rows->item(0)->data(workspace::Id).toString(), person.id);
        QCOMPARE(backend->chatRefreshCalls.count(QStringLiteral("directory")), requests);
        tabs->setState(ui::ChatViewBar::Tasks, false);
        QCOMPARE(backend->taskChatRequests, 1);
        QCOMPARE(rows->count(), 1);
        QCOMPARE(rows->item(0)->data(workspace::Id).toString(), task.id);
    }

    void viewSelectorTextAlignsWithSearchPlaceholder()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(1000, 700);
        window.show();
        QTest::qWait(200); // let the stylesheet polish and the layout settle before measuring
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        auto *search = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск чатов"));
        QVERIFY(tabs && search);
        // First column holding ink (a pixel differing from the widget background), left of the border radius.
        const QImage shot = window.grab().toImage();
        const auto inkStart = [&shot](QWidget *widget) {
            const QPoint origin = widget->mapTo(widget->window(), QPoint(0, 0));
            const QRgb bg = shot.pixel(origin.x() + 4, origin.y() + widget->height() / 2);
            for (int x = 4; x < widget->width(); ++x)
                for (int y = 4; y < widget->height() - 4; ++y)
                    if (qAbs(qGray(shot.pixel(origin.x() + x, origin.y() + y)) - qGray(bg)) > 40)
                        return origin.x() + x;
            return -1;
        };
        const int selector = inkStart(tabs->viewButton());
        const int field = inkStart(search);
        QVERIFY(selector > 0 && field > 0);
        QVERIFY2(qAbs(selector - field) <= 1, qPrintable(QStringLiteral("selector %1 field %2").arg(selector).arg(field)));
    }

    void restoresFolderByIdOnlyOnItsPortal()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        ChatFolder folder{QStringLiteral("folder1"), QStringLiteral("Проекты"), {QStringLiteral("c-1")}};
        {
            MainWindow window(backend.get(), bx::test::workspaceSections());
            auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
            QVERIFY(tabs);
            emit backend->chatFoldersLoaded({folder});
            tabs->setState(ui::ChatViewBar::FirstFolder, false);
        }
        {
            MainWindow window(backend.get(), bx::test::workspaceSections());
            auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
            QVERIFY(tabs);
            QCOMPARE(tabs->view(), int(ui::ChatViewBar::All));
            folder.title = QStringLiteral("Работа");
            emit backend->chatFoldersLoaded({{QStringLiteral("other"), QStringLiteral("Отдел"), {}}, folder});
            QCOMPARE(tabs->view(), int(ui::ChatViewBar::FirstFolder) + 1);
            QCOMPARE(tabs->viewTitle(ui::ChatViewBar::FirstFolder + 1), folder.title);
        }
        backend->origin = QUrl(QStringLiteral("https://another.example.test"));
        MainWindow window(backend.get(), bx::test::workspaceSections());
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        QVERIFY(tabs);
        emit backend->chatFoldersLoaded({folder});
        QCOMPARE(tabs->view(), int(ui::ChatViewBar::All));
    }

    void restoresSavedFilterWhenOriginAppearsAfterStartAndFoldersFail()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        {
            MainWindow window(backend.get(), bx::test::workspaceSections());
            auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
            QVERIFY(tabs);
            tabs->setState(ui::ChatViewBar::Personal, true);
        }
        const auto origin = backend->origin;
        backend->origin = QUrl();
        MainWindow window(backend.get(), bx::test::workspaceSections());
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        QVERIFY(tabs);
        QCOMPARE(tabs->view(), int(ui::ChatViewBar::All));
        QVERIFY(!tabs->unreadOnly());
        backend->origin = origin;
        emit backend->accountScopeChanged();
        emit backend->chatFoldersUnavailable();
        QCOMPARE(tabs->view(), int(ui::ChatViewBar::Personal));
        QVERIFY(tabs->unreadOnly());
    }

    void showsSeparateUnreadBadgesOnChatTabs()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->railUnread = 150;
        backend->provideTaskBadges = true;
        auto ordinary = backend->chats.first();
        ordinary.serverChatId = 67;
        ordinary.unread = 3;
        auto duplicate = ordinary;
        duplicate.id = QStringLiteral("legacy-task");
        duplicate.serverChatId = 71;
        duplicate.unread = 7;
        auto task = duplicate;
        task.id = QStringLiteral("chat71");
        task.serverChatId = 0;
        task.taskChat = true;
        task.taskId = QStringLiteral("501");
        task.unread = 2;
        auto otherTask = task;
        otherTask.id = QStringLiteral("chat72");
        otherTask.taskId = QStringLiteral("502");
        otherTask.unread = 4;
        backend->chats = {ordinary, duplicate};
        backend->taskChats = {task, otherTask};

        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.show();
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        auto *rail = window.findChild<QListWidget *>(QStringLiteral("sections"));
        QVERIFY(tabs && rail);
        QCOMPARE(backend->taskChatBadgeRequests, 1);
        QCOMPARE(backend->taskChatRequests, 0);
        QCOMPARE(tabs->view(), int(ui::ChatViewBar::All));
        QCOMPARE(tabs->unreadCount(), 3);
        QCOMPARE(tabs->taskUnreadCount(), 6);
        QCOMPARE(tabs->viewTitle(ui::ChatViewBar::Tasks), QStringLiteral("Чаты задач"));
        QCOMPARE(tabs->unreadButton()->toolTip(), QStringLiteral("Только непрочитанные · 3"));
        const auto railCount = [rail] { return rail->item(0)->data(ui::SectionUnreadCount).toLongLong(); };
        QCOMPARE(railCount(), 9);
        auto *unreadBadge = tabs->unreadButton()->findChild<QLabel *>(QStringLiteral("chatScopeUnreadBadge"));
        QVERIFY(unreadBadge);
        QCOMPARE(unreadBadge->text(), QStringLiteral("3"));
        QVERIFY(tabs->viewMenu()->actions().at(ui::ChatViewBar::Tasks)->text().endsWith(QStringLiteral("· 6")));
        const auto screenshot = qEnvironmentVariable("B24_CHAT_TABS_SCREENSHOT");
        if (!screenshot.isEmpty())
            QVERIFY(tabs->grab().save(screenshot));

        QSignalSpy railUnread(&window, &MainWindow::railUnreadChanged);
        backend->taskChats[0].unread = 0;
        emit backend->taskChatsLoaded(backend->taskChats);
        QCOMPARE(tabs->unreadCount(), 3);
        QCOMPARE(tabs->taskUnreadCount(), 4);
        QCOMPARE(railCount(), 7);
        // The tray dot and the taskbar count follow this rail badge while the window lives.
        QCOMPARE(window.railUnreadCount(QStringLiteral("chats")), 7);
        QVERIFY(!railUnread.isEmpty());
        QCOMPARE(railUnread.last().at(0).toString(), QStringLiteral("chats"));
        QCOMPARE(railUnread.last().at(1).toLongLong(), 7);
        backend->chats[0].unread = 0;
        backend->taskChats[1].unread = 95;
        emit backend->recentChatsLoaded(backend->chats);
        emit backend->taskChatsLoaded(backend->taskChats);
        QCOMPARE(tabs->unreadCount(), 0);
        QCOMPARE(tabs->taskUnreadCount(), 95);
        QCOMPARE(railCount(), 95);
        emit backend->unreadChatCountChanged(150);
        QCOMPARE(railCount(), 95);
        backend->chats[0].unread = 2;
        backend->taskChats[1].unread = 96;
        emit backend->taskChatsLoaded(backend->taskChats);
        emit backend->recentChatsLoaded(backend->chats);
        QCOMPARE(tabs->unreadCount(), 2);
        QCOMPARE(tabs->taskUnreadCount(), 96);
        QCOMPARE(railCount(), 98);
        tabs->setState(ui::ChatViewBar::Tasks, false);
        QCOMPARE(backend->taskChatRequests, 1);
        QCOMPARE(railCount(), 98);
        backend->chats[0].unread = 0;
        emit backend->recentChatsLoaded(backend->chats);
        backend->taskChats[1].unread = 0;
        emit backend->taskChatsLoaded(backend->taskChats);
        QCOMPARE(tabs->taskUnreadCount(), 0);
        QCOMPARE(railCount(), 0);
        emit backend->recentChatsLoaded(backend->chats);
        emit backend->unreadChatCountChanged(150);
        QCOMPARE(backend->taskChatBadgeRequests, 1);
        QCOMPARE(tabs->unreadCount(), 0);
        QCOMPARE(railCount(), 0);

        backend->taskChats[1].unread = 95;
        emit backend->taskChatsLoaded(backend->taskChats);
        backend->accountScope = QStringLiteral("fixture/chat-badges-first");
        emit backend->accountScopeChanged();
        QCOMPARE(railCount(), 95);
        backend->chats.clear();
        backend->taskChats.clear();
        backend->accountScope = QStringLiteral("fixture/chat-badges-second");
        emit backend->accountScopeChanged();
        QCOMPARE(tabs->unreadCount(), 0);
        QCOMPARE(tabs->taskUnreadCount(), 0);
        QCOMPARE(railCount(), 0);
    }

    void upEditsLatestEligibleMessageOnlyFromEmptyComposer()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->demoMode = false;
        backend->chats.first().id = QStringLiteral("chat91");
        backend->stages.first().tasks.first().chatDialogId = QStringLiteral("chat67");
        const auto now = QDateTime::currentDateTime();
        Message earlier{QStringLiteral("701"), QStringLiteral("Я"), QStringLiteral("Раннее"), now.addSecs(-40), true};
        Message latest{QStringLiteral("702"), QStringLiteral("Я"), QStringLiteral("Последнее своё"), now.addSecs(-30), true};
        Message incoming{QStringLiteral("703"), QStringLiteral("Другой"), QStringLiteral("Входящее"), now.addSecs(-20)};
        Message system{QStringLiteral("704"), {}, QStringLiteral("Системное"), now.addSecs(-10), true};
        system.system = true;
        backend->messages = {earlier, latest, incoming, system};
        backend->taskMessages = {earlier, latest, incoming};
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        emit backend->connectionChanged(true);

        auto *history = findAccessible<QListWidget>(&window, QStringLiteral("Сообщения чата"));
        auto *composer = dynamic_cast<ui::ChatComposer *>(
            window.findChild<QFrame *>(QStringLiteral("chatComposer")));
        QVERIFY(history && composer);
        QTRY_COMPARE(history->count(), 4);
        auto *input = composer->input();
        history->setCurrentRow(3);
        QTest::keyClick(history, Qt::Key_Up);
        QCOMPARE(history->currentRow(), 2);
        QVERIFY(!composer->editingMessage());
        input->setFocus();
        QTest::keyClick(input, Qt::Key_Up, Qt::ShiftModifier);
        QVERIFY(!composer->editingMessage());
        input->setPlainText(QStringLiteral("Черновик"));
        QTest::keyClick(input, Qt::Key_Up);
        QCOMPARE(input->toPlainText(), QStringLiteral("Черновик"));
        QVERIFY(!composer->editingMessage());
        input->clear();
        ui::ChatReply reply;
        reply.id = incoming.id;
        reply.preview = incoming.text;
        composer->setReply(reply);
        QTest::keyClick(input, Qt::Key_Up);
        QVERIFY(!composer->editingMessage());
        QCOMPARE(composer->reply().id, reply.id);
        composer->setReply({});
        QInputMethodEvent preedit(QStringLiteral("か"), {});
        QApplication::sendEvent(input, &preedit);
        QTest::keyClick(input, Qt::Key_Up);
        QVERIFY(!composer->editingMessage());
        QInputMethodEvent endPreedit;
        QApplication::sendEvent(input, &endPreedit);
        QTest::keyClick(input, Qt::Key_Up);
        QVERIFY(composer->matchesEdit(QStringLiteral("chat91"), latest.id));
        QCOMPARE(input->toPlainText(), latest.text);
        QTest::keyClick(input, Qt::Key_Escape);
        QVERIFY(input->toPlainText().isEmpty());
        QVERIFY(backend->messageActionId.isEmpty());

        window.openTaskCard(QStringLiteral("501"));
        auto *card = window.findChild<QDialog *>(QStringLiteral("taskCardDialog"));
        QVERIFY(card);
        QApplication::setActiveWindow(card);
        auto *taskHistory = findAccessible<QListWidget>(card, QStringLiteral("Чат карточки"));
        auto *taskComposer = dynamic_cast<ui::ChatComposer *>(
            card->findChild<QFrame *>(QStringLiteral("chatComposer")));
        QVERIFY(taskHistory && taskComposer);
        QTRY_COMPARE(taskHistory->count(), 3);
        taskComposer->input()->setFocus();
        QTest::keyClick(taskComposer->input(), Qt::Key_Up);
        QVERIFY(taskComposer->matchesEdit(QStringLiteral("chat67"), latest.id));
        QCOMPARE(taskComposer->input()->toPlainText(), latest.text);
    }

    void growsComposerForVisualLinesAndShrinksAfterResize()
    {
        QWidget host;
        auto *layout = new QVBoxLayout(&host);
        auto *composer = new ui::ChatComposer(&host, QStringLiteral("Input"), QStringLiteral("Emoji"),
                                               QStringLiteral("File"), QStringLiteral("Send"));
        layout->addWidget(composer);
        layout->addStretch();
        host.resize(420, 440);
        host.show();
        auto *input = composer->input();
        QVERIFY(input->isVisible());
        const auto minimum = input->height();
        QTest::keyClick(input, Qt::Key_Return, Qt::ShiftModifier);
        QTRY_VERIFY(input->height() > minimum);
        input->clear();
        QTRY_COMPARE(input->height(), minimum);
        input->setPlainText(QStringLiteral("wrapped word ").repeated(9));
        QCOMPARE(input->document()->blockCount(), 1);
        QTRY_VERIFY(input->height() > minimum);
        const auto wrapped = input->height();
        host.resize(1200, 440);
        QTRY_VERIFY(input->height() < wrapped);
        input->setPlainText(QStringLiteral("line\n").repeated(35));
        QTRY_VERIFY(input->verticalScrollBar()->maximum() > 0);
        const auto capped = input->height();
        input->appendPlainText(QStringLiteral("line\n").repeated(20));
        QTRY_COMPARE(input->height(), capped);
        input->clear();
        QTRY_COMPARE(input->height(), minimum);
    }

    void reportsOnlyCommittedUserTextToTypingIndicator()
    {
        ui::ChatTextEdit input(nullptr);
        int edits = 0;
        input.userEdited = [&edits] { ++edits; };
        input.setPlainText(QStringLiteral("Черновик"));
        QCOMPARE(edits, 0);
        QInputMethodEvent preedit(QStringLiteral("か"), {});
        QApplication::sendEvent(&input, &preedit);
        QVERIFY(input.composing());
        QCOMPARE(edits, 0);
        QInputMethodEvent commit;
        commit.setCommitString(QStringLiteral("か"));
        QApplication::sendEvent(&input, &commit);
        QVERIFY(!input.composing());
        QCOMPARE(edits, 1);
        QTest::keyClicks(&input, QStringLiteral("x"));
        QCOMPARE(edits, 2);
    }

    void chatSendsFromKeyboardAndRestoresDraft()
    {
        DemoBackend demo;
        demo.start();
        MainWindow window(&demo, bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);

        auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        auto *messages = findAccessible<QListWidget>(&window, QStringLiteral("Сообщения чата"));
        auto *composer = findAccessible<QPlainTextEdit>(&window, QStringLiteral("Текст сообщения"));
        QVERIFY(chats);
        QVERIFY(messages);
        QVERIFY(composer);
        QTRY_COMPARE(messages->count(), 3);
        QTRY_VERIFY(chats->currentItem());
        composer->setFocus();

        const auto screenshotPath = qEnvironmentVariable("B24_CHAT_SCREENSHOT");
        if (!screenshotPath.isEmpty())
            QVERIFY(window.grab().save(screenshotPath));

        QTest::keyClicks(composer, QStringLiteral("First line"));
        QTest::keyClick(composer, Qt::Key_Return, Qt::ShiftModifier);
        QTest::keyClicks(composer, QStringLiteral("Second line"));
        QCOMPARE(composer->toPlainText(), QStringLiteral("First line\nSecond line"));
        chats->setCurrentRow(1);
        QVERIFY(composer->toPlainText().isEmpty());
        chats->setCurrentRow(0);
        QCOMPARE(composer->toPlainText(), QStringLiteral("First line\nSecond line"));

        QSignalSpy sent(&demo, &Backend::messageSent);
        QTest::keyClick(composer, Qt::Key_Return);
        QTRY_COMPARE(sent.count(), 1);
        QCOMPARE(sent.first().first().toString(), QStringLiteral("chat:c-1"));
        QTRY_VERIFY(composer->toPlainText().isEmpty());

        QTest::keyClick(&window, Qt::Key_3, Qt::AltModifier);
        auto *notifications = findAccessible<QListWidget>(&window, QStringLiteral("Уведомления"));
        QVERIFY(notifications);
        QTRY_COMPARE(notifications->count(), 1);
        QCOMPARE(notifications->item(0)->data(workspace::Id).toString(), QStringLiteral("n-2"));
    }

    void taskChatSearchUsesTaskPromptAndHidesGroupCreation()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->demoMode = false;
        backend->accountScope = QStringLiteral("fixture/task-chat-search-first");
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 720);
        window.show();
        QApplication::setActiveWindow(&window);
        auto *tabs = findAccessible<ui::ChatViewBar>(&window, QStringLiteral("Список чатов"));
        auto *query = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск чатов"));
        auto *create = findAccessible<QPushButton>(&window, QStringLiteral("Новый чат"));
        QVERIFY(tabs && query && create);
        QVERIFY(create->isVisible());
        tabs->setState(ui::ChatViewBar::Tasks, false);
        QVERIFY(create->isHidden());
        QCOMPARE(query->placeholderText(), QStringLiteral("Название или номер задачи"));
        const auto taskNumber = QStringLiteral("№ 99123");
        query->setText(taskNumber);
        QTest::keyClick(query, Qt::Key_Return);
        QCOMPARE(backend->searchedTaskChats, taskNumber);
        QVERIFY(backend->searchedChats.isEmpty());
        Chat result;
        result.id = QStringLiteral("chat555");
        result.title = QStringLiteral("Сборка наличия");
        result.taskChat = true;
        result.taskId = QStringLiteral("99123");
        emit backend->taskChatsFound(taskNumber, {result});
        auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Чаты задач"));
        QVERIFY(rows);
        QCOMPARE(rows->count(), 1);
        QCOMPARE(rows->item(0)->data(workspace::Id).toString(), result.id);

        backend->accountScope = QStringLiteral("fixture/task-chat-search-second");
        emit backend->accountScopeChanged();
        QVERIFY(query->text().isEmpty());
        QCOMPARE(rows->count(), 1);
        QVERIFY(rows->item(0)->data(workspace::Id).toString().isEmpty());
        emit backend->taskChatsFound(taskNumber, {result});
        QCOMPARE(rows->count(), 1);
        QVERIFY(rows->item(0)->data(workspace::Id).toString().isEmpty());

        tabs->setState(ui::ChatViewBar::All, false);
        QVERIFY(create->isVisible());
        QCOMPARE(query->placeholderText(), QStringLiteral("Поиск чатов"));
        query->setText(QStringLiteral("Команда"));
        QTest::keyClick(query, Qt::Key_Return);
        QCOMPARE(backend->searchedChats, QStringLiteral("Команда"));
        QCOMPARE(backend->searchedTaskChats, taskNumber);
    }

    void switchingChatTabsClosesHistoryEvenWithoutASelectedChat()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->chats.clear();
        MainWindow window(backend.get(), bx::test::workspaceSections());
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        QVERIFY(tabs);
        QSignalSpy closed(&window, &MainWindow::historyClosed);
        tabs->setState(ui::ChatViewBar::Tasks, false);
        QCOMPARE(closed.count(), 1);
        QCOMPARE(closed.first().first().toBool(), false);
    }

    void replyDraftsStayScopedAndOpenExactOriginal()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        auto second = backend->chats.first();
        second.id = QStringLiteral("chat42");
        second.title = QStringLiteral("Другой чат");
        backend->chats.append(second);
        Message photo;
        photo.id = QStringLiteral("871");
        photo.outgoing = true;
        photo.files = {{QStringLiteral("88"), QStringLiteral("Снимок.jpg")}};
        Message reply;
        reply.id = QStringLiteral("872");
        reply.author = QStringLiteral("Анна");
        reply.text = QStringLiteral("Ответ");
        reply.replyId = QStringLiteral("999");
        backend->messages = {photo, reply};
        backend->taskMessages = {photo, reply};
        backend->stages[0].tasks[0].chatDialogId = QStringLiteral("chat51");
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        auto *history = findAccessible<QListWidget>(&window, QStringLiteral("Сообщения чата"));
        auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        auto *input = findAccessible<QPlainTextEdit>(&window, QStringLiteral("Текст сообщения"));
        auto *strip = findAccessible<QLabel>(&window, QStringLiteral("Цитата в черновике"));
        QVERIFY(history && chats && input && strip);
        QTRY_COMPARE(history->count(), 2);
        QCOMPARE(history->item(1)->data(workspace::ReplyPreview).toString(), QStringLiteral("Сообщение №999"));

        const auto chooseReply = [](QListWidget *list, int row) {
            list->setCurrentRow(row);
            const auto point = list->visualItemRect(list->item(row)).center();
            QContextMenuEvent event(QContextMenuEvent::Keyboard, point, list->viewport()->mapToGlobal(point));
            QApplication::sendEvent(list->viewport(), &event);
            auto *menu = visibleMessageMenu();
            QVERIFY(menu);
            QCOMPARE(menu->actions().first()->text(), QStringLiteral("Ответить"));
            menu->setActiveAction(menu->actions().first());
            QTest::keyClick(menu, Qt::Key_Return);
        };

        chooseReply(history, 0);
        QTRY_VERIFY(strip->isVisible());
        QVERIFY(strip->text().contains(QStringLiteral("Снимок.jpg")));
        input->setPlainText(QStringLiteral("Черновик"));
        chats->setCurrentRow(1);
        QVERIFY(input->toPlainText().isEmpty());
        QVERIFY(!strip->isVisible());
        chats->setCurrentRow(0);
        QCOMPARE(input->toPlainText(), QStringLiteral("Черновик"));
        QVERIFY(strip->isVisible());
        QTest::keyClick(input, Qt::Key_Return);
        QCOMPARE(backend->sentReplyScope, QStringLiteral("chat:c-1"));
        QCOMPARE(backend->sentReplyId, QStringLiteral("871"));
        QCOMPARE(backend->sentReplyText, QStringLiteral("Черновик"));
        emit backend->failed(QStringLiteral("send:chat:c-1"), QStringLiteral("Нет сети"));
        QCOMPARE(input->toPlainText(), QStringLiteral("Черновик"));
        QVERIFY(strip->isVisible());
        QTest::keyClick(input, Qt::Key_Return);
        chats->setCurrentRow(1);
        input->setPlainText(QStringLiteral("Другой черновик"));
        emit backend->messageSent(QStringLiteral("chat:c-1"), QStringLiteral("900"));
        QCOMPARE(input->toPlainText(), QStringLiteral("Другой черновик"));
        chats->setCurrentRow(0);
        QVERIFY(input->toPlainText().isEmpty());
        QVERIFY(!strip->isVisible());

        const auto clickQuote = [](QListWidget *list) {
            const auto row = list->visualItemRect(list->item(1));
            const auto *painter = static_cast<const workspace::RowPainter *>(list->itemDelegate());
            const auto bubble = painter->receiptArea(list->model()->index(1, 0), row);
            QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, bubble.topLeft() + QPoint(30, 30));
        };
        clickQuote(history);
        QCOMPARE(backend->contextDialog, QStringLiteral("c-1"));
        QCOMPARE(backend->contextMessage, QStringLiteral("999"));

        auto *sections = findAccessible<QListWidget>(&window, QStringLiteral("Разделы"));
        QVERIFY(sections);
        sections->setCurrentRow(1);
        window.openTaskCard(QStringLiteral("501"));
        auto *task = window.findChild<QDialog *>(QStringLiteral("taskCardDialog"));
        QVERIFY(task);
        auto *taskHistory = findAccessible<QListWidget>(task, QStringLiteral("Чат карточки"));
        auto *taskInput = findAccessible<QPlainTextEdit>(task, QStringLiteral("Текст в чате карточки"));
        auto *taskStrip = findAccessible<QLabel>(task, QStringLiteral("Цитата в черновике"));
        QVERIFY(taskHistory && taskInput && taskStrip);
        QTRY_COMPARE(taskHistory->count(), 2);
        chooseReply(taskHistory, 1);
        QVERIFY(taskStrip->isVisible());
        taskInput->setPlainText(QStringLiteral("Ответ в задаче"));
        QTest::keyClick(taskInput, Qt::Key_Return);
        QCOMPARE(backend->sentReplyScope, QStringLiteral("task:501"));
        QCOMPARE(backend->sentReplyId, QStringLiteral("872"));
        QCOMPARE(backend->sentReplyText, QStringLiteral("Ответ в задаче"));
        emit backend->failed(QStringLiteral("send:task:501"), QStringLiteral("Нет сети"));
        auto *cancel = findAccessible<QPushButton>(task, QStringLiteral("Отменить ответ"));
        QVERIFY(cancel && cancel->isVisible());
        QTest::keyClick(cancel, Qt::Key_Space);
        QVERIFY(!taskStrip->isVisible());
        QCOMPARE(taskInput->toPlainText(), QStringLiteral("Ответ в задаче"));
        clickQuote(taskHistory);
        QCOMPARE(backend->contextDialog, QStringLiteral("chat51"));
        QCOMPARE(backend->contextMessage, QStringLiteral("999"));
    }

    void namesVisibleTypersWithoutRestartingTheExpiry()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        auto &personal = backend->chats.first();
        personal.id = QStringLiteral("22");
        personal.kind = QStringLiteral("im");
        personal.title = QStringLiteral("Вера Смирнова");
        const auto taskDialog = QStringLiteral("chat51");
        backend->stages.first().tasks.first().chatDialogId = taskDialog;
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.show();
        QApplication::setActiveWindow(&window);
        auto *typing = findAccessible<QLabel>(&window, QStringLiteral("Индикатор набора сообщения"));
        auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QVERIFY(typing && chats);
        QTRY_VERIFY(chats->currentItem() && chats->currentItem()->data(workspace::Id).toString() == personal.id);
        emit backend->chatTypingChanged(QStringLiteral("chat999"), QStringLiteral("99"), 1000);
        emit backend->chatTypingChanged(personal.id, QStringLiteral("99"), 0);
        QVERIFY(backend->personRequests.isEmpty());

        emit backend->chatTypingChanged(personal.id, personal.id, 1000);
        QVERIFY(typing->isVisible());
        QCOMPARE(typing->text(), QStringLiteral("Вера Смирнова печатает…"));
        QCOMPARE(typing->textFormat(), Qt::PlainText);
        QVERIFY(backend->personRequests.isEmpty());

        const auto another = QStringLiteral("23");
        emit backend->chatTypingChanged(personal.id, another, 1000);
        emit backend->chatTypingChanged(personal.id, another, 1000);
        QCOMPARE(typing->text(), QStringLiteral("Печатает…"));
        QCOMPARE(backend->personRequests, QStringList{another});
        auto *composer = dynamic_cast<ui::ChatComposer *>(typing->parentWidget());
        QVERIFY(composer);
        auto &expiry = testClock(*composer);
        QVERIFY(expiry.isActive());
        QCOMPARE(expiry.interval(), 1000);
        // Qt can reuse a stopped timer's ID. Mark the next registration so a
        // restart during name resolution is detectable even on those versions.
        const auto registeredType = expiry.timerType();
        expiry.setTimerType(registeredType == Qt::PreciseTimer ? Qt::CoarseTimer : Qt::PreciseTimer);
        emit backend->personLoaded(Person{another, QStringLiteral("Павел <дежурный>"), {}, {}});
        QCOMPARE(typing->text(), QStringLiteral("Павел <дежурный> печатает…"));
        const auto registrations = QAbstractEventDispatcher::instance()->registeredTimers(&expiry);
        QCOMPARE(registrations.size(), 1);
        QCOMPARE(registrations.first().timerType, registeredType);
        fireTimer(expiry);
        QVERIFY(!typing->isVisible());
        emit backend->chatTypingChanged(personal.id, another, 1000);
        QCOMPARE(typing->text(), QStringLiteral("Павел <дежурный> печатает…"));
        QCOMPARE(backend->personRequests.size(), 1);

        window.openTaskCard(QStringLiteral("501"));
        auto *card = window.findChild<QDialog *>(QStringLiteral("taskCardDialog"));
        QVERIFY(card && card->isVisible());
        auto *taskTyping = findAccessible<QLabel>(card, QStringLiteral("Индикатор набора сообщения"));
        QVERIFY(taskTyping);
        emit backend->chatTypingChanged(taskDialog, another, 1000);
        QCOMPARE(taskTyping->text(), QStringLiteral("Павел <дежурный> печатает…"));
        const auto next = QStringLiteral("24");
        emit backend->chatTypingChanged(taskDialog, next, 1000);
        QCOMPARE(backend->personRequests.last(), next);
        emit backend->chatTypingChanged(taskDialog, next, 0);
        emit backend->personLoaded(Person{next, QStringLiteral("Поздний ответ"), {}, {}});
        QVERIFY(!taskTyping->isVisible());
    }

    void chatHistoryTypingUsesComposerAndPreservesNavigation_data()
    {
        QTest::addColumn<bool>("readOnly");
        QTest::newRow("writable") << false;
        QTest::newRow("read-only") << true;
    }

    void chatHistoryTypingUsesComposerAndPreservesNavigation()
    {
        QFETCH(bool, readOnly);
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->messages.first().text = QStringLiteral("Alpha");
        Message second;
        second.id = QStringLiteral("2");
        second.text = QStringLiteral("Beta");
        backend->messages.append(second);
        backend->taskMessages = backend->messages;
        Chat taskChat;
        taskChat.id = QStringLiteral("task-dialog");
        taskChat.taskChat = true;
        taskChat.title = QStringLiteral("Чат задачи");
        taskChat.taskId = QStringLiteral("501");
        backend->taskChats = {taskChat};
        MainWindow window(backend.get(), bx::test::workspaceSections(), readOnly);
        window.show();
        QApplication::setActiveWindow(&window);
        auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        auto *history = findAccessible<QListWidget>(&window, QStringLiteral("Сообщения чата"));
        auto *input = findAccessible<QPlainTextEdit>(&window, QStringLiteral("Текст сообщения"));
        auto *search = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск по сообщениям"));
        QVERIFY(chats && history && input && search);
        QTRY_COMPARE(history->count(), 2);
        QTest::mouseClick(chats->viewport(), Qt::LeftButton, Qt::NoModifier, chats->visualItemRect(chats->item(0)).center());
        QTRY_COMPARE(input->hasFocus(), !readOnly);

        history->setFocus();
        history->setCurrentRow(0);
        QTest::keyClick(history, Qt::Key_Down);
        QCOMPARE(history->currentRow(), 1);
        history->setCurrentRow(0);
        QTest::keyClick(history, Qt::Key_B);
        QCOMPARE(history->currentRow(), 0);
        QCOMPARE(input->toPlainText(), readOnly ? QString() : QStringLiteral("b"));
        QTRY_COMPARE(input->hasFocus(), !readOnly);
        if (!readOnly) {
            history->setFocus();
            QInputMethodEvent ime;
            ime.setCommitString(QStringLiteral("текст"));
            QCoreApplication::sendEvent(history, &ime);
            QCOMPARE(input->toPlainText(), QStringLiteral("bтекст"));
        }

        history->setFocus();
        QTest::keyClick(history, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(search->hasFocus());
        QTest::keyClicks(search, QStringLiteral("Beta"));
        QCOMPARE(search->text(), QStringLiteral("Beta"));
        QCOMPARE(input->toPlainText(), readOnly ? QString() : QStringLiteral("bтекст"));

        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        QVERIFY(tabs);
        tabs->setState(ui::ChatViewBar::Tasks, false);
        QTRY_COMPARE(chats->count(), 1);
        chats->setFocus();
        QTest::keyClick(chats, Qt::Key_Return);
        QTRY_COMPARE(input->hasFocus(), !readOnly);
        QVERIFY(input->toPlainText().isEmpty());
        history->setFocus();
        QTest::keyClick(history, Qt::Key_T);
        QCOMPARE(input->toPlainText(), readOnly ? QString() : QStringLiteral("t"));
        tabs->setState(ui::ChatViewBar::All, false);
        QCOMPARE(input->toPlainText(), readOnly ? QString() : QStringLiteral("bтекст"));

        auto *sections = findAccessible<QListWidget>(&window, QStringLiteral("Разделы"));
        QVERIFY(sections);
        sections->setCurrentRow(1);
        window.openTaskCard(QStringLiteral("501"));
        auto *card = window.findChild<QDialog *>(QStringLiteral("taskCardDialog"));
        QVERIFY(card);
        auto *taskInput = findAccessible<QPlainTextEdit>(card, QStringLiteral("Текст в чате карточки"));
        auto *taskHistory = findAccessible<QListWidget>(card, QStringLiteral("Чат карточки"));
        QVERIFY(taskInput && taskHistory);
        QTRY_COMPARE(taskInput->hasFocus(), !readOnly);
        QTRY_COMPARE(taskHistory->count(), 2);
        taskHistory->setFocus();
        QTest::keyClick(taskHistory, Qt::Key_C);
        QCOMPARE(taskInput->toPlainText(), readOnly ? QString() : QStringLiteral("c"));
    }

    void mentionSuggestionsLoadVisiblePhotosAndKeepKeyboardSelection_data()
    {
        QTest::addColumn<bool>("photoFirst");
        QTest::newRow("photo-before-selection") << true;
        QTest::newRow("selection-before-photo") << false;
    }

    void mentionSuggestionsLoadVisiblePhotosAndKeepKeyboardSelection()
    {
        QFETCH(bool, photoFirst);
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->holdAvatarResponses = true;
        const QUrl portrait(QStringLiteral("https://example.bitrix24.ru/upload/mention-anna.png"));
        const QUrl offscreen(QStringLiteral("https://example.bitrix24.ru/upload/mention-olga.png"));
        const auto name = QStringLiteral("Анна Орлова");
        const auto position = QStringLiteral("Руководитель отдела по работе с клиентами");
        backend->people = {{QStringLiteral("42"), name, position, portrait},
                           {QStringLiteral("43"), QStringLiteral("Михаил Новиков"), {}, {}}};
        for (int i = 0; i < 8; ++i)
            backend->people.append({QString::number(50 + i), QStringLiteral("Сотрудник %1").arg(i), {}, {}});
        backend->people.append({QStringLiteral("60"), QStringLiteral("Ольга Волкова"), {}, offscreen});

        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(900, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        auto *input = findAccessible<QPlainTextEdit>(&window, QStringLiteral("Текст сообщения"));
        auto *suggestions = findAccessible<QListWidget>(&window, QStringLiteral("Найденные сотрудники"));
        QVERIFY(input && suggestions);
        input->setFocus();
        QTest::keyClicks(input, "@");
        QTRY_VERIFY(suggestions->isVisible());
        QTRY_COMPARE(suggestions->count(), backend->people.size());
        QTRY_COMPARE(backend->avatarRequests.count(portrait), 1);
        QVERIFY(!backend->avatarRequests.contains(offscreen));
        QCOMPARE(suggestions->item(0)->font().weight(), QFont::DemiBold);
        QVERIFY(suggestions->item(0)->data(Qt::AccessibleTextRole).toString().contains(position));
        QVERIFY(!suggestions->item(1)->icon().isNull());

        // Qt can give the view a current index on focus-in without selecting an item.
        QFocusEvent activation(QEvent::FocusIn, Qt::ActiveWindowFocusReason);
        QApplication::sendEvent(suggestions, &activation);
        QVERIFY(suggestions->selectedItems().isEmpty());
        if (!photoFirst) {
            QTest::keyClick(input, Qt::Key_Down);
            QCOMPARE(suggestions->currentRow(), 0);
            QVERIFY(suggestions->item(0)->isSelected());
        }

        QImage photo(36, 36, QImage::Format_RGB32);
        const QColor red(QStringLiteral("#ef392b"));
        photo.fill(red);
        QByteArray png;
        QBuffer buffer(&png);
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        QVERIFY(photo.save(&buffer, "PNG"));
        emit backend->avatarLoaded(portrait, png);
        const auto photoColor = [suggestions] {
            const auto icon = suggestions->item(0)->icon().pixmap(22, 22).toImage();
            return icon.isNull() ? QColor() : icon.pixelColor(10, 10);
        };
        QTRY_COMPARE(photoColor(), red);

        suggestions->scrollToItem(suggestions->item(suggestions->count() - 1));
        QTRY_COMPARE(backend->avatarRequests.count(offscreen), 1);
        if (photoFirst)
            QTest::keyClick(input, Qt::Key_Down);
        QCOMPARE(suggestions->currentRow(), 0);
        QVERIFY(suggestions->item(0)->isSelected());
        QTest::keyClick(input, Qt::Key_Return);
        QCOMPARE(input->toPlainText().trimmed(), QStringLiteral("@") + name);
        QVERIFY(!suggestions->isVisible());
        QVERIFY(backend->sentChat.isEmpty());
    }

    void scopedMentionsSendFromChatAndTaskCardWithLazyTaskChoices()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        auto &task = backend->stages.first().tasks.first();
        task.projectId = QStringLiteral("101");
        task.project = QStringLiteral("Проект один");
        task.chatDialogId = QStringLiteral("chat451");
        task.editRights.project = true;
        backend->people = {{QStringLiteral("42"), QStringLiteral("Анна"), {}, {}}};
        backend->projects.append({QStringLiteral("102"), QStringLiteral("Проект два"), {}});
        backend->projectStageChoices = {{QStringLiteral("601"), QStringLiteral("Работа"), {}, {}},
                                        {QStringLiteral("602"), QStringLiteral("Готово"), {}, {}}};
        backend->moreProjects = {{QStringLiteral("103"), QStringLiteral("Проект с новой страницы"), {}}};
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        auto *input = findAccessible<QPlainTextEdit>(&window, QStringLiteral("Текст сообщения"));
        QVERIFY(input);
        input->setFocus();
        QTest::keyClicks(input, "@");
        QTRY_COMPARE(backend->peopleRequests.size(), 1);
        QCOMPARE(backend->peopleRequests.last().first, QString());
        QCOMPARE(backend->peopleRequests.last().second, QStringLiteral("c-1"));
        QTest::keyClick(input, Qt::Key_Down);
        QTest::keyClick(input, Qt::Key_Return);
        QVERIFY(backend->sentChat.isEmpty());
        QCOMPARE(input->toPlainText().trimmed(), QStringLiteral("@Анна"));
        QTest::keyClick(input, Qt::Key_Return);
        QCOMPARE(backend->sentChat, QStringLiteral("[USER=42]Анна[/USER]"));

        QCOMPARE(backend->projectRequests, 0);
        window.openTaskCard(QStringLiteral("501"));
        auto *card = window.findChild<QDialog *>(QStringLiteral("taskCardDialog"));
        QVERIFY(card);
        QApplication::setActiveWindow(card);
        QCOMPARE(backend->projectRequests, 1);
        QCOMPARE(backend->projectStageRequests, QStringList{QStringLiteral("101")});
        auto *stage = findAccessible<QListWidget>(card, QStringLiteral("Этап задачи"));
        auto *move = findAccessible<QPushButton>(card, QStringLiteral("Повторить перенос задачи"));
        QVERIFY(stage && move && stage->count() == 2);
        auto *currentStage = findAccessible<QLabel>(card, QStringLiteral("Этап"));
        QVERIFY(currentStage);
        QCOMPARE(currentStage->text(), QStringLiteral("Работа"));
        auto *requisite = findAccessible<QPushButton>(card, QStringLiteral("Проект"));
        QVERIFY(requisite && requisite->isEnabled());
        requisite->click();
        auto *moreProjects = findAccessible<QPushButton>(card, QStringLiteral("Загрузить следующие проекты"));
        auto *projectChoices = findAccessible<QListWidget>(card, QStringLiteral("Проект задачи"));
        QVERIFY(moreProjects && moreProjects->isVisible() && projectChoices);
        QVERIFY(projectChoices->findItems(QStringLiteral("Проект с новой страницы"), Qt::MatchExactly).isEmpty());
        moreProjects->click();
        QCOMPARE(backend->projectMoreRequests, 1);
        QVERIFY(!projectChoices->findItems(QStringLiteral("Проект с новой страницы"), Qt::MatchExactly).isEmpty());
        auto *cancelRequisite = findAccessible<QPushButton>(card, QStringLiteral("Отменить изменение реквизита"));
        QVERIFY(cancelRequisite);
        cancelRequisite->click();
        auto *taskInput = findAccessible<QPlainTextEdit>(card, QStringLiteral("Текст в чате карточки"));
        QVERIFY(taskInput);
        taskInput->setFocus();
        QTest::keyClicks(taskInput, "+");
        QTRY_COMPARE(backend->peopleRequests.size(), 2);
        QCOMPARE(backend->peopleRequests.last().first, QString());
        QCOMPARE(backend->peopleRequests.last().second, QStringLiteral("chat451"));
        QTest::keyClick(taskInput, Qt::Key_Down);
        QTest::keyClick(taskInput, Qt::Key_Return);
        QVERIFY(backend->sentTask.isEmpty());
        QCOMPARE(taskInput->toPlainText().trimmed(), QStringLiteral("@Анна"));
        QTest::keyClick(taskInput, Qt::Key_Return);
        QCOMPARE(backend->sentTask, QStringLiteral("[USER=42]Анна[/USER]"));

        backend->holdTaskUpdate = true;
        auto *stageRequisite = findAccessible<QPushButton>(card, QStringLiteral("Этап"));
        QVERIFY(stageRequisite && stageRequisite->isEnabled());
        stageRequisite->click();
        QVERIFY(stage->isVisible());
        stage->setCurrentRow(1);
        QVERIFY(!move->isVisible());
        QTest::keyClick(stage, Qt::Key_Return);
        QCOMPARE(backend->lastUpdate.stageId, std::optional<QString>(QStringLiteral("602")));
        QCOMPARE(backend->updatedTask, QStringLiteral("501"));
        QVERIFY(backend->movedTask.isEmpty());
    }

    void refreshesTheSelectedHistoryFirstAndKeepsItsDraft()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.show();
        auto *history = findAccessible<QListWidget>(&window, QStringLiteral("Сообщения чата"));
        auto *input = findAccessible<QPlainTextEdit>(&window, QStringLiteral("Текст сообщения"));
        auto *refresh = findAccessible<QPushButton>(&window, QStringLiteral("Обновить чат (F5)"));
        if (!refresh)
            refresh = findAccessible<QPushButton>(&window, QStringLiteral("Обновить чаты (F5)"));
        QVERIFY(history && input && refresh);
        QTRY_VERIFY(history->count() > 0);
        input->setPlainText(QStringLiteral("Черновик"));

        const auto verifyRefresh = [&] {
            QCOMPARE(backend->chatRefreshCalls, QStringList({QStringLiteral("c-1"), QStringLiteral("directory")}));
            QCOMPARE(input->toPlainText(), QStringLiteral("Черновик"));
            QVERIFY(history->count() > 0);
        };
        backend->chatRefreshCalls.clear();
        refresh->click();
        verifyRefresh();
        backend->chatRefreshCalls.clear();
        QApplication::setActiveWindow(&window);
        input->setFocus();
        QTest::keyClick(input, Qt::Key_F5);
        verifyRefresh();
    }

    void emptyChatSearchNamesTheQueryAndOffersAReset()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        auto *search = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск чатов"));
        QVERIFY(chats && search);
        QVERIFY(!findAccessible<QPushButton>(&window, QStringLiteral("Сбросить поиск чатов")) ||
                !findAccessible<QPushButton>(&window, QStringLiteral("Сбросить поиск чатов"))->isVisible());
        search->setText(QStringLiteral("ничего"));
        QTest::keyClick(search, Qt::Key_Return);
        emit backend->chatsFound(QStringLiteral("ничего"), {});
        QTRY_COMPARE(chats->count(), 1);
        QCOMPARE(chats->item(0)->data(workspace::Detail).toString(), QStringLiteral("Чатов по «ничего» нет"));
        auto *reset = findAccessible<QPushButton>(&window, QStringLiteral("Сбросить поиск чатов"));
        QVERIFY(reset && reset->isVisible());
        reset->click();
        QVERIFY(search->text().isEmpty());
        QVERIFY(!reset->isVisible());
        QVERIFY(chats->count() > 1 || !chats->item(0)->data(workspace::Id).toString().isEmpty());
    }

    void chatSearchResetFollowsTheDirectoryState()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->holdTaskChatDirectory = true;
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        auto *reset = findAccessible<QPushButton>(&window, QStringLiteral("Сбросить поиск чатов"));
        QVERIFY(tabs && reset);
        // A found-nothing search on the recent chats offers the reset; the other tab does not inherit it.
        auto *search = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск чатов"));
        QVERIFY(search);
        search->setText(QStringLiteral("ничего"));
        QTest::keyClick(search, Qt::Key_Return);
        emit backend->chatsFound(QStringLiteral("ничего"), {});
        QTRY_VERIFY(reset->isVisible());
        tabs->setState(ui::ChatViewBar::Tasks, false);
        QVERIFY(reset->isHidden());
        // A search that found nothing, then the directory failing to load: the error is not offered a reset.
        auto *taskSearch = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск чатов задач"));
        QVERIFY(taskSearch);
        taskSearch->setText(QStringLiteral("пусто"));
        QTest::keyClick(taskSearch, Qt::Key_Return);
        emit backend->taskChatsFound(QStringLiteral("пусто"), {});
        QTRY_VERIFY(reset->isVisible());
        emit backend->failed(operationKey(OperationKind::TaskChats), QStringLiteral("Нет сети"));
        QVERIFY(reset->isHidden());
    }

    void escapeInTheChatSearchClearsIt()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        auto *search = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск чатов"));
        QVERIFY(search);
        search->setFocus();
        search->setText(QStringLiteral("ничего"));
        QTest::keyClick(search, Qt::Key_Return);
        emit backend->chatsFound(QStringLiteral("ничего"), {});
        QTest::keyClick(search, Qt::Key_Escape);
        QVERIFY(search->text().isEmpty());
        auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QVERIFY(chats);
        QTRY_VERIFY(!chats->item(0)->data(workspace::Id).toString().isEmpty());
    }

    void searchFieldsClearWithTheBuiltInGlyphButton()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        auto *search = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск чатов"));
        QVERIFY(search);
        QVERIFY(search->isClearButtonEnabled());
        QVERIFY(!findAccessible<QPushButton>(&window, QStringLiteral("Очистить поиск чатов")));
        auto *action = search->findChild<QAction *>(QStringLiteral("_q_qlineeditclearaction"));
        QVERIFY(action);
        QVERIFY(!action->icon().isNull());
    }

    void unfocusedSelectedMessageIsNotOutlinedWithAccent()
    {
        QListWidget list;
        list.resize(400, 120);
        auto *delegate = workspace::configureRows(&list, workspace::Row::Message);
        auto *item = workspace::addRow(&list, QStringLiteral("Анна"), QStringLiteral("Привет"), QStringLiteral("10:00"),
                                       QStringLiteral("m-1"));
        item->setData(workspace::Outgoing, false);
        const auto render = [&](QStyle::State state) {
            QImage image(400, 100, QImage::Format_RGB32);
            image.fill(Qt::white);
            QStyleOptionViewItem option;
            option.rect = image.rect();
            option.state = state;
            QPainter painter(&image);
            delegate->paint(&painter, option, list.model()->index(0, 0));
            painter.end();
            return image;
        };
        const auto plain = render(QStyle::State_Enabled);
        QCOMPARE(render(QStyle::State_Enabled | QStyle::State_Selected), plain);
        // The contour goes with the list's focus: the focused message has it selected or not.
        const auto focused = render(QStyle::State_Enabled | QStyle::State_HasFocus);
        QVERIFY(focused != plain);
        QCOMPARE(render(QStyle::State_Enabled | QStyle::State_Selected | QStyle::State_HasFocus), focused);
    }

    void profileSettingsGroupChatOptionsApartFromTheSystemOnes()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.show();
        auto *profile = findAccessible<QPushButton>(&window, QStringLiteral("Настройки"));
        QVERIFY(profile);
        profile->click();
        QDialog *dialog = nullptr;
        for (auto *candidate : window.findChildren<QDialog *>())
            if (candidate->windowTitle() == QStringLiteral("Настройки"))
                dialog = candidate;
        QVERIFY(dialog);
        const auto titles = dialog->findChildren<QLabel *>();
        const auto group = [&titles](const char *name) -> QLabel * {
            for (auto *label : titles)
                if (label->objectName() == QLatin1String(name))
                    return label;
            return nullptr;
        };
        auto *chats = group("settingsGroupChats");
        QVERIFY(chats);
        QCOMPARE(chats->text(), QStringLiteral("Чаты"));
        QCOMPARE(chats->property("textRole").toString(), QStringLiteral("title"));
        for (auto *label : titles)
            QVERIFY(label->text() != QStringLiteral("Список чатов"));
        auto *dismissed = dialog->findChild<QCheckBox *>();
        QVERIFY(dismissed);
        QVERIFY(dismissed->mapTo(dialog, QPoint()).y() > chats->mapTo(dialog, QPoint()).y());
#if defined(Q_OS_LINUX) || defined(Q_OS_WIN)
        auto *system = group("settingsGroupSystem");
        QVERIFY(system);
        QCOMPARE(system->text(), QStringLiteral("Система"));
        const auto autostart = dialog->findChildren<QCheckBox *>().last();
        QVERIFY(system->mapTo(dialog, QPoint()).y() > dismissed->mapTo(dialog, QPoint()).y());
        QVERIFY(autostart->mapTo(dialog, QPoint()).y() > system->mapTo(dialog, QPoint()).y());
#endif
    }

    void searchesChatsAndMessagesWithoutPushOverwrite()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);

        auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        auto *messages = findAccessible<QListWidget>(&window, QStringLiteral("Сообщения чата"));
        QVERIFY(chats);
        QVERIFY(messages);
        QTRY_COMPARE(messages->count(), 1);

        auto *chatSearch = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск чатов"));
        QVERIFY(chatSearch);
        chatSearch->setText(QStringLiteral("работ"));
        QTest::keyClick(chatSearch, Qt::Key_Return);
        QCOMPARE(backend->searchedChats, QStringLiteral("работ"));

        Chat found;
        found.id = QStringLiteral("c-9");
        found.title = QStringLiteral("Найденный чат");
        found.lastMessage = QStringLiteral("[B]Из поиска[/B]");
        emit backend->chatsFound(QStringLiteral("работ"), QVector<Chat>{found});
        emit backend->recentChatsLoaded(backend->chats);
        QTRY_COMPARE(chats->count(), 1);
        QCOMPARE(chats->item(0)->data(workspace::Title).toString(), QStringLiteral("Найденный чат"));
        QCOMPARE(chats->item(0)->data(workspace::Detail).toString(), QStringLiteral("Из поиска"));

        auto *messageSearch = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск по сообщениям"));
        QVERIFY(messageSearch);
        auto *showMessageSearch = findAccessible<QPushButton>(&window, QStringLiteral("Найти в чате"));
        QVERIFY(showMessageSearch);
        QVERIFY(!messageSearch->isVisible());
        QTest::mouseClick(showMessageSearch, Qt::LeftButton);
        QTRY_VERIFY(messageSearch->isVisible() && messageSearch->hasFocus());
        messageSearch->setText(QStringLiteral("Привет"));
        QTest::keyClick(messageSearch, Qt::Key_Return);
        QCOMPARE(backend->searchedScope, QStringLiteral("c-1"));
        QCOMPARE(backend->searchedQuery, QStringLiteral("Привет"));
        QCOMPARE(backend->searchedTask, false);

        Message hit;
        hit.id = QStringLiteral("m-9");
        hit.author = QStringLiteral("Иван");
        hit.text = QStringLiteral("Привет [B]из поиска[/B]");
        emit backend->messagesFound(QStringLiteral("c-1"), QStringLiteral("Привет"), false,
                                    QVector<Message>{hit});
        QTRY_COMPARE(messages->count(), 1);

        Message push;
        push.id = QStringLiteral("m-10");
        push.text = QStringLiteral("Свежее сообщение");
        emit backend->chatMessagesLoaded(QStringLiteral("c-1"), QVector<Message>{push, push});
        QCoreApplication::processEvents();
        QCOMPARE(messages->count(), 1);
        QCOMPARE(messages->item(0)->data(workspace::Detail).toString(), QStringLiteral("Привет из поиска"));

        auto *clear = findAccessible<QPushButton>(&window, QStringLiteral("Очистить поиск по сообщениям"));
        QVERIFY(clear);
        clear->click();
        QTRY_COMPARE(messages->count(), 1);
        QTest::mouseClick(showMessageSearch, Qt::LeftButton);
        QVERIFY(!messageSearch->isVisible());
        QCOMPARE(messages->item(0)->data(workspace::Detail).toString(), backend->messages.front().text);

        QTest::mouseClick(showMessageSearch, Qt::LeftButton);
        QTRY_VERIFY(messageSearch->hasFocus());
        messageSearch->setText(QStringLiteral("Нет такого сообщения"));
        QTest::keyClick(messageSearch, Qt::Key_Return);
        const auto query = backend->searchedQuery;
        QCOMPARE(query, QStringLiteral("Нет такого сообщения"));
        emit backend->messagesFound(QStringLiteral("c-1"), query, false, {});
        QTest::keyClick(messageSearch, Qt::Key_Escape);
        QVERIFY(!messageSearch->isVisible());
        QVERIFY(showMessageSearch->hasFocus());
        QCOMPARE(messages->item(0)->data(workspace::Detail).toString(), backend->messages.front().text);
    }

    void chatDirectoriesKeepDraftSearchSelectionAndConfirmedPin()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        auto makeChat = [](const char *id, const QString &title, int unread = 0, bool pinned = false) {
            Chat chat;
            chat.id = QString::fromLatin1(id);
            chat.title = title;
            chat.unread = unread;
            chat.pinned = pinned;
            chat.kind = QStringLiteral("im");
            return chat;
        };
        const QUrl photo(QStringLiteral("https://example.bitrix24.ru/avatar.png"));
        {
            QBuffer buffer(&backend->avatarBytes);
            QVERIFY(buffer.open(QIODevice::WriteOnly));
            QImage image(180, 150, QImage::Format_ARGB32);
            image.fill(QColor("#53938a"));
            QVERIFY(image.save(&buffer, "PNG"));
        }
        const auto regular = makeChat("second", QStringLiteral("Анна Лебедева"));
        auto unread = makeChat("unread", QStringLiteral("Поддержка"), 4);
        unread.avatarUrl = photo;
        auto manuallyUnread = makeChat("marked", QStringLiteral("Документы"));
        manuallyUnread.markedUnread = true;
        backend->chats += {regular, unread, manuallyUnread, makeChat("pinned", QStringLiteral("Команда"), 0, true)};
        auto task = makeChat("task-dialog", QStringLiteral("Починить кран"), 2);
        task.taskChat = true;
        task.taskId = QStringLiteral("501");
        backend->taskChats = {makeChat("another-task", QStringLiteral("Обновить справку")), task};
        backend->taskMessages.first().author = QStringLiteral("Анна Лебедева");
        backend->taskMessages.first().authorAvatarUrl = photo;
        backend->taskMessages.first().text = QStringLiteral("Смета уже у поставщика, можно начинать.");
        backend->taskMessages.first().forwarded = true;
        backend->taskMessages.first().forwardedAuthor = QStringLiteral("Иван Соколов");
        Message own;
        own.id = QStringLiteral("my-message");
        own.outgoing = true;
        own.text = QStringLiteral("Начинаем сегодня.");
        own.replyId = backend->taskMessages.first().id;
        backend->taskMessages.append(own);
        backend->projects.first().avatarUrl = photo;
        Project pinnedProject;
        pinnedProject.id = QStringLiteral("102");
        pinnedProject.name = QStringLiteral("Поддержка");
        pinnedProject.pinned = true;
        backend->projects.append(pinnedProject);
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(720, 500);
        window.show();
        QApplication::setActiveWindow(&window);
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        auto *list = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        auto *search = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск чатов"));
        auto *input = findAccessible<QPlainTextEdit>(&window, QStringLiteral("Текст сообщения"));
        QVERIFY(tabs);
        QVERIFY(list);
        QVERIFY(search);
        QVERIFY(input);
        const auto idAt = [](QListWidget *rows, int row) {
            const auto *item = rows->item(row);
            return item ? item->data(workspace::Id).toString() : QString();
        };
        QCOMPARE(idAt(list, 0), QStringLiteral("pinned"));
        QCOMPARE(idAt(list, 1), unread.id);
        QCOMPARE(idAt(list, 2), manuallyUnread.id);
        QVERIFY(list->item(2)->data(workspace::MarkedUnread).toBool());
        QTRY_VERIFY(!list->item(1)->data(workspace::AvatarImage).value<QPixmap>().isNull());
        QCOMPARE(backend->avatarRequests.count(photo), 1);
        list->setCurrentRow(4);
        QCOMPARE(idAt(list, 4), regular.id);
        input->setPlainText(QStringLiteral("Обычный черновик"));
        search->setText(QStringLiteral("Анна"));
        QTest::keyClick(search, Qt::Key_Return);
        emit backend->chatsFound(QStringLiteral("Анна"), {regular});
        tabs->setState(ui::ChatViewBar::Tasks, false);
        QVERIFY(search->text().isEmpty());
        QCOMPARE(idAt(list, 0), task.id);
        QCOMPARE(list->item(0)->data(workspace::Title).toString(), task.title);
        auto *history = findAccessible<QListWidget>(&window, QStringLiteral("Сообщения чата"));
        QVERIFY(history);
        QCOMPARE(history->item(1)->data(workspace::ReplyPreview).toString(), backend->taskMessages.first().text);
        QVERIFY(input->toPlainText().isEmpty());
        input->setPlainText(QStringLiteral("Черновик задачи"));
        search->setText(QStringLiteral("кран"));
        QTest::keyClick(search, Qt::Key_Return);
        QCOMPARE(backend->searchedTaskChats, QStringLiteral("кран"));
        emit backend->chatsFound(QStringLiteral("Анна"), {regular});
        emit backend->taskChatsFound(QStringLiteral("кран"), {task});
        QCOMPARE(idAt(list, 0), task.id);
        auto *openTask = findAccessible<QPushButton>(&window, QStringLiteral("Открыть карточку задачи"));
        QVERIFY(openTask && openTask->isVisible());
        openTask->click();
        auto *card = window.findChild<QDialog *>(QStringLiteral("taskCardDialog"));
        QVERIFY(card);
        card->close();
        tabs->setState(ui::ChatViewBar::All, false);
        QCOMPARE(search->text(), QStringLiteral("Анна"));
        QCOMPARE(idAt(list, 0), regular.id);
        QCOMPARE(input->toPlainText(), QStringLiteral("Обычный черновик"));
        QVERIFY(!openTask->isVisible());
        tabs->setState(ui::ChatViewBar::Tasks, false);
        QCOMPARE(search->text(), QStringLiteral("кран"));
        QCOMPARE(input->toPlainText(), QStringLiteral("Черновик задачи"));
        search->clear();

        auto openPin = [](QListWidget *rows, int row, const QString &label) {
            const auto point = rows->visualItemRect(rows->item(row)).center();
            emit rows->customContextMenuRequested(point);
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            QVERIFY(menu);
            QCOMPARE(menu->actions().front()->text(), label);
            menu->actions().front()->trigger();
            menu->close();
        };
        openPin(list, 1, QStringLiteral("Закрепить"));
        QCOMPARE(backend->pinTarget, QStringLiteral("another-task"));
        QVERIFY(backend->pinValue);
        QCOMPARE(idAt(list, 0), task.id);
        emit backend->chatPinChanged(backend->pinTarget, true);
        QCOMPARE(idAt(list, 0), QStringLiteral("another-task"));
        QCOMPARE(list->currentItem()->data(workspace::Id).toString(), task.id);
        QCOMPARE(input->toPlainText(), QStringLiteral("Черновик задачи"));
        const auto capture = qEnvironmentVariable("B24_DIRECTORY_COMPACT_SCREENSHOT");
        if (!capture.isEmpty()) {
            QCoreApplication::processEvents();
            QVERIFY(window.grab().save(capture));
        }

        auto *sections = findAccessible<QListWidget>(&window, QStringLiteral("Разделы"));
        QVERIFY(sections);
        sections->setCurrentRow(1);
        auto *projects = findAccessible<QListWidget>(&window, QStringLiteral("Проекты"));
        QVERIFY(projects);
        QCOMPARE(idAt(projects, 0), pinnedProject.id);
        QTRY_VERIFY(!projects->item(1)->data(workspace::AvatarImage).value<QPixmap>().isNull());
        QCOMPARE(backend->avatarRequests.count(photo), 1);
        const auto projectCapture = qEnvironmentVariable("B24_PROJECT_AVATAR_SCREENSHOT");
        if (!projectCapture.isEmpty()) {
            projects->setCurrentRow(1);
            QCoreApplication::processEvents();
            QVERIFY(window.grab().save(projectCapture));
            projects->setCurrentRow(0);
        }
        openPin(projects, 0, QStringLiteral("Открепить"));
        QCOMPARE(backend->pinTarget, pinnedProject.id);
        QVERIFY(!backend->pinValue);
        emit backend->failed(QStringLiteral("project-pin:102"), QStringLiteral("Ошибка записи"));
        QCOMPARE(idAt(projects, 0), pinnedProject.id);
        openPin(projects, 0, QStringLiteral("Открепить"));
        emit backend->projectPinChanged(pinnedProject.id, false);
        QCOMPARE(idAt(projects, 0), QStringLiteral("101"));
        QCOMPARE(projects->currentItem()->data(workspace::Id).toString(), pinnedProject.id);
    }

    void chatDirectoryWidthPersistsAfterDragging()
    {
        auto settings = bx::chatPreferences();
        const auto key = QStringLiteral("ui/chatDirectoryWidth");
        settings.remove(key);
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        int savedWidth = 0;
        {
            MainWindow window(backend.get(), bx::test::workspaceSections());
            window.resize(960, 650);
            window.show();
            auto *splitter = window.findChild<QSplitter *>(QStringLiteral("chatDirectorySplitter"));
            QVERIFY(splitter);
            QVERIFY(splitter->sizes().first() >= 196);
            auto *handle = splitter->handle(1);
            const auto start = handle->rect().center();
            const int old = splitter->sizes().first();
            QTest::mousePress(handle, Qt::LeftButton, Qt::NoModifier, start);
            QTest::mouseMove(handle, start + QPoint(63, 0));
            QTest::mouseRelease(handle, Qt::LeftButton, Qt::NoModifier, start + QPoint(63, 0));
            QTRY_VERIFY(splitter->sizes().first() > old + 30);
            savedWidth = splitter->sizes().first();
            QCOMPARE(settings.value(key).toInt(), savedWidth);
        }
        MainWindow restored(backend.get(), bx::test::workspaceSections());
        restored.resize(960, 650);
        restored.show();
        auto *splitter = restored.findChild<QSplitter *>(QStringLiteral("chatDirectorySplitter"));
        QVERIFY(splitter);
        QTRY_COMPARE(splitter->sizes().first(), savedWidth);
        restored.resize(720, 500);
        QTRY_VERIFY(splitter->sizes().at(1) >= 325);
        restored.resize(960, 650);
        QTRY_COMPARE(splitter->sizes().first(), savedWidth);
        settings.remove(key);
    }

    void emojiPanelAnchorsToBothComposers()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        const auto checkPanel = [](QWidget *host, const QString &inputName, const QString &toggleName,
                                   const char *screenshotVariable) {
            auto *input = findAccessible<QPlainTextEdit>(host, inputName);
            auto *toggle = findAccessible<QPushButton>(host, toggleName);
            QVERIFY(input);
            QVERIFY(toggle);
            input->setPlainText(QStringLiteral("До встречи"));
            auto cursor = input->textCursor();
            cursor.setPosition(2);
            input->setTextCursor(cursor);
            toggle->click();
            auto *panel = host->findChild<QWidget *>(QStringLiteral("emojiPanel"));
            QVERIFY(panel);
            QVERIFY(panel->isVisible());
            QVERIFY(!panel->isWindow());
            QVERIFY(panel->parentWidget()->rect().contains(panel->geometry()));
            const auto screenshot = qEnvironmentVariable(screenshotVariable);
            if (!screenshot.isEmpty()) {
                QCoreApplication::processEvents();
                QVERIFY(host->grab().save(screenshot));
            }

            auto *tile = findAccessible<QPushButton>(panel, QStringLiteral("Улыбка"));
            QVERIFY(tile);
            QVERIFY(tile->width() >= 40);
            QVERIFY(tile->height() >= 38);
            tile->click();
            QCOMPARE(input->toPlainText(), QStringLiteral("До😀 встречи"));
            QTRY_VERIFY(input->hasFocus());
            if (!panel->isVisible())
                toggle->click();
            QTest::keyClick(input, Qt::Key_Escape);
            QVERIFY(!panel->isVisible());
            QVERIFY(host->isVisible());
            QCOMPARE(input->toPlainText(), QStringLiteral("До😀 встречи"));

            toggle->click();
            QVERIFY(panel->isVisible());
            QTest::mouseClick(input->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(8, 8));
            QVERIFY(!panel->isVisible());
        };

        checkPanel(&window, QStringLiteral("Текст сообщения"), QStringLiteral("Эмодзи в чате"),
                   "B24_CHAT_EMOJI_SCREENSHOT");
        window.resize(720, 500);
        checkPanel(&window, QStringLiteral("Текст сообщения"), QStringLiteral("Эмодзи в чате"),
                   "B24_COMPACT_CHAT_SCREENSHOT");

        QTest::keyClick(&window, Qt::Key_2, Qt::AltModifier);
        window.openTaskCard(QStringLiteral("501"));
        auto *card = window.findChild<QDialog *>(QStringLiteral("taskCardDialog"));
        QVERIFY(card);
        checkPanel(card, QStringLiteral("Текст в чате карточки"), QStringLiteral("Эмодзи в карточке"),
                   "B24_TASK_EMOJI_SCREENSHOT");
    }

    void uploadsKeepDraftAndCorrelateReplies_data()
    {
        QTest::addColumn<bool>("changeAccount");
        QTest::newRow("same account") << false;
        QTest::newRow("late reply after account switch") << true;
    }

    void uploadsKeepDraftAndCorrelateReplies()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        QFETCH(bool, changeAccount);
        backend->accountScope = QStringLiteral("fixture/upload-A");
        backend->holdUpload = true;
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.show();
        QApplication::setActiveWindow(&window);
        auto *fileButton = findAccessible<QPushButton>(&window, QStringLiteral("Прикрепить файл в чат"));
        auto *composer = findAccessible<QPlainTextEdit>(&window, QStringLiteral("Текст сообщения"));
        QVERIFY(fileButton);
        QVERIFY(composer);
        composer->setPlainText(QStringLiteral("Черновик"));

        QTemporaryFile file;
        QVERIFY(file.open());
        const auto path = file.fileName();
        file.close();
        QTimer::singleShot(0, &window, [path] {
            if (auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget())) {
                dialog->selectFile(path);
                QMetaObject::invokeMethod(dialog, "accept", Qt::QueuedConnection);
            }
        });
        QTimer::singleShot(1500, &window, [] {
            if (auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget()))
                dialog->reject();
        });
        fileButton->click();
        QCOMPARE(backend->uploadedPath, path);
        QVERIFY(!fileButton->isEnabled());
        if (changeAccount) {
            backend->accountScope = QStringLiteral("fixture/upload-B");
            emit backend->accountScopeChanged();
            emit backend->recentChatsLoaded(backend->chats);
            QVERIFY(fileButton->isEnabled());
            composer->setPlainText(QStringLiteral("Черновик B"));
            auto *status = findAccessible<QLabel>(&window, QStringLiteral("Состояние"));
            QVERIFY(status);
            const auto previousStatus = status->text();
            const auto requests = backend->chatRefreshCalls;
            emit backend->fileUploaded(backend->uploadedScope, QStringLiteral("chat"));
            QCOMPARE(status->text(), previousStatus);
            QCOMPARE(backend->chatRefreshCalls, requests);
            emit backend->failed(QStringLiteral("upload-chat:") + backend->uploadedScope, QStringLiteral("Ошибка A"));
            QCOMPARE(status->text(), previousStatus);
            QCOMPARE(composer->toPlainText(), QStringLiteral("Черновик B"));
            QVERIFY(fileButton->isEnabled());
            return;
        }
        emit backend->fileUploaded(QStringLiteral("c-1"), QStringLiteral("task"));
        emit backend->failed(QStringLiteral("upload-chat:c-9"), QStringLiteral("Другой запрос"));
        QVERIFY(!fileButton->isEnabled());
        emit backend->failed(QStringLiteral("upload-chat:c-1"), QStringLiteral("Файл не загружен"));
        QVERIFY(fileButton->isEnabled());
        QVERIFY(backend->sentChat.isEmpty());
        QCOMPARE(composer->toPlainText(), QStringLiteral("Черновик"));
    }

    void paintsEmojiInChatListPreviews()
    {
        if (!QFontDatabase::hasFamily(QStringLiteral("Noto Color Emoji")))
            QSKIP("Noto Color Emoji is required for the color rendering check");
        const auto applicationFont = QApplication::font();
        const auto restoreFont = qScopeGuard([applicationFont] { QApplication::setFont(applicationFont); });
        auto textFont = applicationFont;
        textFont.setStyleStrategy(QFont::NoFontMerging);
        QApplication::setFont(textFont);

        QListWidget chats;
        auto *delegate = workspace::configureRows(&chats, workspace::Row::Directory);
        const auto smile = QString::fromUtf8("😀");
        Chat chat;
        chat.title = QStringLiteral("Messages");
        chat.lastMessage = smile;
        ui::addChatRow(&chats, chat);
        chat.taskChat = true;
        ui::addChatRow(&chats, chat);

        for (int row = 0; row < chats.count(); ++row) {
            QImage pixels(220, 56, QImage::Format_RGB32);
            pixels.fill(Qt::white);
            QStyleOptionViewItem option;
            option.rect = pixels.rect();
            QPainter painter(&pixels);
            delegate->paint(&painter, option, chats.model()->index(row, 0));
            painter.end();

            bool hasYellow = false;
            for (int y = 29; y < 46; ++y) {
                for (int x = 54; x < 85; ++x) {
                    const auto pixel = pixels.pixelColor(x, y);
                    hasYellow |= pixel.red() > 200 && pixel.green() > 130 && pixel.blue() < 110;
                }
            }
            QVERIFY2(hasYellow, row == 0 ? "Ordinary chat preview" : "Task chat preview");
        }
    }

    void showsTheAuthorInThePreviewOfAGroupChat()
    {
        QListWidget chats;
        Chat group;
        group.title = QStringLiteral("Отдел");
        group.kind = QStringLiteral("chat");
        group.lastMessage = QStringLiteral("Счёт за август");
        group.lastMessageAuthor = QStringLiteral("Ирина");
        group.lastMessageAuthorId = 22;
        auto *groupRow = ui::addChatRow(&chats, group);

        Chat own = group;
        own.lastMessageAuthor = QString();
        own.lastMessageAuthorOwn = true;
        auto *ownRow = ui::addChatRow(&chats, own);

        Chat personal = group;
        personal.kind = QStringLiteral("im");
        auto *personalRow = ui::addChatRow(&chats, personal);

        Chat system = group;
        system.lastMessageAuthor = QString();
        system.lastMessageAuthorId = 0;
        auto *systemRow = ui::addChatRow(&chats, system);

        QCOMPARE(groupRow->data(workspace::Detail).toString(), QStringLiteral("Счёт за август"));
        QCOMPARE(ownRow->data(workspace::Detail).toString(), QStringLiteral("Счёт за август"));
        QCOMPARE(personalRow->data(workspace::Detail).toString(), QStringLiteral("Счёт за август"));
        QCOMPARE(systemRow->data(workspace::Detail).toString(), QStringLiteral("Счёт за август"));
        QCOMPARE(groupRow->data(workspace::ChatPreviewPrefix).toString(), QStringLiteral("Ирина: "));
        QCOMPARE(ownRow->data(workspace::ChatPreviewPrefix).toString(), QStringLiteral("Вы: "));
        QVERIFY(personalRow->data(workspace::ChatPreviewPrefix).toString().isEmpty());
        QVERIFY(systemRow->data(workspace::ChatPreviewPrefix).toString().isEmpty());
    }

    void exposesDistinctBadgesInChatRows()
    {
        QListWidget chats;
        Chat ordinary;
        ordinary.unread = 127;
        ordinary.pinned = true;
        ordinary.hasMention = true;
        auto *first = ui::addChatRow(&chats, ordinary);
        Chat task;
        task.taskChat = true;
        task.unread = 7;
        task.hasReaction = true;
        auto *second = ui::addChatRow(&chats, task);

        QCOMPARE(first->data(workspace::Count).toInt(), 127);
        QVERIFY(first->data(workspace::Pinned).toBool());
        QVERIFY(first->data(workspace::HasMention).toBool());
        QVERIFY(!first->data(workspace::HasReaction).toBool());
        QCOMPARE(second->data(workspace::Count).toInt(), 7);
        QVERIFY(!second->data(workspace::HasMention).toBool());
        QVERIFY(second->data(workspace::HasReaction).toBool());
        QVERIFY(first->data(Qt::AccessibleDescriptionRole).toString().contains(QStringLiteral("упоминание")));
        QVERIFY(second->data(Qt::AccessibleDescriptionRole).toString().contains(QStringLiteral("реакция")));
    }

    void dismissedChatsStayHiddenUnlessEnabledForThisAccount()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->demoMode = false;
        backend->accountScope = QStringLiteral("example.bitrix24.ru/first-user");
        Chat dismissed;
        dismissed.id = QStringLiteral("453");
        dismissed.title = QStringLiteral("Бывший сотрудник");
        dismissed.kind = QStringLiteral("im");
        dismissed.pinned = true;
        dismissed.dismissed = true;
        backend->chats.append(dismissed);
        Chat group;
        group.id = QStringLiteral("chat475");
        group.title = QStringLiteral("Группа");
        group.kind = QStringLiteral("group");
        backend->chats.append(group);
        Notification notice;
        notice.id = QStringLiteral("n-dismissed");
        notice.title = QStringLiteral("Событие в чате");
        notice.targets = {{NotificationTargetKind::Chat, dismissed.id, QStringLiteral("421"),
                           {}, QStringLiteral("Открыть сообщение")}};
        backend->notifications = {notice};
        const auto contains = [](QListWidget *list, const QString &id) {
            for (int i = 0; i < list->count(); ++i)
                if (list->item(i)->data(workspace::Id).toString() == id)
                    return true;
            return false;
        };

        {
            MainWindow window(backend.get(), bx::test::workspaceSections());
            window.show();
            auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
            auto *profile = findAccessible<QPushButton>(&window, QStringLiteral("Настройки"));
            auto *query = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск чатов"));
            auto *sections = findAccessible<QListWidget>(&window, QStringLiteral("Разделы"));
            auto *notices = findAccessible<QListWidget>(&window, QStringLiteral("Уведомления"));
            QVERIFY(chats && profile && query && sections && notices);
            QVERIFY(profile->isVisible());
            QVERIFY(contains(chats, group.id));
            QVERIFY(!contains(chats, dismissed.id));

            sections->setCurrentRow(2);
            notices->setCurrentRow(0);
            QApplication::setActiveWindow(&window);
            notices->setFocus();
            QTest::keyClick(notices, Qt::Key_Return, Qt::ControlModifier);
            QCOMPARE(backend->contextDialog, dismissed.id);
            QCOMPARE(backend->contextMessage, QStringLiteral("421"));
            QVERIFY(!contains(chats, dismissed.id));

            // A navigation target can outlive its recent row.
            auto page = backend->chats;
            page.removeIf([&](const Chat &chat) { return chat.id == dismissed.id; });
            emit backend->recentChatsLoaded(page);
            emit backend->chatDismissalChanged(dismissed.id, false);
            QVERIFY(contains(chats, dismissed.id));
            emit backend->chatDismissalChanged(dismissed.id, true);
            QVERIFY(!contains(chats, dismissed.id));
            emit backend->recentChatsLoaded(backend->chats);

            query->setText(QStringLiteral("сотрудник"));
            QTest::keyClick(query, Qt::Key_Return);
            Chat external;
            external.id = QStringLiteral("765");
            external.title = QStringLiteral("Внешний участник");
            external.kind = QStringLiteral("im");
            emit backend->chatsFound(query->text(), {dismissed, external});
            QVERIFY(!contains(chats, dismissed.id));
            QVERIFY(contains(chats, external.id));

            // This personal dialog exists only in search results.
            backend->searchedChats.clear();
            emit backend->chatDismissalChanged(external.id, true);
            QVERIFY(!contains(chats, external.id));
            emit backend->chatDismissalChanged(external.id, false);
            QVERIFY(contains(chats, external.id));
            QVERIFY(backend->searchedChats.isEmpty());

            profile->click();
            auto *check = findAccessible<QCheckBox>(
                &window, QStringLiteral("Показывать чаты с уволенными сотрудниками"));
            QVERIFY(check && check->isVisible() && !check->isChecked());
            check->click();
            QVERIFY(contains(chats, dismissed.id));
            QCOMPARE(chats->item(0)->data(workspace::Id).toString(), dismissed.id);
            query->clear();
            QVERIFY(contains(chats, dismissed.id));
            QVERIFY(contains(chats, group.id));
        }

        MainWindow restored(backend.get(), bx::test::workspaceSections());
        restored.show();
        auto *chats = findAccessible<QListWidget>(&restored, QStringLiteral("Недавние чаты"));
        auto *profile = findAccessible<QPushButton>(&restored, QStringLiteral("Настройки"));
        QVERIFY(chats && profile);
        QVERIFY(contains(chats, dismissed.id));
        profile->click();
        auto *check = findAccessible<QCheckBox>(
            &restored, QStringLiteral("Показывать чаты с уволенными сотрудниками"));
        QVERIFY(check && check->isChecked());
        backend->accountScope = QStringLiteral("example.bitrix24.ru/second-user");
        emit backend->accountScopeChanged();
        emit backend->recentChatsLoaded(backend->chats);
        QVERIFY(check->isEnabled());
        QVERIFY(!check->isChecked());
        QVERIFY(!contains(chats, dismissed.id));
        backend->accountScope.clear();
        emit backend->accountScopeChanged();
        QVERIFY(!check->isEnabled());
        QVERIFY(!check->isChecked());
        check->click();
        QVERIFY(!contains(chats, dismissed.id));
        MainWindow unscoped(backend.get(), bx::test::workspaceSections());
        auto *unscopedChats = findAccessible<QListWidget>(&unscoped, QStringLiteral("Недавние чаты"));
        QVERIFY(unscopedChats);
        QVERIFY(!contains(unscopedChats, dismissed.id));
        backend->accountScope = QStringLiteral("example.bitrix24.ru/first-user");
        emit backend->accountScopeChanged();
        emit backend->recentChatsLoaded(backend->chats);
        QVERIFY(check->isEnabled());
        QVERIFY(check->isChecked());
        QVERIFY(contains(chats, dismissed.id));
    }

    void pastedChatPictureWaitsInComposer()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        auto *input = findAccessible<QPlainTextEdit>(&window, QStringLiteral("Текст сообщения"));
        QVERIFY(input);

        QImage image(80, 40, QImage::Format_ARGB32);
        image.fill(QColor("#42788f"));
        auto *clipboard = QApplication::clipboard();
        auto *mime = new QMimeData;
        mime->setImageData(image);
        clipboard->setMimeData(mime);
        const auto clearClipboard = qScopeGuard([clipboard] { clipboard->clear(); });
        QTest::keyClick(input, Qt::Key_V, Qt::ControlModifier);

        auto *preview = findAccessible<QLabel>(&window, QStringLiteral("Изображение из буфера"));
        QVERIFY(preview && preview->isVisible());
        QVERIFY(!preview->pixmap().isNull());
        QVERIFY(backend->uploadedPath.isEmpty());
        QVERIFY(input->toPlainText().isEmpty());
    }

    void pastedChatPictureUploadsWithItsOwnDraft_data()
    {
        QTest::addColumn<bool>("taskChat");
        QTest::newRow("ordinary chat with caption") << false;
        QTest::newRow("task chat without caption") << true;
    }

    void pastedChatPictureUploadsWithItsOwnDraft()
    {
        QFETCH(bool, taskChat);
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->holdUpload = true;
        backend->chats.append({QStringLiteral("c-2"), QStringLiteral("Другой чат")});
        auto secondTask = backend->stages.first().tasks.first();
        secondTask.id = QStringLiteral("502");
        backend->stages.first().tasks.append(secondTask);
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        const auto activeTaskCard = [&]() -> ui::TaskCardDialog * {
            const auto dialogs = window.findChildren<QDialog *>(QStringLiteral("taskCardDialog"));
            for (auto *dialog : dialogs) {
                auto *card = dynamic_cast<ui::TaskCardDialog *>(dialog);
                if (card && card->isVisible())
                    return card;
            }
            return nullptr;
        };
        auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QVERIFY(chats);
        QTRY_COMPARE(chats->count(), 2);

        QWidget *owner = &window;
        if (taskChat) {
            window.openTaskCard(QStringLiteral("501"));
            QTRY_VERIFY(activeTaskCard());
            owner = activeTaskCard();
        }
        const auto inputName = taskChat ? QStringLiteral("Текст в чате карточки") : QStringLiteral("Текст сообщения");
        auto *input = findAccessible<QPlainTextEdit>(owner, inputName);
        QVERIFY(input);
        auto *clipboard = QApplication::clipboard();
        const auto clearClipboard = qScopeGuard([clipboard] { clipboard->clear(); });
        auto *html = new QMimeData;
        html->setHtml(QStringLiteral("<b>Подпись</b>"));
        html->setText(QStringLiteral("Подпись"));
        html->setData(QStringLiteral("application/x-qt-image"), QByteArray("invalid optional image representation"));
        clipboard->setMimeData(html);
        QTest::keyClick(input, Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(input->toPlainText(), QStringLiteral("Подпись"));
        if (taskChat)
            input->clear();
        const auto caption = input->toPlainText();

        const QColor color("#477f9d");
        QImage image(80, 40, QImage::Format_ARGB32);
        image.fill(color);
        if (taskChat) {
            QByteArray png;
            QBuffer buffer(&png);
            QVERIFY(buffer.open(QIODevice::WriteOnly));
            QVERIFY(image.save(&buffer, "PNG"));
            auto *raw = new QMimeData;
            raw->setData(QStringLiteral("image/png"), png);
            clipboard->setMimeData(raw);
        } else {
            clipboard->setImage(image);
        }
        QTest::keyClick(input, Qt::Key_V, Qt::ControlModifier);
        auto *preview = findAccessible<QLabel>(owner, QStringLiteral("Изображение из буфера"));
        QVERIFY(preview && preview->isVisible());
        QCOMPARE(backend->imageUploadRequests, 0);

        if (taskChat) {
            auto *card = activeTaskCard();
            QVERIFY(card);
            card->setDiscardConfirmation([] { return true; });
            QVERIFY(card->close());
            window.openTaskCard(QStringLiteral("502"));
            QTRY_VERIFY(activeTaskCard());
            QCOMPARE(activeTaskCard()->taskId(), QStringLiteral("502"));
            auto *otherPreview = findAccessible<QLabel>(activeTaskCard(), QStringLiteral("Изображение из буфера"));
            QVERIFY(otherPreview && !otherPreview->isVisible());
            QVERIFY(activeTaskCard()->close());
            window.openTaskCard(QStringLiteral("501"));
            QTRY_VERIFY(activeTaskCard());
            owner = activeTaskCard();
            input = findAccessible<QPlainTextEdit>(owner, inputName);
            preview = findAccessible<QLabel>(owner, QStringLiteral("Изображение из буфера"));
        } else {
            chats->setCurrentRow(1);
            QVERIFY(!preview->isVisible());
            QVERIFY(input->toPlainText().isEmpty());
            chats->setCurrentRow(0);
        }
        QVERIFY(input && preview && preview->isVisible());
        QCOMPARE(input->toPlainText(), caption);

        const auto capture = qEnvironmentVariable("B24_CHAT_PASTE_SCREENSHOT");
        if (!capture.isEmpty() && !taskChat)
            QVERIFY(input->parentWidget()->grab().save(capture));
        auto *composer = static_cast<ui::ChatComposer *>(input->parentWidget());
        const auto restoredPath = composer->draft().image->path;
        auto *remove = findAccessible<QPushButton>(owner, QStringLiteral("Удалить изображение из черновика"));
        QVERIFY(remove && remove->isVisible());
        remove->click();
        QVERIFY(!preview->isVisible());
        QVERIFY(!QFileInfo::exists(restoredPath));
        QTest::keyClick(input, Qt::Key_V, Qt::ControlModifier);
        QVERIFY(preview->isVisible());
        const auto replyId = QStringLiteral("999");
        composer->setReply({replyId, QStringLiteral("Анна"), QStringLiteral("Исходное сообщение")});
        auto &typingDelay = testClock(*composer, TypingDelay{});
        typingDelay.start();
        QTest::keyClick(input, Qt::Key_Return);
        QVERIFY(!typingDelay.isActive());
        QCOMPARE(backend->imageUploadRequests, 0);
        QCOMPARE(composer->reply().id, replyId);
        QVERIFY(preview->isVisible());
        composer->setReply({});

        const auto scope = taskChat ? QStringLiteral("501") : QStringLiteral("c-1");
        const auto kind = taskChat ? QStringLiteral("task-chat") : QStringLiteral("chat");
        QTest::keyClick(input, Qt::Key_Return);
        QCOMPARE(backend->imageUploadRequests, 1);
        QCOMPARE(backend->imageUploadForTask, taskChat);
        QCOMPARE(backend->uploadedScope, scope);
        QCOMPARE(backend->uploadedCaption, caption);
        const auto uploaded = backend->uploadedPath;
        QVERIFY(QFileInfo::exists(uploaded));
        QVERIFY(uploaded.endsWith(QStringLiteral(".png")));
        const QImage stored(uploaded);
        QCOMPARE(stored.size(), image.size());
        QCOMPARE(stored.pixelColor(20, 20), color);
        QVERIFY(preview->isVisible());

        emit backend->failed((taskChat ? QStringLiteral("upload-task-chat:") : QStringLiteral("upload-chat:")) + scope,
                             QStringLiteral("Ошибка отправки"));
        QVERIFY(preview->isVisible());
        QVERIFY(QFileInfo::exists(uploaded));
        QCOMPARE(input->toPlainText(), caption);
        QTest::keyClick(input, Qt::Key_Return);
        QCOMPARE(backend->imageUploadRequests, 2);
        QCOMPARE(backend->uploadedPath, uploaded);
        const auto newerDraft = QStringLiteral("Новый текст");
        input->setPlainText(newerDraft);
        emit backend->fileUploaded(QStringLiteral("other"), kind);
        QVERIFY(preview->isVisible());
        emit backend->fileUploaded(scope, kind);
        QVERIFY(!preview->isVisible());
        QCOMPARE(input->toPlainText(), newerDraft);
        QVERIFY(!QFileInfo::exists(uploaded));

        QTest::keyClick(input, Qt::Key_V, Qt::ControlModifier);
        QVERIFY(preview->isVisible());
        QVERIFY(remove->isVisible());
        remove->click();
        QVERIFY(!preview->isVisible());
        QCOMPARE(input->toPlainText(), newerDraft);
        QCOMPARE(backend->imageUploadRequests, 2);

        input->clear();
        QTest::keyClick(input, Qt::Key_V, Qt::ControlModifier);
        QTest::keyClick(input, Qt::Key_Return);
        QCOMPARE(backend->imageUploadRequests, 3);
        emit backend->fileUploaded(scope, kind);
        QVERIFY(!preview->isVisible());
        QVERIFY(input->toPlainText().isEmpty());

        const auto waitCaption = QStringLiteral("Подпись уже отправляется");
        input->setPlainText(waitCaption);
        QTest::keyClick(input, Qt::Key_V, Qt::ControlModifier);
        QTest::keyClick(input, Qt::Key_Return);
        QCOMPARE(backend->imageUploadRequests, 4);
        QVERIFY(remove->isVisible());
        remove->click();
        QTest::keyClick(input, Qt::Key_Return);
        QCOMPARE(backend->chatSendRequests, 0);
        QCOMPARE(backend->taskSendRequests, 0);
        QCOMPARE(input->toPlainText(), waitCaption);
        emit backend->fileUploaded(scope, kind);
        QVERIFY(input->toPlainText().isEmpty());
        QVERIFY(!QFileInfo::exists(backend->uploadedPath));
    }

    void keepsSelectedTaskChatAtTheSameScrollPositionAfterRead()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->accountScope = QStringLiteral("fixture/task-chat-before-read");
        for (int i = 0; i < 30; ++i) {
            Chat chat;
            chat.id = i == 11 ? QStringLiteral("task-dialog") : QStringLiteral("chat%1").arg(100 + i);
            chat.title = QStringLiteral("Чат задачи %1").arg(i);
            chat.taskId = QString::number(200 + i);
            chat.taskChat = true;
            chat.unread = 2;
            backend->taskChats.append(chat);
        }
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        QVERIFY(tabs);
        tabs->setState(ui::ChatViewBar::Tasks, false);
        auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Чаты задач"));
        QVERIFY(chats);
        QTRY_COMPARE(chats->count(), 30);

        const auto rowId = [](const QListWidgetItem *row) {
            return row ? row->data(workspace::Id).toString() : QString{};
        };
        const auto topRow = [chats] { return chats->itemAt(QPoint(4, 0)); };
        const auto anchorId = backend->taskChats[10].id;
        const auto activeId = backend->taskChats[11].id;
        const auto nextId = backend->taskChats[12].id;
        chats->setCurrentRow(11);
        chats->scrollToItem(chats->item(10), QAbstractItemView::PositionAtTop);
        auto *scroll = chats->verticalScrollBar();
        QTRY_COMPARE(rowId(topRow()), anchorId);
        scroll->setValue(scroll->value() + 7);
        QVERIFY(scroll->value() > 0);
        QCOMPARE(rowId(topRow()), anchorId);
        QVERIFY(chats->visualItemRect(topRow()).top() < 0);
        const int selectedOffset = chats->visualItemRect(chats->currentItem()).top();
        QSignalSpy historyReloaded(backend.get(), &Backend::chatMessagesLoaded);

        emit backend->chatReadConfirmed(activeId, {QStringLiteral("701")}, 701);
        backend->taskChats[1].unread = 0;
        backend->taskChats[11].unread = 0;
        emit backend->taskChatsLoaded(backend->taskChats);
        QTRY_COMPARE(rowId(chats->currentItem()), activeId);
        QCOMPARE(chats->currentItem()->data(workspace::Count).toInt(), 0);
        QCOMPARE(chats->currentRow(), 11);
        QVERIFY(chats->viewport()->rect().intersects(chats->visualItemRect(chats->currentItem())));
        QCOMPARE(chats->visualItemRect(chats->currentItem()).top(), selectedOffset);
        QCOMPARE(chats->count(), 30);
        QCOMPARE(historyReloaded.count(), 0);

        backend->taskChats.removeAt(11);
        emit backend->taskChatsLoaded(backend->taskChats);
        QTRY_COMPARE(rowId(chats->currentItem()), activeId);
        QCOMPARE(chats->visualItemRect(chats->currentItem()).top(), selectedOffset);
        QCOMPARE(historyReloaded.count(), 0);

        emit backend->taskChatsLoaded(backend->taskChats);
        QTRY_COMPARE(rowId(chats->currentItem()), activeId);
        QCOMPARE(chats->visualItemRect(chats->currentItem()).top(), selectedOffset);

        const auto lookup = [chats, &rowId](const QString &id) -> QListWidgetItem * {
            for (int row = 0; row < chats->count(); ++row) {
                if (rowId(chats->item(row)) == id)
                    return chats->item(row);
            }
            return nullptr;
        };
        auto *next = lookup(nextId);
        QVERIFY(next);
        chats->setCurrentItem(next);
        QTRY_COMPARE(rowId(chats->currentItem()), nextId);
        QTRY_VERIFY(!lookup(activeId));

        backend->taskChats[11].unread = 0;
        emit backend->taskChatsLoaded(backend->taskChats);
        QCOMPARE(rowId(chats->currentItem()), nextId);
        QVERIFY(lookup(nextId));

        const auto otherId = backend->taskChats[12].id;
        auto *other = lookup(otherId);
        QVERIFY(other);
        chats->setCurrentItem(other);
        backend->taskChats[12].unread = 0;
        emit backend->taskChatsLoaded(backend->taskChats);
        QCOMPARE(rowId(chats->currentItem()), otherId);
        backend->taskChats.clear();
        backend->accountScope = QStringLiteral("fixture/task-chat-another-account");
        emit backend->accountScopeChanged();
        QVERIFY(!lookup(otherId));
    }

    void keepsTaskChatSelectionThroughChangingRecentSnapshots_data()
    {
        QTest::addColumn<bool>("initiallyRead");
        QTest::newRow("intermediate-unread") << false;
        QTest::newRow("already-read-on-selection") << true;
    }

    void keepsTaskChatSelectionThroughChangingRecentSnapshots()
    {
        QFETCH(bool, initiallyRead);
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        const auto activeId = QStringLiteral("task-dialog");
        const int selectedRow = 9;
        for (int i = 0; i < 30; ++i) {
            Chat chat;
            chat.id = i == selectedRow ? activeId : QStringLiteral("chat%1").arg(100 + i);
            chat.title = QStringLiteral("Чат задачи %1").arg(i);
            chat.taskId = QString::number(200 + i);
            chat.taskChat = true;
            chat.unread = i < selectedRow || (i == selectedRow && !initiallyRead) ? 2 : 0;
            backend->taskChats.append(chat);
        }
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        QVERIFY(tabs);
        tabs->setState(ui::ChatViewBar::Tasks, false);
        auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Чаты задач"));
        QVERIFY(chats);
        QTRY_COMPARE(chats->count(), 30);
        const auto rowId = [](const QListWidgetItem *row) {
            return row ? row->data(workspace::Id).toString() : QString{};
        };
        chats->setCurrentRow(selectedRow);
        QCOMPARE(rowId(chats->currentItem()), activeId);
        chats->scrollToItem(chats->item(selectedRow - 1), QAbstractItemView::PositionAtTop);
        const int selectedOffset = chats->visualItemRect(chats->currentItem()).top();

        if (!initiallyRead) {
            emit backend->chatReadConfirmed(activeId, {QStringLiteral("701")}, 701);
            backend->taskChats[selectedRow].unread = 0;
            emit backend->taskChatsLoaded(backend->taskChats);
            QCOMPARE(chats->currentRow(), selectedRow);
        }
        backend->taskChats.move(selectedRow, 28);
        backend->taskChats[28].unread = initiallyRead ? 0 : 2;
        for (int row = 10; row < 15; ++row)
            backend->taskChats[row].unread = 2;
        emit backend->taskChatsLoaded(backend->taskChats);
        QCOMPARE(rowId(chats->currentItem()), activeId);
        QCOMPARE(chats->currentRow(), selectedRow);
        QCOMPARE(chats->visualItemRect(chats->currentItem()).top(), selectedOffset);
        QCOMPARE(chats->currentItem()->data(workspace::Count).toInt(), initiallyRead ? 0 : 2);

        auto *scroll = chats->verticalScrollBar();
        scroll->setValue(scroll->maximum());
        auto *top = chats->itemAt(QPoint(4, 0));
        QVERIFY(top);
        const auto topOffset = chats->visualItemRect(top).top();
        const auto topId = rowId(top);
        QVERIFY(!chats->viewport()->rect().intersects(chats->visualItemRect(chats->currentItem())));
        backend->taskChats[28].unread = 0;
        emit backend->taskChatsLoaded(backend->taskChats);
        QCOMPARE(rowId(chats->currentItem()), activeId);
        QCOMPARE(chats->currentRow(), selectedRow);
        QCOMPARE(rowId(chats->itemAt(QPoint(4, 0))), topId);
        QCOMPARE(chats->visualItemRect(chats->itemAt(QPoint(4, 0))).top(), topOffset);

        emit backend->taskChatsLoaded({backend->taskChats[28]});
        QCOMPARE(rowId(chats->currentItem()), activeId);
        QCOMPARE(chats->currentRow(), 0);
        emit backend->taskChatsLoaded(backend->taskChats);
        QCOMPARE(rowId(chats->currentItem()), activeId);
        QCOMPARE(chats->currentRow(), selectedRow);

        chats->setCurrentRow(selectedRow + 1);
        QTRY_VERIFY(rowId(chats->item(selectedRow)) != activeId);
    }

    void taskChatRowsStayInPlaceUntilMouseRelease_data()
    {
        QTest::addColumn<bool>("ungrab");
        QTest::addColumn<bool>("leaveSection");
        QTest::newRow("release") << false << false;
        QTest::newRow("ungrab") << true << false;
        QTest::newRow("switch-section") << false << true;
    }

    void taskChatRowsStayInPlaceUntilMouseRelease()
    {
        QFETCH(bool, ungrab);
        QFETCH(bool, leaveSection);
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        const auto activeId = QStringLiteral("task-dialog");
        const auto targetId = QStringLiteral("chat201");
        for (const auto &id : {activeId, targetId, QStringLiteral("chat202"), QStringLiteral("chat203")}) {
            Chat chat;
            chat.id = id;
            chat.title = id;
            chat.taskChat = true;
            chat.unread = 2;
            backend->taskChats.append(chat);
        }
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        QVERIFY(tabs);
        tabs->setState(ui::ChatViewBar::Tasks, false);
        auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Чаты задач"));
        QVERIFY(chats);
        QTRY_COMPARE(chats->count(), 4);
        const auto idOf = [](const QListWidgetItem *item) {
            return item ? item->data(workspace::Id).toString() : QString{};
        };
        QCOMPARE(idOf(chats->currentItem()), activeId);
        backend->taskChats.removeFirst();
        emit backend->taskChatsLoaded(backend->taskChats);
        QCOMPARE(idOf(chats->item(0)), activeId);
        auto *target = chats->item(1);
        QCOMPARE(idOf(target), targetId);
        const auto point = chats->visualItemRect(target).center();
        QVERIFY(chats->viewport()->rect().contains(point));
        QString clicked;
        connect(chats, &QListWidget::itemClicked, &window, [&](const QListWidgetItem *item) { clicked = idOf(item); });

        QTest::mousePress(chats->viewport(), Qt::LeftButton, {}, point);
        QCOMPARE(idOf(chats->currentItem()), targetId);
        QCoreApplication::processEvents();
        QCOMPARE(idOf(chats->item(0)), activeId);
        QCOMPARE(chats->itemAt(point), target);

        emit backend->chatReadConfirmed(targetId, {QStringLiteral("701")}, 701);
        backend->taskChats[0].unread = 0;
        backend->taskChats[1].pinned = true;
        emit backend->taskChatsLoaded(backend->taskChats);
        backend->taskChats[2].pinned = true;
        emit backend->taskChatsLoaded(backend->taskChats);
        QCOMPARE(idOf(chats->itemAt(point)), targetId);
        QCOMPARE(chats->itemAt(point), target);

        if (ungrab) {
            QEvent cancelled(QEvent::UngrabMouse);
            QCoreApplication::sendEvent(chats->viewport(), &cancelled);
            QTRY_COMPARE(chats->count(), 3);
        }
        if (leaveSection) {
            auto *sections = findAccessible<QListWidget>(&window, QStringLiteral("Разделы"));
            QVERIFY(sections);
            backend->holdTaskChatDirectory = true;
            sections->setCurrentRow(1);
            QVERIFY(!chats->isVisible());
            QTest::mouseRelease(sections->viewport(), Qt::LeftButton, {}, sections->visualItemRect(sections->currentItem()).center());
            QCoreApplication::processEvents();
            QCOMPARE(chats->count(), 4);
            sections->setCurrentRow(0);
        } else {
            QTest::mouseRelease(chats->viewport(), Qt::LeftButton, {}, point);
        }
        QCOMPARE(clicked, ungrab || leaveSection ? QString{} : targetId);
        QTRY_COMPARE(chats->count(), 3);
        QCOMPARE(idOf(chats->currentItem()), targetId);
        QCOMPARE(idOf(chats->item(1)), QStringLiteral("chat203"));
        QCOMPARE(chats->currentItem()->data(workspace::Count).toInt(), 0);
        QCOMPARE(backend->chatRefreshCalls.last(), targetId);
    }

    void changingPortalRestoresChatDirectory_data()
    {
        QTest::addColumn<int>("firstTab");
        QTest::addColumn<int>("nextTab");
        QTest::newRow("ordinary-to-ordinary") << 0 << 0;
        QTest::newRow("tasks-to-ordinary") << 3 << 0;
        QTest::newRow("tasks-to-tasks") << 3 << 3;
    }

    void changingPortalRestoresChatDirectory()
    {
        QFETCH(int, firstTab);
        QFETCH(int, nextTab);
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->demoMode = false;
        backend->accountScope = QStringLiteral("first/user");
        Chat task;
        task.id = QStringLiteral("chat101");
        task.title = QStringLiteral("Задача первого портала");
        task.taskChat = true;
        backend->taskChats = {task};
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.show();
        auto *tabs = findAccessible<ui::ChatViewBar>(&window, QStringLiteral("Список чатов"));
        auto *search = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск чатов"));
        auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        auto *create = findAccessible<QPushButton>(&window, QStringLiteral("Новый чат"));
        QVERIFY(tabs && search && rows && create);
        tabs->setState(firstTab, false);
        QCOMPARE(rows->count(), 1);
        search->setText(QStringLiteral("первый портал"));

        backend->origin = QUrl(QStringLiteral("https://second.example.test"));
        backend->accountScope = QStringLiteral("second/user");
        const auto key = chatPreferenceKey(backend->origin.toString(), QLatin1String("directoryFilter"));
        chatPreferences().setValue(key, nextTab == 3 ? QStringLiteral("tasks") : QStringLiteral("all"));
        auto second = backend->chats.first();
        second.id = QStringLiteral("chat202");
        second.title = QStringLiteral("Второй портал");
        second.taskChat = nextTab == 3;
        backend->chats.clear();
        backend->taskChats.clear();
        (nextTab == 3 ? backend->taskChats : backend->chats).append(second);
        backend->holdTaskChatDirectory = nextTab == 3;
        const auto beforeRecent = backend->chatRefreshCalls.count(QStringLiteral("directory"));
        const int beforeTasks = backend->taskChatRequests;
        emit backend->accountScopeChanged();

        QCOMPARE(tabs->view(), nextTab);
        QVERIFY(search->text().isEmpty());
        QCOMPARE(create->isVisible(), nextTab == 0);
        QCOMPARE(rows->accessibleName(), nextTab == 3 ? QStringLiteral("Чаты задач") : QStringLiteral("Недавние чаты"));
        QCOMPARE(backend->chatRefreshCalls.count(QStringLiteral("directory")) - beforeRecent, nextTab == 0 ? 1 : 0);
        QCOMPARE(backend->taskChatRequests - beforeTasks, nextTab == 3 ? 1 : 0);
        if (nextTab == 3) {
            QCOMPARE(rows->count(), 1);
            QVERIFY(rows->item(0)->data(workspace::Id).toString().isEmpty());
            emit backend->taskChatsLoaded(backend->taskChats);
        }
        QCOMPARE(rows->count(), 1);
        QCOMPARE(rows->item(0)->data(workspace::Id).toString(), second.id);
    }

    void chatUnreadFilterWorksTogetherWithSearch()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        Chat unreadChat;
        unreadChat.id = QStringLiteral("c-2");
        unreadChat.title = QStringLiteral("Непрочитанный чат");
        unreadChat.unread = 3;
        backend->chats = {backend->chats.first(), unreadChat};
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QVERIFY(chats);
        QTRY_COMPARE(chats->count(), 2);

        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        QVERIFY(tabs);
        tabs->setState(ui::ChatViewBar::All, true);
        QTRY_COMPARE(chats->count(), 1);
        QCOMPARE(chats->item(0)->data(workspace::Id).toString(), QStringLiteral("c-2"));
        auto *search = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск чатов"));
        QVERIFY(search);
        search->setText(QStringLiteral("чат"));
        QTest::keyClick(search, Qt::Key_Return);
        emit backend->chatsFound(QStringLiteral("чат"), backend->chats);
        QCOMPARE(chats->count(), 1);
        QCOMPARE(chats->item(0)->data(workspace::Id).toString(), unreadChat.id);

        tabs->setState(ui::ChatViewBar::All, false);
        QTRY_COMPARE(chats->count(), 2);
    }

    void unreadFilterEmptyStateOffersToClearIt()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->chats = {backend->chats.first()};
        backend->chats[0].unread = 0;
        backend->chats[0].markedUnread = false;
        backend->chats[0].kind = QStringLiteral("chat");
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        auto *clear = findAccessible<QPushButton>(&window, QStringLiteral("Снять фильтр непрочитанных"));
        QVERIFY(tabs && rows && clear);
        QVERIFY(clear->isHidden());
        QTRY_COMPARE(rows->count(), 1);
        tabs->setState(ui::ChatViewBar::Groups, true);
        QCOMPARE(rows->count(), 1);
        QVERIFY(rows->item(0)->data(workspace::Id).toString().isEmpty());
        QVERIFY(rows->item(0)->text().contains(QStringLiteral("Нет непрочитанных в «Группы»")));
        QVERIFY(clear->isVisible());
        clear->click();
        QVERIFY(!tabs->unreadOnly());
        QCOMPARE(tabs->view(), int(ui::ChatViewBar::Groups));
        QCOMPARE(rows->count(), 1);
        QCOMPARE(rows->item(0)->data(workspace::Id).toString(), backend->chats[0].id);
        QVERIFY(clear->isHidden());
    }

    void chatViewSelectorMenuAndUnreadToggleAreKeyboardReachable()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.show();
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        QVERIFY(tabs);
        emit backend->chatFoldersLoaded({{QStringLiteral("f1"), QStringLiteral("Работа"), {}}});
        QVERIFY(tabs->viewButton()->focusPolicy() & Qt::TabFocus);
        QVERIFY(tabs->unreadButton()->focusPolicy() & Qt::TabFocus);
        QVERIFY(tabs->unreadButton()->isCheckable());
        QCOMPARE(tabs->unreadButton()->accessibleName(), QStringLiteral("Только непрочитанные"));
        QVERIFY(!tabs->unreadButton()->toolTip().isEmpty());
        QVERIFY(tabs->viewButton()->menu());
        const auto actions = tabs->viewMenu()->actions();
        QCOMPARE(actions.size(), 6); // All, Personal, Groups, Tasks, separator, folder
        QVERIFY(actions.at(4)->isSeparator());
        QCOMPARE(actions.at(5)->text(), QStringLiteral("Работа"));
        actions.at(5)->trigger();
        QCOMPARE(tabs->view(), int(ui::ChatViewBar::FirstFolder));
        QCOMPARE(tabs->viewButton()->text(), QStringLiteral("Работа"));
        tabs->unreadButton()->click();
        QVERIFY(tabs->unreadOnly());
        QCOMPARE(tabs->view(), int(ui::ChatViewBar::FirstFolder));
        emit backend->chatFoldersLoaded({});
        QCOMPARE(tabs->viewMenu()->actions().size(), 4); // no folders: no separator, no folder section
        QCOMPARE(tabs->view(), int(ui::ChatViewBar::All));
        tabs->setState(ui::ChatViewBar::All, false);
    }

    void chatViewBarFitsLongFolderTitleAndKeepsButtonsVisible()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(900, 650);
        window.show();
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        auto *splitter = window.findChild<QSplitter *>(QStringLiteral("chatDirectorySplitter"));
        auto *create = findAccessible<QPushButton>(&window, QStringLiteral("Новый чат"));
        QVERIFY(tabs && splitter && create);
        const auto title = QString(40, QLatin1Char('Ф'));
        emit backend->chatFoldersLoaded({{QStringLiteral("long"), title, {}}});
        tabs->setState(ui::ChatViewBar::FirstFolder, true);
        const int compact = splitter->widget(0)->minimumWidth();
        const int available = splitter->contentsRect().width() - splitter->handle(1)->width();
        splitter->setSizes({compact, available - compact});
        QTRY_COMPARE(splitter->sizes().first(), compact);
        QTRY_VERIFY(tabs->width() <= compact);
        for (auto *button : {static_cast<QWidget *>(tabs->viewButton()), static_cast<QWidget *>(tabs->unreadButton()),
                             static_cast<QWidget *>(create)}) {
            QVERIFY(button->isVisible());
            QVERIFY(tabs->rect().contains(button->geometry()));
        }
        QCOMPARE(tabs->viewButton()->toolTip(), title);
        QVERIFY(tabs->viewButton()->text() != title && tabs->viewButton()->text().endsWith(QChar(0x2026)));
        QVERIFY(tabs->unreadButton()->geometry().right() < create->geometry().left());
    }

    void unreadBadgeStaysInsideFilterButtonAfterShow()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->chats[0].unread = 127;
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.show();
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        QVERIFY(tabs);
        auto *badge = tabs->unreadButton()->findChild<QLabel *>(QStringLiteral("chatScopeUnreadBadge"));
        QVERIFY(badge);
        QTRY_VERIFY(badge->isVisible());
        QCOMPARE(badge->text(), QStringLiteral("99+"));
        QVERIFY(tabs->unreadButton()->rect().contains(badge->geometry()));
        QCOMPARE(badge->visibleRegion().boundingRect(), badge->rect());
    }

    void chatDirectoryHeaderTabOrderAndKeyboardMenu()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.show();
        QApplication::setActiveWindow(&window);
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        auto *create = findAccessible<QPushButton>(&window, QStringLiteral("Новый чат"));
        auto *search = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск чатов"));
        QVERIFY(tabs && create && search);
        const auto nextTab = [](QWidget *widget) {
            auto *next = widget->nextInFocusChain();
            while (!(next->focusPolicy() & Qt::TabFocus))
                next = next->nextInFocusChain();
            return next;
        };
        QCOMPARE(nextTab(tabs->viewButton()), tabs->unreadButton());
        QCOMPARE(nextTab(tabs->unreadButton()), create);
        QCOMPARE(nextTab(create), search);
        QTimer::singleShot(200, [tabs] {
            auto *menu = tabs->viewMenu();
            QTest::keyClick(menu, Qt::Key_Down);
            QTest::keyClick(menu, Qt::Key_Down);
            QTest::keyClick(menu, Qt::Key_Return);
        });
        tabs->viewButton()->showMenu();
        QCOMPARE(tabs->view(), int(ui::ChatViewBar::Personal));
    }

    void chatOpenedFromUnreadListStaysListedUntilFilterChanges()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        Chat unreadChat;
        unreadChat.id = QStringLiteral("c-2");
        unreadChat.title = QStringLiteral("Непрочитанный чат");
        unreadChat.unread = 3;
        backend->chats = {backend->chats.first(), unreadChat};
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QVERIFY(tabs && chats);
        tabs->setState(ui::ChatViewBar::All, false);
        QTRY_COMPARE(chats->count(), 2);
        tabs->setState(ui::ChatViewBar::All, true);
        QTRY_COMPARE(chats->count(), 1);
        chats->setCurrentRow(0);
        QCOMPARE(chats->item(0)->data(workspace::Id).toString(), unreadChat.id);
        backend->chats[1].unread = 0;
        emit backend->recentChatsLoaded(backend->chats);
        QCOMPARE(chats->count(), 1);
        QCOMPARE(chats->item(0)->data(workspace::Id).toString(), unreadChat.id);
        QVERIFY(tabs->unreadOnly());
        tabs->setState(ui::ChatViewBar::Personal, true);
        QVERIFY(tabs->unreadOnly());
        QVERIFY(chats->item(0)->data(workspace::Id).toString() != unreadChat.id);
    }

    void savedUnreadTabMigratesToAllViewWithFilter()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        const auto key = chatPreferenceKey(backend->origin.toString(), QLatin1String("directoryFilter"));
        const auto unreadKey = chatPreferenceKey(backend->origin.toString(), QLatin1String("directoryUnreadOnly"));
        chatPreferences().setValue(key, QStringLiteral("unread"));
        chatPreferences().remove(unreadKey);
        {
            MainWindow window(backend.get(), bx::test::workspaceSections());
            auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
            QVERIFY(tabs);
            QCOMPARE(tabs->view(), int(ui::ChatViewBar::All));
            QVERIFY(tabs->unreadOnly());
            tabs->setState(ui::ChatViewBar::Groups, true);
        }
        {
            MainWindow window(backend.get(), bx::test::workspaceSections());
            auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
            QCOMPARE(tabs->view(), int(ui::ChatViewBar::Groups));
            QVERIFY(tabs->unreadOnly());
            tabs->setState(ui::ChatViewBar::Groups, false);
        }
        MainWindow window(backend.get(), bx::test::workspaceSections());
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        QCOMPARE(tabs->view(), int(ui::ChatViewBar::Groups));
        QVERIFY(!tabs->unreadOnly());
        chatPreferences().remove(key);
        chatPreferences().remove(unreadKey);
    }


    void keepsStandardFiltersWhenPortalHasNoFolders_data()
    {
        QTest::addColumn<bool>("supported");
        QTest::newRow("portal without folder support") << false;
        QTest::newRow("empty personal folder list") << true;
    }

    void keepsStandardFiltersWhenPortalHasNoFolders()
    {
        QFETCH(bool, supported);
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        QSignalSpy requests(backend.get(), &Backend::chatFoldersRequested);
        connect(backend.get(), &Backend::chatFoldersRequested, backend.get(), [&] {
            if (supported)
                emit backend->chatFoldersLoaded({});
            else
                emit backend->chatFoldersUnavailable();
        });
        MainWindow window(backend.get(), bx::test::workspaceSections());
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        auto *refresh = findAccessible<QPushButton>(&window, QStringLiteral("Обновить чат (F5)"));
        QVERIFY(tabs && refresh);
        QCOMPARE(requests.size(), 1);
        emit backend->taskChatsLoaded(backend->taskChats);
        QCOMPARE(requests.size(), 1);
        refresh->click();
        QCOMPARE(requests.size(), supported ? 1 : 2);
        QCOMPARE(tabs->viewCount(), 4);
        QCOMPARE(tabs->view(), int(ui::ChatViewBar::All));
        QCOMPARE(tabs->viewTitle(ui::ChatViewBar::Tasks), QStringLiteral("Чаты задач"));
    }

    void retriesFolderLookupOnRefreshAndRestoresSelection()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        const ChatFolder folder{QStringLiteral("sales"), QStringLiteral("Продажи"), {QStringLiteral("c-1")}};
        {
            MainWindow previous(backend.get(), bx::test::workspaceSections());
            auto *tabs = previous.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
            QVERIFY(tabs);
            emit backend->chatFoldersLoaded({folder});
            tabs->setState(ui::ChatViewBar::FirstFolder, false);
        }
        QSignalSpy requests(backend.get(), &Backend::chatFoldersRequested);
        MainWindow window(backend.get(), bx::test::workspaceSections());
        auto *tabs = window.findChild<ui::ChatViewBar *>(QStringLiteral("chatViewBar"));
        auto *refresh = findAccessible<QPushButton>(&window, QStringLiteral("Обновить чат (F5)"));
        QVERIFY(tabs && refresh);
        QCOMPARE(requests.size(), 1);
        emit backend->chatFoldersUnavailable();
        emit backend->taskChatsLoaded(backend->taskChats);
        QCOMPARE(requests.size(), 1);
        QCOMPARE(tabs->viewCount(), 4);
        refresh->click();
        QCOMPARE(requests.size(), 2);
        emit backend->chatFoldersLoaded({folder});
        QCOMPARE(tabs->view(), int(ui::ChatViewBar::FirstFolder));
        QCOMPARE(tabs->viewTitle(ui::ChatViewBar::FirstFolder), folder.title);
        refresh->click();
        QCOMPARE(requests.size(), 2);
    }

    // A photo that failed while the network or the portal sign-in was down must load again once
    // the connection or the sign-in is back; otherwise the chat list keeps initials until a manual refresh.
    void chatListRetriesFailedAvatarsWhenConnectionOrSignInReturns()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        const QUrl photo(QStringLiteral("https://example.bitrix24.ru/upload/avatar.png"));
        Chat person;
        person.id = QStringLiteral("17");
        person.title = QStringLiteral("Анна Лебедева");
        person.kind = QStringLiteral("im");
        person.avatarUrl = photo;
        backend->chats = {person};
        QByteArray png;
        {
            QBuffer buffer(&png);
            QVERIFY(buffer.open(QIODevice::WriteOnly));
            QImage image(40, 40, QImage::Format_ARGB32);
            image.fill(QColor("#53938a"));
            QVERIFY(image.save(&buffer, "PNG"));
        }
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(720, 500);
        window.show();
        auto *list = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QVERIFY(list);
        const auto photoOf = [list] { return list->item(0)->data(workspace::AvatarImage).value<QPixmap>(); };
        QTRY_COMPARE(backend->avatarRequests.count(photo), 1);   // the fixture answers with no bytes: a failure
        QCoreApplication::processEvents();
        QVERIFY(photoOf().isNull());

        backend->avatarBytes = png;
        emit backend->connectionChanged(false);
        emit backend->connectionChanged(true);
        QTRY_COMPARE(backend->avatarRequests.count(photo), 2);
        QTRY_VERIFY(!photoOf().isNull());

        // The same retry after the portal sign-in is renewed.
        auto failed = person;
        failed.id = QStringLiteral("18");
        failed.avatarUrl = QUrl(QStringLiteral("https://example.bitrix24.ru/upload/other.png"));
        backend->avatarImages.insert(failed.avatarUrl, {});
        emit backend->recentChatsLoaded({person, failed});
        QTRY_COMPARE(backend->avatarRequests.count(failed.avatarUrl), 1);
        backend->avatarImages.insert(failed.avatarUrl, png);
        window.setSessionRecoveryAvailable(true);
        window.setSessionRecoveryAvailable(false);
        QTRY_COMPARE(backend->avatarRequests.count(failed.avatarUrl), 2);
        const auto rowPhoto = [list](const QString &id) {
            for (int row = 0; row < list->count(); ++row)
                if (list->item(row)->data(workspace::Id).toString() == id)
                    return list->item(row)->data(workspace::AvatarImage).value<QPixmap>();
            return QPixmap();
        };
        QTRY_VERIFY(!rowPhoto(failed.id).isNull());
        QVERIFY(!rowPhoto(person.id).isNull());   // a loaded photo stays loaded
        QCOMPARE(backend->avatarRequests.count(photo), 2);
    }

    // The window of the forwarded message: the search field with the magnifier, the row of the
    // filters of the kinds of the chats, the list of the chats in the window itself and the
    // button of the forward. Every chat of the list is a recipient: the click marks it, the
    // message goes to every marked chat.
    void forwardPickerShowsChatsOfEveryKindAndForwardsToEveryMarkedOne()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->demoMode = false;
        backend->accountScope = QStringLiteral("fixture/account");
        Chat colleague;
        colleague.id = QStringLiteral("103");
        colleague.title = QStringLiteral("Сергей Миронов");
        colleague.kind = QStringLiteral("im");
        colleague.position = QStringLiteral("Разработчик");
        colleague.avatarUrl = QUrl(QStringLiteral("https://example.bitrix24.ru/upload/colleague.png"));
        Chat support;
        support.id = QStringLiteral("chat92");
        support.title = QStringLiteral("Техническая поддержка");
        support.kind = QStringLiteral("chat");
        Chat open;
        open.id = QStringLiteral("chat91");
        open.title = QStringLiteral("Команда разработки");
        open.kind = QStringLiteral("chat");
        Chat taskChat;
        taskChat.id = QStringLiteral("chat73");
        taskChat.title = QStringLiteral("Мало заказов в сборке наличности");
        taskChat.kind = QStringLiteral("tasksTask");
        taskChat.taskChat = true;
        Chat projectChat;
        projectChat.id = QStringLiteral("chat74");
        projectChat.title = QStringLiteral("Проект Альфа");
        projectChat.kind = QStringLiteral("chat");
        projectChat.projectChat = true;
        Chat channel;
        channel.id = QStringLiteral("chat75");
        channel.title = QStringLiteral("Новости компании");
        channel.kind = QStringLiteral("openChannel");
        backend->chats = {colleague, support, open, taskChat, projectChat, channel};
        Message message;
        message.id = QStringLiteral("729");
        message.author = QStringLiteral("Анна");
        message.text = QStringLiteral("Привет");
        backend->messages = {message};
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(700, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        emit backend->connectionChanged(true);
        auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QVERIFY(chats);
        // The list of the shell keeps the chats of the ordinary scope: the chat of a task is in
        // the task scope, the window of the forward takes the chats of both scopes.
        QTRY_COMPARE(chats->count(), 5);
        for (int row = 0; row < chats->count(); ++row) {
            if (chats->item(row)->data(workspace::Id).toString() == QLatin1String("chat91"))
                chats->setCurrentRow(row);
        }
        auto *history = findAccessible<QListWidget>(&window, QStringLiteral("Сообщения чата"));
        QVERIFY(history);
        QTRY_COMPARE(history->count(), 1);

        // The menu of the message opens the choice of the recipients.
        const auto openForward = [&history, &window]() -> ui::ForwardDialog * {
            history->setCurrentRow(0);
            const auto point = history->visualItemRect(history->item(0)).center();
            QContextMenuEvent event(QContextMenuEvent::Keyboard, point, history->viewport()->mapToGlobal(point));
            QApplication::sendEvent(history->viewport(), &event);
            auto *menu = visibleMessageMenu();
            if (!menu)
                return nullptr;
            QAction *forward = nullptr;
            for (auto *action : menu->actions()) {
                if (action->text() == QStringLiteral("Переслать…"))
                    forward = action;
            }
            if (!forward)
                return nullptr;
            menu->setActiveAction(forward);
            QTest::keyClick(menu, Qt::Key_Return);
            for (auto *dialog : window.findChildren<ui::ForwardDialog *>()) {
                if (dialog->isVisible())
                    return dialog;
            }
            return nullptr;
        };

        auto *dialog = openForward();
        QTRY_VERIFY(dialog && dialog->isVisible());
        auto *list = findAccessible<QListWidget>(dialog, QStringLiteral("Чаты для пересылки"));
        auto *search = findAccessible<QLineEdit>(dialog, QStringLiteral("Поиск чата для пересылки"));
        auto *cancel = findAccessible<QPushButton>(dialog, QStringLiteral("Отмена"));
        auto *accept = findAccessible<QPushButton>(dialog, QStringLiteral("Переслать сообщение"));
        auto *chips = dialog->findChild<ui::ChoiceChips *>();
        QVERIFY(list && search && cancel && accept && chips);
        // The filters of the kinds of the chats: one of them is chosen at a time.
        QCOMPARE(chips->count(), 5);
        QCOMPARE(chips->chip(0)->text(), QStringLiteral("Все"));
        QCOMPARE(chips->chip(1)->text(), QStringLiteral("Чаты"));
        QCOMPARE(chips->chip(2)->text(), QStringLiteral("Чаты задач"));
        QCOMPARE(chips->chip(3)->text(), QStringLiteral("Проекты"));
        QCOMPARE(chips->chip(4)->text(), QStringLiteral("Каналы"));
        QVERIFY(chips->chip(0)->isChecked());
        // The label of every filter is whole: the chip is as wide as its own text.
        for (int index = 0; index < chips->count(); ++index) {
            auto *chip = chips->chip(index);
            QVERIFY2(chip->width() >= chip->sizeHint().width(),
                     qPrintable(QStringLiteral("chip %1: width %2, sizeHint %3")
                                    .arg(chip->text())
                                    .arg(chip->width())
                                    .arg(chip->sizeHint().width())));
        }
        // The header of the list names the chosen filter.
        auto *section = findAccessible<QLabel>(dialog, QStringLiteral("Заголовок списка чатов"));
        QVERIFY(section);
        QCOMPARE(section->text(), QStringLiteral("Все"));

        // All the chats of the shell are in the list, with their avatars and their kinds.
        QTRY_COMPARE(list->count(), 6);
        QVERIFY(!list->item(0)->icon().isNull());
        QTRY_VERIFY(backend->avatarRequests.contains(colleague.avatarUrl));
        const auto typeOf = [&list](const QString &title) {
            for (int row = 0; row < list->count(); ++row) {
                if (list->item(row)->text() == title)
                    return list->item(row)->data(bx::ui::ForwardRowTypeRole).toString();
            }
            return QString();
        };
        QCOMPARE(typeOf(QStringLiteral("Сергей Миронов")), QStringLiteral("Пользователь"));
        QCOMPARE(typeOf(QStringLiteral("Техническая поддержка")), QStringLiteral("Групповой чат"));
        QCOMPARE(typeOf(QStringLiteral("Мало заказов в сборке наличности")), QStringLiteral("Чат задачи"));
        QCOMPARE(typeOf(QStringLiteral("Проект Альфа")), QStringLiteral("Проект"));
        QCOMPARE(typeOf(QStringLiteral("Новости компании")), QStringLiteral("Канал"));
        // The window is not wider than the window of the owner and the buttons are inside it.
        QVERIFY(dialog->width() <= window.width());
        QVERIFY(dialog->width() >= 420);
        const auto cancelRect = QRect(cancel->mapTo(dialog, QPoint(0, 0)), cancel->size());
        QVERIFY(dialog->rect().contains(cancelRect));
        // The screenshot for the acceptance of the owner.
        const auto shot = QStringLiteral("/home/lli/tmp/bitrix24-work/tasks/forward-new.png");
        if (QFileInfo::exists(QFileInfo(shot).absolutePath()))
            QVERIFY(dialog->grab().save(shot));
        // The button waits for a marked chat.
        QVERIFY(!accept->isEnabled());

        // The filter of the kind shows the chats of that kind only.
        const auto clickChip = [&chips](int index) {
            QTest::mouseClick(chips->chip(index), Qt::LeftButton);
        };
        clickChip(2);
        QTRY_COMPARE(list->count(), 1);
        QCOMPARE(list->item(0)->text(), QStringLiteral("Мало заказов в сборке наличности"));
        QCOMPARE(section->text(), QStringLiteral("Чаты задач"));
        clickChip(3);
        QTRY_COMPARE(list->count(), 1);
        QCOMPARE(list->item(0)->text(), QStringLiteral("Проект Альфа"));
        QCOMPARE(section->text(), QStringLiteral("Проекты"));
        clickChip(4);
        QTRY_COMPARE(list->count(), 1);
        QCOMPARE(list->item(0)->text(), QStringLiteral("Новости компании"));
        QCOMPARE(section->text(), QStringLiteral("Каналы"));
        // The chats of the ordinary chats: the personal one and the group ones.
        clickChip(1);
        QTRY_COMPARE(list->count(), 3);
        QCOMPARE(section->text(), QStringLiteral("Чаты"));
        // A filter without a chat of that kind says so.
        clickChip(0);
        QTRY_COMPARE(list->count(), 6);

        // The click on a row marks the chat, and the button of the forward wakes up.
        const auto rowOf = [&list](const QString &title) {
            for (int row = 0; row < list->count(); ++row) {
                if (list->item(row)->text() == title)
                    return row;
            }
            return -1;
        };
        const auto supportRow = rowOf(QStringLiteral("Техническая поддержка"));
        QVERIFY(supportRow >= 0);
        QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
                          list->visualItemRect(list->item(supportRow)).center());
        QVERIFY(accept->isEnabled());
        QCOMPARE(list->item(supportRow)->data(bx::ui::ForwardRowMarkRole).toBool(), true);
        // The mark of a chat stays when the filter changes.
        clickChip(2);
        QTRY_COMPARE(list->count(), 1);
        clickChip(0);
        QTRY_COMPARE(list->count(), 6);
        const auto supportAgain = rowOf(QStringLiteral("Техническая поддержка"));
        QVERIFY(supportAgain >= 0);
        QCOMPARE(list->item(supportAgain)->data(bx::ui::ForwardRowMarkRole).toBool(), true);
        QVERIFY(accept->isEnabled());
        // The second chat is marked too.
        const auto taskRow = rowOf(QStringLiteral("Мало заказов в сборке наличности"));
        QVERIFY(taskRow >= 0);
        QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
                          list->visualItemRect(list->item(taskRow)).center());
        QCOMPARE(dialog->targets().size(), 2);

        // The message goes to every marked chat.
        QTest::mouseClick(accept, Qt::LeftButton);
        QTRY_COMPARE(backend->forwarded.count(), 2);
        QCOMPARE(backend->forwarded.at(0).value(0), QStringLiteral("chat91"));
        QCOMPARE(backend->forwarded.at(0).value(1), QStringLiteral("729"));
        QCOMPARE(backend->forwarded.at(0).value(2), QStringLiteral("chat92"));
        QCOMPARE(backend->forwarded.at(1).value(2), QStringLiteral("chat73"));
        // The window leaves the tree of the shell with the forwarded message.
        const QPointer<ui::ForwardDialog> closed(dialog);
        QTRY_VERIFY(closed.isNull());

        // The name filters the list, and the search works together with the filter.
        // The field takes the text of the search: the keyboard of the test cannot type Cyrillic.
        backend->forwarded.clear();
        dialog = openForward();
        QTRY_VERIFY(dialog && dialog->isVisible());
        search = findAccessible<QLineEdit>(dialog, QStringLiteral("Поиск чата для пересылки"));
        list = findAccessible<QListWidget>(dialog, QStringLiteral("Чаты для пересылки"));
        chips = dialog->findChild<ui::ChoiceChips *>();
        accept = findAccessible<QPushButton>(dialog, QStringLiteral("Переслать сообщение"));
        QVERIFY(search && list && chips && accept);
        search->setText(QStringLiteral("Новости"));
        emit search->textEdited(QStringLiteral("Новости"));
        QTRY_COMPARE(list->count(), 1);
        QCOMPARE(list->item(0)->text(), QStringLiteral("Новости компании"));
        QTRY_COMPARE(backend->searchedChats, QStringLiteral("Новости"));
        // The search and the filter work together: the channel of the search is in another filter.
        chips->setCurrentIndex(1);
        QTRY_COMPARE(list->count(), 0);
        auto *empty = findAccessible<QLabel>(dialog, QStringLiteral("Ничего не найдено"));
        QVERIFY(empty);
        QVERIFY(empty->isVisible());
        chips->setCurrentIndex(4);
        QTRY_COMPARE(list->count(), 1);
        // A number typed by hand is not a chat: the field only searches by the name, so Enter
        // forwards nothing.
        QTest::keyClick(search, Qt::Key_Escape);
        QTRY_VERIFY(!dialog->isVisible());
        QVERIFY(backend->forwarded.isEmpty());

        // The answer of the portal comes with the query of the request: the spaces at the edges of
        // the input do not hide the chats it found.
        backend->forwarded.clear();
        dialog = openForward();
        QTRY_VERIFY(dialog && dialog->isVisible());
        search = findAccessible<QLineEdit>(dialog, QStringLiteral("Поиск чата для пересылки"));
        list = findAccessible<QListWidget>(dialog, QStringLiteral("Чаты для пересылки"));
        QVERIFY(search && list);
        search->setFocus();
        QTest::keyClicks(search, QStringLiteral(" Support "));
        // The request to the portal goes without the spaces at the edges.
        QTRY_COMPARE(backend->searchedChats, QStringLiteral("Support"));
        Chat portal;
        portal.id = QStringLiteral("chat93");
        portal.title = QStringLiteral("Рабочая группа");
        portal.kind = QStringLiteral("chat");
        emit backend->chatsFound(QStringLiteral(" Support "), {portal});
        // The chat the portal found stays in the list: the portal already matched it by the name,
        // the title of the row does not have to contain the query.
        QTRY_COMPARE(list->count(), 1);
        QCOMPARE(list->item(0)->text(), QStringLiteral("Рабочая группа"));
        QTest::keyClick(search, Qt::Key_Escape);
        QTRY_VERIFY(!dialog->isVisible());

        // Escape forwards nothing.
        backend->forwarded.clear();
        dialog = openForward();
        QTRY_VERIFY(dialog && dialog->isVisible());
        search = findAccessible<QLineEdit>(dialog, QStringLiteral("Поиск чата для пересылки"));
        QVERIFY(search);
        search->setFocus();
        QTest::keyClick(search, Qt::Key_Escape);
        QTRY_VERIFY(!dialog->isVisible());
        QVERIFY(backend->forwarded.isEmpty());

        // The Space on a row of the list marks the chat of the row.
        backend->forwarded.clear();
        dialog = openForward();
        QTRY_VERIFY(dialog && dialog->isVisible());
        list = findAccessible<QListWidget>(dialog, QStringLiteral("Чаты для пересылки"));
        chips = dialog->findChild<ui::ChoiceChips *>();
        accept = findAccessible<QPushButton>(dialog, QStringLiteral("Переслать сообщение"));
        QVERIFY(list && chips && accept);
        list->setCurrentRow(0);
        const auto markedId = list->item(0)->data(bx::ui::ForwardRowIdRole).toString();
        QVERIFY(!markedId.isEmpty());
        list->setFocus();
        QTest::keyClick(list, Qt::Key_Space);
        QCOMPARE(dialog->targets().size(), 1);
        QCOMPARE(dialog->targets().first(), markedId);
        QVERIFY(accept->isEnabled());
        // The Space on the same row drops the mark again.
        QTest::keyClick(list, Qt::Key_Space);
        QCOMPARE(dialog->targets().size(), 0);
        QVERIFY(!accept->isEnabled());

        // The Enter on a chip is the button of the forward: the message goes to the marked chats.
        list->setCurrentRow(0);
        list->setFocus();
        QTest::keyClick(list, Qt::Key_Space);
        QCOMPARE(dialog->targets().size(), 1);
        chips->chip(0)->setFocus();
        QTest::keyClick(chips->chip(0), Qt::Key_Return);
        QTRY_COMPARE(backend->forwarded.count(), 1);
        QCOMPARE(backend->forwarded.at(0).value(2), markedId);
    }

    // A new message moves a chat up in the list of the chats: the rows on screen show the new
    // order and not the pixels of the old one.
    void chatListRedrawsRowsAfterTheResort()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->demoMode = false;
        Chat alfa;
        alfa.id = QStringLiteral("c-1");
        alfa.title = QStringLiteral("Альфа");
        alfa.lastMessage = QStringLiteral("Первое сообщение");
        Chat beta;
        beta.id = QStringLiteral("c-2");
        beta.title = QStringLiteral("Бета");
        beta.lastMessage = QStringLiteral("Второе сообщение");
        Chat gamma;
        gamma.id = QStringLiteral("c-3");
        gamma.title = QStringLiteral("Гамма");
        gamma.lastMessage = QStringLiteral("Третье сообщение");
        backend->chats = {alfa, beta, gamma};

        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        emit backend->connectionChanged(true);
        auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QTRY_VERIFY(rows && rows->count() == 3);
        QTRY_VERIFY(rows->viewport()->height() > 100);
        const auto before = rows->viewport()->grab();
        QVERIFY(!before.isNull());
        QVERIFY(!before.toImage().isNull());

        // A new message in the third chat: it becomes the most recent one and moves up.
        emit backend->recentChatsLoaded({gamma, alfa, beta});
        QTRY_COMPARE(rows->count(), 3);
        QCOMPARE(rows->item(0)->data(workspace::Id).toString(), QStringLiteral("c-3"));

        // The rows of the list hold the chats of the new order, and the delegate draws them.
        const QStringList expected{QStringLiteral("Гамма"), QStringLiteral("Альфа"), QStringLiteral("Бета")};
        for (int row = 0; row < rows->count(); ++row) {
            QCOMPARE(rows->item(row)->data(workspace::Title).toString(), expected.at(row));
            QCOMPARE(rows->item(row)->data(workspace::Detail).toString(),
                     expected.at(row) == QStringLiteral("Гамма") ? QStringLiteral("Третье сообщение")
                         : expected.at(row) == QStringLiteral("Альфа") ? QStringLiteral("Первое сообщение")
                                                                      : QStringLiteral("Второе сообщение"));
        }

        const auto after = rows->viewport()->grab();
        QVERIFY(!after.isNull());
        QVERIFY2(before.toImage() != after.toImage(),
                 "The list of the chats kept the pixels of the old order");
        // The picture of the first row is the picture of the chat that moved up.
        const auto avatar = [](const QPixmap &shot) {
            return shot.toImage().copy(11, 11, 36, 36);
        };
        QVERIFY2(avatar(before) != avatar(after),
                 "The row of the moved chat kept the picture of the chat that was there before");
    }

    // The filters of the kinds of the chats keep their labels whole even when the window of the
    // owner is narrow: the window of the forward grows past the narrow owner.
    void forwardPickerKeepsFilterLabelsWholeInNarrowOwner()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->demoMode = false;
        Chat chat;
        chat.id = QStringLiteral("chat91");
        chat.title = QStringLiteral("Команда разработки");
        chat.kind = QStringLiteral("chat");
        backend->chats = {chat};
        // The window of the owner is narrow: the filters of the kinds still show their labels.
        QWidget owner;
        owner.resize(300, 400);
        owner.show();
        ui::ForwardDialog dialog(backend.get(), backend->chats, {}, &owner);
        dialog.show();
        QTRY_VERIFY(dialog.isVisible());
        auto *chips = dialog.findChild<ui::ChoiceChips *>();
        QVERIFY(chips);
        QCOMPARE(chips->count(), 5);
        for (int index = 0; index < chips->count(); ++index) {
            auto *chip = chips->chip(index);
            QVERIFY2(chip->width() >= chip->sizeHint().width(),
                     qPrintable(QStringLiteral("chip %1: width %2, sizeHint %3")
                                    .arg(chip->text())
                                    .arg(chip->width())
                                    .arg(chip->sizeHint().width())));
        }
    }

    // The window comes back from the minimized state: the rows of the chat list are drawn again
    // with the data of the moment. The compositor can show the picture of the window from before
    // it was hidden, so the list must not wait for the mouse.
    void chatListIsDrawnAgainWhenTheWindowComesBack()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->demoMode = false;
        QVector<Chat> chats;
        const QStringList titles{QStringLiteral("Альфа"), QStringLiteral("Бета"), QStringLiteral("Вера")};
        for (int i = 0; i < titles.size(); ++i) {
            Chat chat;
            chat.id = QStringLiteral("c-%1").arg(i + 1);
            chat.title = titles.at(i);
            chat.lastMessage = QStringLiteral("Сообщение %1").arg(i + 1);
            chats.append(chat);
        }
        backend->chats = chats;
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        QApplication::setActiveWindow(&window);
        emit backend->connectionChanged(true);
        auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QTRY_VERIFY(rows && rows->count() == 3);
        QTRY_COMPARE(rows->item(0)->data(workspace::Title).toString(), QStringLiteral("Альфа"));

        auto *spy = new PaintSpy(rows, workspace::Row::Directory);
        rows->setItemDelegate(spy);
        QTest::qWait(100);

        // The window is minimized and a new message moves the last chat to the top of the list.
        window.showMinimized();
        QTest::qWait(200);
        Chat fresh = chats.last();
        fresh.unread = 2;
        QVector<Chat> moved{fresh};
        moved.append(chats.mid(0, chats.size() - 1));
        emit backend->recentChatsLoaded(moved);
        QTRY_COMPARE(rows->item(0)->data(workspace::Title).toString(), QStringLiteral("Вера"));
        QTest::qWait(300);
        const int painted = spy->paintCount;
        const int rounds = spy->topRowPaints;

        // The window comes back: the rows are drawn again with the new data, without the mouse.
        window.showNormal();
        window.activateWindow();
        QTRY_VERIFY(spy->paintCount > painted);
        QCOMPARE(spy->lastTitle.value(0), QStringLiteral("Вера"));
        // The rows are drawn twice: once when the window comes back and once more when the window
        // is on the screen, because the compositor could show the old picture of the window until
        // then. The expose belongs to the handle of the window.
        QTRY_VERIFY(spy->topRowPaints >= rounds + 2);
    }
};

QTEST_MAIN(UiChatTest)
#include "tst_ui_chat.moc"
