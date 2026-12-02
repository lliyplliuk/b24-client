#pragma once

#include <QStringList>

namespace bx {

enum class OperationKind {
    Unknown,
    AttachTask,
    Board,
    BoardColumn,
    BoardEdit,
    Chat,
    ChatAssets,
    ChatBadgesSnapshot,
    ChatFolders,
    ChatHistoryIdentity,
    ChatHistoryRead,
    ChatHistorySnapshot,
    ChatImageUpload,
    ChatMember,
    ChatMute,
    ChatPin,
    ChatSoundSettings,
    ChatTyping,
    Chats,
    Checklist,
    ChecklistWrite,
    ConfirmNotification,
    CreateChat,
    CreateProject,
    CreateSubtask,
    CreateTask,
    CreateTaskFromMessage,
    CsrfRefresh,
    CurrentPerson,
    DeleteNotification,
    DeleteTask,
    ForwardMessage,
    GanttLinks,
    InvalidMessageReaction,
    LinkPreview,
    LinkPreviewChatAssets,
    LinkPreviewStage,
    MessageAction,
    MessageContext,
    MessageEdit,
    MessageFileDownload,
    MessagePoll,
    MessageVote,
    MessageReaction,
    MessageViewers,
    NotificationBatch,
    NotificationSettings,
    NotificationSettingsUpdate,
    Notifications,
    NotificationsOlder,
    OlderChat,
    Person,
    Pins,
    PortalStatus,
    PortalStatusBootstrap,
    PortalStatusUpdate,
    ProjectFiles,
    ProjectMembers,
    ProjectPageFallback,
    ProjectPin,
    ProjectPinIdentity,
    ProjectStages,
    ProjectTaskChats,
    ProjectUnreadDialogs,
    ProjectUnreadTasks,
    Projects,
    Push,
    ReadAllNotifications,
    ReadNotification,
    ReadNotifications,
    ReadVisibleAnchors,
    ReadVisibleMessages,
    RecentUserStatus,
    SearchChat,
    SearchChats,
    SearchNotifications,
    SearchPeople,
    SearchProjectTasks,
    SearchTaskChat,
    SearchTaskChats,
    SendChat,
    SendTask,
    SessionKeepalive,
    SessionRecovery,
    SettingsIdentity,
    Subtasks,
    Task,
    TaskCardAction,
    TaskCardRead,
    TaskChatTitles,
    TaskChatTitlesRequest,
    TaskChats,
    TaskDetails,
    TaskFiles,
    TaskHistory,
    TaskMessages,
    Timeline,
    UpdateTask,
    UploadChat,
    UploadTaskChat,
    Workday,
    WorkdayChange,
    WorktimeExport,
    WorktimeSheet,
    Count
};

enum class RequestPolicy {
    Required,
    Optional,
    AccountScoped,        // Use a separate in-flight key per account revision.
    NotifyAccountChange,  // Release a busy UI control when its request becomes stale.
    HistorySnapshot,
    HistoryRead
};

struct OperationSpec; // core/operation_catalog.h

struct ParsedOperation {
    OperationKind kind = OperationKind::Unknown;
    QStringList ids;
    const OperationSpec *spec = nullptr; // nullptr — the key matches no catalog entry
};

// The catalog entry of a built-in operation; Unknown and out-of-range kinds get the Unknown entry.
const OperationSpec &operationSpec(OperationKind kind);

QString operationKey(OperationKind kind, const QStringList &ids = {});
inline QString operationKey(OperationKind kind, const QString &id)
{
    return operationKey(kind, QStringList{id});
}
inline QString operationKey(OperationKind kind, const QString &first, const QString &second)
{
    return operationKey(kind, QStringList{first, second});
}
inline QString operationKey(OperationKind kind, const QString &first, const QString &second, const QString &third)
{
    return operationKey(kind, QStringList{first, second, third});
}
ParsedOperation parseOperation(const QString &key);
QString operationName(OperationKind kind);
RequestPolicy defaultRequestPolicy(OperationKind kind);
QString operationErrorHint(OperationKind kind);

} // namespace bx
