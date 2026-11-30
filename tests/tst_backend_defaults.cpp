#include "core/backend.h"

#include <QSignalSpy>
#include <QTest>

using namespace bx;

// The Backend contract for a backend that implements only the required reads and writes: every optional
// read answers empty at once (the view stops waiting) and every optional write is refused with a text
// the user can read, under the operation key the view tracks. A new backend gets this without code.

namespace {

class MinimalBackend final : public Backend {
public:
    QStringList calls;

    QString displayName() const override { return QStringLiteral("Минимальный"); }
    bool isDemo() const override { return true; }
    QUrl portalOrigin() const override { return QUrl(QStringLiteral("https://portal.example")); }
    void start() override {}
    void stop() override {}
    void requestRecentChats() override {}
    void requestChatMessages(const QString &) override {}
    void requestProjects() override {}
    void requestProjectBoard(const QString &) override {}
    void requestTask(const QString &) override {}
    void requestTaskMessages(const QString &) override {}
    void requestNotifications() override {}
    void sendChatMessage(const QString &, const QString &) override {}
    void sendTaskMessage(const QString &, const QString &) override {}
    void updateTask(const QString &, const TaskEdit &) override {}
    void createTask(const QString &, const TaskEdit &) override {}
    void createProject(const QString &) override {}
    void moveTask(const QString &, const QString &, const QString &) override {}
    void saveStage(const QString &, const QString &, const QString &, const QString &, const QString &) override {}
    void deleteStage(const QString &, const QString &) override {}
    void searchChats(const QString &) override {}
    void searchMessages(const QString &, const QString &, bool) override {}
    void uploadChatFile(const QString &scopeId, const QString &localPath, bool task) override
    {
        calls.append(QStringLiteral("upload %1 %2 %3").arg(scopeId, localPath, task ? QStringLiteral("task") : QStringLiteral("chat")));
    }
    void attachTaskFile(const QString &, const QString &) override {}
};

} // namespace

class TestBackendDefaults : public QObject {
    Q_OBJECT

private slots:
    void identityDefaults();
    void optionalReadsAnswerEmptyAtOnce();
    void optionalWritesAreRefusedWithReadableText();
    void imageWithoutCaptionGoesAsAFile();
    void domainFailuresReachTheBackend();
};

void TestBackendDefaults::identityDefaults()
{
    MinimalBackend backend;
    QCOMPARE(backend.messageMediaOrigin(), backend.portalOrigin());
    QVERIFY(backend.portalSendByEnter());
    QVERIFY(backend.settingsScope().isEmpty());
    QCOMPARE(backend.portalCulture().firstDayOfWeek(), PortalCulture().firstDayOfWeek());
    QVERIFY(!backend.unreadChatCount().has_value());
    QCOMPARE(Backend::reactionOperationKey(QStringLiteral("chat91"), QStringLiteral("5"), QStringLiteral("like")),
             operationKey(OperationKind::MessageReaction, QStringLiteral("chat91"), QStringLiteral("5"),
                          QStringLiteral("like")));
    const auto &constBackend = backend;
    QCOMPARE(&constBackend.domains(), &backend.domains());
}

