#include "ui/chat_panel.h"
#include "core/chat_unread.h"
#include "core/calendar/calendar_api.h"
#include "ui/task_dialog_controls.h"
#include "ui/status_line.h"
#include "ui/chat_mute_action.h"
#include "ui/chat_widgets.h"
#include "ui/workspace_presentation.h"
#include "ui/workspace_directory.h"
#include <QToolButton>
#include "ui/prompt_dialogs.h"
#include "ui/new_chat_dialog.h"
#include "ui/chat_view_bar.h"
#include "ui/glyph_button.h"
#include <QAction>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QTimer>
#include <QSignalBlocker>
#include <QStyle>
#include <algorithm>
#include <utility>

namespace bx {

using workspace::label;
using ui::ListViewportAnchor;
using ui::listViewportAnchor;
using ui::restoreListViewport;

namespace {
qint64 directoryServerId(const Chat &chat)
{
    if (chat.serverChatId > 0)
        return chat.serverChatId;
    return chat.id.startsWith(QLatin1String("chat")) ? portalTaskIdentifier(chat.id.mid(4)).toLongLong() : 0;
}

// Saved view keys; "unread" is a legacy view that now means "all chats" with the unread filter on.
const QStringList filterKeys{QStringLiteral("all"), QStringLiteral("personal"), QStringLiteral("groups"),
                             QStringLiteral("tasks")};
const auto legacyUnreadKey = QStringLiteral("unread");
}

QWidget *ChatPanel::createDirectory(QWidget *splitter)
{
    auto *side = directory(QStringLiteral("Чаты"), &m_chats, splitter);
    m_chats->setAccessibleName(QStringLiteral("Недавние чаты"));
    m_taskChatPressEnd = new QTimer(this);
    m_taskChatPressEnd->setSingleShot(true);
    connect(m_taskChatPressEnd, &QTimer::timeout, this, [this] {
        m_taskChatPressActive = false;
        if (m_active && m_chats->isVisible() && std::exchange(m_taskChatRefreshDeferred, false) && m_chatScope == 1
            && m_chatDirectories[1].query.isEmpty())
            showChatResults(m_chatDirectories[1].recent, true, true);
    });
    m_chats->viewport()->installEventFilter(this);
    connect(m_chats, &QListWidget::currentItemChanged, this, &ChatPanel::onChatSelected);
    const auto focusSelectedComposer = [this](const QListWidgetItem *item) {
        if (item && item->data(workspace::Id).toString() == m_currentChatId) {
            focusChatComposer();
            scheduleVisibleChatRead();
        }
    };
    connect(m_chats, &QListWidget::itemClicked, this, focusSelectedComposer);
    connect(m_chats, &QListWidget::itemActivated, this, focusSelectedComposer);
    auto *sideLayout = qobject_cast<QVBoxLayout *>(side->layout());
    sideLayout->setContentsMargins(8, 13, 8, 8);
    sideLayout->setSpacing(6);
    sideLayout->itemAt(0)->widget()->hide();
    m_chatTabs = new ui::ChatViewBar(side);
    side->setMinimumWidth(196);
    sideLayout->insertWidget(0, m_chatTabs);
    connect(m_chatTabs, &ui::ChatViewBar::changed, this, &ChatPanel::onChatFilterChanged);
    m_chats->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_chats, &QWidget::customContextMenuRequested, this,
            [this](const QPoint &point) { showChatPinMenu(m_chats, point); });
    connect(m_chats->verticalScrollBar(), &QScrollBar::valueChanged, this, &ChatPanel::avatarsRequested);
    auto *chatSearchRow = new QHBoxLayout;
    chatSearchRow->setSpacing(2);
    m_chatSearch = new QLineEdit(side);
    ui::editor(m_chatSearch);
    ui::enableClearButton(m_chatSearch);
    m_chatSearch->installEventFilter(this);
    m_chatSearch->setAccessibleName(QStringLiteral("Поиск чатов"));
    m_chatSearch->setPlaceholderText(QStringLiteral("Поиск чатов"));
    chatSearchRow->addWidget(m_chatSearch, 1);
    // The view selector above is exactly as tall as the search field below it.
    m_chatSearch->ensurePolished();
    m_chatTabs->viewButton()->setFixedHeight(m_chatSearch->sizeHint().height());
    const auto newChat = QStringLiteral("Новый чат");
    m_newChatAction = new QAction(newChat, this);
    m_newChatAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_N));
    m_newChatAction->setVisible(!m_readOnly);
    window()->addAction(m_newChatAction);
    connect(m_newChatAction, &QAction::triggered, this, &ChatPanel::promptNewChat);
    m_newChatButton = new ui::GlyphButton(ui::Glyph::Plus, newChat, side);
    m_newChatButton->setToolTip(QStringLiteral("Новый чат (Ctrl+N)"));
    m_newChatButton->setVisible(!m_readOnly);
    connect(m_newChatButton, &QPushButton::clicked, m_newChatAction, &QAction::trigger);
    m_chatTabs->addTrailing(m_newChatButton);
    QWidget::setTabOrder(m_chatTabs->unreadButton(), m_newChatButton);
    QWidget::setTabOrder(m_newChatButton, m_chatSearch);
    sideLayout->insertLayout(1, chatSearchRow);
    m_chatSearchProgress = label({}, "quiet", side);
    m_chatSearchProgress->setAccessibleName(QStringLiteral("Состояние поиска чатов"));
    m_chatSearchProgress->hide();
    sideLayout->insertWidget(2, m_chatSearchProgress);
    m_clearUnreadFilter = ui::button(QStringLiteral("Снять фильтр «Непрочитанные»"),
                                     QStringLiteral("Снять фильтр непрочитанных"), side);
    m_clearUnreadFilter->hide();
    connect(m_clearUnreadFilter, &QPushButton::clicked, this,
            [this] { m_chatTabs->setState(m_chatTabs->view(), false); });
    sideLayout->insertWidget(3, m_clearUnreadFilter);
    m_resetChatSearch = ui::button(QStringLiteral("Сбросить поиск"), QStringLiteral("Сбросить поиск чатов"), side);
    m_resetChatSearch->hide();
    connect(m_resetChatSearch, &QPushButton::clicked, this, &ChatPanel::clearChatSearch);
    sideLayout->insertWidget(4, m_resetChatSearch);
    connect(m_chatSearch, &QLineEdit::returnPressed, this, &ChatPanel::runSearchChats);
    connect(m_chatSearch, &QLineEdit::textChanged, this, [this](const QString &text) {
        if (text.trimmed().isEmpty())
            clearChatSearch();
        else
            m_chatSearchTimer->start();
    });
    return side;
}

