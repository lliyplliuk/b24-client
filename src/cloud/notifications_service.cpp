#include "cloud/notifications_service.h"
#include "cloud/cloud_chat_metadata.h"
#include "cloud/cloud_notification_links.h"
#include "cloud/cloud_rows.h"
#include "core/notification_targets.h"
#include "core/origin_guard.h"
#include "core/tunables.h"

#include <QSet>
#include <algorithm>
#include <limits>
#include <utility>

namespace bx {
using namespace cloud_rows;

const QString notificationsOp = operationKey(OperationKind::Notifications);
const QString olderNotificationsOp = operationKey(OperationKind::NotificationsOlder);
constexpr int maxNotifications = 100;
constexpr int notificationPageSize = 50;

static qsizetype notificationHistoryLimit(int olderPages)
{
    constexpr auto maxPages = (std::numeric_limits<qsizetype>::max() - maxNotifications) / notificationPageSize;
    return maxNotifications + qMin<qsizetype>(olderPages, maxPages) * notificationPageSize;
}

void NotificationsService::trimNotificationHistory(QVector<Notification> &notices, int olderPages)
{
    if (notices.size() <= maxNotifications)
        return;
    const auto historyLimit = notificationHistoryLimit(olderPages);
    qsizetype ordinary = 0;
    qsizetype visible = 0;
    notices.removeIf([&](const Notification &notice) {
        return notice.ordinaryChatMessage ? ++ordinary > maxNotifications : ++visible > historyLimit;
    });
}

static QString notificationRequestKey(quint64 scopeRevision, const QString &key)
{
    return operationKey(OperationKind::NotificationBatch, QString::number(scopeRevision), key);
}

QString NotificationsService::noticeAuthorId(const QJsonObject &notice, const QJsonObject &outer)
{
    QString author;
    for (const auto *source : {&notice, &outer}) {
        for (const auto *key : {"author_id", "authorId", "AUTHOR_ID"}) {
            const auto value = source->value(QLatin1String(key));
            if (value.isUndefined())
                continue;
            const auto id = numericId(string(value));
            if (id.isEmpty() || (!author.isEmpty() && author != id))
                return {};
            author = id;
        }
    }
    return author;
}

QString NotificationsService::noticeAuthorName(const QString &id, const QJsonValue &users)
{
    if (id.isEmpty())
        return {};
    const auto matchedName = [&id](const QJsonObject &user) {
        auto matches = false;
        for (const auto *key : {"id", "ID"}) {
            const auto value = user.value(QLatin1String(key));
            if (!value.isUndefined()) {
                if (numericId(string(value)) != id)
                    return QString();
                matches = true;
            }
        }
        return matches ? userName(user) : QString();
    };
    if (users.isArray()) {
        for (const auto &item : users.toArray())
            if (const auto name = matchedName(item.toObject()); !name.isEmpty())
                return name;
        return {};
    }
    const auto object = users.toObject();
    return matchedName(object.contains(id) ? object.value(id).toObject() : object);
}

NotificationsService::NotificationsService(NotificationsHost &host, const ChatTimeline &timeline, PortalHttp &http, QObject *parent)
    : QObject(parent), m_host(host), m_timeline(timeline), m_portalHttp(http)
{
}

QString NotificationsService::historyRequestKey() const
{
    return notificationRequestKey(m_host.accountScopeRevision(), notificationsOp);
}

void NotificationsService::handleCallInvite(const IncomingCall &call)
{
    if (call.id.isEmpty() || m_pendingCalls.contains(call.id)
        || (!call.callerId.isEmpty() && call.callerId == m_host.currentUserId()))
        return;
    auto identified = call;
    if (identified.callerName.isEmpty())
        identified.callerName = m_host.recentTitle(call.callerId, QStringLiteral("Неизвестный абонент"));
    const auto generation = ++m_nextCallGeneration;
    m_pendingCalls.insert(call.id, {identified, generation});
    // Safety net when the end event is lost; an approved limit (see core/tunables.h).
    auto *safety = new QTimer(this);
    safety->setObjectName(QStringLiteral("call-safety-timer"));
    safety->setSingleShot(true);
    safety->setInterval(tunables::kIncomingCallSafetyMs);
    connect(safety, &QTimer::timeout, this, [this, id = call.id] { handleCallEnd(id, true); });
    m_pendingCalls[call.id].safety = safety;
    safety->start();
    // A replay may contain both invite and finish in the same Pull batch.
    QMetaObject::invokeMethod(this, [this, id = call.id, generation] {
        auto it = m_pendingCalls.find(id);
        if (it == m_pendingCalls.end() || it->generation != generation || it->presentation != CallPresentation::Queued)
            return;
        it->presentation = CallPresentation::Visible;
        const auto call = it->call;
        emit incomingCall(call, m_host.initialStatusPending() || m_host.popupPortalStatus() == QLatin1String("dnd"));
    }, Qt::QueuedConnection);
}

void NotificationsService::dismissCall(const QString &id, bool answeredInBrowser)
{
    auto it = m_pendingCalls.find(id);
    if (it == m_pendingCalls.end()) {
        emit incomingCallEnded(id);
        return;
    }
    // The user took the call in the browser, so a finish that follows a lost answer is not a miss.
    it->answered = it->answered || answeredInBrowser;
    if (it->safety)
        it->safety->stop();
    if (std::exchange(it->presentation, CallPresentation::Dismissed) == CallPresentation::Visible)
        emit incomingCallEnded(id);
}

void NotificationsService::handleCallEnd(const QString &id, bool missed)
{
    const auto pending = m_pendingCalls.take(id);
    if (pending.call.id.isEmpty())
        return;
    if (pending.safety) pending.safety->deleteLater();
    if (pending.presentation == CallPresentation::Visible)
        emit incomingCallEnded(id);
    if (!missed || pending.answered || std::any_of(m_notifications.cbegin(), m_notifications.cend(), [&id](const Notification &entry) {
            return entry.missedCallId == id;
        }))
        return;
    Notification notice{QStringLiteral("push:missed-call:") + id, QStringLiteral("call"),
                        QStringLiteral("Пропущенный звонок"), pending.call.callerName, QDateTime::currentDateTime()};
    notice.missedCallId = id;
    if (!pending.call.dialogId.isEmpty())
        notice.targets.append({NotificationTargetKind::Chat, pending.call.dialogId, {}, {}, QStringLiteral("Открыть чат")});
    prepareNotificationDisplay(notice);
    m_notifications.prepend(notice);
    trimNotificationHistory(m_notifications, m_notificationOlderPages);
    emit notificationsLoaded(m_notifications);
}

// The portal's own missed-call row replaces ours; call metadata arrives just before the IM event creates the row.
void NotificationsService::adoptPortalMissedCall()
{
    if (m_portalMissedCallId.isEmpty() || m_notifications.isEmpty() || m_notifications.first().id != m_portalCallNoticeId)
        return;
    auto &row = m_notifications.first();
    row.missedCallId = std::exchange(m_portalMissedCallId, {});
    row.ordinaryChatMessage = false;
    const auto callId = row.missedCallId;
    const auto rowId = std::exchange(m_portalCallNoticeId, {});
    m_notifications.removeIf([&](const Notification &other) { return other.id != rowId && other.missedCallId == callId; });
    handleCallEnd(callId, false);
}

void NotificationsService::observePortalNotice(const QString &command, const QJsonObject &params)
{
    m_portalCallNoticeId.clear();
    m_portalMissedCallId.clear();
    const bool message = command == QLatin1String("message") || command == QLatin1String("messageChat");
    const auto record = params.value(message ? QStringLiteral("message") : QStringLiteral("notify")).toObject();
    const auto nestedId = numericId(field(record, {"id"}));
    const auto outerId = numericId(field(params, {"id"}));
    if (!message && !nestedId.isEmpty() && !outerId.isEmpty() && nestedId != outerId)
        return;
    const auto id = message || outerId.isEmpty() ? nestedId : outerId;
    if (id.isEmpty())
        return;
    auto details = record.value(QStringLiteral("params")).toObject();
    if (!message && details.isEmpty())
        details = params.value(QStringLiteral("params")).toObject();
    m_portalMissedCallId = missedCallId(details, !message);
    if (!m_portalMissedCallId.isEmpty())
        m_portalCallNoticeId = message ? QStringLiteral("message:") + id : id;
}

QString NotificationsService::missedCallId(const QJsonObject &params, bool notification)
{
    const bool callMessage = field(params, {"COMPONENT_ID", "componentId"}).compare(
        QLatin1String("CallMessage"), Qt::CaseInsensitive) == 0;
    if (!callMessage && !notification)
        return {};
    const auto details = callMessage ? oneOf(params, {"COMPONENT_PARAMS", "componentParams"}).toObject() : params;
    if (field(details, {"MESSAGE_TYPE", "messageType"}).compare(QLatin1String("MISSED"), Qt::CaseInsensitive) != 0)
        return {};
    return numericId(field(details, {"CALL_ID", "callId"}));
}

void NotificationsService::reset()
{
    const bool pagingVisible = m_loadingOlderNotifications || m_notificationOlderCursor.id > 0;
    m_portalCallNoticeId.clear();
    m_portalMissedCallId.clear();
    const auto pendingCalls = std::exchange(m_pendingCalls, {});
    for (const auto &pending : pendingCalls) {
        if (pending.safety) pending.safety->deleteLater();
        if (pending.presentation == CallPresentation::Visible)
            emit incomingCallEnded(pending.call.id);
    }
    m_notifications.clear();
    m_notificationSearchRows.clear();
    m_notificationSearchQuery.clear();
    m_notificationMutations.clear();
    m_notificationRevision = 0;
    m_notificationOlderCursor = {};
    m_notificationOlderPages = 0;
    m_loadingOlderNotifications = false;
    m_pendingInitialAlerts.clear();
    m_pendingChatPopups.clear();
    m_seenChatPopups.clear();
    m_chatPopupHistory = {};
    m_taskPopupHistory = {};
    if (pagingVisible)
        publishNotificationHistoryPageState();
}

void NotificationsService::requestNotifications()
{
    QUrlQuery parameters;
    parameters.addQueryItem(QStringLiteral("LIMIT"), QString::number(notificationPageSize));
    parameters.addQueryItem(QStringLiteral("CONVERT_TEXT"), QStringLiteral("Y"));
    notificationBatch(QStringLiteral("im.notify.get"), parameters, notificationsOp,
                      [this, revision = m_notificationRevision](QJsonValue result) {
        const auto response = result.toObject();
        const auto rows = response.value(QStringLiteral("notifications"));
        if (!rows.isArray())
            return m_host.failShape(notificationsOp);

        const auto page = rows.toArray();
        if (m_notificationOlderPages == 0 && !m_loadingOlderNotifications)
            m_notificationOlderCursor = notificationCursor(page);
        publishNotificationPage(decodeNotifications(page, response.value(QStringLiteral("users")), revision));
    });
}

void NotificationsService::requestOlderNotifications()
{
    const auto cursor = m_notificationOlderCursor;
    if (!m_host.started() || m_loadingOlderNotifications || cursor.id <= 0)
        return;
    m_loadingOlderNotifications = true;
    publishNotificationHistoryPageState();
    QUrlQuery parameters;
    parameters.addQueryItem(QStringLiteral("LIMIT"), QString::number(notificationPageSize));
    parameters.addQueryItem(QStringLiteral("CONVERT_TEXT"), QStringLiteral("Y"));
    parameters.addQueryItem(QStringLiteral("LAST_ID"), QString::number(cursor.id));
    parameters.addQueryItem(QStringLiteral("LAST_TYPE"), QString::number(cursor.type));
    notificationBatch(QStringLiteral("im.notify.get"), parameters, olderNotificationsOp,
                      [this, cursor, revision = m_notificationRevision](QJsonValue result) {
        const auto response = result.toObject();
        const auto rows = response.value(QStringLiteral("notifications"));
        if (!rows.isArray())
            return m_host.failShape(olderNotificationsOp);
        const auto page = rows.toArray();
        const auto next = notificationCursor(page);
        const bool advances = next.id > 0 && ((next.type == cursor.type && next.id < cursor.id)
            || (cursor.type == 1 && next.type == 3));
        m_notificationOlderCursor = advances ? next : NotificationCursor{};
        if (m_notificationOlderPages < std::numeric_limits<int>::max())
            ++m_notificationOlderPages;
        m_loadingOlderNotifications = false;
        publishNotificationPage(decodeNotifications(page, response.value(QStringLiteral("users")), revision));
    });
}

void NotificationsService::searchNotifications(const QString &query)
{
    const auto operation = operationKey(OperationKind::SearchNotifications, query);
    if (query.size() < 3 || query.size() > 200)
        return m_host.failShape(operation);
    if (m_notificationSearchQuery != query)
        m_notificationSearchRows.clear();
    m_notificationSearchQuery = query;
    QUrlQuery parameters;
    // The batch command is decoded again to build REST query parameters. Encode
    // separators in the literal search term before constructing the command.
    parameters.setQuery(QStringLiteral("SEARCH_TEXT=") + QString::fromLatin1(QUrl::toPercentEncoding(query)));
    notificationBatch(QStringLiteral("im.notify.history.search"), parameters, operation,
                      [this, query, operation, revision = m_notificationRevision](QJsonValue result) {
        if (query != m_notificationSearchQuery)
            return;
        const auto response = result.toObject();
        const auto rows = response.value(QStringLiteral("notifications"));
        if (!rows.isArray())
            return m_host.failShape(operation);
        m_notificationSearchRows = decodeNotifications(rows.toArray(), response.value(QStringLiteral("users")), revision);
        emit notificationsFound(query, m_notificationSearchRows);
    });
}

void NotificationsService::markNotificationRead(const QString &id)
{
    const auto operation = operationKey(OperationKind::ReadNotification);
    if (id.isEmpty() || numericId(id) != id)
        return m_host.failShape(operation);
    QUrlQuery parameters;
    parameters.addQueryItem(QStringLiteral("ID"), id);
    parameters.addQueryItem(QStringLiteral("ACTION"), QStringLiteral("Y"));
    parameters.addQueryItem(QStringLiteral("ONLY_CURRENT"), QStringLiteral("Y"));
    notificationBatch(QStringLiteral("im.notify.read"), parameters, operation,
                      [this, id, operation, started = m_notificationRevision](QJsonValue result) {
        if (result != true && result.toObject().value(QStringLiteral("result")) != true)
            return m_host.failShape(operation);
        updateNotificationReadState({id}, true, started);
        emit notificationActionFinished(operation);
    });
}

void NotificationsService::markNotificationsRead(const QStringList &ids)
{
    if (ids.isEmpty())
        return;
    const auto operation = operationKey(OperationKind::ReadNotifications);
    QStringList selected;
    QStringList local;
    QSet<QString> seen;
    QUrlQuery parameters;
    for (const auto &id : ids) {
        if (id.isEmpty() || seen.contains(id))
            continue;
        seen.insert(id);
        if (isLocalNotificationId(id)) {
            const auto known = std::any_of(m_notifications.cbegin(), m_notifications.cend(), [&id](const Notification &item) {
                return item.id == id;
            });
            if (known)
                local.append(id);
            continue;
        }
        if (numericId(id) != id)
            continue;
        selected.append(id);
        parameters.addQueryItem(QStringLiteral("IDS[]"), id);
        if (selected.size() == maxNotifications)
            break;
    }
    if (selected.isEmpty() && local.isEmpty())
        return m_host.failShape(operation);
    updateNotificationReadState(local, true);
    if (selected.isEmpty()) {
        emit notificationActionFinished(operation);
        return;
    }
    parameters.addQueryItem(QStringLiteral("ACTION"), QStringLiteral("Y"));
    auto keyIds = selected;
    keyIds.sort();
    const auto requestKey = operation + QLatin1Char(':') + keyIds.join(QLatin1Char(','));
    notificationBatch(QStringLiteral("im.notify.read.list"), parameters, operation,
                      [this, operation, selected = std::move(selected), started = m_notificationRevision](QJsonValue result) {
        if (result != true)
            return m_host.failShape(operation);
        updateNotificationReadState(selected, true, started);
        emit notificationActionFinished(operation);
    }, requestKey);
}

void NotificationsService::markAllNotificationsRead()
{
    const auto operation = operationKey(OperationKind::ReadAllNotifications);
    QStringList snapshot;
    for (const auto *source : {&m_notifications, &m_notificationSearchRows})
        for (const auto &item : *source)
            if (!item.read && !snapshot.contains(item.id))
                snapshot.append(item.id);
    notificationBatch(QStringLiteral("im.notify.read.all"), {}, operation,
                      [this, operation, snapshot, started = m_notificationRevision](QJsonValue result) {
        if (result.toObject().value(QStringLiteral("result")) != true)
            return m_host.failShape(operation);
        updateNotificationReadState(snapshot, true, started);
        emit notificationActionFinished(operation);
    });
}

void NotificationsService::deleteNotification(const QString &id)
{
    const auto operation = operationKey(OperationKind::DeleteNotification);
    if (id.isEmpty() || numericId(id) != id)
        return m_host.failShape(operation);
    QUrlQuery parameters;
    parameters.addQueryItem(QStringLiteral("ID"), id);
    notificationBatch(QStringLiteral("im.notify.delete"), parameters, operation, [this, id, operation](QJsonValue result) {
        if (result != true)
            return m_host.failShape(operation);
        removeNotification(id);
        emit notificationActionFinished(operation);
    });
}

KeyboardButtons NotificationsService::decodeNoticeButtons(const QJsonValue &json)
{
    auto buttons = decodeKeyboardButtons(json);
    // Portal notification keyboards carry the answer as COMMAND_PARAMS "<notifyId>|<VALUE>".
    for (auto &button : buttons)
        if (button.value.isEmpty() && button.command == QLatin1String("notifyConfirm"))
            button.value = button.commandParams.section(QLatin1Char('|'), -1);
    return buttons;
}

void NotificationsService::confirmNotification(const QString &id, const QString &value)
{
    const auto operation = operationKey(OperationKind::ConfirmNotification);
    if (id.isEmpty() || numericId(id) != id || value.isEmpty())
        return m_host.failShape(operation);
    QUrlQuery parameters;
    // The research accepts both ID and NOTIFY_ID for im.notify.confirm; ID matches the other im.notify.* calls here.
    parameters.addQueryItem(QStringLiteral("ID"), id);
    parameters.addQueryItem(QStringLiteral("NOTIFY_VALUE"), value);
    notificationBatch(QStringLiteral("im.notify.confirm"), parameters, operation, [this, id, operation](QJsonValue result) {
        // Success is `true` or an object (e.g. {"result_message": [...]}); the exact shape is
        // to be confirmed by the owner's live portal check. Anything else is a failure.
        if (result != true && !result.isObject())
            return m_host.failShape(operation);
        for (auto *source : {&m_notifications, &m_notificationSearchRows})
            for (auto &item : *source)
                if (item.id == id)
                    item.buttons.clear();
        updateNotificationReadState({id}, true);
        const auto mutation = m_notificationMutations.find(id);
        if (mutation != m_notificationMutations.end())
            mutation->answered = true;
        else
            m_notificationMutations.insert(id, {++m_notificationRevision, true, false, true});
        emit notificationButtonsAnswered(id);
        emit notificationActionFinished(operation);
    }, operation + QLatin1Char(':') + id);
}

void NotificationsService::handleNotificationStatePull(const QString &command, const QJsonObject &params)
{
    const bool remove = command == QLatin1String("notifyConfirm") || command == QLatin1String("notifyDelete");
    if (remove) {
        removeNotification(numericId(field(params, {"id"})));
    } else {
        QStringList ids;
        for (const auto value : params.value(QStringLiteral("list")).toArray()) {
            const auto id = numericId(string(value));
            if (!id.isEmpty())
                ids.append(id);
        }
        updateNotificationReadState(ids, command == QLatin1String("notifyRead"));
    }
    emit notificationsLoaded(m_notifications);
}

void NotificationsService::notificationBatch(const QString &method, const QUrlQuery &parameters,
                                     const QString &operation, std::function<void(QJsonValue)> onResult,
                                     const QString &requestKey)
{
    auto command = method;
    if (!parameters.isEmpty())
        command += QLatin1Char('?') + parameters.toString(QUrl::FullyEncoded);
    const auto url = OriginGuard(m_host.portalOrigin()).resolve(QStringLiteral("/rest/batch.json"));
    m_portalHttp.webRequest(url, {{QStringLiteral("halt"), QStringLiteral("0")},
                     {QStringLiteral("cmd[notify]"), command}},
               operation, QStringLiteral("result"),
               [this, operation, onResult = std::move(onResult)](QJsonValue batch) {
        const auto result = batch.toObject().value(QStringLiteral("result")).toObject().value(QStringLiteral("notify"));
        if (result.isUndefined() || result.isNull())
            return m_host.failShape(operation);
        onResult(result);
    }, notificationRequestKey(m_host.accountScopeRevision(), requestKey.isEmpty() ? operation : requestKey));
}

QVector<Notification> NotificationsService::decodeNotifications(const QJsonArray &rows, const QJsonValue &users,
                                                         quint64 requestedAt) const
{
    QVector<Notification> items;
    QSet<QString> ids;
    for (const auto row : rows) {
        if (items.size() == maxNotifications)
            break;
        const auto item = row.toObject();
        const auto id = numericId(field(item, {"id"}));
        if (id.isEmpty() || ids.contains(id))
            continue;
        const auto version = m_notificationMutations.constFind(id);
        const bool newer = version != m_notificationMutations.cend() && version->revision > requestedAt;
        if (newer && version->removed)
            continue;
        ids.insert(id);
        const auto title = notificationDisplayText(field(item, {"notify_title"}));
        Notification notice{id, field(item, {"notify_module"}),
                            title.isEmpty() ? QStringLiteral("Уведомление Битрикс24") : title, {},
                            date(item.value(QStringLiteral("date"))),
                            newer ? version->read : field(item, {"notify_read"}) == QLatin1String("Y")};
        const auto authorId = noticeAuthorId(item);
        decodeNotificationContent(notice, m_host.portalOrigin(), field(item, {"text"}),
                                  item.value(QStringLiteral("params")).toObject(),
                                  authorId, noticeAuthorName(authorId, users),
                                  {field(item, {"notify_tag", "tag"}), field(item, {"notify_sub_tag", "sub_tag", "subTag"})});
        notice.buttons = decodeNoticeButtons(item.contains(QStringLiteral("notify_buttons"))
                                                 ? item.value(QStringLiteral("notify_buttons"))
                                                 : item.value(QStringLiteral("buttons")));
        if (newer && version->answered)
            notice.buttons.clear();
        notice.missedCallId = missedCallId(item.value(QStringLiteral("params")).toObject(), true);
        items.append(std::move(notice));
    }
    return items;
}

NotificationsService::NotificationCursor NotificationsService::notificationCursor(const QJsonArray &rows)
{
    if (rows.size() != notificationPageSize)
        return {};
    const auto tail = rows.last().toObject();
    const auto id = numericId(field(tail, {"id"})).toLongLong();
    const int type = field(tail, {"notify_type"}).toInt();
    if (id <= 0 || (type != 1 && type != 2 && type != 4))
        return {};
    return {id, type == 1 ? 1 : 3};
}

void NotificationsService::publishNotificationHistoryPageState()
{
    const bool more = m_notificationOlderCursor.id > 0;
    emit notificationHistoryPageStateChanged(more, m_loadingOlderNotifications);
}

void NotificationsService::publishNotificationPage(QVector<Notification> items)
{
    QSet<QString> ids;
    QSet<QString> callIds;
    for (const auto &item : std::as_const(items)) {
        ids.insert(item.id);
        if (!item.missedCallId.isEmpty())
            callIds.insert(item.missedCallId);
    }
    for (const auto &live : std::as_const(m_notifications)) {
        if (!ids.contains(live.id) && !callIds.contains(live.missedCallId)) {
            ids.insert(live.id);
            items.append(live);
        }
    }
    std::stable_sort(items.begin(), items.end(), [](const Notification &left, const Notification &right) {
        return left.createdAt > right.createdAt;
    });
    trimNotificationHistory(items, m_notificationOlderPages);
    m_notifications = std::move(items);
    emit notificationsLoaded(m_notifications);
    publishNotificationHistoryPageState();
}

void NotificationsService::updateNotificationReadState(const QStringList &ids, bool read, std::optional<quint64> started)
{
    if (ids.isEmpty())
        return;
    const auto revision = ++m_notificationRevision;
    QStringList changed;
    for (const auto &id : ids) {
        const auto previous = m_notificationMutations.constFind(id);
        if (previous != m_notificationMutations.cend()
            && (previous->removed || (started && previous->revision > *started)))
            continue;
        const bool answered = previous != m_notificationMutations.cend() && previous->answered;
        if (m_notificationMutations.size() >= 256 && !m_notificationMutations.contains(id))
            m_notificationMutations.erase(m_notificationMutations.begin());
        m_notificationMutations.insert(id, {revision, read, false, answered});
        changed.append(id);
    }
    if (changed.isEmpty())
        return;
    for (auto *source : {&m_notifications, &m_notificationSearchRows})
        for (auto &item : *source)
            if (changed.contains(item.id))
                item.read = read;
    emit notificationReadStateChanged(changed, read);
}

void NotificationsService::removeNotification(const QString &id)
{
    if (id.isEmpty())
        return;
    const auto previous = m_notificationMutations.constFind(id);
    if (previous != m_notificationMutations.cend() && previous->removed)
        return;
    if (m_notificationMutations.size() >= 256 && !m_notificationMutations.contains(id))
        m_notificationMutations.erase(m_notificationMutations.begin());
    m_notificationMutations.insert(id, {++m_notificationRevision, false, true});
    for (auto *source : {&m_notifications, &m_notificationSearchRows})
        source->erase(std::remove_if(source->begin(), source->end(), [&id](const Notification &item) {
            return item.id == id;
        }), source->end());
    emit notificationRemoved(id);
}

void NotificationsService::handleOperationFailure(const QString &operation)
{
    if (operation == olderNotificationsOp && m_loadingOlderNotifications) {
        m_loadingOlderNotifications = false;
        publishNotificationHistoryPageState();
    }
}

} // namespace bx
