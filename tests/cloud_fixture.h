#pragma once

#include "cloud/cloud_backend.h"

#include <QJsonArray>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QSet>
#include <QUrlQuery>
#include <QWebSocketServer>

#include <functional>

namespace cloud_test {

inline const QString ajaxPath = QStringLiteral("/bitrix/services/main/ajax.php");
inline const QString pushPath = QStringLiteral("/rest/pull.config.get.json");
inline const QString batchPath = QStringLiteral("/rest/batch.json");
inline const QByteArray fixtureCookie = "BITRIX_TEST=synthetic";
inline const QByteArray fixtureCsrf = "fixture-token";

QByteArray invalidCsrf(const QByteArray &token);
QByteArray ajaxResult(const QByteArray &data);

struct Request {
    QByteArray method;
    QByteArray body;
    QUrl url;
    QUrlQuery form;
    QHash<QByteArray, QByteArray> headers;

    QString action() const { return QUrlQuery(url).queryItemValue(QStringLiteral("action")); }
    QString field(const QString &key) const
    {
        for (const auto &item : form.queryItems(QUrl::FullyDecoded)) {
            if (item.first == key)
                return item.second;
        }
        return {};
    }
};

class CloudFixture final {
public:
    CloudFixture();
    bool start();
    bx::Session session() const;
    QList<Request> requestsFor(const QString &key) const;
    void pushIm(const QString &mid, const QString &command, const QJsonObject &params, int age = 0,
                const QString &module = QStringLiteral("im"));
    void pushMessage(const QString &mid, const QString &id, int chatId = 91, int author = 22,
                     bool important = false, int age = 0, bool messageMute = false);
    bool waitForPullDelivery();
    // Sends a text frame as is to the newest pull client (framing and batching tests).
    void pushRaw(const QString &frame);
    // The local pull server, for a hand-written pull.config.get route.
    quint16 pullPort() const;
    int pullConnections() const { return int(clients.size()); }
    void closePull();
    void releaseHeldOnlineResponse();
    void releaseHeldChatResponse();
    void releaseHeldReadResponse(const QByteArray &extraHeaders = {});
    void releaseHeldBoardResponse();

    // Table routes: a responder answers every request whose AJAX action or URL path equals the key; it
    // takes precedence over the built-in branches of reply(). A section's tests register their stubs
    // here, written by hand from the documented structure, instead of growing the if-chain.
    using Responder = std::function<QByteArray(const Request &)>;
    void route(const QString &key, Responder responder);
    void route(const QString &key, const QByteArray &body);
    // Holds the next response to the key (action or path) until release(key): the request is
    // recorded and answered, but the answer stays unsent. Replaces one flag-and-socket pair per scenario.
    void hold(const QString &key);
    bool isHeld(const QString &key) const; // a response to the key is waiting for release()
    void release(const QString &key, const QByteArray &extraHeaders = {});
    void releaseHeldNotificationReply(bool fail = false);

