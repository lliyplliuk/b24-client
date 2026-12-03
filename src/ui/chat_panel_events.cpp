#include "ui/chat_panel.h"
#include "core/worktime/worktime_api.h"
#include "ui/colleague_workday_watch.h"
#include "ui/new_chat_dialog.h"
#include "ui/history_surface.h"
#include "ui/chat_widgets.h"
#include "ui/task_dialogs.h"
#include "ui/status_line.h"
#include "ui/reaction_catalog.h"
#include "ui/workspace_directory.h"
#include "ui/workspace_presentation.h"
#include "ui/workspace_message_previews.h"
#include "ui/workspace_viewed_by_line.h"
#include <QApplication>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QScrollBar>
#include <QTabBar>
#include <QTimer>
#include <QWindow>

namespace bx {
using ui::showEmpty;

namespace {
const QString historyRecovery = QStringLiteral("Не удалось загрузить сообщения. Нажмите «Обновить» или F5");
} // namespace

void ChatPanel::resetAccount()
{
    if (m_newChatDialog)
        m_newChatDialog->reject();
    m_pendingGroupTitle.reset();
    m_chatSendController.reset();
    m_historySearch.reset();
    for (auto &directory : m_chatDirectories)
        directory = {};
    m_chatSearchTimer->stop();
    m_unreadKeepId.clear();
    setDirectoryScope(restoreChatTabs({}));
    m_chats->clear();
    ui::setStatusLabel(m_chatSearchProgress, {});
    closeCurrentChat();
    m_messageSearchToggle->setChecked(false);
    m_chatDrafts.clear();
    m_typingNames.clear();
    m_typingNamesPending.clear();
    m_chatSource.clear();
    m_folderLookup = FolderLookup::Pending;
    m_pendingPins.clear();
    m_pendingMutes.clear();
    m_taskChatPressEnd->stop();
    m_taskChatPressActive = false;
    m_taskChatRefreshDeferred = false;
    m_retainedTaskChat = {};
    m_retainedTaskChatRow = -1;
    m_taskChatBadgesRequested = false;
    m_colleagueWorkday->clear();
    if (m_active && !m_backend->settingsScope().isEmpty())
        requestCurrentChatList();
}

QStringList ChatPanel::visiblePersonChats() const
{
    QStringList ids;
    const QRect screen = m_chats->viewport()->rect();
    if (screen.height() <= 1)
        return ids; // not laid out yet: the first resize asks again (ChatPanel::eventFilter)
    for (int row = 0; row < m_chats->count(); ++row) {
        const auto *item = m_chats->item(row);
        if (item->isHidden() || item->data(workspace::AvatarType).toInt() != int(workspace::AvatarKind::Person)
            || !m_chats->visualItemRect(item).intersects(screen))
            continue;
        if (const QString id = item->data(workspace::Id).toString(); !id.isEmpty())
            ids.append(id); // a personal chat is named by the person's id
    }
    return ids;
}

void ChatPanel::applyChatWorkdays()
{
    for (int row = 0; row < m_chats->count(); ++row) {
        auto *item = m_chats->item(row);
        if (item->data(workspace::AvatarType).toInt() != int(workspace::AvatarKind::Person))
            continue;
        const ColleagueWorkday state = m_chatListWorkday->state(item->data(workspace::Id).toString());
        const QVariant value = state == ColleagueWorkday::Unknown ? QVariant() : QVariant(int(state));
        if (item->data(workspace::ContactWorkday) != value)
            item->setData(workspace::ContactWorkday, value);
    }
}

void ChatPanel::connectBackend()
{
    m_chatSearchTimer = new QTimer(this);
    m_chatSearchTimer->setSingleShot(true);
    m_chatSearchTimer->setInterval(300);
    connect(m_chatSearchTimer, &QTimer::timeout, this, &ChatPanel::runSearchChats);
    m_messageSearchTimer = new QTimer(this);
    m_messageSearchTimer->setSingleShot(true);
    m_messageSearchTimer->setInterval(300);
    connect(m_messageSearchTimer, &QTimer::timeout, this, &ChatPanel::runMessageSearch);
    m_visibleChatReadTimer = new QTimer(this);
    m_visibleChatReadTimer->setObjectName(QStringLiteral("visibleChatReadTimer"));
    m_visibleChatReadTimer->setSingleShot(true);
    m_visibleChatReadTimer->setInterval(160);
    connect(m_visibleChatReadTimer, &QTimer::timeout, this, &ChatPanel::reportVisibleChatRead);
    connect(qApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow *) {
        scheduleVisibleChatRead();
    });
    // The focus of the window can arrive before the foreground is known: the read of the
    // visible messages is planned again when the window really comes to the foreground.
    connect(m_backend, &Backend::foregroundChanged, this, [this](bool foreground) {
        if (foreground)
            scheduleVisibleChatRead();
    });
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *current) {
        if (current && (current->window() == window() || current->window() == m_workspace.card()))
            scheduleVisibleChatRead();
    });
    // The workday of the person in the open personal chat, said after the presence in the header.
    m_colleagueWorkday = new ui::ColleagueWorkdayWatch(m_backend->domains().get<WorktimeApi>(), this, [this] {
        return m_chatContactIsPerson && !m_chatContactId.isEmpty() ? QStringList{m_chatContactId} : QStringList{};
    });
    connect(m_colleagueWorkday, &ui::ColleagueWorkdayWatch::changed, this, &ChatPanel::updateChatContactPresentation);
    // The marks on the photos of the personal chats on screen: one read for the rows that came or
    // scrolled in (the shared states skip people read within the interval).
    m_chatListWorkday = new ui::ColleagueWorkdayWatch(m_backend->domains().get<WorktimeApi>(), m_chats,
                                                      [this] { return visiblePersonChats(); });
    connect(m_chatListWorkday, &ui::ColleagueWorkdayWatch::changed, this, &ChatPanel::applyChatWorkdays);
    const auto rowsCame = [this] {
        applyChatWorkdays();
        m_chatListWorkday->refreshSoon();
    };
    connect(m_chats->model(), &QAbstractItemModel::rowsInserted, this, rowsCame);
    connect(m_chats->model(), &QAbstractItemModel::modelReset, this, rowsCame);
    connect(m_chats->verticalScrollBar(), &QScrollBar::valueChanged, m_chatListWorkday,
            &ui::ColleagueWorkdayWatch::refreshSoon);
    m_chatContactTimer = new QTimer(this);
    m_chatContactTimer->setSingleShot(true);
    connect(m_chatContactTimer, &QTimer::timeout, this, &ChatPanel::updateChatContactPresentation);
    connect(m_backend, &Backend::chatFoldersUnavailable, this, [this] {
        m_folderLookup = FolderLookup::RetryOnRefresh;
    });
    connect(m_backend, &Backend::chatFoldersLoaded, this, &ChatPanel::setChatFolders);
    connect(m_backend, &Backend::recentChatsLoaded, this,
            [this](const auto &chats) { onChatListLoaded(0, chats); });
    connect(m_backend, &Backend::taskChatsLoaded, this,
            [this](const auto &chats) { onChatListLoaded(1, chats); });
    connect(m_backend, &Backend::chatDismissalChanged, this, [this](const QString &id, bool dismissed) {
        auto &directory = m_chatDirectories[0];
        const auto update = [&](Chat &chat) {
            if (chat.id != id || chat.taskChat || chat.dismissed == dismissed)
                return false;
            chat.dismissed = dismissed;
            return true;
        };
        // Recent rows are published by the backend. Search and notification links can outlive a page.
        const bool linkedChanged = update(directory.linked);
        bool foundChanged = false;
        for (auto &chat : directory.found)
            foundChanged |= update(chat);
        const bool searching = !directory.query.isEmpty();
        if (m_active && m_chatScope == 0 && !m_showDismissedChats && (searching ? foundChanged : linkedChanged))
            showChatResults(searching ? directory.found : directory.recent, true, true);
    });
    connect(m_backend, &Backend::chatPinChanged, this, [this](const QString &id, bool pinned) {
        m_pendingPins.remove(operationKey(OperationKind::ChatPin, id));
        for (auto &directory : m_chatDirectories) {
            for (auto *chats : {&directory.recent, &directory.found})
                for (auto &chat : *chats)
                    if (chat.id == id)
                        chat.pinned = pinned;
        }
        const auto &directory = m_chatDirectories[m_chatScope];
        if (m_active)
            showChatResults(directory.query.isEmpty() ? directory.recent : directory.found, true, true);
    });
    connect(m_backend, &Backend::chatMuteChanged, this, [this](const QString &id, bool muted) {
        m_pendingMutes.remove(operationKey(OperationKind::ChatMute, id));
        applyChatMute(id, muted);
    });
    connect(m_backend, &Backend::chatContactChanged, this,
            [this](const QString &id, const QDateTime &onlineUntil, const QString &position) {
        const auto apply = [&](Chat &chat) {
            if (chat.id == id && !chat.taskChat && chat.kind == QStringLiteral("im")) {
                chat.onlineUntil = onlineUntil;
                chat.position = position;
            }
        };
        for (auto &directory : m_chatDirectories) {
            for (auto *chats : {&directory.recent, &directory.found})
                for (auto &chat : *chats)
                    apply(chat);
            apply(directory.linked);
        }
        for (int row = 0; row < m_chats->count(); ++row) {
            auto *item = m_chats->item(row);
            if (item->data(workspace::Id).toString() == id &&
                item->data(workspace::AvatarType).toInt() == int(workspace::AvatarKind::Person)) {
                item->setData(workspace::ContactOnlineUntil, onlineUntil);
                item->setData(workspace::ContactPosition, position);
            }
        }
        if (m_currentChatId == id && m_chatContactIsPerson) {
            m_chatContactUntil = onlineUntil;
            m_chatContactPosition = position;
        }
        updateChatContactPresentation();
    });
    auto *surface = new ui::HistorySurface(m_backend, false, [this] {
        return ui::HistorySurface::View{static_cast<ui::HistoryList *>(m_chatMessages), m_currentChatId,
                                        m_currentChatId, m_active, m_messageSearchActive, !m_contextDialogId.isEmpty()};
    }, this);
    connect(surface, &ui::HistorySurface::pinsChanged, m_chatPinned, &ui::PinnedMessageBar::setMessages);
    connect(surface, &ui::HistorySurface::olderPageAdded, this, [this] {
        emit avatarRowsChanged();
        emit avatarsRequested();
    });
    connect(surface, &ui::HistorySurface::historyCleared, this, [this] {
        resetMessageContext();
        showEmpty(m_chatMessages, m_chatEmpty, QStringLiteral("Сообщений пока нет"));
    });
    connect(m_backend, &Backend::chatMessagesLoaded, this,
            [this](const QString &chatId, const QVector<Message> &messages) {
        if (m_active && chatId == m_currentChatId && !m_messageSearchActive &&
            m_contextDialogId != chatId) {
            static_cast<ui::HistoryList *>(m_chatMessages)->showHistory(chatId, m_chatEmpty, messages);
            emit statusResolved(historyRecovery);
            emit avatarRowsChanged();
            emit avatarsRequested();
        }
    });
    connect(m_backend, &Backend::chatBadgeAnchorAvailable, this, [this](const QString &dialog) {
        if (dialog.isEmpty())
            return;
        const auto *active = QApplication::activeWindow();
        auto *card = m_workspace.card();
        if ((active == window() && m_active && m_currentChatId == dialog)
            || (card && active == card && card->taskChatDialogId() == dialog))
            scheduleVisibleChatRead();
    });
    connect(m_backend, &Backend::personLoaded, this, [this](const Person &person) {
        rememberTypingName(person.id, person.name);
    });
    connect(m_backend, &Backend::messageSent, this, [this](const QString &scope, const QString &) {
        m_chatSendController.confirm(scope, m_chatComposer, m_currentChatId, m_chatDrafts);
    });
    connect(m_backend, &Backend::chatMessagesSeen, this, [this](const QString &dialog, const QStringList &ids) {
        const QSet<QString> seen(ids.cbegin(), ids.cend());
        const auto mark = [&seen](QListWidget *history) {
            for (int i = 0; i < history->count(); ++i) {
                auto *item = history->item(i);
                if (item->data(workspace::Outgoing).toBool() && !item->data(workspace::MessageSeen).toBool()
                    && seen.contains(item->data(workspace::ReceiptMessageId).toString())) {
                    item->setData(workspace::MessageSeen, true);
                    item->setData(Qt::AccessibleTextRole,
                                  item->data(Qt::AccessibleTextRole).toString() + QStringLiteral(". Просмотрено"));
                }
            }
        };
        if (auto *card = m_workspace.card(); card && card->taskChatDialogId() == dialog)
            mark(card->messageList());
        if (m_currentChatId == dialog)
            mark(m_chatMessages);
    });
    connect(m_backend, &Backend::messageViewersResolved, this,
            [this](const QString &scope, const QString &messageId, const QString &name) {
        if (m_currentChatId == scope)
            workspace::applyViewedByName(m_chatMessages, messageId, name);
    });
    connect(m_backend, &Backend::lastMessageViewersChanged, this,
            [this](const QString &dialog, const QString &messageId, int count) {
        if (m_currentChatId == dialog)
            workspace::applyViewedByCount(m_chatMessages, messageId, count);
    });
    connect(m_backend, &Backend::chatTypingChanged, this, &ChatPanel::handleChatTyping);
    connect(m_backend, &Backend::chatActionSucceeded, this, [this](const QString &dialog, const QString &message) {
        if (message.isEmpty())
            return;
        // Only the result of a successful action comes here («Сообщение переслано»,
        // «Участник добавлен», «Добавлено в избранное»…): a one-time message that hides itself.
        if (auto *card = m_workspace.card(); card && card->taskChatDialogId() == dialog)
            card->setStatus(message, false, true);
        emit statusChanged(message, false, true);
    });
    connect(m_backend, &Backend::messageEditAccepted, this,
            [this](const QString &dialog, const QString &id, const QString &text) {
        if (m_chatComposer->matchesEdit(dialog, id))
            m_chatComposer->acceptMessageEdit(text);
        if (auto *card = m_workspace.card(); card && card->composer()->matchesEdit(dialog, id))
            card->composer()->acceptMessageEdit(text);
        if (m_currentChatId == dialog)
            static_cast<ui::HistoryList *>(m_chatMessages)->confirmMessageEdit(id, text);
        if (auto *card = m_workspace.card(); card && card->taskChatDialogId() == dialog)
            static_cast<ui::HistoryList *>(card->messageList())->confirmMessageEdit(id, text);
    });
    connect(m_backend, &Backend::chatOwnReactionChanged, this,
            [this](const QString &dialog, const QString &id, const QString &code, bool present) {
        if (present)
            recordConfirmedReaction(dialog, id, code);
        if (m_currentChatId == dialog)
            static_cast<ui::HistoryList *>(m_chatMessages)->confirmMessageReaction(id, code, present);
        if (auto *card = m_workspace.card(); card && card->taskChatDialogId() == dialog)
            static_cast<ui::HistoryList *>(card->messageList())->confirmMessageReaction(id, code, present);
    });
    connect(m_backend, &Backend::groupChatCreated, this, [this](const QString &id) {
        if (!m_pendingGroupTitle)
            return;
        Chat chat;
        chat.id = id;
        chat.title = *m_pendingGroupTitle;
        chat.kind = QStringLiteral("chat");
        m_pendingGroupTitle.reset();
        openChosenChat(chat);
        updateComposers();
        if (m_active && m_chatScope == 0)
            m_backend->requestRecentChats();
        emit statusChanged(QStringLiteral("Групповой чат создан"), false, true);
    });
    connect(m_backend, &Backend::peopleFound, m_chatComposer, &ui::ChatComposer::setMentionResults);
    connect(m_backend, &Backend::messagesFound, this,
            [this](const QString &scope, const QString &query, bool task, const QVector<Message> &messages) {
        if (!task && m_historySearch.accept(scope, query))
            showSearchResponse(scope, query, messages);
    });
    connect(m_backend, &Backend::chatsFound, this,
            [this](const auto &query, const auto &chats) { onChatsFound(0, query, chats); });
    connect(m_backend, &Backend::taskChatsFound, this,
            [this](const auto &query, const auto &chats) { onChatsFound(1, query, chats); });
}

