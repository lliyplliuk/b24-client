#include "ui/chat_panel.h"
#include "ui/task_dialog_controls.h"
#include "ui/chat_widgets.h"
#include "ui/workspace_presentation.h"
#include "ui/workspace_directory.h"
#include <QInputDialog>
#include "ui/new_chat_dialog.h"
#include <QAction>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QTabBar>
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

const QStringList filterKeys{QStringLiteral("all"), QStringLiteral("unread"), QStringLiteral("personal"),
                             QStringLiteral("groups"), QStringLiteral("tasks")};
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
    m_chatTabs = new QTabBar(side);
    m_chatTabs->setObjectName(QStringLiteral("chatScopeTabs"));
    m_chatTabs->setAccessibleName(QStringLiteral("Список чатов"));
    m_chatTabs->addTab(QStringLiteral("Все"));
    m_chatTabs->addTab(QStringLiteral("Непрочитанные"));
    m_chatTabs->addTab(QStringLiteral("Личные"));
    m_chatTabs->addTab(QStringLiteral("Группы"));
    m_chatTabs->addTab(QStringLiteral("Чаты задач"));
    m_chatTabs->setExpanding(true);
    m_chatTabs->setDrawBase(false);
    m_chatTabs->setUsesScrollButtons(true);
    m_chatTabs->setElideMode(Qt::ElideNone);
    m_chatTabs->ensurePolished();
    for (int scope : {Unread, Tasks}) {
        auto *badge = new QLabel(m_chatTabs);
        badge->setObjectName(QStringLiteral("chatScopeUnreadBadge"));
        badge->setAlignment(Qt::AlignCenter);
        badge->setAttribute(Qt::WA_TransparentForMouseEvents);
        badge->ensurePolished();
        const auto metrics = badge->fontMetrics();
        // QTabBar positions the button with its current size when it is installed.
        badge->setFixedSize(qMax(20, metrics.horizontalAdvance(QStringLiteral("99+")) + 8), metrics.height() + 2);
        m_chatTabs->setTabButton(scope, QTabBar::RightSide, badge);
        badge->hide();
    }
    const auto margins = sideLayout->contentsMargins();
    const auto arrowWidth = m_chatTabs->style()->pixelMetric(QStyle::PM_TabBarScrollButtonWidth, nullptr, m_chatTabs);
    const auto unreadWidth = m_chatTabs->tabRect(Unread).width() + 2 * arrowWidth;
    side->setMinimumWidth(qMax(196, unreadWidth + margins.left() + margins.right()));
    sideLayout->insertWidget(0, m_chatTabs);
    connect(m_chatTabs, &QTabBar::currentChanged, this, &ChatPanel::onChatFilterChanged);
    m_chats->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_chats, &QWidget::customContextMenuRequested, this,
            [this](const QPoint &point) { showChatPinMenu(m_chats, point); });
    connect(m_chats->verticalScrollBar(), &QScrollBar::valueChanged, this, &ChatPanel::avatarsRequested);
    auto *chatSearchRow = new QHBoxLayout;
    chatSearchRow->setSpacing(2);
    m_chatSearch = new QLineEdit(side);
    ui::editor(m_chatSearch);
    m_chatSearch->setAccessibleName(QStringLiteral("Поиск чатов"));
    m_chatSearch->setPlaceholderText(QStringLiteral("Поиск чатов"));
    chatSearchRow->addWidget(m_chatSearch, 1);
    m_chatSearchClear = new ui::GlyphButton(ui::Glyph::Close, QStringLiteral("Очистить поиск чатов"), side);
    chatSearchRow->addWidget(m_chatSearchClear);
    const auto newChat = QStringLiteral("Новый чат");
    m_newChatAction = new QAction(newChat, this);
    m_newChatAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_N));
    m_newChatAction->setVisible(!m_readOnly);
    window()->addAction(m_newChatAction);
    connect(m_newChatAction, &QAction::triggered, this, &ChatPanel::promptNewChat);
    m_newChatButton = ui::button(newChat, newChat, side);
    m_newChatButton->setToolTip(QStringLiteral("Новый чат (Ctrl+N)"));
    m_newChatButton->setVisible(!m_readOnly);
    connect(m_newChatButton, &QPushButton::clicked, m_newChatAction, &QAction::trigger);
    chatSearchRow->addWidget(m_newChatButton);
    sideLayout->insertLayout(1, chatSearchRow);
    m_chatSearchProgress = label({}, "quiet", side);
    m_chatSearchProgress->setAccessibleName(QStringLiteral("Состояние поиска чатов"));
    m_chatSearchProgress->hide();
    sideLayout->insertWidget(2, m_chatSearchProgress);
    connect(m_chatSearch, &QLineEdit::returnPressed, this, &ChatPanel::runSearchChats);
    connect(m_chatSearch, &QLineEdit::textChanged, this, [this](const QString &text) {
        if (text.trimmed().isEmpty())
            clearChatSearch();
        else
            m_chatSearchTimer->start();
    });
    connect(m_chatSearchClear, &QPushButton::clicked, this, &ChatPanel::clearChatSearch);
    return side;
}