void ChatPanel::onChatSelected()
{
    const auto *item = m_chats->currentItem();
    if (!item)
        return;
    const auto id = item->data(workspace::Id).toString();
    if (m_chatTabs->unreadOnly() && !id.isEmpty())
        m_unreadKeepId = id;
    const bool leftRetainedTask = !m_retainedTaskChat.id.isEmpty() && id != m_retainedTaskChat.id;
    openChatRow(*item);
    if (leftRetainedTask) {
        QTimer::singleShot(0, this, [this, id] {
            if (m_active && m_chatScope == 1 && m_currentChatId == id
                && m_chatDirectories[1].query.isEmpty()
                && !m_retainedTaskChat.id.isEmpty() && id != m_retainedTaskChat.id)
                showChatResults(m_chatDirectories[1].recent, true, true);
        });
    }
}

void ChatPanel::onChatListLoaded(int scope, const QVector<Chat> &chats)
{
    auto &directory = m_chatDirectories[scope];
    directory.recent = chats;
    directory.loaded = true;
    if (m_folderLookup == FolderLookup::Pending && m_workspace.sessionReady()) {
        m_folderLookup = FolderLookup::Requested;
        m_backend->requestChatFolders();
    }
    updateChatUnreadBadges();
    if (m_active && (scope == m_chatScope || m_chatScope == 0) && m_chatDirectories[m_chatScope].query.isEmpty())
        showChatResults(m_chatDirectories[m_chatScope].recent, true, true);
    if (scope == 0 && m_active && m_chatScope == 0 && !m_taskChatBadgesRequested
        && !m_chatDirectories[1].loaded && m_workspace.sessionReady()) {
        m_taskChatBadgesRequested = true;
        m_backend->requestTaskChatBadges();
    }
}

