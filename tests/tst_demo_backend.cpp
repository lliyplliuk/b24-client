#include "core/demo_backend.h"

#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryFile>
#include <QTemporaryDir>
#include <algorithm>
#include <QTest>

namespace bx {
class DemoBackendTestAccess {
public:
    static void setRecentChats(DemoBackend &backend, const QVector<Chat> &chats)
    {
        backend.m_chats = chats;
    }
};
} // namespace bx

using namespace bx;

class TestDemoBackend : public QObject {
    Q_OBJECT
private slots:
    void chatsLoaded();
    void togglingDismissedChatsUpdatesDock();
    void mutedChatLeavesTheDockCount();
    void loadsPersonalChatFolders();
    void messagesLoaded();
    void showsViewersUnderTheLastMessage();
    void visibleReadsUpdateUnreadDialogs();
    void incomingMessagesUpdateUnreadDialogs();
    void showsAnIncomingPoll();
    void servesDemoMediaOffline();
    void projectsAndBoard();
    void timelineShowsSameTasksAsBoard();
    void taskAndTaskMessages();
    void notificationsLoaded();
    void demoIncomingCall();
    void demoNeverRingsByItself();
    void sendMessageReportsId();
    void sentMessageAppearsInTheChatAndItsPreview();
    void personalChatUsesEmployeeIdAndAcceptsFirstMessage();
    void createsOneWritableGroupWhilePending();
    void emptyMessageRejected();
    void editsTasksAndStagesInTheirProject();
    void createsTasksAndSubtasksWithSelectedRequisites();
    void searchesMessagesAndKeepsAttachments();
};

void TestDemoBackend::chatsLoaded() {
    DemoBackend backend;
    QSignalSpy spy(&backend, &Backend::recentChatsLoaded);
    backend.requestRecentChats();
    QTRY_VERIFY(spy.count() > 0);
    const auto chats = spy.first().at(0).value<QVector<Chat>>();
    QVERIFY(!chats.isEmpty());
    QCOMPARE(chats.first().title, QStringLiteral("Отдел продаж"));
    QCOMPARE(backend.unreadChatDialogCount().value_or(-1), 2);
}

void TestDemoBackend::togglingDismissedChatsUpdatesDock()
{
    DemoBackend backend;
    Chat chat;
    chat.id = QStringLiteral("103");
    chat.kind = QStringLiteral("im");
    chat.unread = 3;
    chat.dismissed = true;
    DemoBackendTestAccess::setRecentChats(backend, {chat});
    QSignalSpy counts(&backend, &Backend::unreadChatDialogCountChanged);
    QCOMPARE(backend.unreadChatDialogCount().value_or(-1), 0);
    backend.setShowDismissedChats(true);
    QCOMPARE(counts.size(), 1);
    QCOMPARE(counts.last().first().toLongLong(), 1);
    QCOMPARE(backend.unreadChatDialogCount().value_or(-1), 1);
    backend.setShowDismissedChats(false);
    QCOMPARE(counts.size(), 2);
    QCOMPARE(counts.last().first().toLongLong(), 0);
    QCOMPARE(backend.unreadChatDialogCount().value_or(-1), 0);
}

// A muted chat keeps its badge, but the dock does not count it.
void TestDemoBackend::mutedChatLeavesTheDockCount()
{
    DemoBackend backend;
    Chat chat;
    chat.id = QStringLiteral("103");
    chat.kind = QStringLiteral("im");
    chat.unread = 3;
    DemoBackendTestAccess::setRecentChats(backend, {chat});
    QSignalSpy mute(&backend, &Backend::chatMuteChanged);
    QCOMPARE(backend.unreadChatDialogCount().value_or(-1), 1);
    backend.setChatMuted(QStringLiteral("103"), true);
    QTRY_COMPARE(mute.size(), 1);
    QCOMPARE(mute.last().at(0).toString(), QStringLiteral("103"));
    QVERIFY(mute.last().at(1).toBool());
    QCOMPARE(backend.unreadChatDialogCount().value_or(-1), 0);
    backend.setChatMuted(QStringLiteral("103"), false);
    QTRY_COMPARE(mute.size(), 2);
    QVERIFY(!mute.last().at(1).toBool());
    QCOMPARE(backend.unreadChatDialogCount().value_or(-1), 1);
}

