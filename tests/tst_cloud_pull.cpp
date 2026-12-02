#include "cloud_fixture.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>

using namespace bx;
using namespace cloud_test;

class TestCloudPull : public CloudTestCase {
    Q_OBJECT

private slots:
    void minimizedWorkspaceStillRefreshesChatListOnIncomingMessage();
    void minimizedWorkspaceReloadsChatListChangedDuringLoad();
    void handlesIncomingCallLifecycle();
    void disconnectSilencesCallAndResumeProcessesFinish();
    void lostFinishEndsCallAfterSafetyLimit();
    void onlyListedCommandsAreCallEvents();
    void ownAnswerStopsRingingWithoutMissedCallOthersDoNot();
    void unknownOwnIdStillShowsInvite();
    void refreshesOnlyActiveViewsAndKeepsInflightInvalidations();
    void receivesInBackgroundAndResumesAfterDisconnect();
    void catchesUpWhenAnActiveChatStopsReceivingPush();
    void refreshesVisibleInactiveHistory_data();
    void refreshesVisibleInactiveHistory();
    void refreshesTheViewersOfTheLastMessageOnOpponentRead();
    void keepsTheHistoryWhenTheReadIsNotTheLastMessage();
    void dispatchesPullByModuleAndDeduplicatesAcrossModules();
    void routesANewModuleAndKeepsWatchesWithTheAccount();
};

void TestCloudPull::handlesIncomingCallLifecycle()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    auto *pull = backend.findChild<PullChannel *>();
    QVERIFY(pull);
    QSignalSpy invites(pull, &PullChannel::callInvite);
    QSignalSpy ends(pull, &PullChannel::callEnd);
    QSignalSpy connected(&backend, &Backend::connectionChanged);
    backend.start();
    QTRY_COMPARE(connected.size(), 1);

    const QJsonObject payload{
        {"callId", 81}, {"call", QJsonObject{{"ID", 81}, {"CHAT_ID", 91}}},
        {"senderId", 22}, {"userData", QJsonObject{{"22", QJsonObject{{"name", "Ирина"}, {"avatar", "/upload/avatar.png"}}}}},
        {"video", true}
    };
    fixture.pushIm("wrong-module", "Call::incoming", payload, 0, "tasks");
    fixture.pushIm("invite", "Call::incoming", payload);
    fixture.pushIm("invite", "Call::incoming", payload);
    fixture.pushIm("other-user-left", "Call::hangup", {{"callId", 81}, {"senderId", 33}});
    fixture.pushIm("cancel", "Call::hangup", {{"callId", 81}, {"senderId", 22}});
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(invites.size(), 1);
    const auto call = invites.front().front().value<IncomingCall>();
    QCOMPARE(call.id, QStringLiteral("81"));
    QCOMPARE(call.dialogId, QStringLiteral("chat91"));
    QCOMPARE(call.callerId, QStringLiteral("22"));
    QCOMPARE(call.callerName, QStringLiteral("Ирина"));
    QCOMPARE(call.avatarUrl.path(), QStringLiteral("/upload/avatar.png"));
    QVERIFY(call.video);
    QCOMPARE(ends.size(), 1);
    QCOMPARE(ends.front().front().toString(), call.id);
    QVERIFY(ends.front().at(1).toBool());

    fixture.pushIm("another-invite", "callInvite", {{"callId", 82}, {"senderId", 22}}, 0, "call");
    fixture.pushIm("finish", "Call::finish", {{"call", QJsonObject{{"ID", 82}}}}, 0, "call");
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(invites.size(), 2);
    QVERIFY(!invites.back().front().value<IncomingCall>().video);
    QCOMPARE(ends.size(), 2);
    QCOMPARE(ends.back().front().toString(), QStringLiteral("82"));
    QVERIFY(ends.back().at(1).toBool());

    // Identity comes from the ordinary recent-chat response, as in a running client.
    QSignalSpy recent(&backend, &Backend::recentChatsLoaded);
    backend.requestRecentChats();
    QTRY_VERIFY(!recent.isEmpty());
    fixture.pushIm("outgoing", "Call::incoming", {{"callId", 83}, {"senderId", 11}});
    fixture.pushIm("third-invite", "Call::incoming", {{"callId", 84}, {"senderId", 22},
        {"call", QJsonObject{{"CHAT_ID", 202}, {"ASSOCIATED_ENTITY", QJsonObject{{"id", "11"}}}}},
        {"callUrl", "https://unrelated.invalid/call"}});
    fixture.pushIm("answered-elsewhere", "Call::answer", {{"callId", 84}, {"senderId", 11}});
    fixture.pushIm("finished-later", "Call::finish", {{"callId", 84}});
    fixture.pushIm("fourth-invite", "callInvite", {{"callId", 85}, {"senderId", 22}}, 0, "call");
    fixture.pushIm("timeout", "callTimeout", {{"callId", 85}}, 0, "call");
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(invites.size(), 4);
    const auto personal = invites.at(2).front().value<IncomingCall>();
    QCOMPARE(personal.dialogId, QStringLiteral("22"));
    QVERIFY(personal.callUrl.isEmpty());
    QCOMPARE(ends.size(), 4);
    QCOMPARE(ends.at(2).front().toString(), QStringLiteral("84"));
    QVERIFY(!ends.at(2).at(1).toBool());
    QCOMPARE(ends.back().front().toString(), QStringLiteral("85"));
    QVERIFY(ends.back().at(1).toBool());
}