void ChatPanel::updateChatUnreadBadges()
{
    QHash<QString, qint64> serverIds;
    for (const auto &directory : m_chatDirectories) {
        for (const auto &chat : directory.recent) {
            if (!chat.id.isEmpty() && chat.serverChatId > 0)
                serverIds.insert(chat.id, chat.serverChatId);
        }
    }
    struct Counter {
        int unread = 0;
        int source = -1;
        bool dismissed = false;
        bool muted = false;
    };
    QHash<QString, Counter> counters;
    for (int scope = 0; scope < 2; ++scope) {
        for (const auto &chat : m_chatDirectories[scope].recent) {
            if (chat.id.isEmpty())
                continue;
            auto id = serverIds.value(chat.id);
            if (id <= 0)
                id = directoryServerId(chat);
            const auto key = id > 0 ? QStringLiteral("server:%1").arg(id) : QStringLiteral("dialog:") + chat.id;
            // A row from the dedicated task list supersedes older copies in the ordinary list.
            const int source = scope == 1 ? 2 : int(isTaskChat(chat));
            const auto unread = visibleUnreadCount(chat.unread, chat.markedUnread);
            auto &counter = counters[key];
            if (source > counter.source)
                counter = {unread, source, chat.dismissed, chat.muted};
            else if (source == counter.source) {
                counter.unread = qMax(counter.unread, unread);
                counter.muted = counter.muted || chat.muted;
            }
        }
    }
    qint64 ordinaryUnread = 0, taskUnread = 0, total = 0;
    for (const auto &counter : counters) {
        // A muted chat keeps its badge in the list, but the counters of the portal skip it.
        total += railMessageCount(counter.unread, counter.muted);
        if (counter.source > 0) {
            taskUnread += railMessageCount(counter.unread, counter.muted);
        } else if (countsAsUnreadDialog(counter.unread, counter.dismissed, m_showDismissedChats, counter.muted)) {
            ordinaryUnread += railMessageCount(counter.unread, counter.muted);
        }
    }
    m_chatTabs->setUnreadCount(ordinaryUnread);
    m_chatTabs->setTaskUnreadCount(taskUnread);
    emit unreadCountChanged(total);
}

void ChatPanel::requestCurrentChatList()
{
    if (m_folderLookup == FolderLookup::RetryOnRefresh)
        m_folderLookup = FolderLookup::Pending;
    if (!m_chatDirectories[m_chatScope].loaded) {
        m_clearUnreadFilter->hide();
        m_resetChatSearch->hide();
        m_chats->clear();
        workspace::loadingRow(m_chats, QStringLiteral("Загружаем чаты…"));
    }
    if (m_chatScope == 0)
        m_backend->requestRecentChats();
    else
        m_backend->requestTaskChats();
}

QString ChatPanel::filterPreferenceKey(QLatin1String name) const
{
    const auto origin = m_backend->portalOrigin();
    const auto portal = origin.isEmpty() && m_backend->isDemo() ? QStringLiteral("demo")
        : origin.toString(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment | QUrl::RemoveUserInfo);
    return chatPreferenceKey(portal, name);
}

int ChatPanel::restoreChatTabs(const QVector<ChatFolder> &folders)
{
    const QSignalBlocker blocker(m_chatTabs);
    m_chatFolders = folders;
    QStringList titles;
    for (const auto &folder : folders)
        titles.append(folder.title);
    m_chatTabs->setFolders(titles);

    m_restoredFilterKey = filterPreferenceKey();
    const auto preferences = chatPreferences();
    const auto saved = preferences.value(m_restoredFilterKey).toString();
    auto index = filterKeys.indexOf(saved);
    for (qsizetype i = 0; i < m_chatFolders.size(); ++i)
        if (saved == QStringLiteral("folder/") + m_chatFolders[i].id)
            index = FirstFolder + i;
    const auto unreadKey = filterPreferenceKey(QLatin1String("directoryUnreadOnly"));
    const bool unreadOnly = saved == legacyUnreadKey || preferences.value(unreadKey).toBool();
    m_chatTabs->setState(index < 0 ? All : int(index), unreadOnly);
    return m_chatTabs->view();
}

void ChatPanel::restoreFilterForOrigin()
{
    // The preference key depends on the portal origin; restore the saved filter once it becomes known,
    // whether or not the portal folders load.
    if (filterPreferenceKey() != m_restoredFilterKey)
        applyChatFilter(restoreChatTabs(m_chatFolders));
}

void ChatPanel::setChatFolders(const QVector<ChatFolder> &folders)
{
    applyChatFilter(restoreChatTabs(folders));
}