void TestDemoBackend::loadsPersonalChatFolders(){
    DemoBackend backend;
    QSignalSpy loaded(&backend, &Backend::chatFoldersLoaded);
    backend.requestChatFolders();
    QTRY_COMPARE(loaded.size(), 1);
    const auto folders = loaded.first().first().value<QVector<ChatFolder>>();
    QVERIFY(!folders.isEmpty());
    QVERIFY(!folders.first().id.isEmpty());
    QVERIFY(!folders.first().title.isEmpty());
    QVERIFY(folders.first().dialogIds.contains(QStringLiteral("c-1")));
}

void TestDemoBackend::messagesLoaded() {
    DemoBackend backend;
    QSignalSpy spy(&backend, &Backend::chatMessagesLoaded);
    backend.requestChatMessages(QStringLiteral("c-1"));
    QTRY_VERIFY(spy.count() > 0);
    const auto messages = spy.first().at(1).value<QVector<Message>>();
    QCOMPARE(messages.size(), 3);
    QVERIFY(!messages.first().id.isEmpty());
    QVERIFY(messages.at(1).outgoing);
}

// The demo shows the line under the last message of the feed: a group chat names the first
// viewer, a personal chat shows the count without a name.
void TestDemoBackend::showsViewersUnderTheLastMessage() {
    DemoBackend backend;
    QSignalSpy spy(&backend, &Backend::chatMessagesLoaded);
    backend.requestChatMessages(QStringLiteral("c-1"));
    QTRY_VERIFY(spy.count() > 0);
    const auto messages = spy.first().at(1).value<QVector<Message>>();
    QCOMPARE(messages.size(), 3);
    const auto &last = messages.last();
    QCOMPARE(last.viewers.count, 3);
    QVERIFY(last.viewers.named);
    QVERIFY(!last.viewers.firstName.isEmpty());
    // The list of the viewers of the demo: the people of the demo.
    std::optional<MessageViewers> viewers;
    backend.requestMessageViewers(QStringLiteral("c-1"), last.id, false,
                                  [&viewers](std::optional<MessageViewers> value) { viewers = std::move(value); });
    QVERIFY(viewers.has_value());
    QCOMPARE(viewers->people.size(), 3);
    QCOMPARE(viewers->count, 3);

    QSignalSpy personal(&backend, &Backend::chatMessagesLoaded);
    backend.requestChatMessages(QStringLiteral("2"));
    QTRY_VERIFY(personal.count() > 0);
    const auto one = personal.first().at(1).value<QVector<Message>>().last();
    QCOMPARE(one.viewers.count, 1);
    QVERIFY(!one.viewers.named);
}

void TestDemoBackend::visibleReadsUpdateUnreadDialogs()
{
    DemoBackend backend;
    QSignalSpy history(&backend, &Backend::chatMessagesLoaded);
    QSignalSpy counts(&backend, &Backend::unreadChatDialogCountChanged);
    QSignalSpy recent(&backend, &Backend::recentChatsLoaded);
    const auto dialog = QStringLiteral("c-1");
    backend.requestChatMessages(dialog);
    QTRY_COMPARE(history.size(), 1);
    const auto messages = history.first().at(1).value<QVector<Message>>();
    backend.readChatMessages(dialog, {messages.first().id});
    backend.readChatMessages(dialog, {messages.first().id, messages.at(1).id});
    QCOMPARE(backend.unreadChatDialogCount().value_or(-1), 2);
    QVERIFY(counts.isEmpty());
    backend.readChatMessages(dialog, {messages.last().id});
    QCOMPARE(counts.size(), 1);
    QCOMPARE(counts.last().first().toLongLong(), 1);
    QCOMPARE(backend.unreadChatDialogCount().value_or(-1), 1);
    QVERIFY(!recent.isEmpty());
    QCOMPARE(recent.last().first().value<QVector<Chat>>().first().unread, 0);
    // The history view submits only positive numeric receipt IDs.
    QVERIFY(messages.first().id.toLongLong() > 0);
    QVERIFY(messages.last().id.toLongLong() > 0);
}

