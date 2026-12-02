#include "operations.h"

#include "core/operation_catalog.h"

#include <QDebug>
#include <QUuid>
#include <iterator>

namespace bx {
namespace {

using K = OperationKind;
using P = RequestPolicy;
constexpr auto Read = OperationAccess::Read;
constexpr auto Change = OperationAccess::Change;
constexpr auto Service = OperationAccess::Service;
constexpr bool Shared = true;
constexpr bool Own = false;
constexpr bool EscapeIds = true;
constexpr QLatin1String None{};
constexpr QLatin1String Chats("chats");
constexpr QLatin1String Tasks("tasks");
constexpr QLatin1String Projects("projects");
constexpr QLatin1String Notifications("notifications");
constexpr const char *NoHint = nullptr;
constexpr const char *ResendHint = ". Проверьте историю перед повторной отправкой";
constexpr const char *ReattachHint = ". Проверьте файлы задачи перед повторным прикреплением";
constexpr const char *ResaveHint = ". Проверьте сохранённые изменения перед повтором";

// Every built-in operation chooses its policy, access, sharing, owner and hint.
constexpr OperationSpec builtin(K kind, const char *prefix, int idCount, P policy, OperationAccess access,
                                bool shared, QLatin1String owner, const char *hint, bool escapeIds = false)
{
    return OperationSpec(QLatin1String(prefix), idCount, policy, access, shared, escapeIds, owner, hint, kind);
}

// A read step inside a mutation still belongs to that mutation, so only plain reads are shared.
constexpr OperationSpec operations[] = {
    builtin(K::Unknown, "", 0, P::Required, Change, Own, None, NoHint),
    builtin(K::AttachTask, "attach-task:", 1, P::AccountScoped, Change, Own, Tasks, ReattachHint),
    builtin(K::Board, "board:", 1, P::Required, Read, Shared, Projects, NoHint),
    builtin(K::BoardColumn, "board-column:", 2, P::Required, Read, Shared, Projects, NoHint),
    builtin(K::BoardEdit, "board-edit:", 1, P::NotifyAccountChange, Change, Own, Projects, ResaveHint),
    builtin(K::Chat, "chat:", 1, P::Required, Read, Own, Chats, NoHint),
    builtin(K::ChatAssets, "chat-assets:", 3, P::Required, Read, Shared, None, NoHint),
    builtin(K::ChatBadgesSnapshot, "chat-badges-snapshot", 0, P::Optional, Read, Shared, None, NoHint),
    builtin(K::ChatFolders, "im.v2.Folder.list", 0, P::Optional, Read, Own, Chats, NoHint),
    builtin(K::ChatHistoryIdentity, "chat-history-identity", 0, P::Required, Read, Shared, Chats, NoHint),
    builtin(K::ChatHistoryRead, "chat-history-read:", 1, P::HistoryRead, Read, Shared, Chats, NoHint),
    builtin(K::ChatHistorySnapshot, "chat-history-snapshot:", 1, P::HistorySnapshot, Read, Shared, Chats, NoHint),
    builtin(K::ChatImageUpload, "chat-image-upload:", 2, P::Required, Change, Own, None, NoHint),
    builtin(K::ChatMember, "chat-member:", 1, P::Required, Change, Own, Chats, NoHint),
    builtin(K::ChatMute, "chat-mute:", 1, P::NotifyAccountChange, Change, Own, Chats, NoHint),
    builtin(K::ChatPin, "chat-pin:", 1, P::NotifyAccountChange, Change, Own, Chats, NoHint),
    builtin(K::ChatSoundSettings, "chat-sound-settings", 0, P::Required, Read, Shared, None, NoHint),
    builtin(K::ChatTyping, "chat-typing:", 1, P::Optional, Change, Own, Chats, NoHint),
    builtin(K::Chats, "chats", 0, P::Required, Read, Shared, Chats, NoHint),
    builtin(K::Checklist, "checklist:", 1, P::Required, Read, Shared, Tasks, NoHint),
    builtin(K::ChecklistWrite, "checklist-write:", 1, P::Required, Change, Own, Tasks, NoHint),
    builtin(K::ConfirmNotification, "confirm-notification", 0, P::Required, Change, Own, Notifications, NoHint),
    builtin(K::CreateChat, "create-chat", 0, P::AccountScoped, Change, Own, Chats, NoHint),
    builtin(K::CreateProject, "create-project", 0, P::NotifyAccountChange, Change, Own, Projects, NoHint),
    builtin(K::CreateSubtask, "create-subtask:", 1, P::AccountScoped, Change, Own, Tasks, NoHint),
    builtin(K::CreateTask, "create-task:", 1, P::AccountScoped, Change, Own, Tasks, NoHint),
    builtin(K::CreateTaskFromMessage, "create-task-from-message:", 2, P::Required, Change, Own, Chats, NoHint),
    builtin(K::CsrfRefresh, "csrf-refresh", 0, P::Required, Service, Own, None, NoHint),
    builtin(K::CurrentPerson, "current-person:", 1, P::Optional, Read, Shared, None, NoHint),
    builtin(K::DeleteNotification, "delete-notification", 0, P::Required, Change, Own, Notifications, NoHint),
    builtin(K::DeleteTask, "delete-task:", 1, P::Required, Change, Own, Tasks, NoHint),
    builtin(K::ForwardMessage, "forward-message:", 2, P::Required, Change, Own, Chats, NoHint),
    builtin(K::GanttLinks, "gantt-links:", 1, P::Required, Read, Shared, Tasks, NoHint),
    builtin(K::InvalidMessageReaction, "message-reaction", 0, P::Required, Change, Own, Chats, NoHint),
    builtin(K::LinkPreview, "link-preview:", 1, P::Optional, Read, Shared, None, NoHint, EscapeIds),
    builtin(K::LinkPreviewChatAssets, "link-preview:chat-assets:", 1, P::Optional, Read, Shared, None, NoHint),
    builtin(K::LinkPreviewStage, "link-preview:stage:", 1, P::Optional, Read, Shared, Projects, NoHint),
    builtin(K::MessageAction, "message-action:", 2, P::Required, Change, Own, Chats, NoHint),
    builtin(K::MessageContext, "message-context:", 2, P::Required, Read, Shared, None, NoHint),
    builtin(K::MessageEdit, "message-edit:", 2, P::Required, Change, Own, Chats, NoHint),
    builtin(K::MessageFileDownload, "message-file-download", 0, P::Required, Read, Own, None, NoHint),
    builtin(K::MessagePoll, "message-poll:", 1, P::Optional, Read, Own, Chats, NoHint),
    builtin(K::MessageVote, "message-vote:", 1, P::Required, Change, Own, Chats, NoHint),
    builtin(K::MessageReaction, "message-reaction:", 3, P::Required, Change, Own, Chats, NoHint),
    builtin(K::MessageViewers, "message-viewers:", 1, P::Optional, Read, Shared, None, NoHint),
    builtin(K::NotificationBatch, "notification-batch:", 2, P::Required, Change, Own, Notifications, NoHint),
    builtin(K::NotificationSettings, "notification-settings", 0, P::Required, Read, Shared, None, NoHint),
    builtin(K::NotificationSettingsUpdate, "notification-settings-update", 0, P::Required, Change, Own, None, NoHint),
    builtin(K::Notifications, "notifications", 0, P::Required, Read, Shared, Notifications, NoHint),
    builtin(K::NotificationsOlder, "notifications-older", 0, P::Required, Read, Shared, Notifications, NoHint),
    builtin(K::OlderChat, "older-chat:", 3, P::Required, Read, Shared, Chats, NoHint),
    builtin(K::Person, "person:", 1, P::AccountScoped, Read, Shared, None, NoHint),
    builtin(K::Pins, "pins:", 1, P::Required, Read, Shared, Chats, NoHint),
    builtin(K::PortalStatus, "portal-status", 0, P::Required, Read, Shared, None, NoHint),
    builtin(K::PortalStatusBootstrap, "portal-status-bootstrap", 0, P::Optional, Read, Shared, None, NoHint),
    builtin(K::PortalStatusUpdate, "portal-status-update", 0, P::Required, Change, Own, None, NoHint),
    builtin(K::ProjectFiles, "project-files:", 2, P::Optional, Read, Shared, Projects, NoHint),
    builtin(K::ProjectMembers, "project-members:", 1, P::Optional, Read, Shared, Projects, NoHint),
    builtin(K::ProjectPageFallback, "project-page-fallback", 0, P::Optional, Read, Shared, Projects, NoHint),
    builtin(K::ProjectPin, "project-pin:", 1, P::NotifyAccountChange, Change, Own, Projects, NoHint),
    builtin(K::ProjectPinIdentity, "project-pin-identity", 0, P::Optional, Read, Shared, Projects, NoHint),
    builtin(K::ProjectStages, "project-stages:", 1, P::Required, Read, Shared, Projects, NoHint),
    builtin(K::ProjectTaskChats, "project-task-chats:", 1, P::Required, Read, Shared, Projects, NoHint),
    builtin(K::ProjectUnreadDialogs, "project-unread:dialogs", 0, P::Optional, Read, Shared, Projects, NoHint),
    builtin(K::ProjectUnreadTasks, "project-unread:tasks", 0, P::Optional, Read, Shared, Projects, NoHint),
    builtin(K::Projects, "projects", 0, P::Required, Read, Own, Projects, NoHint),
    builtin(K::Push, "push", 0, P::Required, Service, Own, None, NoHint),
    builtin(K::ReadAllNotifications, "read-all-notifications", 0, P::Required, Change, Own, Notifications, NoHint),
    builtin(K::ReadNotification, "read-notification", 0, P::Required, Change, Own, Notifications, NoHint),
    builtin(K::ReadNotifications, "read-notifications", 0, P::Required, Change, Own, Notifications, NoHint),
    builtin(K::ReadVisibleAnchors, "read-visible:anchors:", 1, P::Optional, Change, Own, None, NoHint),
    builtin(K::ReadVisibleMessages, "read-visible:messages:", 1, P::Optional, Change, Own, None, NoHint),
    builtin(K::RecentUserStatus, "recent-user-status", 0, P::Optional, Read, Shared, Chats, NoHint),
    builtin(K::SearchChat, "search-chat:", 1, P::Required, Read, Shared, Chats, NoHint),
    builtin(K::SearchChats, "search-chats:", 1, P::Required, Read, Shared, Chats, NoHint),
    builtin(K::SearchNotifications, "search-notifications:", 1, P::Required, Read, Shared, Notifications, NoHint),
    builtin(K::SearchPeople, "search-people:", 1, P::Optional, Read, Shared, None, NoHint),
    builtin(K::SearchProjectTasks, "search-project-tasks:", 1, P::NotifyAccountChange, Read, Shared, Projects, NoHint),
    builtin(K::SearchTaskChat, "search-task-chat:", 1, P::Required, Read, Shared, Chats, NoHint),
    builtin(K::SearchTaskChats, "search-task-chats:", 1, P::Required, Read, Shared, Chats, NoHint),
    builtin(K::SendChat, "send:chat:", 1, P::NotifyAccountChange, Change, Own, Chats, ResendHint),
    builtin(K::SendTask, "send:task:", 1, P::NotifyAccountChange, Change, Own, Chats, ResendHint),
    builtin(K::SessionKeepalive, "session-keepalive", 0, P::Optional, Service, Shared, None, NoHint),
    builtin(K::SessionRecovery, "session-recovery", 0, P::Required, Service, Own, None, NoHint),
    builtin(K::SettingsIdentity, "settings-identity", 0, P::Optional, Read, Shared, Chats, NoHint),
    builtin(K::Subtasks, "subtasks:", 1, P::Required, Read, Shared, Tasks, NoHint),
    builtin(K::Task, "task:", 1, P::Required, Read, Shared, Tasks, NoHint),
    builtin(K::TaskCardAction, "task-card-action:", 2, P::Required, Change, Own, Tasks, NoHint),
    builtin(K::TaskCardRead, "task-card-read:", 2, P::Required, Read, Own, Tasks, NoHint),
    builtin(K::TaskChatTitles, "task-chat-titles", 0, P::Required, Read, Shared, Chats, NoHint),
    builtin(K::TaskChatTitlesRequest, "task-chat-titles:", 2, P::Required, Read, Shared, Chats, NoHint),
    builtin(K::TaskChats, "task-chats", 0, P::Required, Read, Shared, Chats, NoHint),
    builtin(K::TaskDetails, "task-details:", 1, P::Optional, Read, Shared, Tasks, NoHint),
    builtin(K::TaskFiles, "task-files:", 1, P::Required, Read, Shared, Tasks, NoHint),
    builtin(K::TaskHistory, "task-history:", 1, P::Optional, Read, Shared, Tasks, NoHint),
    builtin(K::TaskMessages, "task-messages:", 1, P::Required, Read, Shared, Chats, NoHint),
    builtin(K::Timeline, "timeline:", 1, P::Required, Read, Shared, Projects, NoHint),
    builtin(K::UpdateTask, "update-task:", 1, P::Required, Change, Own, Tasks, ResaveHint),
    builtin(K::UploadChat, "upload-chat:", 1, P::NotifyAccountChange, Change, Own, None, ResendHint),
    builtin(K::UploadTaskChat, "upload-task-chat:", 1, P::NotifyAccountChange, Change, Own, None, ResendHint),
    builtin(K::Workday, "workday", 0, P::Required, Read, Own, None, NoHint),
    builtin(K::WorkdayChange, "workday-change", 0, P::Required, Change, Own, None, NoHint),
    builtin(K::WorktimeExport, "worktime-export:", 1, P::Required, Change, Own, None, NoHint),
    builtin(K::WorktimeSheet, "worktime-sheet:", 1, P::Required, Read, Own, None, NoHint),
};

constexpr bool completeCatalog()
{
    if (std::size(operations) != static_cast<size_t>(OperationKind::Count))
        return false;
    for (size_t i = 0; i < std::size(operations); ++i) {
        if (static_cast<size_t>(operations[i].kind) != i)
            return false;
    }
    return true;
}
static_assert(completeCatalog());

} // namespace

const OperationSpec &operationSpec(OperationKind kind)
{
    if (kind <= OperationKind::Unknown || kind >= OperationKind::Count)
        return operations[0];
    return operations[static_cast<size_t>(kind)];
}

QString operationKey(OperationKind kind, const QStringList &ids)
{
    if (kind <= OperationKind::Unknown || kind >= OperationKind::Count)
        return {};
    const auto &spec = operations[static_cast<size_t>(kind)];
    if (ids.size() != spec.idCount) {
        qWarning("operationKey: %s expected %d ids, got %lld", spec.prefix.data(), spec.idCount,
                 static_cast<long long>(ids.size()));
        Q_ASSERT_X(ids.size() == spec.idCount, "operationKey", "wrong number of identifiers");
        // Invalid keys must stay distinct in the transport's in-flight request map.
        return QStringLiteral("!invalid-operation:") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    return OperationCatalog::key(spec, ids);
}

ParsedOperation parseOperation(const QString &key)
{
    return OperationCatalog::builtin().parse(key);
}

QString operationName(OperationKind kind)
{
    if (kind <= OperationKind::Unknown || kind >= OperationKind::Count)
        return {};
    const auto prefix = operations[static_cast<size_t>(kind)].prefix;
    const auto separator = prefix.indexOf(QLatin1Char(':'));
    return (separator < 0 ? prefix : prefix.first(separator)).toString();
}

RequestPolicy defaultRequestPolicy(OperationKind kind)
{
    if (kind < OperationKind::Unknown || kind >= OperationKind::Count)
        return RequestPolicy::Required;
    return operations[static_cast<size_t>(kind)].policy;
}

QString operationErrorHint(OperationKind kind)
{
    return operationSpec(kind).hint();
}

} // namespace bx