void ChatPanel::onChatFilterChanged()
{
    m_unreadKeepId.clear();
    const int tab = m_chatTabs->view();
    const auto key = filterPreferenceKey();
    if (!key.isEmpty()) {
        auto preferences = chatPreferences();
        preferences.setValue(key, tab < FirstFolder ? filterKeys[tab]
            : QStringLiteral("folder/") + m_chatFolders.at(tab - FirstFolder).id);
        preferences.setValue(filterPreferenceKey(QLatin1String("directoryUnreadOnly")), m_chatTabs->unreadOnly());
    }
    applyChatFilter(tab);
}

void ChatPanel::applyChatFilter(int tab)
{
    const int scope = tab == Tasks;
    if (scope == m_chatScope) {
        const auto &directory = m_chatDirectories[scope];
        if (m_active && (directory.loaded || !directory.query.isEmpty()))
            showChatResults(directory.query.isEmpty() ? directory.recent : directory.found);
        return;
    }
    m_chatSearchTimer->stop();
    ui::setStatusLabel(m_chatSearchProgress, {});
    m_chatDirectories[m_chatScope].input = m_chatSearch->text();
    setDirectoryScope(tab);
    closeCurrentChat(true);
    emit statusChanged({});
    if (!m_active)
        return;
    const auto &directory = m_chatDirectories[scope];
    if (!directory.query.isEmpty()) {
        const auto &initial = std::any_of(directory.found.cbegin(), directory.found.cend(), [&directory](const Chat &chat) {
            return chat.id == directory.selected;
        }) ? directory.found : directory.recent;
        showChatResults(initial, false);
    }
    showChatResults(directory.query.isEmpty() ? directory.recent : directory.found);
    if (!m_chatSearch->text().trimmed().isEmpty())
        runSearchChats();
    else
        requestCurrentChatList();
}

void ChatPanel::setDirectoryScope(int tab)
{
    m_chatScope = tab == Tasks;
    m_clearUnreadFilter->hide();
    m_resetChatSearch->hide();
    const QSignalBlocker blocker(m_chatSearch);
    m_chatSearch->setText(m_chatDirectories[m_chatScope].input);
    const auto searchLabel = m_chatScope == 0 ? QStringLiteral("Поиск чатов") : QStringLiteral("Поиск чатов задач");
    m_chatSearch->setAccessibleName(searchLabel);
    m_chatSearch->setPlaceholderText(m_chatScope == 0 ? searchLabel : QStringLiteral("Название или номер задачи"));
    m_newChatButton->setVisible(m_chatScope == 0 && !m_readOnly);
    m_chats->setAccessibleName(m_chatScope == 0 ? QStringLiteral("Недавние чаты") : QStringLiteral("Чаты задач"));
}