void TestDemoBackend::incomingMessagesUpdateUnreadDialogs()
{
    DemoBackend backend;
    QSignalSpy counts(&backend, &Backend::unreadChatDialogCountChanged);
    QSignalSpy recent(&backend, &Backend::recentChatsLoaded);
    QSignalSpy taskChats(&backend, &Backend::taskChatsLoaded);
    QSignalSpy history(&backend, &Backend::chatMessagesLoaded);
    QSignalSpy taskHistory(&backend, &Backend::taskMessagesLoaded);
    const auto text = QStringLiteral("Новое сообщение");
    backend.simulateIncomingMessage(QStringLiteral("c-1"), text);
    QVERIFY(counts.isEmpty());
    QCOMPARE(recent.size(), 1);
    QCOMPARE(recent.last().first().value<QVector<Chat>>().first().unread, 3);

    const auto task = QStringLiteral("t-1");
    backend.simulateIncomingMessage(task, text);
    QVERIFY(counts.isEmpty());
    QCOMPARE(backend.unreadChatDialogCount().value_or(-1), 2);
    QCOMPARE(taskChats.size(), 1);
    QCOMPARE(taskHistory.size(), 1);
    QCOMPARE(history.last().first().toString(), task);
    const auto message = taskHistory.last().at(1).value<QVector<Message>>().last();
    QVERIFY(message.id.toLongLong() > 0);
    QVERIFY(message.unread);
    QVERIFY(!message.outgoing);
    QCOMPARE(message.text, text);
    backend.readTaskChatMessages(task, {message.id});
    backend.readChatMessages(task, {message.id});
    QVERIFY(counts.isEmpty());
    QCOMPARE(backend.unreadChatDialogCount().value_or(-1), 2);
    QCOMPARE(taskChats.size(), 2);
    const auto replies = taskHistory.size();
    backend.requestTaskMessages(task);
    QTRY_COMPARE(taskHistory.size(), replies + 1);
    QVERIFY(!taskHistory.last().at(1).value<QVector<Message>>().last().unread);
}

void TestDemoBackend::showsAnIncomingPoll()
{
    DemoBackend backend;
    QSignalSpy loaded(&backend, &Backend::chatMessagesLoaded);
    backend.requestChatMessages(QStringLiteral("c-2"));
    QTRY_COMPARE(loaded.size(), 1);
    const auto messages = loaded.first().at(1).value<QVector<Message>>();
    const auto entry = std::find_if(messages.cbegin(), messages.cend(), [](const Message &message) {
        return !message.outgoing && message.poll && !message.poll->question.isEmpty()
            && message.poll->options.size() > 1 && message.poll->anonymous.value_or(false);
    });
    QVERIFY(entry != messages.cend());
    const auto &poll = *entry->poll;
    QVERIFY(poll.canVote);
    QSignalSpy voted(&backend, &Backend::messagePollUpdated);
    backend.voteInMessage(entry->id, poll.questionId, poll.options.first().id);
    QTRY_COMPARE(voted.size(), 1);
    const auto result = voted.first().at(1).value<MessagePoll>();
    QVERIFY(!result.canVote);
    QVERIFY(result.voted);
    QCOMPARE(result.options.first().votes, poll.options.first().votes + 1);
    backend.requestChatMessages(QStringLiteral("c-2"));
    QTRY_COMPARE(loaded.size(), 2);
    const auto refreshed = loaded.last().at(1).value<QVector<Message>>();
    const auto saved = std::find_if(refreshed.cbegin(), refreshed.cend(), [&](const Message &message) {
        return message.id == entry->id;
    });
    QVERIFY(saved != refreshed.cend() && saved->poll);
    QVERIFY(!saved->poll->canVote);
}

void TestDemoBackend::servesDemoMediaOffline()
{
    DemoBackend backend;
    QSignalSpy loaded(&backend, &Backend::chatMessagesLoaded);
    backend.requestChatMessages(QStringLiteral("c-2"));
    QTRY_COMPARE(loaded.size(), 1);
    const auto messages = loaded.first().at(1).value<QVector<Message>>();
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSignalSpy previews(&backend, &Backend::messageImageLoaded);
    QSignalSpy audio(&backend, &Backend::messageFileDownloaded);
    QSignalSpy video(&backend, &Backend::messageVideoDownloaded);
    for (const auto &message : messages) {
        for (const auto &file : message.files) {
            if (file.isSticker)
                backend.requestMessageImage(file.previewUrl);
            if (file.isVoice)
                backend.downloadMessageFile(file.downloadUrl, directory.filePath(file.name));
            if (file.isVideo)
                backend.downloadMessageVideo(file.downloadUrl, directory.filePath(file.name));
        }
    }
    QCOMPARE(previews.size(), 1);
    QVERIFY(previews.first().at(1).toByteArray().startsWith("\x89PNG"));
    QCOMPARE(audio.size(), 1);
    QCOMPARE(video.size(), 1);
    for (const auto *received : {&audio, &video})
        QVERIFY(QFileInfo(received->first().at(1).toString()).size() > 0);
}

