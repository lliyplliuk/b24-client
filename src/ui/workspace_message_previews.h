#pragma once

#include "core/backend.h"
#include "ui/preview_disk_cache.h"
#include "ui/public_link_preview.h"

#include <QCache>
#include <QHash>
#include <QPersistentModelIndex>
#include <QPixmap>
#include <QPointer>
#include <QSet>

class QListWidget;
class QMenu;
class QWidget;

namespace bx {

class NotificationsPanel;
namespace ui { class MessageFiles; class TaskCardDialog; }
namespace workspace { class RowPainter; }

// The key of a preview of a link of the portal: the scope it belongs to (the chat, the task or
// the notifications) and the link itself. The scope keeps the previews of two histories apart,
// so the answer of one history does not paint another one.
struct ChatLinkKey {
    QString scope;
    QUrl url;
    bool operator==(const ChatLinkKey &other) const { return scope == other.scope && url == other.url; }
};

inline size_t qHash(const ChatLinkKey &key, size_t seed = 0)
{
    return qHash(key.scope + QLatin1Char('\n') + key.url.toString(QUrl::FullyEncoded), seed);
}

// The key of an external link preview: the scope it belongs to (the chat or the task), the
// message and the link itself. The scope keeps the previews of two chats apart, so a chat
// shows its own previews again at once when it comes back.
struct ExternalLinkKey {
    QString scope;
    QString messageId;
    QUrl url;
    bool operator==(const ExternalLinkKey &other) const
    {
        return scope == other.scope && messageId == other.messageId && url == other.url;
    }
};

inline size_t qHash(const ExternalLinkKey &key, size_t seed = 0)
{
    return qHash(key.scope + QLatin1Char('\n') + key.messageId + QLatin1Char('\n')
                     + key.url.toString(QUrl::FullyEncoded), seed);
}

class WorkspaceMessagePreviews final : public QObject {
public:
    using PublicLinkRequest = std::function<bool(const QUrl &, ui::PublicLinkPreviewFetcher::Completion)>;
    struct Workspace {
        std::function<QListWidget *()> chatMessages;
        std::function<QString()> chatId;
        std::function<QString()> chatTaskId;
        std::function<ui::TaskCardDialog *()> taskCard;
        std::function<NotificationsPanel *()> events;
        std::function<bool()> online;
        std::function<bool()> recovering;
        std::function<void(const QUrl &)> requestAvatar;
        std::function<const QPixmap *(const QUrl &)> avatar;
        std::function<void()> scheduleAvatars;
    };

    WorkspaceMessagePreviews(Backend *backend, ui::MessageFiles *files, PublicLinkRequest request,
                             Workspace workspace, QWidget *window);

    void connectBackend();
    void scheduleExternalLinkPreviews();
    void bindLinkCards(QListWidget *list, workspace::RowPainter *delegate);
    void refreshChatMediaRows();
    void loadVisibleChatPreviews();
    void addPublicLinkPreviewActions(QMenu &menu, const QPersistentModelIndex &message,
                                     const std::function<QPersistentModelIndex()> &resolve);
    void scheduleLinkPreviewLayout();
    void invalidateTaskLinkPreview(const QString &taskId);
    // The account or the access to the previews changed: the ready previews are dropped.
    void clearLinkPreviews();

private:
    bool isCurrentTaskLink(const QListWidget *history, const QUrl &url) const;
    QString scopeKey(const QListWidget *history) const;
    void requestExternalLinkPreviews(QListWidget *history, qint64 newest);
    bool needsPublicLinkPreview(QListWidget *history, const QString &id, const QUrl &url) const;
    void requestPublicLinkPreview(QListWidget *history, const QString &id, const QUrl &url);
    void loadMessageLinkPreview(const QString &href, const QString &scope);
    void refreshLinkPreviewRows();
    void restorePublicLinkPreview(const QUrl &target);
    void storePublicLinkPreview(const QUrl &target, const ui::PublicLinkMetadata &metadata);

    Backend *m_backend;
    ui::MessageFiles *m_files;
    Workspace m_workspace;
    QWidget *m_window;
    QCache<ChatLinkKey, MessageLinkPreview> m_chatLinkPreviews{300};
    QCache<ExternalLinkKey, ChatAsset> m_externalLinkPreviews{150};
    PublicLinkRequest m_publicLinkRequest;
    ui::PublicLinkPreviewFetcher *m_publicLinkFetcher = nullptr;
    QCache<QUrl, ui::PublicLinkMetadata> m_publicLinkPreviews{300};
    quint64 m_publicLinkAccountGeneration = 0;
    bool m_publicLinkPending = false;
    QPointer<QListWidget> m_externalLinkHistory;
    quint64 m_externalLinkGeneration = 0;
    // The scope of the chat or of the task whose external link previews are requested: the
    // newest message that was asked for. The previews of a scope are asked for once.
    QHash<QString, qint64> m_latestExternalLinkMessages;
    // One request of the external link previews for the whole application.
    bool m_externalLinkPending = false;
    // The links whose preview is not on the disk: the disk is not asked for them again in this
    // session.
    QSet<QUrl> m_publicLinkDiskMisses;
    QHash<ChatLinkKey, quint64> m_pendingLinkPreviews;
    int m_linkPreviewRequests = 0;
    quint64 m_lastLinkPreviewRequest = 0;
    bool m_linkPreviewLayoutQueued = false;
    bool m_linkPreviewAccess = true;
    ui::PreviewDiskCache m_diskCache;
};

} // namespace bx