    QList<Request> requests;
    QList<QNetworkRequest> socketRequests;
    bool redirectProjects = false;
    QString redirectLocation;
    bool holdNextChatResponse = false;
    bool closeChatSnapshotConnection = false;
    bool closeChatHistoryConnections = false;
    QByteArray chatResponseOverride;
    QByteArray chatResponseStatus;
    QByteArray chatResponseHeaders;
    QByteArray offeredCsrf;
    QByteArray acceptedCsrf;
    QByteArray challengeCookie;
    QByteArray nextCsrf;
    bool failReplacementProbe = false;
    QString holdNextReadResponse;
    bool holdNextOnlineResponse = false;
    bool holdNextIdentityResponse = false;
    bool rejectTaskSearch = false;
    bool malformedTaskSearch = false;
    bool extendedStageFixture = false;
    bool boardPagingFixture = false;
    QByteArray kanbanMoveResult = R"({"id":60})";
    bool holdNextBoardPage = false;
    mutable bool badNextBoardPage = false;
    bool omitRecentUser = false;
    bool unreadHistoryFixture = false;
    bool serverSoundMuted = false;
    QJsonValue serverSendByEnter = QJsonValue::Undefined;
    bool portalStatusFixture = false;
    mutable QString portalStatus = QStringLiteral("online");
    mutable int serverGeneralVolume = 100;
    int serverMessageVolume = 100;
    mutable bool serverSiteDelivery = true;
    bool omitDesktopDelivery = false;
    QString serverNotificationScheme;
    bool ignoreSoundUpdate = false;
    QString holdNotificationReply;
    QJsonArray noticeFixture;
    QJsonObject noticeUsersFixture;
    QHash<QString, QJsonArray> olderNoticeFixtures;
    bool rejectNoticeBatch = false;
    QString noticeConfirmReply; // raw JSON for result.notify of im.notify.confirm; empty = object with result_message
    bool richRecentFixture = false;
    bool dismissedChatsFixture = false;
    bool liveRecentFixture = false;
    bool chatBadgesFixture = false;
    QByteArray ordinaryRecentBadgeFixture;
    QByteArray recentHistoryFixture;
    QByteArray taskRecentBadgeFixture;
    QString taskChatTitle = QStringLiteral("Проверить маршрут");
    QByteArray messengerPage;
    bool approveVisibleRead = false;
    bool approveAnchorRead = true;
    QByteArray visibleReadResult = R"({"chatId":91,"lastId":804,"counter":0})";
    bool richMessagesFixture = false;
    bool replyPreviewFixture = false;
    bool forwardedReplyFixture = false;
    bool forwardedReplyInline = false;
    bool forwardedReplyMissing = false;
    bool chatActionsFixture = false;
    QByteArray createChatResponse = ajaxResult(R"({"result":{"chatId":93}})");
    QByteArray taskShareResult;
    mutable bool taskSharedInSource = false;
    bool refuseChatAction = false;
    bool refuseChatMute = false;
    bool completeReactionCatalog = false;
    mutable QString addedReaction;
    // When set, the chat actions page lists these reactors per code (reactionUsers) with users, and the
    // counters follow the lists.
    mutable QJsonObject reactionUsers;
    QJsonArray reactionUsersShort;
    bool omitReplySource = false;
    bool mismatchDownload = false;
    bool denyIdentity = false;
    bool denyCanonicalSession = false;
    int currentUserId = 11;
    QString downloadRedirect;
    mutable bool pinnedProject = false;
    bool projectGridFixture = false;
    QString projectGridNavigation = QStringLiteral("classic");
    bool projectFallbackFixture = false;
    bool legacyProjectFallbackFixture = false;
    bool editableTaskFixture = false;
    QJsonObject actionTaskLegacy;
    QJsonArray taskAttachmentRows;
    QByteArray taskLegacyResponseOverride;
    QByteArray taskCurrentResponseOverride;
    QJsonObject actionTaskCurrent;
    QJsonObject taskRatingReply;
    QJsonObject taskDeletionReply;
    QHash<QString, QByteArray> projectTaskChatPages;
    QJsonArray taskChatSearchRows;
    QJsonObject projectUnreadDialogReplies;
    QJsonArray projectUnreadTaskReplies;
    mutable QList<qint64> taskAuditorIds{13};
    QByteArray legacyTaskAuditors = R"({"33":{"id":33,"name":"Наблюдатель","icon":"/upload/resize_cache/task-auditor-legacy.png"}})";
    bool presencePinsFixture = false;
    // Statuses answered to an action in order ("close" drops the connection mid-response); afterwards the
    // action gets its ordinary reply, or an empty AJAX success when it has none.
    QHash<QString, QList<QByteArray>> scriptedStatuses;

private:
    void respond(QTcpSocket *socket, QByteArray &buffer);

    QByteArray reply(const Request &request) const;