void TestDemoBackend::projectsAndBoard() {
    DemoBackend backend;
    QSignalSpy projectsSpy(&backend, &Backend::projectsLoaded);
    QSignalSpy boardSpy(&backend, &Backend::boardLoaded);
    backend.requestProjects();
    backend.requestProjectBoard(QStringLiteral("p-1"));
    QTRY_VERIFY(projectsSpy.count() > 0);
    QTRY_VERIFY(boardSpy.count() > 0);
    const auto projects = projectsSpy.first().at(0).value<QVector<Project>>();
    QCOMPARE(projects.size(), 2);
    const auto stages = boardSpy.first().at(1).value<QVector<Stage>>();
    QCOMPARE(stages.size(), 3);
    QVERIFY(!stages.first().tasks.isEmpty());
}

void TestDemoBackend::timelineShowsSameTasksAsBoard()
{
    DemoBackend backend;
    QSignalSpy board(&backend, &Backend::boardLoaded);
    QSignalSpy timeline(&backend, &Backend::projectTimelineLoaded);
    const auto project = QStringLiteral("p-1");
    backend.requestProjectBoard(project);
    backend.requestProjectTimeline(project);
    QTRY_COMPARE(board.size(), 1);
    QTRY_COMPARE(timeline.size(), 1);
    QCOMPARE(timeline.first().first().toString(), project);
    QCOMPARE(timeline.first().at(2).toBool(), false);
    QStringList expected;
    for (const auto &stage : board.first().at(1).value<QVector<Stage>>())
        for (const auto &task : stage.tasks)
            expected.append(task.id);
    QVERIFY(!expected.isEmpty());
    QStringList actual;
    for (const auto &task : timeline.first().at(1).value<QVector<Task>>())
        actual.append(task.id);
    QCOMPARE(actual, expected);
}

void TestDemoBackend::taskAndTaskMessages() {
    DemoBackend backend;
    QSignalSpy taskSpy(&backend, &Backend::taskLoaded);
    QSignalSpy msgSpy(&backend, &Backend::taskMessagesLoaded);
    backend.requestTask(QStringLiteral("t-2"));
    backend.requestTaskMessages(QStringLiteral("t-2"));
    QTRY_VERIFY(taskSpy.count() > 0);
    QTRY_VERIFY(msgSpy.count() > 0);
    const Task task = taskSpy.first().at(0).value<Task>();
    QCOMPARE(task.id, QStringLiteral("t-2"));
    QCOMPARE(task.stageName, QStringLiteral("В работе"));
    QCOMPARE(msgSpy.first().at(1).value<QVector<Message>>().size(), 2);
}

void TestDemoBackend::demoNeverRingsByItself()
{
    DemoBackend backend;
    QSignalSpy invite(&backend, &Backend::incomingCall);
    QSignalSpy connection(&backend, &Backend::connectionChanged);
    backend.start();
    QTRY_VERIFY(!connection.isEmpty());
    QTest::qWait(0);
    QVERIFY(invite.isEmpty());
}

void TestDemoBackend::demoIncomingCall()
{
    DemoBackend backend;
    QSignalSpy invite(&backend, &Backend::incomingCall);
    QSignalSpy ended(&backend, &Backend::incomingCallEnded);
    backend.simulateIncomingCall();
    QCOMPARE(invite.size(), 1);
    QVERIFY(!invite.first().at(1).toBool());
    const auto call = invite.first().first().value<IncomingCall>();
    QVERIFY(!call.callerName.isEmpty());
    QVERIFY(!call.id.isEmpty());
    backend.dismissIncomingCall(call.id);
    QCOMPARE(ended.size(), 1);
    QCOMPARE(ended.first().first().toString(), call.id);
    backend.simulateIncomingCall();
    backend.stop();
    QCOMPARE(ended.size(), 2);
}