void TestCloudPull::lostFinishEndsCallAfterSafetyLimit()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    QSignalSpy invite(&backend, &Backend::incomingCall);
    QSignalSpy hidden(&backend, &Backend::incomingCallEnded);
    QSignalSpy notices(&backend, &Backend::notificationsLoaded);
    QSignalSpy connected(&backend, &Backend::connectionChanged);
    backend.start();
    QTRY_COMPARE(connected.size(), 1);
    fixture.pushIm("lost-finish", "Call::incoming", {{"callId", 90}, {"senderId", 22}});
    QTRY_COMPARE(invite.size(), 1);
    auto *timer = backend.findChild<QTimer *>(QStringLiteral("call-safety-timer"));
    QVERIFY(timer);
    QVERIFY(timer->isActive());
    QCOMPARE(timer->interval(), 60000);
    QVERIFY(hidden.isEmpty());
    QVERIFY(QMetaObject::invokeMethod(timer, "timeout"));
    QCOMPARE(hidden.size(), 1);
    QCOMPARE(hidden.front().front().toString(), QStringLiteral("90"));
    QCOMPARE(notices.size(), 1);
    const auto rows = notices.front().front().value<QVector<Notification>>();
    QCOMPARE(rows.size(), 1);
    QCOMPARE(rows.front().title, QStringLiteral("Пропущенный звонок"));
    // A real finish that arrives later adds neither a second row nor a second hide.
    fixture.pushIm("late-finish", "Call::finish", {{"callId", 90}});
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(hidden.size(), 1);
    QCOMPARE(notices.size(), 1);
}

void TestCloudPull::onlyListedCommandsAreCallEvents()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    auto *pull = backend.findChild<PullChannel *>();
    QVERIFY(pull);
    QSignalSpy invites(pull, &PullChannel::callInvite);
    QSignalSpy ends(pull, &PullChannel::callEnd);
    QStringList commands;
    CloudTestAccess::pullRouter(backend).subscribe(QLatin1String("im"), [&](const PullEvent &event) {
        commands.append(event.command);
    });
    QSignalSpy connected(&backend, &Backend::connectionChanged);
    backend.start();
    QTRY_COMPARE(connected.size(), 1);
    fixture.pushIm("invite", "Call::incoming", {{"callId", 60}, {"senderId", 22}});
    fixture.pushIm("unlisted", "callRinging", {{"callId", 60}, {"senderId", 22}});
    fixture.pushIm("unlisted-namespaced", "Call::ping", {{"callId", 60}, {"senderId", 22}});
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(invites.size(), 1);
    QCOMPARE(ends.size(), 0);
    QCOMPARE(commands, (QStringList{QStringLiteral("callRinging"), QStringLiteral("Call::ping")}));
}