void ChatPanel::showChatResults(const QVector<Chat> &chats, bool useSearchMode, bool backgroundRefresh)
{
    const auto &directory = m_chatDirectories[m_chatScope];
    const bool searching = useSearchMode && !directory.query.isEmpty();
    const bool taskRecent = m_chatScope == 1 && !searching;
    if (m_taskChatPressActive && taskRecent && backgroundRefresh) {
        m_taskChatRefreshDeferred = true;
        return;
    }
    m_taskChatPressActive = false;
    m_taskChatRefreshDeferred = false;
    const bool preserveViewport = !searching && backgroundRefresh
        && (!m_chatSource.isEmpty() || !m_retainedTaskChat.id.isEmpty());
    const auto anchor = preserveViewport ? listViewportAnchor(m_chats) : ListViewportAnchor{};
    const auto initialId = m_currentChatId.isEmpty() ? directory.selected : m_currentChatId;
    const auto *current = m_chats->currentItem();
    const int previousRow = preserveViewport && current && !m_currentChatId.isEmpty()
        && current->data(workspace::Id).toString() == m_currentChatId ? m_chats->row(current) : -1;
    const bool wasRetained = previousRow >= 0 && m_retainedTaskChat.id == initialId;
    const int retainedRow = wasRetained ? m_retainedTaskChatRow : previousRow;
    const auto selectedRect = previousRow >= 0 ? m_chats->visualItemRect(current) : QRect{};
    Chat previousTask;
    if (taskRecent && previousRow >= 0) {
        const auto previous = std::find_if(m_chatSource.cbegin(), m_chatSource.cend(), [&initialId](const Chat &chat) {
            return chat.taskChat && chat.id == initialId;
        });
        if (previous != m_chatSource.cend())
            previousTask = *previous;
        else if (wasRetained)
            previousTask = m_retainedTaskChat;
    }
    m_retainedTaskChat = {};
    m_retainedTaskChatRow = -1;
    const int filter = m_chatTabs->view();
    const bool unreadOnly = m_chatTabs->unreadOnly();
    auto ordered = chats;
    m_chatSource = chats;
    if (!searching && !directory.linked.id.isEmpty() &&
        std::none_of(ordered.cbegin(), ordered.cend(), [&directory](const Chat &chat) {
            return chat.id == directory.linked.id;
        })) {
        ordered.prepend(directory.linked);
    }
    const auto hidden = [this](const Chat &chat) {
        return !chat.taskChat && !isChatVisible(chat.dismissed, m_showDismissedChats);
    };
    Chat hiddenLinked;
    if (!searching && !initialId.isEmpty() && initialId == directory.linked.id) {
        const auto match = std::find_if(ordered.cbegin(), ordered.cend(), [&initialId, &hidden](const Chat &chat) {
            return chat.id == initialId && hidden(chat);
        });
        if (match != ordered.cend())
            hiddenLinked = *match;
    }
    ordered.erase(std::remove_if(ordered.begin(), ordered.end(), hidden), ordered.end());
    QSet<QString> taskDialogs;
    QSet<qint64> taskServerIds;
    if (m_chatScope == 0) {
        for (const auto &task : m_chatDirectories[1].recent) {
            taskDialogs.insert(task.id);
            const auto serverId = directoryServerId(task);
            if (serverId > 0)
                taskServerIds.insert(serverId);
        }
    }
    ordered.erase(std::remove_if(ordered.begin(), ordered.end(), [&](const Chat &chat) {
        if (m_chatScope == 0 && (isTaskChat(chat) || taskDialogs.contains(chat.id)
                                || taskServerIds.contains(directoryServerId(chat))))
            return true;
        if (unreadOnly && visibleUnreadCount(chat.unread, chat.markedUnread) == 0 && chat.id != m_unreadKeepId)
            return true;
        switch (filter) {
        case Personal: return chat.kind != QLatin1String("im");
        case Groups: return chat.kind == QLatin1String("im");
        default: return filter >= FirstFolder && !m_chatFolders[filter - FirstFolder].dialogIds.contains(chat.id);
        }
    }), ordered.end());
    const auto rank = [](const Chat &chat) {
        if (chat.pinned)
            return 0;
        return visibleUnreadCount(chat.unread, chat.markedUnread) > 0 ? 1 : 2;
    };
    std::stable_sort(ordered.begin(), ordered.end(), [&rank](const Chat &a, const Chat &b) {
        return rank(a) < rank(b);
    });
    if (!previousTask.id.isEmpty()) {
        const auto active = std::find_if(ordered.begin(), ordered.end(), [&initialId](const Chat &chat) {
            return chat.id == initialId;
        });
        if (active == ordered.end() || active->taskChat) {
            // Hold the row for the lifetime of the selection, independently of its changing badges.
            m_retainedTaskChat = active == ordered.end() ? previousTask : *active;
            m_retainedTaskChatRow = retainedRow;
            if (active != ordered.end())
                ordered.erase(active);
            const qsizetype pinnedCount = std::partition_point(ordered.cbegin(), ordered.cend(),
                [](const Chat &entry) { return entry.pinned; }) - ordered.cbegin();
            const auto first = m_retainedTaskChat.pinned ? qsizetype(0) : pinnedCount;
            const auto last = m_retainedTaskChat.pinned ? pinnedCount : ordered.size();
            ordered.insert(qBound(first, qsizetype(retainedRow), last), m_retainedTaskChat);
        }
    }
    {
        const QSignalBlocker blocker(m_chats);
        const QSignalBlocker scrollBlocker(m_chats->verticalScrollBar());
        m_chats->clear();
        QListWidgetItem *selected = nullptr;
        for (const auto &chat : ordered) {
            auto *item = ui::addChatRow(m_chats, chat);
            if (chat.id == initialId)
                selected = item;
        }
        if (searching || (unreadOnly && !m_currentChatId.isEmpty()) || !hiddenLinked.id.isEmpty()) {
            if (selected)
                m_chats->setCurrentItem(selected);
        } else {
            selectAvailable(m_chats, selected);
        }
        if (ordered.isEmpty()) {
            emit directoryEmpty();
            auto text = m_chatScope == 0 ? QStringLiteral("Чатов пока нет") : QStringLiteral("Чатов задач пока нет");
            if (searching)
                text = m_chatScope == 0 ? QStringLiteral("Чатов по «%1» нет").arg(directory.query)
                                        : QStringLiteral("Чатов задач по «%1» нет").arg(directory.query);
            else if (unreadOnly)
                text = QStringLiteral("Нет непрочитанных в «%1»").arg(m_chatTabs->viewTitle(filter));
            else if (filter >= FirstFolder)
                text = QStringLiteral("В папке пока нет чатов");
            else if (filter == Personal)
                text = QStringLiteral("Личных чатов пока нет");
            else if (filter == Groups)
                text = QStringLiteral("Групповых чатов пока нет");
            else if (!directory.loaded)
                text = QStringLiteral("Загружаем чаты…");
            if (!searching && !unreadOnly && !directory.loaded)
                workspace::loadingRow(m_chats, text);
            else
                workspace::emptyRow(m_chats, text);
        }
        m_clearUnreadFilter->setVisible(ordered.isEmpty() && unreadOnly && !searching);
        m_resetChatSearch->setVisible(ordered.isEmpty() && searching);
        if (preserveViewport) {
            if (selected && !m_retainedTaskChat.id.isEmpty() && m_chats->viewport()->rect().intersects(selectedRect))
                restoreListViewport(m_chats, {{initialId}, selectedRect.top(), anchor.scroll});
            else
                restoreListViewport(m_chats, anchor);
        }
    }
    if (m_chats->currentItem() && !ordered.isEmpty())
        onChatSelected();
    else if (!hiddenLinked.id.isEmpty()) {
        // Explicit notification links can open a hidden chat without listing it.
        const std::unique_ptr<QListWidgetItem> item(ui::addChatRow(nullptr, hiddenLinked));
        openChatRow(*item);
    } else if (!searching && !(unreadOnly && !m_currentChatId.isEmpty())) {
        closeCurrentChat();
    }
    emit avatarRowsChanged();
    emit avatarsRequested();
}