void TestBackendDefaults::optionalReadsAnswerEmptyAtOnce()
{
    MinimalBackend backend;
    const QString id = QStringLiteral("7");
    int answers = 0;
    const auto count = [&answers] { ++answers; };
    connect(&backend, &Backend::chatFoldersRequested, &backend, count);
    connect(&backend, &Backend::taskChatsLoaded, &backend, count);
    connect(&backend, &Backend::projectTaskChatsLoaded, &backend,
            [&](const QString &project, int offset, const QVector<Chat> &chats, int next) {
                QCOMPARE(project, id);
                QCOMPARE(offset, 3);
                QVERIFY(chats.isEmpty());
                QCOMPARE(next, -1);
                ++answers;
            });
    connect(&backend, &Backend::messageImageLoaded, &backend, count);
    connect(&backend, &Backend::olderChatMessagesLoaded, &backend, count);
    connect(&backend, &Backend::pinnedMessagesLoaded, &backend, count);
    connect(&backend, &Backend::projectMembersLoaded, &backend, count);
    connect(&backend, &Backend::projectFilesLoaded, &backend, count);
    connect(&backend, &Backend::projectStagesLoaded, &backend, count);
    connect(&backend, &Backend::taskChecklistLoaded, &backend, count);
    connect(&backend, &Backend::subtasksLoaded, &backend, count);
    connect(&backend, &Backend::taskDependenciesLoaded, &backend, count);
    connect(&backend, &Backend::taskHistoryLoaded, &backend, count);
    connect(&backend, &Backend::projectTimelineLoaded, &backend, count);
    connect(&backend, &Backend::incomingCallEnded, &backend, count);
    connect(&backend, &Backend::peopleFound, &backend, count);
    connect(&backend, &Backend::taskChatsFound, &backend, count);
    QSignalSpy failures(&backend, &Backend::failed);

    backend.setVisibleAreas({QStringLiteral("chats")});
    backend.requestChatFolders();
    backend.requestTaskChats();
    backend.requestTaskChatBadges();
    backend.requestProjectTaskChats(QString()); // no project: nothing to answer
    backend.requestProjectTaskChats(id, 3);
    backend.requestAvatar(QUrl(QStringLiteral("https://portal.example/a.png")));
    bool viewersAnswered = false;
    backend.requestMessageViewers(id, id, false, [&](std::optional<MessageViewers> viewers) {
        viewersAnswered = !viewers.has_value();
    });
    backend.requestMessageImage(QUrl(QStringLiteral("https://portal.example/i.png")));
    bool previewAnswered = false;
    backend.requestMessageLinkPreview(QUrl(QStringLiteral("https://example.org")),
                                      [&](MessageLinkPreview preview) { previewAnswered = preview.title.isEmpty(); });
    bool assetsAnswered = false;
    backend.requestChatLinkPreviews(id, false, [&](QVector<ChatAsset> assets) { assetsAnswered = assets.isEmpty(); });
    backend.cancelMessagePhoto(id);
    backend.cancelMessageVideo(id);
    backend.requestOlderChatMessages(id, id, false);
    backend.requestPinnedMessages(id);
    backend.readChatMessages(id, {id});
    backend.readTaskChatMessages(id, {id});
    backend.requestProjectMembers(id);
    backend.requestProjectFiles(id, QString(), 0);
    backend.requestMoreProjects();
    backend.requestMoreBoardTasks(id, id);
    backend.requestProjectStages(id);
    backend.requestTaskChecklist(id);
    backend.addTaskChecklistItem(id, id, id);
    backend.setTaskChecklistComplete(id, id, true);
    backend.requestSubtasks(id);
    backend.createSubtask(id, id, TaskEdit{});
    backend.requestTaskDependencies(id);
    backend.requestTaskHistory(id);
    backend.requestProjectTimeline(id);
    backend.notifyChatTyping(id);
    backend.requestChatAssets(id, ChatAssetKind::Files);
    backend.requestMessagePoll(id);
    backend.voteInMessage(id, id, id);
    backend.changeMessage(id, id, MessageAction::Delete);
    backend.forwardMessage(id, id, id);
    backend.createGroupChat(id, {id});
    backend.changeChatMember(id, id, true);
    backend.requestOlderNotifications();
    backend.dismissIncomingCall(id, true);
    backend.requestPortalStatus();
    backend.updatePortalStatus(id, id);
    bool personAnswered = false;
    backend.requestCurrentPerson([&](Person person) { personAnswered = person.id.isEmpty(); });
    backend.searchPeople(id, QStringLiteral("Анна"));
    backend.searchTaskChats(QStringLiteral("план"));

    QVERIFY(viewersAnswered);
    QVERIFY(previewAnswered);
    QVERIFY(assetsAnswered);
    QVERIFY(personAnswered);
    QCOMPARE(answers, 17);
    QVERIFY(failures.isEmpty());
}

