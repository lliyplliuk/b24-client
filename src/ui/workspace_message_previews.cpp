#include "ui/workspace_message_previews.h"

#include "core/notification_targets.h"
#include "core/origin_guard.h"
#include "ui/chat_widgets.h"
#include "ui/message_files.h"
#include "ui/notifications_panel.h"
#include "ui/task_dialogs.h"
#include "ui/workspace_style.h"

#include <QApplication>
#include <QBuffer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QWindow>

#include <memory>
#include <utility>

namespace bx {

namespace {

QString publicMetaKey(const QUrl &target)
{
    return QStringLiteral("public-meta:") + target.toString(QUrl::FullyEncoded);
}

QString publicImageKey(const QUrl &target)
{
    return QStringLiteral("public-image:") + target.toString(QUrl::FullyEncoded);
}

QUrl resolvedChatLink(const QUrl &portal, const QString &href)
{
    const QUrl url(href, QUrl::StrictMode);
    if (url.isRelative() && portal.isValid())
        return workspace::messageWebLink(portal.resolved(url).toString(QUrl::FullyEncoded));
    return workspace::messageWebLink(href);
}

QUrl publicLinkTarget(QUrl url)
{
    url.setFragment({});
    if (url.port() == 443)
        url.setPort(-1);
    return url;
}

bool allowsAutomaticPublicPreview(const QModelIndex &row)
{
    return row.data(workspace::Outgoing).toBool() && !row.data(workspace::SystemMessage).toBool()
        && row.data(workspace::ForwardByline).toString().isEmpty() && !row.data(workspace::MarkupBlock).toBool();
}

} // namespace

WorkspaceMessagePreviews::WorkspaceMessagePreviews(Backend *backend, ui::MessageFiles *files,
                                                  PublicLinkRequest request, Workspace workspace, QWidget *window)
    : QObject(window), m_backend(backend), m_files(files), m_workspace(std::move(workspace)), m_window(window),
      m_publicLinkRequest(std::move(request))
{
    // The entries of the disk cache belong to the account of the client.
    m_diskCache.setAccountScope(backend->settingsScope());
}

void WorkspaceMessagePreviews::connectBackend()
{
    connect(qApp, &QGuiApplication::focusWindowChanged, this, [this] {
        if (m_workspace.online())
            scheduleExternalLinkPreviews();
    });
    const auto resetLinkPreviewAccess = [this](bool available) {
        if (m_linkPreviewAccess != available && !m_publicLinkPreviews.isEmpty())
            scheduleLinkPreviewLayout();
        m_linkPreviewAccess = available;
        clearLinkPreviews();
    };
    connect(m_backend, &Backend::messageLinkPreviewAccessChanged, this, resetLinkPreviewAccess);
    connect(m_backend, &Backend::accountScopeChanged, this, [this, resetLinkPreviewAccess] {
        ++m_publicLinkAccountGeneration;
        // The entries of the disk cache belong to the account: the cache of another account is
        // not read.
        m_diskCache.setAccountScope(m_backend->settingsScope());
        resetLinkPreviewAccess(m_linkPreviewAccess);
    });
}

void WorkspaceMessagePreviews::scheduleExternalLinkPreviews()
{
    if (m_externalLinkHistory)
        m_workspace.scheduleAvatars();
}

void WorkspaceMessagePreviews::bindLinkCards(QListWidget *list, workspace::RowPainter *delegate)
{
    delegate->setLinkAvatarSource([this](const QUrl &url) { return m_workspace.avatar(url); });
    delegate->setLinkThumbnailSource([this](const QUrl &url) -> const QImage * {
        const auto *preview = m_publicLinkPreviews.object(url);
        return preview && !preview->thumbnail.isNull() ? &preview->thumbnail : nullptr;
    });
    delegate->setLinkPreviewSource([this, list](const QModelIndex &index, const QString &href) -> MessageLinkPreview {
        const auto portal = m_backend->portalOrigin();
        const auto url = resolvedChatLink(portal, href);
        if (url.isEmpty())
            return {};
        if (OriginGuard(portal).isSameOrigin(url)) {
            if (isCurrentTaskLink(list, url))
                return {};
            const auto *preview = m_chatLinkPreviews.object({scopeKey(list), url});
            return preview ? *preview : MessageLinkPreview{};
        }
        const auto scope = scopeKey(list);
        if (!scope.isEmpty()) {
            const auto id = index.data(workspace::ReceiptMessageId).toString();
            if (const auto *asset = m_externalLinkPreviews.object({scope, id, url})) {
                MessageLinkPreview preview{asset->name.isEmpty() ? url.host() : asset->name, {url.host()}};
                if (!asset->description.isEmpty())
                    preview.details.prepend(asset->description);
                preview.thumbnailUrl = asset->thumbnailUrl;
                return preview;
            }
        }
        const auto *taskCard = m_workspace.taskCard();
        if (m_linkPreviewAccess && (list == m_workspace.chatMessages() || (taskCard && list == taskCard->messageList()))) {
            const auto target = publicLinkTarget(url);
            const auto *preview = m_publicLinkPreviews.object(target);
            if (preview && (!preview->title.isEmpty() || !preview->description.isEmpty() || !preview->thumbnail.isNull())) {
                QStringList details{url.host()};
                if (!preview->description.isEmpty())
                    details.prepend(preview->description);
                MessageLinkPreview card{preview->title.isEmpty() ? url.host() : preview->title, details};
                if (!preview->thumbnail.isNull())
                    card.thumbnailUrl = target;
                return card;
            }
        }
        const auto path = url.path(QUrl::FullyDecoded);
        return {url.host(), path.isEmpty() || path == QStringLiteral("/") ? QStringList{} : QStringList{path.left(180)}};
    });
}

bool WorkspaceMessagePreviews::isCurrentTaskLink(const QListWidget *history, const QUrl &url) const
{
    const auto *card = m_workspace.taskCard();
    QString taskId;
    if (card && history == card->messageList())
        taskId = card->taskId();
    else if (history == m_workspace.chatMessages())
        taskId = m_workspace.chatTaskId();
    const auto currentTaskId = portalTaskIdentifier(taskId);
    return !currentTaskId.isEmpty() && portalTaskUrl(url).taskId == currentTaskId;
}

QString WorkspaceMessagePreviews::scopeKey(const QListWidget *history) const
{
    // The scope of a history: the chat or the task it belongs to. The previews of a scope are
    // kept, so a chat shows them again at once when it comes back.
    const auto *card = m_workspace.taskCard();
    if (card && history == card->messageList())
        return QStringLiteral("task:") + card->taskId();
    if (history == m_workspace.chatMessages()) {
        const auto chatId = m_workspace.chatId();
        if (chatId.isEmpty())
            return {};
        return QStringLiteral("chat:") + chatId;
    }
    return {};
}

void WorkspaceMessagePreviews::refreshChatMediaRows()
{
    const auto *card = m_workspace.taskCard();
    for (auto *list : {m_workspace.chatMessages(), card ? card->messageList() : nullptr}) {
        if (list && list->isVisible())
            static_cast<ui::HistoryList *>(list)->refreshRowSizes();
    }
    if (card) {
        card->descriptionList()->requestHeight();
        card->attachmentList()->requestHeight();
    }
}

void WorkspaceMessagePreviews::loadVisibleChatPreviews()
{
    const auto *card = m_workspace.taskCard();
    const auto load = [this, card](QListWidget *list) {
        auto *delegate = static_cast<workspace::RowPainter *>(list->itemDelegate());
        const auto visible = list->viewport()->visibleRegion().boundingRect();
        if (!list->isVisible() || list->count() == 0 || visible.isEmpty()) {
            delegate->setPreviewAnimation(false);
            return;
        }
        constexpr int nearby = 125;
        const auto first = list->indexAt(QPoint(4, qMax(0, visible.top() - nearby)));
        const int start = first.isValid() ? qMax(0, first.row() - 3) : 0;
        const bool chatHistory = list == m_workspace.chatMessages() || (card && list == card->messageList());
        const bool taskContent = card && (list == card->descriptionList() || list == card->attachmentList());
        const auto scope = scopeKey(list);
        if (chatHistory && !scope.isEmpty())
            m_externalLinkHistory = list;
        const auto portal = m_backend->portalOrigin();
        const OriginGuard guard(portal);
        qint64 newestExternalLink = 0;
        QPair<QString, QUrl> publicCandidate;
        bool animatePreviews = false;
        const bool foreground = chatHistory && !m_publicLinkPending && !m_window->isMinimized()
            && QApplication::activeWindow() == list->window()
            && QGuiApplication::applicationState() == Qt::ApplicationActive;
        for (int row = start; row < list->count(); ++row) {
            const auto *item = list->item(row);
            const auto bounds = list->visualItemRect(item);
            if (bounds.top() > visible.bottom() + nearby)
                break;
            if (bounds.bottom() < visible.top() - nearby)
                continue;
            if (chatHistory) {
                const auto id = item->data(workspace::ReceiptMessageId).toString();
                const auto links = item->data(workspace::MessageLinks).toStringList();
                for (const auto &href : links) {
                    const auto url = resolvedChatLink(portal, href);
                    if (guard.isSameOrigin(url)) {
                        if (!isCurrentTaskLink(list, url))
                            loadMessageLinkPreview(href, scope);
                    } else if (!url.isEmpty() && m_linkPreviewAccess && !id.isEmpty()) {
                        newestExternalLink = qMax(newestExternalLink, id.toLongLong());
                        // The ready preview of the link may be on the disk: it is shown at once,
                        // without a request to the network.
                        const auto target = publicLinkTarget(url);
                        if (!m_publicLinkPreviews.contains(target))
                            restorePublicLinkPreview(target);
                        const auto *preview = m_externalLinkPreviews.object({scope, id, url});
                        if (preview && m_files->imagePreviews().begin(preview->thumbnailUrl)
                            && !m_files->restoreImagePreview(preview->thumbnailUrl))
                            m_backend->requestMessageImage(preview->thumbnailUrl);
                        if (foreground && publicCandidate.second.isEmpty() && !preview
                            && allowsAutomaticPublicPreview(list->model()->index(row, 0))
                            && bounds.intersected(visible).height() >= qMin(24, bounds.height())
                            && needsPublicLinkPreview(list, id, url))
                            publicCandidate = {id, url};
                    }
                }
            }
            const auto loadImage = [this, taskContent, &bounds, &visible](const MessageFile &file) {
                if (file.isVideo)
                    return;
                const auto url = m_files->imagePreviews().requestUrl(file.previewUrl, file.originalPreviewUrl);
                if (taskContent && url == file.downloadUrl && !bounds.intersects(visible))
                    return;
                if (m_files->imagePreviews().begin(url)) {
                    // The picture of the preview may be on the disk: then the backend is not
                    // asked for it at all.
                    if (!m_files->restoreImagePreview(url))
                        m_backend->requestMessageImage(url);
                }
            };
            const auto files = item->data(workspace::MessageFiles).value<QVector<MessageFile>>();
            for (const auto &file : files)
                loadImage(file);
            if (bounds.intersects(visible)) {
                const auto index = list->model()->index(row, 0);
                if (chatHistory && !m_workspace.recovering()) {
                    if (const auto representative = delegate->visibleQuoteMedia(index, bounds, visible))
                        loadImage(*representative);
                    const auto videos = delegate->visibleVideos(index, bounds, visible);
                    for (const auto &file : videos)
                        m_files->requestVideo(file);
                }
                animatePreviews = animatePreviews || delegate->hasVisibleLoadingPreview(index, bounds, visible);
            }
        }
        delegate->setPreviewAnimation(animatePreviews);
        if (chatHistory) {
            requestExternalLinkPreviews(list, newestExternalLink);
            if (!publicCandidate.second.isEmpty())
                requestPublicLinkPreview(list, publicCandidate.first, publicCandidate.second);
        }
    };
    if (card) {
        static_cast<workspace::RowPainter *>(m_workspace.chatMessages()->itemDelegate())->setPreviewAnimation(false);
        load(card->messageList());
        load(card->descriptionList());
        load(card->attachmentList());
    } else if (auto *messages = m_workspace.chatMessages()) {
        load(messages);
    }
    if (const auto *events = m_workspace.events()) {
        for (const auto &href : events->visiblePreviewLinks())
            loadMessageLinkPreview(href, QStringLiteral("events"));
    }
}

void WorkspaceMessagePreviews::requestExternalLinkPreviews(QListWidget *history, qint64 newest)
{
    const auto *card = m_workspace.taskCard();
    const auto scope = scopeKey(history);
    const bool task = card && history == card->messageList();
    const auto scopeId = task ? card->taskId() : m_workspace.chatId();
    if (!m_linkPreviewAccess || scope.isEmpty() || scopeId.isEmpty() || m_externalLinkPending
        || newest <= m_latestExternalLinkMessages.value(scope))
        return;
    m_latestExternalLinkMessages[scope] = newest;
    for (int row = 0; row < history->count(); ++row)
        m_latestExternalLinkMessages[scope] = qMax(m_latestExternalLinkMessages.value(scope),
                                                   history->item(row)->data(workspace::ReceiptMessageId).toLongLong());
    m_externalLinkPending = true;
    m_backend->requestChatLinkPreviews(scopeId, task,
        [self = QPointer<WorkspaceMessagePreviews>(this), generation = m_externalLinkGeneration,
         scope = std::move(scope)](QVector<ChatAsset> assets) {
            if (!self)
                return;
            self->m_externalLinkPending = false;
            if (generation == self->m_externalLinkGeneration) {
                const OriginGuard guard(self->m_backend->portalOrigin());
                bool added = false;
                for (auto &asset : assets) {
                    self->m_latestExternalLinkMessages[scope] = qMax(self->m_latestExternalLinkMessages.value(scope),
                                                                     asset.messageId.toLongLong());
                    if (asset.messageId.isEmpty() || asset.link.isEmpty() || guard.isSameOrigin(asset.link)
                        || (asset.description.isEmpty() && asset.thumbnailUrl.isEmpty()
                            && (asset.name.isEmpty() || asset.name == asset.link.toDisplayString())))
                        continue;
                    const auto key = ExternalLinkKey{scope, asset.messageId, asset.link};
                    self->m_externalLinkPreviews.insert(key, new ChatAsset(std::move(asset)));
                    added = true;
                }
                if (added)
                    self->scheduleLinkPreviewLayout();
            }
            self->m_workspace.scheduleAvatars();
        });
}

bool WorkspaceMessagePreviews::needsPublicLinkPreview(QListWidget *history, const QString &id, const QUrl &url) const
{
    const auto scope = scopeKey(history);
    if (!history || !m_workspace.online() || !m_linkPreviewAccess || m_backend->isDemo() || m_workspace.recovering()
        || scope.isEmpty() || !history->isVisible() || m_externalLinkPending
        || id.toLongLong() > m_latestExternalLinkMessages.value(scope)
        || OriginGuard(m_backend->portalOrigin()).isSameOrigin(url)
        || !ui::PublicLinkPreviewFetcher::accepts(url, !m_publicLinkRequest)
        || m_externalLinkPreviews.contains({scope, id, url}))
        return false;
    return !id.isEmpty() && !m_publicLinkPreviews.contains(publicLinkTarget(url));
}

void WorkspaceMessagePreviews::requestPublicLinkPreview(QListWidget *history, const QString &id, const QUrl &url)
{
    if (m_publicLinkPending || !needsPublicLinkPreview(history, id, url))
        return;
    m_publicLinkPending = true;
    const auto target = publicLinkTarget(url);
    const auto finish = [self = QPointer<WorkspaceMessagePreviews>(this), target,
                         account = m_publicLinkAccountGeneration](std::optional<ui::PublicLinkMetadata> result) {
        if (!self)
            return;
        self->m_publicLinkPending = false;
        if (self->m_publicLinkAccountGeneration == account) {
            auto metadata = result.value_or(ui::PublicLinkMetadata{});
            // The ready preview is stored on the disk: it survives a restart of the client.
            self->storePublicLinkPreview(target, metadata);
            const qsizetype imageCost = (metadata.thumbnail.sizeInBytes() + 8191) / 8192;
            const bool hasContent = !metadata.title.isEmpty() || !metadata.description.isEmpty() || imageCost > 0;
            self->m_publicLinkPreviews.insert(target, new ui::PublicLinkMetadata(std::move(metadata)), 1 + imageCost);
            if (hasContent)
                self->scheduleLinkPreviewLayout();
        }
        self->m_workspace.scheduleAvatars();
    };
    if (!m_publicLinkRequest && !m_publicLinkFetcher)
        m_publicLinkFetcher = new ui::PublicLinkPreviewFetcher(this);
    const bool started = m_publicLinkRequest ? m_publicLinkRequest(target, finish) : m_publicLinkFetcher->request(target, finish);
    if (!started)
        finish(std::nullopt);
}

void WorkspaceMessagePreviews::addPublicLinkPreviewActions(QMenu &menu, const QPersistentModelIndex &message,
                                             const std::function<QPersistentModelIndex()> &resolve)
{
    auto *history = m_externalLinkHistory.data();
    if (!history || history->model() != message.model() || message.data(workspace::SystemMessage).toBool()
        || allowsAutomaticPublicPreview(message))
        return;
    const auto id = message.data(workspace::ReceiptMessageId).toString();
    const auto links = message.data(workspace::MessageLinks).toStringList();
    QVector<QPair<QString, QUrl>> available;
    for (const auto &href : links) {
        const auto url = resolvedChatLink(m_backend->portalOrigin(), href);
        if (needsPublicLinkPreview(history, id, url))
            available.append({href, url});
    }
    for (const auto &[href, url] : available) {
        auto caption = QStringLiteral("Загрузить предпросмотр ссылки");
        if (available.size() > 1)
            caption += QStringLiteral(" · %1").arg(url.toDisplayString(QUrl::RemoveQuery | QUrl::RemoveFragment).left(96));
        auto *action = menu.addAction(caption);
        action->setEnabled(!m_publicLinkPending);
        connect(action, &QAction::triggered, this, [this, history = QPointer<QListWidget>(history), resolve, id, href, url] {
            const auto message = resolve();
            if (message.isValid() && message.data(workspace::ReceiptMessageId).toString() == id
                && !allowsAutomaticPublicPreview(message) && !message.data(workspace::SystemMessage).toBool()
                && message.data(workspace::MessageLinks).toStringList().contains(href))
                requestPublicLinkPreview(history, id, url);
        });
    }
}

void WorkspaceMessagePreviews::loadMessageLinkPreview(const QString &href, const QString &scope)
{
    constexpr qsizetype concurrentLinkPreviews = 3;
    if (!m_linkPreviewAccess)
        return;
    const auto portal = m_backend->portalOrigin();
    const auto url = resolvedChatLink(portal, href);
    if (url.isEmpty() || !OriginGuard(portal).isSameOrigin(url))
        return;
    // The preview belongs to the scope it was asked for: the answer of one history does not
    // paint another one.
    const ChatLinkKey key{scope, url};
    if (const auto *preview = m_chatLinkPreviews.object(key)) {
        if (!preview->title.isEmpty()) {
            m_workspace.requestAvatar(preview->imageUrl());
            m_workspace.requestAvatar(preview->creatorAvatarUrl);
            m_workspace.requestAvatar(preview->assigneeAvatarUrl);
        }
        return;
    }
    if (m_linkPreviewRequests >= concurrentLinkPreviews || m_pendingLinkPreviews.contains(key)
        || !portalLinkPreviewTarget(portal, url))
        return;
    const auto request = ++m_lastLinkPreviewRequest;
    m_pendingLinkPreviews.insert(key, request);
    ++m_linkPreviewRequests;
    m_backend->requestMessageLinkPreview(url,
        [self = QPointer<WorkspaceMessagePreviews>(this), key, request](MessageLinkPreview preview) {
            if (!self)
                return;
            --self->m_linkPreviewRequests;
            auto &pending = self->m_pendingLinkPreviews;
            const auto current = pending.find(key);
            if (current != pending.end() && current.value() == request) {
                pending.erase(current);
                const bool available = !preview.title.isEmpty();
                self->m_chatLinkPreviews.insert(key, new MessageLinkPreview(std::move(preview)));
                if (available)
                    self->scheduleLinkPreviewLayout();
            }
            self->m_workspace.scheduleAvatars();
        });
}

void WorkspaceMessagePreviews::invalidateTaskLinkPreview(const QString &taskId)
{
    if (taskId.isEmpty())
        return;
    const auto refersToTask = [&taskId](const QUrl &url) { return portalTaskUrl(url).taskId == taskId; };
    const auto removedPending = m_pendingLinkPreviews.removeIf(
        [&refersToTask](auto entry) { return refersToTask(entry.key().url); });
    bool removedCached = false;
    bool removedCard = false;
    for (const auto &key : m_chatLinkPreviews.keys()) {
        if (!refersToTask(key.url))
            continue;
        const std::unique_ptr<MessageLinkPreview> preview(m_chatLinkPreviews.take(key));
        removedCached = true;
        removedCard = removedCard || (preview && !preview->title.isEmpty());
    }
    if (removedCard)
        scheduleLinkPreviewLayout();
    if (m_linkPreviewAccess && (removedCached || removedPending))
        m_workspace.scheduleAvatars();
}

void WorkspaceMessagePreviews::clearLinkPreviews()
{
    // The account or the access to the previews changed: the ready previews are dropped and the
    // answers that arrive late are not used any more.
    ++m_externalLinkGeneration;
    m_latestExternalLinkMessages.clear();
    m_externalLinkPending = false;
    m_publicLinkDiskMisses.clear();
    m_externalLinkHistory.clear();
    m_pendingLinkPreviews.clear();
    const bool had = !m_chatLinkPreviews.isEmpty() || !m_externalLinkPreviews.isEmpty()
        || !m_publicLinkPreviews.isEmpty();
    m_chatLinkPreviews.clear();
    m_externalLinkPreviews.clear();
    m_publicLinkPreviews.clear();
    if (had)
        refreshLinkPreviewRows();
    if (m_linkPreviewAccess)
        m_workspace.scheduleAvatars();
}

void WorkspaceMessagePreviews::restorePublicLinkPreview(const QUrl &target)
{
    // The ready preview of the link may be on the disk: it is shown at once, without a request
    // to the network. A damaged entry is skipped and removed by the disk cache.
    if (m_publicLinkDiskMisses.contains(target))
        return;
    const auto meta = m_diskCache.read(publicMetaKey(target));
    if (meta.isEmpty()) {
        // There is nothing on the disk: the disk is not asked for this link again in this
        // session.
        m_publicLinkDiskMisses.insert(target);
        return;
    }
    const auto document = QJsonDocument::fromJson(meta);
    if (!document.isObject()) {
        // The entry on the disk is damaged: it goes away and the link is asked for the network
        // again.
        m_diskCache.remove(publicMetaKey(target));
        m_publicLinkDiskMisses.insert(target);
        return;
    }
    const auto object = document.object();
    ui::PublicLinkMetadata metadata;
    metadata.title = object.value(QStringLiteral("title")).toString();
    metadata.description = object.value(QStringLiteral("description")).toString();
    const auto image = m_diskCache.read(publicImageKey(target));
    if (!image.isEmpty()) {
        QImage thumbnail;
        if (thumbnail.loadFromData(image))
            metadata.thumbnail = thumbnail;
    }
    const qsizetype imageCost = (metadata.thumbnail.sizeInBytes() + 8191) / 8192;
    m_publicLinkPreviews.insert(target, new ui::PublicLinkMetadata(std::move(metadata)), 1 + imageCost);
    scheduleLinkPreviewLayout();
}

void WorkspaceMessagePreviews::storePublicLinkPreview(const QUrl &target, const ui::PublicLinkMetadata &metadata)
{
    // Only a ready preview with content goes to the disk: a failed preview stays in the memory
    // and is asked for the network again.
    if (metadata.title.isEmpty() && metadata.description.isEmpty() && metadata.thumbnail.isNull())
        return;
    // The preview is on the disk now: the link is not a miss of the disk any more.
    m_publicLinkDiskMisses.remove(target);
    const auto root = m_diskCache.root();
    const auto scope = m_diskCache.accountScope();
    QJsonObject object;
    object.insert(QStringLiteral("title"), metadata.title);
    object.insert(QStringLiteral("description"), metadata.description);
    const auto json = QJsonDocument(object).toJson(QJsonDocument::Compact);
    const QImage thumbnail = metadata.thumbnail;
    const auto metaKey = publicMetaKey(target);
    const auto imageKey = publicImageKey(target);
    // The picture is encoded and written in the background: the interface is not blocked. The
    // record of the cache checks the epoch of the account: a record that is still on its way
    // when the account leaves the portal does not write any more.
    ui::PreviewDiskCache::writeInBackground(root, scope, [metaKey, imageKey, json, thumbnail](ui::PreviewDiskCache &cache) {
        cache.write(metaKey, json);
        if (thumbnail.isNull())
            return;
        QByteArray picture;
        QBuffer buffer(&picture);
        if (!buffer.open(QIODevice::WriteOnly))
            return;
        if (!thumbnail.save(&buffer, "PNG"))
            return;
        cache.write(imageKey, picture);
    });
}

void WorkspaceMessagePreviews::scheduleLinkPreviewLayout()
{
    if (m_linkPreviewLayoutQueued)
        return;
    m_linkPreviewLayoutQueued = true;
    QTimer::singleShot(0, this, [this] {
        m_linkPreviewLayoutQueued = false;
        refreshLinkPreviewRows();
    });
}

void WorkspaceMessagePreviews::refreshLinkPreviewRows()
{
    const auto *card = m_workspace.taskCard();
    for (auto *list : {m_workspace.chatMessages(), card ? card->messageList() : nullptr}) {
        if (list)
            static_cast<ui::HistoryList *>(list)->refreshRowSizes();
    }
    if (auto *events = m_workspace.events())
        events->refreshPreviewRows();
}

} // namespace bx