void ChatPanel::showChatPinMenu(QListWidget *list, const QPoint &point)
{
    const auto *item = list->itemAt(point);
    const auto id = item ? item->data(workspace::Id).toString() : QString();
    if (id.isEmpty()) {
        if (m_newChatButton->isVisible()) {
            auto *menu = new QMenu(list);
            connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
            menu->addAction(m_newChatAction);
            menu->popup(list->viewport()->mapToGlobal(point));
        }
        return;
    }
    const auto op = operationKey(OperationKind::ChatPin, id);
    const bool pinned = item->data(workspace::Pinned).toBool();
    auto *menu = ui::directoryPinMenu(window(), pinned, [this, op] {
        return writable() && !m_pendingPins.contains(op);
    }, [this, op, id, pinned] {
        emit statusChanged(QString());
        m_pendingPins.insert(op);
        m_backend->setChatPinned(id, !pinned);
    });
    // The same item as in the menu of the open chat: one action, two surfaces.
    const auto muteOp = operationKey(OperationKind::ChatMute, id);
    ui::addChatMuteAction(menu, window(), chatMuteState(id), [this, muteOp] {
        return writable() && !m_pendingMutes.contains(muteOp);
    }, [this, id](bool muted) { toggleChatMute(id, muted); });
    if (m_newChatButton->isVisible())
        menu->insertAction(menu->actions().first(), m_newChatAction);
    if (!m_backend->isDemo()) {
        connect(menu->addAction(QStringLiteral("Медиа, файлы и ссылки")), &QAction::triggered,
                this, [this, id] { showChatAssets(id, window()); });
    }
    // A meeting with the chat's people, in the calendar's own event form (CalendarSection, Navigator).
    if (m_chatScope == 0 && m_backend->domains().get<CalendarApi>()) {
        auto *meeting = menu->addAction(QStringLiteral("Создать встречу"));
        meeting->setEnabled(writable());
        connect(meeting, &QAction::triggered, this, [this, id] { emit meetingRequested(id); });
    }
    if (m_chatScope == 0 && id.startsWith(QLatin1String("chat")) && !m_backend->isDemo()) {
        menu->addSeparator();
        connect(menu->addAction(QStringLiteral("Добавить участника")), &QAction::triggered,
                this, [this, id] { promptChatMember(id, true); });
        connect(menu->addAction(QStringLiteral("Удалить участника")), &QAction::triggered,
                this, [this, id] { promptChatMember(id, false); });
    }
    menu->popup(list->viewport()->mapToGlobal(point));
}