void TestBackendDefaults::optionalWritesAreRefusedWithReadableText()
{
    MinimalBackend backend;
    const QString id = QStringLiteral("7");
    QSignalSpy failures(&backend, &Backend::failed);
    QSignalSpy photo(&backend, &Backend::messagePhotoDownloadFailed);
    QSignalSpy video(&backend, &Backend::messageVideoDownloadFailed);

    backend.downloadMessageFile(QUrl(QStringLiteral("https://portal.example/f")), QStringLiteral("/tmp/f"));
    backend.downloadMessagePhoto(QUrl(QStringLiteral("https://portal.example/p")), QStringLiteral("/tmp/p"));
    backend.downloadMessageVideo(QUrl(QStringLiteral("https://portal.example/v")), QStringLiteral("/tmp/v"));
    QCOMPARE(photo.size(), 1);
    QCOMPARE(photo.first().at(0).toString(), QStringLiteral("/tmp/p"));
    QCOMPARE(photo.first().at(1).toString(), QStringLiteral("Оригинал изображения недоступен"));
    QCOMPARE(video.first().at(1).toString(), QStringLiteral("Видео недоступно"));

    const QList<QPair<std::function<void()>, QString>> refusals{
        {[&] { backend.searchNotifications(QStringLiteral("q")); },
         operationKey(OperationKind::SearchNotifications, QStringLiteral("q"))},
        {[&] { backend.markNotificationRead(id); }, operationKey(OperationKind::ReadNotification)},
        {[&] { backend.markNotificationsRead({id}); }, operationKey(OperationKind::ReadNotifications)},
        {[&] { backend.markAllNotificationsRead(); }, operationKey(OperationKind::ReadAllNotifications)},
        {[&] { backend.deleteNotification(id); }, operationKey(OperationKind::DeleteNotification)},
        {[&] { backend.confirmNotification(id, QStringLiteral("Y")); }, operationKey(OperationKind::ConfirmNotification)},
        {[&] { backend.requestNotificationSettings(); }, operationKey(OperationKind::NotificationSettings)},
        {[&] { backend.updateNotificationSetting(QStringLiteral("sound"), 1); },
         operationKey(OperationKind::NotificationSettingsUpdate)},
        {[&] { backend.requestMessageContext(id, QStringLiteral("5")); },
         operationKey(OperationKind::MessageContext, id, QStringLiteral("5"))},
        {[&] { backend.requestPerson(id); }, operationKey(OperationKind::Person, id)},
        {[&] { backend.sendChatReply(id, QStringLiteral("5"), QStringLiteral("да")); },
         operationKey(OperationKind::SendChat, id)},
        {[&] { backend.sendTaskReply(id, QStringLiteral("5"), QStringLiteral("да")); },
         operationKey(OperationKind::SendTask, id)},
        {[&] { backend.deleteTask(id); }, operationKey(OperationKind::DeleteTask, id)},
        {[&] { backend.setChatPinned(id, true); }, operationKey(OperationKind::ChatPin, id)},
        {[&] { backend.setProjectPinned(id, true); }, operationKey(OperationKind::ProjectPin, id)},
        {[&] { backend.searchProjectTasks(id, QStringLiteral("q")); }, operationKey(OperationKind::SearchProjectTasks, id)},
        {[&] { backend.uploadChatImage(id, QStringLiteral("/tmp/i.png"), true, QStringLiteral("подпись")); },
         operationKey(OperationKind::UploadTaskChat, id)},
        {[&] { backend.uploadChatImage(id, QStringLiteral("/tmp/i.png"), false, QStringLiteral("подпись")); },
         operationKey(OperationKind::UploadChat, id)},
    };
    QCOMPARE(failures.size(), 1); // the file download
    QCOMPARE(failures.first().at(0).toString(), operationKey(OperationKind::MessageFileDownload));
    for (const auto &refusal : refusals) {
        failures.clear();
        refusal.first();
        QCOMPARE(failures.size(), 1);
        QCOMPARE(failures.first().at(0).toString(), refusal.second);
        QVERIFY(failures.first().at(1).toString().contains(QStringLiteral("недоступ")));
    }
    QVERIFY(backend.calls.isEmpty());
}

void TestBackendDefaults::imageWithoutCaptionGoesAsAFile()
{
    MinimalBackend backend;
    QSignalSpy failures(&backend, &Backend::failed);
    backend.uploadChatImage(QStringLiteral("chat91"), QStringLiteral("/tmp/i.png"), false, QString());
    QCOMPARE(backend.calls, QStringList{QStringLiteral("upload chat91 /tmp/i.png chat")});
    QVERIFY(failures.isEmpty());
}

void TestBackendDefaults::domainFailuresReachTheBackend()
{
    MinimalBackend backend;
    QSignalSpy failures(&backend, &Backend::failed);
    emit backend.domains().failed(QStringLiteral("calendar:1"), QStringLiteral("Календарь недоступен"));
    QCOMPARE(failures.size(), 1);
    QCOMPARE(failures.first().at(1).toString(), QStringLiteral("Календарь недоступен"));
}

QTEST_MAIN(TestBackendDefaults)
#include "tst_backend_defaults.moc"