void TestDemoBackend::notificationsLoaded() {
    DemoBackend backend;
    QSignalSpy spy(&backend, &Backend::notificationsLoaded);
    backend.requestNotifications();
    QTRY_VERIFY(spy.count() > 0);
    const auto notifications = spy.first().at(0).value<QVector<Notification>>();
    QCOMPARE(notifications.size(), 2);
    QVERIFY(!notifications.first().read);
}

void TestDemoBackend::sendMessageReportsId() {
    DemoBackend backend;
    QSignalSpy spy(&backend, &Backend::messageSent);
    backend.sendChatMessage(QStringLiteral("c-1"), QStringLiteral("Здравствуйте"));
    QTRY_VERIFY(spy.count() > 0);
    QCOMPARE(spy.first().first().toString(), QStringLiteral("chat:c-1"));
    QVERIFY(!spy.first().at(1).toString().isEmpty());
}

void TestDemoBackend::sentMessageAppearsInTheChatAndItsPreview()
{
    DemoBackend backend;
    QSignalSpy chats(&backend, &Backend::chatMessagesLoaded);
    QSignalSpy tasks(&backend, &Backend::taskMessagesLoaded);
    QSignalSpy previews(&backend, &Backend::recentChatsLoaded);
    QSignalSpy taskPreviews(&backend, &Backend::taskChatsLoaded);
    const auto latest = QStringLiteral("Новое сообщение");
    backend.sendChatMessage(QStringLiteral("c-1"), latest);
    backend.sendTaskMessage(QStringLiteral("t-1"), latest);
    QTRY_COMPARE(chats.size(), 2);
    QTRY_COMPARE(tasks.size(), 1);
    QTRY_COMPARE(previews.size(), 1);
    QTRY_COMPARE(taskPreviews.size(), 1);
    QCOMPARE(chats.first().at(1).value<QVector<Message>>().constLast().text, latest);
    QCOMPARE(chats.last().at(1).value<QVector<Message>>().constLast().text, latest);
    QCOMPARE(tasks.first().at(1).value<QVector<Message>>().constLast().text, latest);
    QCOMPARE(previews.first().first().value<QVector<Chat>>().first().lastMessage, latest);
    QCOMPARE(taskPreviews.first().first().value<QVector<Chat>>().first().lastMessage, latest);
}

void TestDemoBackend::personalChatUsesEmployeeIdAndAcceptsFirstMessage()
{
    DemoBackend backend;
    QSignalSpy histories(&backend, &Backend::chatMessagesLoaded);
    QSignalSpy recent(&backend, &Backend::recentChatsLoaded);
    backend.requestChatMessages(QStringLiteral("2"));
    backend.requestChatMessages(QStringLiteral("3"));
    QTRY_COMPARE(histories.size(), 2);
    QVERIFY(!histories.at(0).at(1).value<QVector<Message>>().isEmpty());
    QVERIFY(histories.at(1).at(1).value<QVector<Message>>().isEmpty());

    const auto text = QStringLiteral("Первое сообщение");
    backend.sendChatMessage(QStringLiteral("3"), text);
    QTRY_COMPARE(recent.size(), 1);
    const auto chats = recent.last().first().value<QVector<Chat>>();
    QCOMPARE(chats.last().id, QStringLiteral("3"));
    QCOMPARE(chats.last().title, QStringLiteral("Тимлид"));
    QCOMPARE(chats.last().lastMessage, text);
    QCOMPARE(histories.last().at(1).value<QVector<Message>>().first().text, text);
}