void TestCloudPull::ownAnswerStopsRingingWithoutMissedCallOthersDoNot()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    auto *pull = backend.findChild<PullChannel *>();
    QVERIFY(pull);
    QSignalSpy ends(pull, &PullChannel::callEnd);
    QSignalSpy connected(&backend, &Backend::connectionChanged);
    backend.start();
    QTRY_COMPARE(connected.size(), 1);
    // Own id comes from the ordinary recent-chat response.
    QSignalSpy recent(&backend, &Backend::recentChatsLoaded);
    backend.requestRecentChats();
    QTRY_VERIFY(!recent.isEmpty());
    fixture.pushIm("invite", "Call::incoming", {{"callId", 61}, {"senderId", 22}});
    fixture.pushIm("other-answer", "Call::answer", {{"callId", 61}, {"senderId", 33}});
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(ends.size(), 0);
    fixture.pushIm("finish", "Call::finish", {{"callId", 61}});
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(ends.size(), 1);
    QVERIFY(ends.first().at(1).toBool());

    fixture.pushIm("invite2", "Call::incoming", {{"callId", 62}, {"senderId", 22}});
    fixture.pushIm("own-answer", "Call::answer", {{"callId", 62}, {"senderId", 11}});
    fixture.pushIm("finish2", "Call::finish", {{"callId", 62}});
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(ends.size(), 2);
    QCOMPARE(ends.last().first().toString(), QStringLiteral("62"));
    QVERIFY(!ends.last().at(1).toBool());
}

void TestCloudPull::unknownOwnIdStillShowsInvite()
{
    // Before the profile or recent chats reveal the own id a sender cannot be compared, so the call is shown.
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    auto *pull = backend.findChild<PullChannel *>();
    QVERIFY(pull);
    QSignalSpy invites(pull, &PullChannel::callInvite);
    QSignalSpy connected(&backend, &Backend::connectionChanged);
    backend.start();
    QTRY_COMPARE(connected.size(), 1);
    fixture.pushIm("invite", "Call::incoming", {{"callId", 63}, {"senderId", 11}});
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(invites.size(), 1);
}

void TestCloudPull::disconnectSilencesCallAndResumeProcessesFinish()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    auto *pull = backend.findChild<PullChannel *>();
    QVERIFY(pull);
    QSignalSpy invite(&backend, &Backend::incomingCall);
    QSignalSpy hidden(&backend, &Backend::incomingCallEnded);
    QSignalSpy terminal(pull, &PullChannel::callEnd);
    QSignalSpy connected(&backend, &Backend::connectionChanged);
    backend.start();
    QTRY_COMPARE(connected.size(), 1);
    fixture.pushIm("before-disconnect", "Call::incoming", {{"callId", 70}, {"senderId", 22}});
    QTRY_COMPARE(invite.size(), 1);
    fixture.closePull();
    QTRY_COMPARE_WITH_TIMEOUT(connected.size(), 3, 5000);
    QCOMPARE(hidden.size(), 1);
    QCOMPARE(hidden.front().front().toString(), QStringLiteral("70"));
    QVERIFY(terminal.isEmpty());
    fixture.pushIm("resumed-finish", "Call::finish", {{"callId", 70}});
    QTRY_COMPARE(terminal.size(), 1);
    QVERIFY(terminal.front().at(1).toBool());
    QCOMPARE(hidden.size(), 1);
}

void TestCloudPull::refreshesOnlyActiveViewsAndKeepsInflightInvalidations()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.holdNextChatResponse = true;
    CloudBackend backend(fixture.session(), true);
    QSignalSpy history(&backend, &Backend::chatMessagesLoaded);
    QSignalSpy recent(&backend, &Backend::recentChatsLoaded);
    QSignalSpy online(&backend, &Backend::connectionChanged);
    backend.start();
    QTRY_COMPARE(online.size(), 1);

    const auto chatLoad = QStringLiteral("im.v2.Chat.load");
    backend.requestChatMessages(QStringLiteral("chat91"));
    QTRY_COMPARE(fixture.requestsFor(chatLoad).size(), 1);

    fixture.pushMessage(QStringLiteral("unrelated"), QStringLiteral("901"), 92);
    QTRY_COMPARE(recent.size(), 1);
    QCOMPARE(history.size(), 0);
    QCOMPARE(fixture.requestsFor(chatLoad).size(), 1);

    fixture.pushMessage(QStringLiteral("related"), QStringLiteral("902"));
    QTRY_COMPARE(recent.size(), 2);
    QCOMPARE(fixture.requestsFor(chatLoad).size(), 1);
    fixture.releaseHeldChatResponse();
    QTRY_COMPARE(history.size(), 2);
    QCOMPARE(fixture.requestsFor(chatLoad).size(), 2);

    backend.setVisibleAreas({area::notifications});
    fixture.pushMessage(QStringLiteral("inactive"), QStringLiteral("903"));
    QVERIFY(fixture.waitForPullDelivery());
    CloudTestAccess::refreshNow(backend);
    QVERIFY(!CloudTestAccess::http(backend).contains(operationKey(OperationKind::Chat, QStringLiteral("chat91"))));
    QCOMPARE(fixture.requestsFor(chatLoad).size(), 2);
    const auto recentBeforeSwitch = recent.size();

    backend.setVisibleAreas({area::chats});
    QTRY_COMPARE(fixture.requestsFor(chatLoad).size(), 3);
    QTRY_COMPARE(recent.size(), recentBeforeSwitch + 1);
}