void ChatPanel::onChatSelected()
{
    const auto *item = m_chats->currentItem();
    if (!item)
        return;
    const auto id = item->data(workspace::Id).toString();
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
            const int source = scope == 1 ? 2 : int(chat.taskChat || !chat.taskId.isEmpty());
            const auto unread = qMax(chat.unread, int(chat.markedUnread));
            auto &counter = counters[key];
            if (source > counter.source)
                counter = {unread, source, chat.dismissed};
            else if (source == counter.source)
                counter.unread = qMax(counter.unread, unread);
        }
    }
    qint64 ordinaryUnread = 0, taskUnread = 0, total = 0;
    for (const auto &counter : counters) {
        total += counter.unread;
        if (counter.source > 0)
            taskUnread += counter.unread;
        else if (!counter.dismissed || m_showDismissedChats)
            ordinaryUnread += counter.unread;
    }
    setChatTabUnreadCount(Unread, ordinaryUnread);
    setChatTabUnreadCount(Tasks, taskUnread);
    emit unreadCountChanged(total);
}

void ChatPanel::setChatTabUnreadCount(int scope, qint64 count)
{
    if (m_chatTabs->tabData(scope).toLongLong() == count)
        return;
    m_chatTabs->setTabData(scope, count);
    auto *badge = static_cast<QLabel *>(m_chatTabs->tabButton(scope, QTabBar::RightSide));
    if (count == 0) {
        badge->hide();
        badge->clear();
        badge->setAccessibleName({});
        m_chatTabs->setTabToolTip(scope, {});
        return;
    }
    const auto detail = QStringLiteral("Непрочитанных сообщений · %1").arg(count);
    badge->setText(count > 99 ? QStringLiteral("99+") : QString::number(count));
    badge->setAccessibleName(detail);
    badge->show();
    m_chatTabs->setTabToolTip(scope, m_chatTabs->tabText(scope) + QStringLiteral(" · ") + detail);
}

void ChatPanel::requestCurrentChatList()
{
    if (m_folderLookup == FolderLookup::RetryOnRefresh)
        m_folderLookup = FolderLookup::Pending;
    if (!m_chatDirectories[m_chatScope].loaded) {
        m_chats->clear();
        workspace::loadingRow(m_chats, QStringLiteral("Загружаем чаты…"));
    }
    if (m_chatScope == 0)
        m_backend->requestRecentChats();
    else
        m_backend->requestTaskChats();
}

QString ChatPanel::filterPreferenceKey() const
{
    const auto origin = m_backend->portalOrigin();
    const auto portal = origin.isEmpty() && m_backend->isDemo() ? QStringLiteral("demo")
        : origin.toString(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment | QUrl::RemoveUserInfo);
    return chatPreferenceKey(portal, QLatin1String("directoryFilter"));
}