    QTcpServer http;
    QWebSocketServer websocket;
    QList<QWebSocket *> clients;
    QPointer<QTcpSocket> heldChatSocket;
    QPointer<QTcpSocket> heldBoardSocket;
    QByteArray heldBoardResponse;
    QPointer<QTcpSocket> heldReadSocket;
    QByteArray heldReadResponse;
    QByteArray heldChatResponse;
    QPointer<QTcpSocket> heldOnlineSocket;
    QByteArray heldOnlineResponse;
    struct Held {
        QPointer<QTcpSocket> socket;
        QByteArray response;
    };
    static bool matches(const Request &request, const QString &key);
    QHash<QString, Responder> routes;
    QSet<QString> holdKeys;
    QHash<QString, Held> held;
    QPointer<QTcpSocket> heldNotificationSocket;
    QByteArray heldNotificationResponse;
};

class CloudTestCase : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();

private:
    QTemporaryDir m_settingsPath;
};

} // namespace cloud_test

class CloudTestAccess {
public:
    static bx::PortalHttp &http(bx::CloudBackend &backend) { return backend.m_portalHttp; }
    static QNetworkReply *pendingReply(bx::CloudBackend &backend, const QString &operation)
    {
        return http(backend).pendingRequests().key(operation);
    }
    static QPointer<QNetworkReply> pendingReplyForRoute(bx::CloudBackend &backend, const QString &route)
    {
        QPointer<QNetworkReply> match;
        const auto pending = http(backend).pendingRequests();
        for (auto *reply : pending.keys()) {
            const auto url = reply->url();
            if (url.path() != route && QUrlQuery(url).queryItemValue(QStringLiteral("action")) != route)
                continue;
            if (match)
                return {}; // The route must identify exactly one outstanding request.
            match = reply;
        }
        return match;
    }
    static void resetAccount(bx::CloudBackend &backend) { backend.resetAccountScopedState(); }
    static bx::PullRouter &pullRouter(bx::CloudBackend &backend) { return backend.m_pullRouter; }
    static bx::PullWatches &watches(bx::CloudBackend &backend) { return backend.m_watches; }
    static quint64 sessionRevision(const bx::CloudBackend &backend) { return backend.m_sessionRevision; }
    static void expireChatBadgeCooldown(bx::CloudBackend &backend) { backend.m_chatBadgeRefresh.invalidate(); }
    static bool expirePersonalStatus(bx::CloudBackend &backend, const QString &id)
    {
        auto &statuses = backend.m_chats.m_personalChatStatuses;
        const auto it = statuses.find(id);
        if (it == statuses.end())
            return false;
        it->expiresAt = 0;
        return true;
    }
    static void markRecentDirty(bx::CloudBackend &backend) { backend.m_timeline.invalidateRecent(); }
    // The ids of the read that wait for the next read trigger.
    static QStringList pendingReadIds(bx::CloudBackend &backend, const QString &dialog)
    {
        return backend.m_timeline.dialogMessageState(dialog).pendingReadIds;
    }
    static void stopRefresh(bx::CloudBackend &backend) { backend.m_refresh.stop(); }
    static bool refreshScheduled(const bx::CloudBackend &backend) { return backend.m_refresh.isActive(); }
    static void refreshNow(bx::CloudBackend &backend)
    {
        backend.m_refresh.stop();
        backend.refreshDirtyViews();
    }
};

namespace cloud_test {

// Collects scheduled read retries so a test runs them without waiting.
struct RetryClock {
    QList<int> delays;
    QList<std::function<void()>> waiting;

    void attach(bx::CloudBackend &backend)
    {
        CloudTestAccess::http(backend).setRetryTimer([this](int delayMs, std::function<void()> retry) {
            delays.append(delayMs);
            waiting.append(std::move(retry));
        });
    }
    void fire() { waiting.takeFirst()(); }
};

} // namespace cloud_test