void TestCloudPull::receivesInBackgroundAndResumesAfterDisconnect()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    QSignalSpy connected(&backend, &Backend::connectionChanged);
    QSignalSpy notices(&backend, &CloudBackend::notificationReceived);
    QSignalSpy errors(&backend, &Backend::failed);
    backend.setForeground(false);
    backend.start();
    QTRY_COMPARE(connected.size(), 1);
    QVERIFY(connected.first().first().toBool());

    const auto configurations = fixture.requestsFor(pushPath);
    QCOMPARE(configurations.size(), 1);
    QCOMPARE(configurations.first().field(QStringLiteral("CACHE")), QStringLiteral("N"));
    QCOMPARE(configurations.first().field(QStringLiteral("sessid")).toLatin1(), fixtureCsrf);
    QCOMPARE(fixture.socketRequests.size(), 1);
    const auto &handshake = fixture.socketRequests.first();
    const QUrlQuery first(handshake.url());
    QCOMPARE(first.queryItemValue(QStringLiteral("CHANNEL_ID")), QStringLiteral("synthetic-private/synthetic-shared"));
    QCOMPARE(first.queryItemValue(QStringLiteral("format")), QStringLiteral("json"));
    QVERIFY(!first.hasQueryItem(QStringLiteral("sessid")));
    QVERIFY(!handshake.hasRawHeader("Cookie"));
    QVERIFY(!handshake.hasRawHeader("X-Bitrix-Csrf-Token"));

    fixture.pushIm(QStringLiteral("old-chat-setting"), QStringLiteral("chatMuteNotify"), {{"dialogId", "chat92"}, {"muted", false}});
    fixture.pushMessage(QStringLiteral("first-event"), QStringLiteral("901"));
    QTRY_COMPARE(notices.size(), 1);
    const auto received = notices.first().first().value<Notification>();
    QCOMPARE(received.id, QStringLiteral("message:901"));
    QCOMPARE(received.text, QStringLiteral("Новое тестовое сообщение"));

    fixture.closePull();
    QTRY_COMPARE_WITH_TIMEOUT(connected.size(), 3, 5000);
    QVERIFY(!connected.at(1).first().toBool());
    QVERIFY(connected.at(2).first().toBool());
    QCOMPARE(fixture.socketRequests.size(), 2);
    const QUrlQuery resumed(fixture.socketRequests.last().url());
    QCOMPARE(resumed.queryItemValue(QStringLiteral("mid")), QStringLiteral("first-event"));

    fixture.pushMessage(QStringLiteral("first-event"), QStringLiteral("999"));
    fixture.pushIm(QStringLiteral("muted-on-reconnect"), QStringLiteral("messageChat"),
                   {{"chatId", 92}, {"dialogId", "chat92"}, {"notify", true},
                    {"chat", QJsonObject{{"92", QJsonObject{{"id", 92}, {"isMuted", true}}}}},
                    {"message", QJsonObject{{"id", 998}, {"authorId", 22}, {"text", "Muted on reconnect"}}}});
    fixture.pushMessage(QStringLiteral("second-event"), QStringLiteral("902"));
    QTRY_COMPARE(notices.size(), 2);
    QCOMPARE(notices.last().first().value<Notification>().id, QStringLiteral("message:902"));
    QVERIFY(fixture.requestsFor(QStringLiteral("im.v2.Recent.load")).isEmpty());
    QCOMPARE(errors.size(), 0);
}