bool ChatPanel::handleFailure(const QString &operation, OperationKind kind, const QStringList &ids,
                              const QString &reason, bool networkFailure, QString &footer, bool &statusPresented)
{
    const bool activeChatHistory = m_active && !m_currentChatId.isEmpty() && !m_messageSearchActive
        && kind == OperationKind::Chat && ids.value(0) == m_currentChatId;
    if (networkFailure && ((kind == OperationKind::Chat && !activeChatHistory)
        || (kind == OperationKind::Chats && (!m_active || m_chatScope != 0))))
        return true;
    switch (kind) {
    case OperationKind::CreateChat:
        if (!m_pendingGroupTitle)
            return true;
        m_pendingGroupTitle.reset();
        updateComposers();
        emit statusChanged(reason);
        return true;
    case OperationKind::SearchPeople:
        m_chatComposer->setMentionSearchError(ids.value(0));
        break;
    case OperationKind::OlderChat:
        if (ids.value(0) != QLatin1String("task")) {
            static_cast<ui::HistoryList *>(m_chatMessages)->olderFailed(ids.value(1), ids.value(2), reason);
            return true;
        }
        break;
    case OperationKind::MessageEdit:
        if (m_chatComposer->matchesEdit(ids.value(0), ids.value(1))) {
            m_chatComposer->failMessageEdit();
            emit statusChanged(reason);
        }
        break;
    case OperationKind::MessageReaction:
        m_pendingReactionAdds.remove(operation);
        [[fallthrough]];
    case OperationKind::MessageAction:
    case OperationKind::ForwardMessage:
    case OperationKind::CreateTaskFromMessage:
    case OperationKind::ChatMember: {
        const auto dialog = ids.value(0);
        if (auto *card = m_workspace.card(); card && card->taskChatDialogId() == dialog)
            card->setStatus(reason);
        emit statusChanged(reason);
        return true;
    }
    case OperationKind::Person:
        rememberTypingName(ids.value(0), {});
        break;
    case OperationKind::ChatPin:
        if (m_pendingPins.remove(operation))
            emit statusChanged(reason);
        return true;
    case OperationKind::ChatMute: {
        // The portal refused the change: the row returns to the state before it.
        const auto previous = m_pendingMutes.value(operation);
        if (m_pendingMutes.remove(operation)) {
            applyChatMute(ids.value(0), previous);
            emit statusChanged(reason);
        }
        return true;
    }
    case OperationKind::SearchChat: {
        const auto query = m_historySearch.takeFailed(ids.value(0));
        if (!query.isEmpty())
            chatSearchFailed(ids.value(0), query, reason);
        return true;
    }
    case OperationKind::SearchChats:
    case OperationKind::SearchTaskChats: {
        const auto expectedKind = m_chatScope == 0 ? OperationKind::SearchChats : OperationKind::SearchTaskChats;
        if (m_active && !m_chatDirectories[m_chatScope].query.isEmpty() &&
            kind == expectedKind && ids.value(0) == m_chatSearch->text().trimmed()) {
            ui::setStatusLabel(m_chatSearchProgress, {});
            showChatResults({});
            emit statusChanged(reason);
        }
        return true;
    }
    case OperationKind::SendChat:
        statusPresented = m_chatSendController.fail(ids.value(0), reason, networkFailure);
        break;
    case OperationKind::Chat: {
        if (!activeChatHistory)
            break;
        if (m_chatMessages->count() == 0)
            showEmpty(m_chatMessages, m_chatEmpty, historyRecovery);
        if (networkFailure)
            footer = historyRecovery;
        break;
    }
    case OperationKind::TaskChats:
        if (!m_active || m_chatScope != 1)
            return true;
        [[fallthrough]];
    case OperationKind::Chats:
        if (!m_active || (kind == OperationKind::Chats && m_chatScope != 0)
            || m_chatDirectories[m_chatScope].loaded)
            break;
        m_chats->clear();
        m_clearUnreadFilter->hide();
        m_resetChatSearch->hide();
        workspace::emptyRow(m_chats, QStringLiteral("Не удалось загрузить чаты"));
        if (m_currentChatId.isEmpty())
            showEmpty(m_chatMessages, m_chatEmpty, QStringLiteral("Выберите чат"));
        break;
    default:
        break;
    }
    return false;
}

bool ChatPanel::failMessageContext(const QStringList &ids, const QString &reason)
{
    if (ids.value(0) == m_contextDialogId && ids.value(1) == m_contextMessageId) {
        const auto dialogId = m_contextDialogId;
        resetMessageContext();
        m_backend->requestChatMessages(dialogId);
        emit statusChanged(reason);
        return true;
    }
    return false;
}

void ChatPanel::refreshMentionAvatars()
{
    m_chatComposer->refreshMentionAvatars();
}

void ChatPanel::clearPendingReactions()
{
    m_pendingReactionAdds.clear();
}

} // namespace bx