int ChatPanel::restoreChatTabs(const QVector<ChatFolder> &folders)
{
    const QSignalBlocker blocker(m_chatTabs);
    while (m_chatTabs->count() > FirstFolder)
        m_chatTabs->removeTab(FirstFolder);
    m_chatFolders = folders;
    for (const auto &folder : folders)
        m_chatTabs->addTab(folder.title);

    m_restoredFilterKey = filterPreferenceKey();
    const auto saved = chatPreferences().value(m_restoredFilterKey).toString();
    auto index = filterKeys.indexOf(saved);
    for (qsizetype i = 0; i < m_chatFolders.size(); ++i)
        if (saved == QStringLiteral("folder/") + m_chatFolders[i].id)
            index = FirstFolder + i;
    m_chatTabs->setCurrentIndex(index < 0 ? All : int(index));
    return m_chatTabs->currentIndex();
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

void ChatPanel::onChatFilterChanged(int tab)
{
    if (tab < 0)
        return;
    const auto key = filterPreferenceKey();
    if (!key.isEmpty()) {
        chatPreferences().setValue(key, tab < FirstFolder ? filterKeys[tab]
            : QStringLiteral("folder/") + m_chatFolders.at(tab - FirstFolder).id);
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
    const int filter = m_chatTabs->currentIndex();
    const bool unreadOnly = filter == Unread;
    auto ordered = chats;
    m_chatSource = chats;
    if (!searching && !directory.linked.id.isEmpty() &&
        std::none_of(ordered.cbegin(), ordered.cend(), [&directory](const Chat &chat) {
            return chat.id == directory.linked.id;
        })) {
        ordered.prepend(directory.linked);
    }
    const auto hidden = [this](const Chat &chat) {
        return !m_showDismissedChats && chat.dismissed && !chat.taskChat;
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
        if (m_chatScope == 0 && (chat.taskChat || !chat.taskId.isEmpty() || taskDialogs.contains(chat.id)
                                || taskServerIds.contains(directoryServerId(chat))))
            return true;
        switch (filter) {
        case Unread: return chat.unread <= 0 && !chat.markedUnread;
        case Personal: return chat.kind != QLatin1String("im");
        case Groups: return chat.kind == QLatin1String("im");
        default: return filter >= FirstFolder && !m_chatFolders[filter - FirstFolder].dialogIds.contains(chat.id);
        }
    }), ordered.end());
    const auto rank = [](const Chat &chat) {
        if (chat.pinned)
            return 0;
        return chat.unread > 0 || chat.markedUnread ? 1 : 2;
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
                text = QStringLiteral("Ничего не найдено");
            else if (unreadOnly)
                text = QStringLiteral("Непрочитанных чатов пока нет");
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
    if (m_newChatButton->isVisible())
        menu->insertAction(menu->actions().first(), m_newChatAction);
    if (!m_backend->isDemo()) {
        connect(menu->addAction(QStringLiteral("Медиа, файлы и ссылки")), &QAction::triggered,
                this, [this, id] { showChatAssets(id, window()); });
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
    m_chatTabs->setCurrentIndex(0);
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
    if (m_chatTabs->currentIndex() == Unread)
        m_chatTabs->setCurrentIndex(All);
    NotificationTarget target;
    target.id = chat.id;
    openLinkedChat(target, chat);
}

void ChatPanel::promptChatMember(const QString &dialog, bool add)
{
    if (!writable())
        return;
    bool accepted = false;
    const auto title = add ? QStringLiteral("Добавить участника") : QStringLiteral("Удалить участника");
    const auto id = QInputDialog::getText(window(), title, QStringLiteral("ID сотрудника"),
                                        QLineEdit::Normal, {}, &accepted).trimmed();
    if (accepted && !id.isEmpty() && writable())
        m_backend->changeChatMember(dialog, id, add);
}

} // namespace bx