void TestCloudPull::catchesUpWhenAnActiveChatStopsReceivingPush()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    QSignalSpy online(&backend, &Backend::connectionChanged);
    QSignalSpy history(&backend, &Backend::chatMessagesLoaded);
    backend.start();
    QTRY_COMPARE(online.size(), 1);
    auto *timer = backend.findChild<QTimer *>(QStringLiteral("active-history-catchup"));
    QVERIFY(timer);
    QVERIFY(!timer->isActive());

    backend.requestChatMessages(QStringLiteral("chat91"));
    QTRY_COMPARE(history.size(), 1);
    QVERIFY(timer->isActive());
    QVERIFY(QMetaObject::invokeMethod(timer, "timeout"));
    QTRY_COMPARE(history.size(), 2);
    QCOMPARE(online.size(), 1);

    backend.setForeground(false);
    QVERIFY(!timer->isActive());
    backend.setForeground(true);
    QTRY_COMPARE(history.size(), 3);
    QVERIFY(timer->isActive());
    backend.setVisibleAreas({area::notifications});
    QVERIFY(!timer->isActive());
}

void TestCloudPull::refreshesVisibleInactiveHistory_data()
{
    QTest::addColumn<bool>("task");
    QTest::newRow("ordinary conversation") << false;
    QTest::newRow("task conversation over another section") << true;
}

void TestCloudPull::refreshesVisibleInactiveHistory()
{
    QFETCH(bool, task);
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    QSignalSpy online(&backend, &Backend::connectionChanged);
    QSignalSpy history(&backend, task ? &Backend::taskMessagesLoaded : &Backend::chatMessagesLoaded);
    QSignalSpy recent(&backend, &Backend::recentChatsLoaded);
    backend.setForeground(false);
    backend.setWorkspaceVisible(true);
    if (task)
        backend.setVisibleAreas({area::projects});
    backend.start();
    QTRY_COMPARE(online.size(), 1);
    if (task) {
        backend.requestTaskMessages(QStringLiteral("42"));
    } else {
        backend.requestRecentChats();
        QTRY_VERIFY(!recent.isEmpty());
        backend.requestChatMessages(QStringLiteral("chat91"));
    }
    QTRY_COMPARE(history.size(), 1);
    const auto recentReads = fixture.requestsFor(QStringLiteral("im.v2.Recent.load")).size();
    const auto push = [&](const QString &suffix, const QString &id) {
        fixture.pushMessage(QStringLiteral("workspace-visible-") + suffix, id, task ? 73 : 91);
    };
    push(QStringLiteral("one"), QStringLiteral("901"));
    push(QStringLiteral("two"), QStringLiteral("902"));
    push(QStringLiteral("three"), QStringLiteral("903"));
    QTRY_COMPARE_WITH_TIMEOUT(history.size(), 2, 1500);
    QVERIFY(fixture.waitForPullDelivery());
    const auto historyOperation = task ? operationKey(OperationKind::TaskMessages, QStringLiteral("42"))
                                       : operationKey(OperationKind::Chat, QStringLiteral("chat91"));
    CloudTestAccess::refreshNow(backend);
    QVERIFY(!CloudTestAccess::http(backend).contains(historyOperation));
    QCOMPARE(history.size(), 2);
    QTRY_COMPARE(fixture.requestsFor(QStringLiteral("im.v2.Recent.load")).size(), recentReads + (task ? 0 : 1));

    auto *timer = backend.findChild<QTimer *>(QStringLiteral("active-history-catchup"));
    QVERIFY(timer && timer->isActive());
    QCOMPARE(timer->interval(), 15000);
    QVERIFY(QMetaObject::invokeMethod(timer, "timeout"));
    QTRY_COMPARE(history.size(), 3);

    backend.setWorkspaceVisible(false);
    QVERIFY(!timer->isActive());
    push(QStringLiteral("hidden"), QStringLiteral("904"));
    QVERIFY(fixture.waitForPullDelivery());
    CloudTestAccess::refreshNow(backend);
    QVERIFY(!timer->isActive());
    QVERIFY(!CloudTestAccess::http(backend).contains(historyOperation));
    QCOMPARE(history.size(), 3);
    backend.setWorkspaceVisible(true);
    QTRY_COMPARE(history.size(), 4);
    QVERIFY(timer->isActive());
    backend.clearOpenHistory(task);
    QVERIFY(!timer->isActive());
    push(QStringLiteral("closed"), QStringLiteral("905"));
    QVERIFY(fixture.waitForPullDelivery());
    CloudTestAccess::refreshNow(backend);
    QVERIFY(!timer->isActive());
    QVERIFY(!CloudTestAccess::http(backend).contains(historyOperation));
    QCOMPARE(history.size(), 4);
    QVERIFY(fixture.requestsFor(QStringLiteral("im.v2.Chat.Message.read")).isEmpty());
    QVERIFY(fixture.requestsFor(QStringLiteral("applyFilter")).isEmpty());
}

