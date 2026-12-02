#pragma once

#include "chat_timeline.h"
#include "cloud_service_context.h"
#include "core/models.h"
#include "core/tunables.h"

#include <QCache>
#include <QJsonArray>
#include <QJsonObject>
#include <QQueue>
#include <QSet>
#include <QTimer>

class CloudTestAccess;

namespace bx {

class Backend;

class ChatActivityHost {
public:
    virtual ~ChatActivityHost() = default;
    virtual bool chatForeground() const = 0;
    virtual bool chatOnline() const = 0;
    virtual bool chatsSectionActive() const = 0;
    virtual bool canAutoRefreshChats() const = 0;
    virtual void updateHistoryCatchup(bool restart) = 0;
    virtual void scheduleRefresh() = 0;
};

class ChatHistoryHost {
public:
    virtual ~ChatHistoryHost() = default;
    virtual void applyReadHistory(const QString &dialog, const QJsonObject &receipt, const QStringList &submitted) = 0;
    virtual void clearPopupHistory(bool task) = 0;
    virtual void loadChatTask(const QString &taskId, const QString &operation, std::function<void(QJsonObject)> onTask) = 0;
    virtual bool handleAnchorPull(const QString &command, const QJsonObject &params) = 0;
    virtual void deliverChatPopups() = 0;
    virtual QVector<Message> decodeMessages(const QJsonObject &data, bool sortChronologically, const QString &dialog = {}) const = 0;
    virtual void reconcileHistoryPopups(const QString &dialog, qint64 chatId, bool task, const QJsonObject &history,
                                const QVector<Message> &messages) = 0;
    // The name of the first viewer of the message, when the chat did not carry it.
    virtual void resolveMessageViewerName(const QString &scopeId, const QString &messageId, bool task)
    {
        Q_UNUSED(scopeId);
        Q_UNUSED(messageId);
        Q_UNUSED(task);
    }
};

class ChatDirectoryHost {
public:
    virtual ~ChatDirectoryHost() = default;
    using ResolvedDialog = std::function<void(const QString &, qint64)>;
    virtual QString currentUserId() const = 0;
    virtual void rememberCurrentUser(const QString &id) = 0;
    virtual void applyChatContact(Chat &chat) const = 0;
    virtual void rememberChatContact(const QString &dialogId, const QJsonObject &user, bool publish) = 0;
    virtual void rememberDialog(const QString &dialogId, const QJsonObject &payload, bool rememberCounter = true) = 0;
    virtual void rememberDialogContact(const QString &dialogId, const QJsonObject &payload) = 0;
    virtual void resolveDialog(const QString &scopeId, bool task, const QString &operation,
                       const QString &requestKey, ResolvedDialog onDialog) = 0;
};

class ChatBadgeHost {
public:
    virtual ~ChatBadgeHost() = default;
    virtual bool hasProjectChat(qint64 chatId) const = 0;
    virtual bool hasChatCounter(qint64 chatId) const = 0;
    virtual void publishProjectChatBadges(qint64 chatId) = 0;
    virtual void republishChatBadges(qint64 changedChatId = 0) = 0;
    virtual void trackProjectChat(const Chat &chat) = 0;
    virtual void publishProjectChatCounts() = 0;
    virtual qint64 badgeChatId(const QString &dialog) const = 0;
    virtual void decorateChatBadges(Chat &chat) const = 0;
    virtual void decorateProjectTaskChat(Chat &chat) const = 0;
    virtual void loadChatBadges() = 0;
    virtual void publishUnreadChatCount() = 0;
    void publishUnreadCounts()
    {
        publishUnreadChatCount();
        publishProjectChatCounts();
    }
    virtual bool hasCounterSnapshot() const = 0;
};

class ChatsService final : public QObject {
    Q_OBJECT
public:
    ChatsService(CloudServiceContext &session, ChatActivityHost &activity, ChatHistoryHost &history,
                 ChatDirectoryHost &directory, ChatBadgeHost &badges, ChatTimeline &timeline,
                 PortalHttp &http, Backend *backend);
    void handleImPull(const QString &command, const QJsonObject &params, const QJsonObject &recentExtra, const QString &mid);
    void reset();
    void invalidateRecentStatuses();
    void resumeRecentWithIdentity();
    void forgetTaskTitle(const QString &task);
    void requestChatMessages(const QString &dialogId);
    void requestTaskMessages(const QString &taskId);
    void changeChatMember(const QString &dialog, const QString &user, bool add);
    void requestMessagePoll(const QString &messageId);
    void voteInMessage(const QString &messageId, const QString &questionId, const QString &answerId);
    void changeMessage(const QString &dialog, const QString &id, MessageAction action, const QString &value = {});
    void createGroupChat(const QString &title, const QStringList &members);
    void forwardMessage(const QString &source, const QString &id, const QString &target);
    void loadMessages(const QString &key, const QString &dialogId, bool task, bool retry = false);
    void loadRecentChats(bool task, bool badgesOnly = false);
    void notifyChatTyping(const QString &dialog);
    void publishRecentChats(QVector<Chat> chats, bool task);
    std::optional<bool> knownChatDismissal(const QString &dialog) const;
    QHash<QString, qint64> dismissedPersonalChats() const;
    void rememberPersonalChatId(const QString &dialog, qint64 chatId);
    QString recentTitle(const QString &dialog, const QString &fallback) const;
    void rememberTaskTitle(const QString &id, const QString &title);
    void requestOlderChatMessages(const QString &scopeId, const QString &beforeId, bool task);
    void requestPinnedMessages(const QString &dialogId);
    void requestRecentChats();
    void requestTaskChatBadges();
    void requestTaskChats();
    void resumeHistoriesWithIdentity();
    void searchChats(const QString &query);
    void searchMessages(const QString &scopeId, const QString &query, bool task);
    void searchTaskChats(const QString &query);
    void sendChatMessage(const QString &dialogId, const QString &text);
    void sendChatReply(const QString &dialog, const QString &text, const QString &replyId);
    void sendTaskMessage(const QString &taskId, const QString &text);
    void sendTaskReply(const QString &task, const QString &text, const QString &replyId);
    void setChatPinned(const QString &dialogId, bool pinned);
    void setChatMuted(const QString &dialogId, bool muted);

signals:
    void chatFoldersUnavailable();
    void chatFoldersLoaded(const QVector<ChatFolder> &folders);
    void popupSettingsChanged(const QJsonObject &params);
    void notificationStateEvent(const QString &command, const QJsonObject &params);
    void incomingNoticeEvent(const QString &command, const QString &dialog, const QString &chatId, const QJsonObject &params, const QJsonObject &extra, const QString &mid);
    void chatMessagesSeen(const QString &dialogId, const QStringList &messageIds);
    // The viewers of the last message of the chat grew: the line under it counts them.
    void lastMessageViewersChanged(const QString &dialogId, const QString &messageId, int count);
    void chatTypingChanged(const QString &dialogId, const QString &userId, int durationMs);
    void messagePollUnavailable(const QString &messageId);
    void messagePollUpdated(const QString &messageId, const MessagePoll &poll);
    void chatActionSucceeded(const QString &dialogId, const QString &message);
    void chatHistoryRemoved(const QString &dialogId, const QStringList &messageIds, qint64 through = 0);
    void chatMessagesLoaded(const QString &chatId, const QVector<Message> &messages);
    void chatOwnReactionChanged(const QString &dialogId, const QString &messageId, const QString &code, bool present);
    void chatDismissalChanged(const QString &dialog, bool dismissed);
    void chatPinChanged(const QString &dialogId, bool pinned);
    void chatMuteChanged(const QString &dialogId, bool muted);
    void chatsFound(const QString &query, const QVector<Chat> &chats);
    void failed(const QString &operation, const QString &reason);
    void groupChatCreated(const QString &dialogId);
    void messageEditAccepted(const QString &dialogId, const QString &messageId, const QString &text);
    void messageSent(const QString &scopeId, const QString &messageId);
    void messagesFound(const QString &scopeId, const QString &query, bool task,
                       const QVector<Message> &messages);
    void olderChatMessagesLoaded(const QString &scopeId, const QString &beforeId, bool task,
                                const QVector<Message> &messages, bool hasMore);
    void pinnedMessagesLoaded(const QString &dialogId, const QVector<Message> &messages);
    void recentChatsLoaded(const QVector<Chat> &chats);
    void taskChatsFound(const QString &query, const QVector<Chat> &chats);
    void taskChatsLoaded(const QVector<Chat> &chats);
    void taskMessagesLoaded(const QString &taskId, const QVector<Message> &messages);

private:
    friend class ::CloudTestAccess;
    void requestChatFolders();
    void handlePinnedPull(const QString &command, const QJsonObject &params);
    bool acceptsRecentRead(const QString &dialog, const QJsonObject &params, const QJsonObject &extra) const;
    void applyRecentPull(const QString &command, const QString &dialog, const QString &chatId,
                         const QJsonObject &params, const QJsonObject &extra);
    Chat chatFromMetadata(const QString &dialog, const QJsonObject &row, const QJsonObject &chat,
                          const QJsonObject &user, qint64 serverChatId);
    void sendTaskMessage(const QString &taskId, const QString &text, const QString &replyId);
    void refreshChangedChat(const QString &dialog, bool pins = false);
    void rememberUnreadHistoryRows(const QString &dialog, qint64 chatId, const QJsonArray &rows, quint64 revision);
    void reconcileHistoryUnread(const QString &dialog, const QJsonObject &chat, const QJsonArray &messages,
                                qint64 expectedChatId, quint64 revision);
    void fetchForwardedReplies(const QString &key, const QString &dialog, bool task, const QVector<Message> &messages);
    void fetchPoll(const QString &messageId, const QString &questionId, const QString &answerId);
    QSet<QString> m_supersededPollReads;
    QCache<QString, bool> m_forwardedReplyRequests{2 * tunables::kPageSizeChats};
    using Fields = PortalHttp::Fields;
    CloudServiceContext &m_session;
    ChatActivityHost &m_activity;
    ChatHistoryHost &m_history;
    ChatDirectoryHost &m_directory;
    ChatBadgeHost &m_badges;
    ChatTimeline &m_timeline;
    PortalHttp &m_portalHttp;
    QString pullDialog(const QJsonObject &params, const QString &chatId) const;
    void handleOpponentReadPull(const QString &dialog, const QJsonObject &params);
    void countLastMessageViewer(const QString &dialog, const QString &user, const QStringList &confirmed);
    void handleTypingPull(const QString &dialog, const QJsonObject &params);
    void handleReactionPull(const QString &dialog, const QJsonObject &params);
    void dropStaleRecentPreview(const QString &dialog, const QStringList &messages, bool historyCleared);
    void handleHistoryRemovalPull(const QString &command, const QString &dialog, const QString &chatId, const QJsonObject &params);
    void handleMutePull(const QString &dialog, const QJsonObject &params);
    // The mute state of the chat, for the list row, the popups and the counters.
    void applyChatMuted(const QString &dialog, bool muted);
    void acceptPinnedSnapshot(const QString &dialog, const QJsonObject &payload);
    struct PersonalChatStatus {
        std::optional<bool> dismissed;
        qint64 expiresAt = 0;
        qint64 serverChatId = 0;
        quint64 lastUsed = 0;
    };
    PersonalChatStatus *personalChatStatus(const QString &id);
    bool currentDismissal(const Chat &chat) const;
    void publishPersonalStatusChanges();
    QVector<Message> decodePinnedMessages(const QJsonObject &payload) const;
    void hydrateRecentUserStatuses(const QStringList &ids, quint64 generation);
    void publishPinnedMessages();
    void rememberDismissalStatus(const QString &id, std::optional<bool> dismissed, qint64 serverChatId = 0);
    void rememberRecentHistoryPreview(const QString &dialog, const QJsonObject &history);
    void resolveTaskChatTitles(QVector<Chat> &chats);
    void sendMessage(const QString &key, const QString &dialogId, const QString &text, bool task,
                     const QString &replyId = {});
    struct PendingRecentPull { QString command; QString dialog; QString chatId; QJsonObject params; QJsonObject extra; };
    QVector<PendingRecentPull> m_recentPullsAwaitingIdentity;
    QHash<QString, PersonalChatStatus> m_personalChatStatuses;
    quint64 m_statusUseOrder = 0;
    quint64 m_recentStatusGeneration = 0;
    quint64 m_taskTitleGeneration = 0;
    struct HistoryRequest { QString key; QString dialog; bool task; };
    QVector<HistoryRequest> m_historiesWaitingForIdentity;
    bool m_triedHistoryIdentity = false;
    QCache<QString, QString> m_recentTitles{2 * tunables::kPageSizeChats};
    QCache<QString, QString> m_taskChatTitles{2 * tunables::kPageSizeChats};
    QHash<QString, qint64> m_lastTypingRequest;
    QString m_pinnedDialog;
    quint64 m_pinnedGeneration = 0;
    bool m_havePinnedSnapshot = false;
    QVector<Message> m_pinnedMessages;
    QHash<QString, std::optional<Message>> m_pinnedChanges;
};

} // namespace bx