void TestDemoBackend::createsOneWritableGroupWhilePending()
{
    DemoBackend backend;
    QSignalSpy groups(&backend, &Backend::groupChatCreated);
    QSignalSpy recent(&backend, &Backend::recentChatsLoaded);
    QSignalSpy histories(&backend, &Backend::chatMessagesLoaded);
    const QStringList members{QStringLiteral("2"), QStringLiteral("3")};
    backend.createGroupChat({}, members);
    backend.createGroupChat({}, members);
    backend.requestRecentChats();
    QTRY_VERIFY(!recent.isEmpty());
    QCOMPARE(groups.size(), 1);
    const auto id = groups.first().first().toString();
    const auto chats = recent.last().first().value<QVector<Chat>>();
    QCOMPARE(chats.last().id, id);
    QVERIFY(!chats.last().title.isEmpty());

    backend.sendChatMessage(id, QStringLiteral("Добрый день"));
    QTRY_COMPARE(histories.size(), 1);
    QCOMPARE(histories.first().at(1).value<QVector<Message>>().size(), 1);
    backend.createGroupChat(QStringLiteral("Обсуждение"), members);
    QTRY_COMPARE(groups.size(), 2);
    QVERIFY(groups.last().first().toString() != id);
    backend.requestRecentChats();
    QTRY_COMPARE(recent.last().first().value<QVector<Chat>>().last().title, QStringLiteral("Обсуждение"));
}

void TestDemoBackend::emptyMessageRejected() {
    DemoBackend backend;
    QSignalSpy spy(&backend, &Backend::failed);
    backend.sendTaskMessage(QStringLiteral("t-2"), QStringLiteral("   "));
    QTRY_VERIFY(spy.count() > 0);
    QCOMPARE(spy.first().at(0).toString(), QStringLiteral("send:task:t-2"));
}

void TestDemoBackend::editsTasksAndStagesInTheirProject()
{
    DemoBackend backend;
    QSignalSpy projectCreated(&backend, &Backend::projectCreated);
    QSignalSpy taskCreated(&backend, &Backend::taskCreated);
    QSignalSpy taskUpdated(&backend, &Backend::taskUpdated);
    QSignalSpy boardUpdated(&backend, &Backend::boardUpdated);
    QSignalSpy boardLoaded(&backend, &Backend::boardLoaded);
    QSignalSpy failed(&backend, &Backend::failed);
    backend.createProject(QStringLiteral("Проверка"));
    QTRY_COMPARE(projectCreated.count(), 1);
    const auto project = projectCreated.first().first().toString();
    backend.saveStage(project, {}, QStringLiteral("Первая"), QStringLiteral("0"), QStringLiteral("#00ADF2"));
    QTRY_COMPARE(boardUpdated.count(), 1);
    backend.requestProjectBoard(project);
    QTRY_COMPARE(boardLoaded.count(), 1);
    const auto initial = boardLoaded.first().at(1).value<QVector<Stage>>().first();
    const auto firstStage = initial.id;
    QCOMPARE(initial.color, QStringLiteral("00adf2"));
    backend.saveStage(project, firstStage, {}, {}, QStringLiteral("47d1e2"));
    QTRY_COMPARE(boardUpdated.count(), 2);
    backend.saveStage(project, firstStage, QStringLiteral("Первая стадия"), {});
    QTRY_COMPARE(boardUpdated.count(), 3);

    TaskEdit draft;
    draft.title = QStringLiteral("Проверить доску");
    draft.description = QStringLiteral("Проверка");
    backend.createTask(project, draft);
    QTRY_COMPARE(taskCreated.count(), 1);
    const auto task = taskCreated.first().at(1).toString();
    TaskEdit edit;
    edit.description = QString();
    edit.highPriority = true;
    backend.updateTask(task, edit);
    QTRY_COMPARE(taskUpdated.count(), 1);
    backend.requestProjectBoard(project);
    QTRY_COMPARE(boardLoaded.count(), 2);
    const auto stages = boardLoaded.last().at(1).value<QVector<Stage>>();
    QCOMPARE(stages.first().id, firstStage);
    QCOMPARE(stages.first().color, QStringLiteral("47d1e2"));
    QCOMPARE(stages.first().name, QStringLiteral("Первая стадия"));
    QCOMPARE(stages.first().tasks.first().name, *draft.title);
    QVERIFY(stages.first().tasks.first().description.isEmpty());
    QCOMPARE(stages.first().tasks.first().priority, QStringLiteral("Высокий"));
    backend.deleteStage(project, firstStage);
    QTRY_COMPARE(failed.count(), 1);
    QCOMPARE(failed.first().first().toString(), QStringLiteral("board-edit:") + project);
}