// The read receipt of the last message: the pull of the read of the opponent counts the reader
// in the line under the last message. The history of the chat is not read again.
void TestCloudPull::refreshesTheViewersOfTheLastMessageOnOpponentRead()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(QStringLiteral("im.v2.Chat.load"), [](const Request &) {
        return cloud_test::ajaxResult(QJsonDocument(QJsonObject{
            {"chatId", 91},
            {"chat", QJsonObject{{"id", 91}, {"dialogId", "chat91"}, {"role", "member"}}},
            {"messages", QJsonArray{QJsonObject{{"id", 730}, {"chatId", 91}, {"authorId", 11},
                                                {"text", "Моё сообщение"}}}},
            {"users", QJsonArray{QJsonObject{{"id", 11}, {"name", "Анна"}}}}})
                                          .toJson(QJsonDocument::Compact));
    });
    CloudBackend backend(fixture.session(), true);
    backend.setVisibleAreas({QString(area::chats)});
    backend.setWorkspaceVisible(true);
    backend.setForeground(true);
    QSignalSpy history(&backend, &Backend::chatMessagesLoaded);
    QSignalSpy viewers(&backend, &Backend::lastMessageViewersChanged);
    backend.start();
    backend.requestChatMessages(QStringLiteral("chat91"));
    QTRY_COMPARE(history.size(), 1);
    const auto loads = fixture.requestsFor(QStringLiteral("im.v2.Chat.load")).size();
    const auto messages = history.first().at(1).value<QVector<Message>>();
    QCOMPARE(messages.size(), 1);
    // Nobody read the message yet: the line has nothing to say.
    QCOMPARE(messages.first().viewers.count, 0);

    // The colleague read the message: the line counts the reader.
    fixture.pushIm(QStringLiteral("opponent-read"), QStringLiteral("readMessageOpponent"),
                   {{"chatId", 91}, {"dialogId", "chat91"}, {"userId", 22},
                    {"viewedMessages", QJsonArray{730}}});
    QVERIFY(fixture.waitForPullDelivery());
    QTRY_COMPARE(viewers.size(), 1);
    QCOMPARE(viewers.first().at(0).toString(), QStringLiteral("chat91"));
    QCOMPARE(viewers.first().at(1).toString(), QStringLiteral("730"));
    QCOMPARE(viewers.first().at(2).toInt(), 1);
    // The history of the open chat is not read again for the line.
    QTest::qWait(800);
    QCOMPARE(fixture.requestsFor(QStringLiteral("im.v2.Chat.load")).size(), loads);
    QCOMPARE(history.size(), 1);
}