bool ChatPanel::chatMuteState(const QString &id) const
{
    for (const auto &directory : m_chatDirectories) {
        for (const auto *chats : {&directory.recent, &directory.found})
            for (const auto &chat : *chats)
                if (chat.id == id)
                    return chat.muted;
        if (directory.linked.id == id)
            return directory.linked.muted;
    }
    // The open chat may be outside the list (a link in a notification): its own state is known.
    if (id == m_currentChatId)
        return m_currentChatMuted;
    return false;
}

void ChatPanel::toggleChatMute(const QString &id, bool muted)
{
    const auto operation = operationKey(OperationKind::ChatMute, id);
    if (m_pendingMutes.contains(operation))
        return;
    // The row answers at once; the portal decides, and a failure puts the old state back.
    m_pendingMutes.insert(operation, chatMuteState(id));
    applyChatMute(id, muted);
    emit statusChanged(QString());
    m_backend->setChatMuted(id, muted);
}

void ChatPanel::applyChatMute(const QString &id, bool muted)
{
    for (auto &directory : m_chatDirectories) {
        for (auto *chats : {&directory.recent, &directory.found})
            for (auto &chat : *chats)
                if (chat.id == id)
                    chat.muted = muted;
        if (directory.linked.id == id)
            directory.linked.muted = muted;
    }
    if (id == m_currentChatId)
        m_currentChatMuted = muted;
    for (int row = 0; row < m_chats->count(); ++row) {
        auto *item = m_chats->item(row);
        if (item->data(workspace::Id).toString() == id)
            item->setData(workspace::ChatMuted, muted);
    }
    const auto &directory = m_chatDirectories[m_chatScope];
    if (m_active)
        showChatResults(directory.query.isEmpty() ? directory.recent : directory.found, true, true);
}

void ChatPanel::setShowDismissedChats(bool show)
{
    if (m_showDismissedChats == show)
        return;
    m_showDismissedChats = show;
    updateChatUnreadBadges();
    if (m_active) {
        const auto &directory = m_chatDirectories[m_chatScope];
        showChatResults(directory.query.isEmpty() ? directory.recent : directory.found);
    }
}

void ChatPanel::promptNewChat()
{
    if (!writable() || m_pendingGroupTitle || m_newChatDialog)
        return;
    m_chatTabs->setState(All, m_chatTabs->unreadOnly());
    emit sectionRequested();
    auto *dialog = new ui::NewChatDialog(m_backend, this);
    m_newChatDialog = dialog;
    connect(dialog, &QDialog::finished, this, [this, dialog](int result) {
        m_newChatDialog = nullptr;
        if (result != QDialog::Accepted || !writable())
            return;
        const auto people = dialog->people();
        if (people.isEmpty())
            return;
        if (people.size() == 1) {
            Chat chat;
            chat.id = people.first().id;
            chat.title = people.first().name;
            chat.kind = QStringLiteral("im");
            chat.avatarUrl = people.first().avatarUrl;
            openChosenChat(chat);
            return;
        }
        QStringList ids, names;
        for (const auto &person : people) {
            ids.append(person.id);
            names.append(person.name);
        }
        const auto title = dialog->groupTitle();
        m_pendingGroupTitle = title.isEmpty() ? names.join(QStringLiteral(", ")) : title;
        updateComposers();
        m_backend->createGroupChat(title, ids);
    });
    dialog->open();
    dialog->showSuggestions();
}

void ChatPanel::openChosenChat(const Chat &chat)
{
    NotificationTarget target;
    target.id = chat.id;
    openLinkedChat(target, chat);
}

void ChatPanel::promptChatMember(const QString &dialog, bool add)
{
    if (!writable())
        return;
    const auto title = add ? QStringLiteral("Добавить участника") : QStringLiteral("Удалить участника");
    ui::openTextPrompt(window(), {title, QStringLiteral("ID сотрудника"),
                                  add ? QStringLiteral("Добавить") : QStringLiteral("Удалить"),
                                  QStringLiteral("chatMemberDialog")},
                       {}, m_backend, this, [this, dialog, add](const QString &id) {
        if (writable())
            m_backend->changeChatMember(dialog, id, add);
    });
}

} // namespace bx