void TestDemoBackend::createsTasksAndSubtasksWithSelectedRequisites()
{
    DemoBackend backend;
    QSignalSpy created(&backend, &Backend::taskCreated);
    QSignalSpy child(&backend, &Backend::subtaskCreated);
    QSignalSpy children(&backend, &Backend::subtasksLoaded);
    QSignalSpy loaded(&backend, &Backend::taskLoaded);
    const auto project = QStringLiteral("p-2");

    TaskEdit draft;
    draft.title = QStringLiteral("Заполненная задача");
    draft.creatorId = QStringLiteral("3");
    draft.assigneeId = QStringLiteral("2");
    draft.observerIds = QStringList{QStringLiteral("1")};
    draft.stageId = QStringLiteral("s-2");
    backend.createTask(project, draft);
    QTRY_COMPARE(created.count(), 1);
    const auto parentId = created.first().at(1).toString();
    backend.requestTask(parentId);
    QTRY_COMPARE(loaded.count(), 1);
    const auto task = loaded.first().first().value<Task>();
    QCOMPARE(task.projectId, project);
    QCOMPARE(task.stageId, *draft.stageId);
    QCOMPARE(task.creatorId, *draft.creatorId);
    QCOMPARE(task.createdBy, QStringLiteral("Тимлид"));
    QCOMPARE(task.assigneeId, *draft.assigneeId);
    QCOMPARE(task.assignee, QStringLiteral("Ирина Соколова"));
    QCOMPARE(task.observers, QStringList{QStringLiteral("Алексей Морозов")});
    QCOMPARE(task.observerPeople.first().id, draft.observerIds->first());

    draft.title = QStringLiteral("Заполненная подзадача");
    draft.stageId = QStringLiteral("s-3");
    backend.createSubtask(parentId, project, draft);
    QTRY_COMPARE(child.count(), 1);
    QCOMPARE(child.first().at(0).toString(), parentId);
    QCOMPARE(child.first().at(1).toString(), project);
    backend.requestSubtasks(parentId);
    QTRY_COMPARE(children.count(), 1);
    const auto subtasks = children.first().at(1).value<QVector<Task>>();
    QCOMPARE(subtasks.size(), 1);
    QCOMPARE(subtasks.first().id, child.first().at(2).toString());
    QCOMPARE(subtasks.first().projectId, project);
    QCOMPARE(subtasks.first().stageId, *draft.stageId);
    QCOMPARE(subtasks.first().creatorId, *draft.creatorId);
    QCOMPARE(subtasks.first().assigneeId, *draft.assigneeId);
    QCOMPARE(subtasks.first().observers, task.observers);

    draft.stageId.reset();
    backend.createSubtask(parentId, {}, draft);
    QTRY_COMPARE(child.count(), 2);
    QVERIFY(child.last().at(1).toString().isEmpty());
    backend.requestTask(child.last().at(2).toString());
    QTRY_COMPARE(loaded.count(), 2);
    const auto detached = loaded.last().first().value<Task>();
    QVERIFY(detached.projectId.isEmpty());
    QVERIFY(detached.stageId.isEmpty());
}

void TestDemoBackend::searchesMessagesAndKeepsAttachments()
{
    DemoBackend backend;
    const QString scope = QStringLiteral("t-2");
    QTemporaryFile attachment;
    QVERIFY(attachment.open());
    QSignalSpy uploaded(&backend, &Backend::fileUploaded);
    QSignalSpy search(&backend, &Backend::messagesFound);
    QSignalSpy loaded(&backend, &Backend::taskLoaded);
    backend.attachTaskFile(scope, attachment.fileName());
    backend.uploadChatFile(scope, attachment.fileName(), true);
    QTRY_COMPARE(uploaded.count(), 2);
    QCOMPARE(uploaded.first().at(1).toString(), QStringLiteral("task"));
    QCOMPARE(uploaded.last().at(1).toString(), QStringLiteral("task-chat"));
    backend.requestTask(scope);
    backend.searchMessages(scope, QFileInfo(attachment.fileName()).fileName(), true);
    QTRY_COMPARE(loaded.count(), 1);
    QTRY_COMPARE(search.count(), 1);
    const auto files = loaded.first().first().value<Task>().attachments;
    QCOMPARE(files, QStringList{QFileInfo(attachment.fileName()).fileName()});
    const auto messages = search.first().at(3).value<QVector<Message>>();
    QCOMPARE(messages.size(), 1);
    QCOMPARE(messages.first().attachments, files);
}

QTEST_GUILESS_MAIN(TestDemoBackend)
#include "tst_demo_backend.moc"