// The pull of a read of an earlier message says nothing about the line under the last message:
// the history of the open chat is not read again.
void TestCloudPull::keepsTheHistoryWhenTheReadIsNotTheLastMessage()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(QStringLiteral("im.v2.Chat.load"), [](const Request &) {
        return cloud_test::ajaxResult(QJsonDocument(QJsonObject{
            {"chatId", 91},
            {"chat", QJsonObject{{"id", 91}, {"dialogId", "chat91"}, {"role", "member"}}},
            {"messages", QJsonArray{QJsonObject{{"id", 730}, {"chatId", 91}, {"authorId", 11},
                                                {"text", "Первое сообщение"}},
                                     QJsonObject{{"id", 731}, {"chatId", 91}, {"authorId", 11},
                                                 {"text", "Последнее сообщение"}}}},
            {"users", QJsonArray{QJsonObject{{"id", 11}, {"name", "Анна"}}}}})
                                          .toJson(QJsonDocument::Compact));
    });
    CloudBackend backend(fixture.session(), true);
    backend.setVisibleAreas({QString(area::chats)});
    backend.setWorkspaceVisible(true);
    backend.setForeground(true);
    QSignalSpy history(&backend, &Backend::chatMessagesLoaded);
    backend.start();
    backend.requestChatMessages(QStringLiteral("chat91"));
    QTRY_COMPARE(history.size(), 1);
    const auto loads = fixture.requestsFor(QStringLiteral("im.v2.Chat.load")).size();
    QCOMPARE(loads, 1);
    // The colleague read the first message, not the last one: the line does not change and the
    // history of the open chat is not read again.
    fixture.pushIm(QStringLiteral("opponent-read"), QStringLiteral("readMessageOpponent"),
                   {{"chatId", 91}, {"dialogId", "chat91"}, {"userId", 22},
                    {"viewedMessages", QJsonArray{730}}});
    QVERIFY(fixture.waitForPullDelivery());
    QTest::qWait(800);
    QCOMPARE(fixture.requestsFor(QStringLiteral("im.v2.Chat.load")).size(), loads);
    QCOMPARE(history.size(), 1);
}

// Minimized or closed to the tray, the chat list must still learn about a new message from the pull socket:
// its counters feed the tray dot and the dock count, and the owner expects the message there on restore.
void TestCloudPull::minimizedWorkspaceStillRefreshesChatListOnIncomingMessage()
{
    CloudFixture fixture;
    fixture.liveRecentFixture = true;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    QSignalSpy online(&backend, &Backend::connectionChanged);
    QSignalSpy recent(&backend, &Backend::recentChatsLoaded);
    backend.setVisibleAreas({QString(area::chats)});
    backend.setWorkspaceVisible(true);
    backend.setForeground(true);
    backend.start();
    QTRY_COMPARE(online.size(), 1);
    backend.requestRecentChats();
    QTRY_VERIFY(!recent.isEmpty());
    // main.cpp: a minimized window is neither visible nor foreground.
    backend.setForeground(false);
    backend.setWorkspaceVisible(false);
    const auto reads = fixture.requestsFor(QStringLiteral("im.v2.Recent.load")).size();
    const auto shown = recent.size();
    fixture.pushMessage(QStringLiteral("while-minimized"), QStringLiteral("901"));
    QVERIFY(fixture.waitForPullDelivery());
    QTRY_VERIFY_WITH_TIMEOUT(fixture.requestsFor(QStringLiteral("im.v2.Recent.load")).size() > reads, 2000);
    QTRY_VERIFY(recent.size() > shown);
    QVERIFY(fixture.requestsFor(QStringLiteral("im.v2.Chat.Message.read")).isEmpty());
}

// A message that arrives while the chat list is loading must cause one more load once it finishes, or the tray
// dot and the dock count lag until the next event.
void TestCloudPull::minimizedWorkspaceReloadsChatListChangedDuringLoad()
{
    CloudFixture fixture;
    fixture.liveRecentFixture = true;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    QSignalSpy online(&backend, &Backend::connectionChanged);
    QSignalSpy recent(&backend, &Backend::recentChatsLoaded);
    backend.setVisibleAreas({QString(area::chats)});
    backend.setWorkspaceVisible(true);
    backend.setForeground(true);
    backend.start();
    QTRY_COMPARE(online.size(), 1);
    backend.requestRecentChats();
    QTRY_VERIFY(!recent.isEmpty());
    backend.setForeground(false);
    backend.setWorkspaceVisible(false);
    const auto load = QStringLiteral("im.v2.Recent.load");
    const auto reads = fixture.requestsFor(load).size();
    fixture.hold(load);
    const auto push = [&fixture](const QString &mid, int id, int counter) {
        fixture.pushIm(mid, QStringLiteral("messageChat"),
                       {{"chatId", 91}, {"dialogId", "chat91"}, {"notify", true}, {"counter", counter},
                        {"message", QJsonObject{{"id", id}, {"authorId", 22}, {"text", "Сообщение"}}}});
    };
    push(QStringLiteral("first"), 901, 1);
    QTRY_VERIFY_WITH_TIMEOUT(fixture.isHeld(load), 2000);
    QCOMPARE(fixture.requestsFor(load).size(), reads + 1);
    push(QStringLiteral("during-load"), 902, 2);
    QVERIFY(fixture.waitForPullDelivery());
    QTRY_COMPARE(backend.unreadChatCount().value_or(-1), 2);
    const auto shown = recent.size();
    fixture.release(load);
    QTRY_VERIFY(recent.size() > shown);
    QTRY_COMPARE_WITH_TIMEOUT(fixture.requestsFor(load).size(), reads + 2, 2000);
    QTRY_COMPARE(backend.unreadChatCount().value_or(-1), 2);
}

void TestCloudPull::dispatchesPullByModuleAndDeduplicatesAcrossModules()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    QSignalSpy connected(&backend, &Backend::connectionChanged);
    QSignalSpy invalidated(&backend, &Backend::taskLinkPreviewInvalidated);
    QSignalSpy notices(&backend, &Backend::notificationsLoaded);
    backend.start();
    QTRY_VERIFY(!connected.isEmpty() && connected.last().first().toBool());

    const QJsonObject task{{"fields", QJsonObject{{"ID", 37}, {"GROUP_ID", 5}}}};
    fixture.pushIm(QStringLiteral("wrong-module"), QStringLiteral("taskUpdate"), task);
    fixture.pushIm(QStringLiteral("shared-id"), QStringLiteral("taskUpdate"), task, 0, QStringLiteral("tasks"));
    fixture.pushIm(QStringLiteral("shared-id"), QStringLiteral("notifyAdd"), {{"id", 81}, {"text", "duplicate"}});
    fixture.pushIm(QStringLiteral("new-id"), QStringLiteral("notifyAdd"), {{"id", 82}, {"text", "new notice"}});

    QTRY_VERIFY(!notices.isEmpty());
    QCOMPARE(invalidated.size(), 1);
    QCOMPARE(invalidated.first().first().toString(), QStringLiteral("37"));
    const auto feed = notices.last().first().value<QVector<Notification>>();
    QCOMPARE(feed.size(), 1);
    QCOMPARE(feed.first().id, QStringLiteral("82"));
}

void TestCloudPull::routesANewModuleAndKeepsWatchesWithTheAccount()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    QStringList calendar;
    CloudTestAccess::pullRouter(backend).subscribe(QLatin1String("calendar"), [&](const PullEvent &event) {
        calendar.append(event.command + QLatin1Char(':') + event.params.value(QStringLiteral("eventId")).toVariant().toString());
    });
    QSignalSpy connected(&backend, &Backend::connectionChanged);
    backend.start();
    QTRY_COMPARE(connected.size(), 1);

    int reloads = 0;
    auto watch = CloudTestAccess::watches(backend).hold(QStringLiteral("CALENDAR_PLANNER_11"), [&] { ++reloads; });
    fixture.pushIm(QStringLiteral("calendar-edit"), QStringLiteral("edit_event"), {{"eventId", 5}}, 0,
                   QStringLiteral("calendar"));
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(calendar, QStringList{QStringLiteral("edit_event:5")});

    auto *timer = backend.findChild<QTimer *>(QStringLiteral("pull-watch-extend"));
    QVERIFY(timer && timer->isActive());
    QVERIFY(QMetaObject::invokeMethod(timer, "timeout"));
    QTRY_COMPARE(fixture.requestsFor(QStringLiteral("/rest/pull.watch.extend.json")).size(), 1);
    const auto extend = fixture.requestsFor(QStringLiteral("/rest/pull.watch.extend.json")).first();
    QCOMPARE(extend.field(QStringLiteral("TAGS[0]")), QStringLiteral("CALENDAR_PLANNER_11"));

    fixture.closePull();
    QTRY_COMPARE_WITH_TIMEOUT(connected.size(), 3, 5000);
    QVERIFY(connected.last().first().toBool());
    QCOMPARE(reloads, 1);

    CloudTestAccess::resetAccount(backend);
    QVERIFY(!watch.isActive());
    QVERIFY(!timer->isActive());
    QVERIFY(CloudTestAccess::watches(backend).tags().isEmpty());
}

QTEST_GUILESS_MAIN(TestCloudPull)
#include "tst_cloud_pull.moc"
