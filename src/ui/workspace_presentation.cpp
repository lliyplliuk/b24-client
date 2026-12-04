#include "ui/special_message_painter.h"
#include "ui/workspace_presentation.h"
#include "core/chat_preview.h"
#include "ui/chat_widgets.h"
#include "ui/workspace_viewed_by_line.h"

#include <QFileInfo>
#include <QMenu>
#include <QScrollBar>
#include <QTimer>

#include <algorithm>
#include <utility>

namespace bx::ui {

void switchDraft(ChatComposer *composer, QHash<QString, ChatDraft> &drafts,
                 const QString &from, const QString &to)
{
    composer->finishMessageEdit();
    if (!from.isEmpty()) {
        const auto draft = composer->draft();
        if (draft.isEmpty()) {
            drafts.remove(from);
        } else {
            constexpr int limit = 30;
            if (drafts.size() >= limit && !drafts.contains(from))
                drafts.erase(drafts.begin());
            drafts.insert(from, draft);
        }
    }
    composer->setDraft(drafts.take(to));
}

QMenu *directoryPinMenu(QWidget *parent, bool pinned, std::function<bool()> canChange,
                        std::function<void()> togglePin)
{
    auto *menu = new QMenu(parent);
    QObject::connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
    auto *action = menu->addAction(pinned ? QStringLiteral("Открепить") : QStringLiteral("Закрепить"));
    action->setEnabled(canChange());
    QObject::connect(action, &QAction::triggered, parent,
                     [canChange = std::move(canChange), togglePin = std::move(togglePin)] {
        if (canChange())
            togglePin();
    });
    return menu;
}

QLabel *emptyState(const QString &text, QWidget *parent)
{
    auto *result = workspace::label(text, "empty", parent);
    result->setAlignment(Qt::AlignCenter);
    return result;
}

ListViewportAnchor listViewportAnchor(const QListWidget *list)
{
    ListViewportAnchor anchor;
    anchor.scroll = list->verticalScrollBar()->value();
    const auto first = list->indexAt(QPoint(4, 0));
    if (first.isValid()) {
        // The chat at the top edge of the screen, even cut off by it: the anchor keeps the
        // place of the owner down to the pixel.
        anchor.offset = list->visualRect(first).top();
        for (int row = first.row(); row < list->count(); ++row)
            anchor.successors.append(list->item(row)->data(workspace::Id).toString());
    }
    return anchor;
}

void restoreListViewport(QListWidget *list, const ListViewportAnchor &anchor)
{
    list->doItemsLayout();
    auto *scroll = list->verticalScrollBar();
    QHash<QString, QListWidgetItem *> byId;
    for (int row = 0; row < list->count(); ++row) {
        auto *item = list->item(row);
        byId.insert(item->data(workspace::Id).toString(), item);
    }
    for (const auto &id : anchor.successors) {
        if (const auto *item = byId.value(id)) {
            // The chat keeps its place under the top edge of the screen. At the end of the list
            // the scrollbar cannot scroll far enough for a chat that moved up from below: the
            // owner stays at the end of the list, and the chat that moved up leaves it.
            scroll->setValue(scroll->value() + list->visualItemRect(item).top() - anchor.offset);
            return;
        }
    }
    scroll->setValue(anchor.scroll);
}

bool positiveTaskId(const QString &id)
{
    if (id.isEmpty() || id.front() == QLatin1Char('0'))
        return false;
    for (auto character : id) {
        if (character < QLatin1Char('0') || character > QLatin1Char('9'))
            return false;
    }
    return true;
}

QString taskLink(const QUrl &origin, const QString &projectId, const QString &taskId)
{
    if (!origin.isValid() || origin.scheme() != QStringLiteral("https") || origin.host().isEmpty() ||
        !origin.userInfo().isEmpty() || origin.hasQuery() || origin.hasFragment() ||
        (!origin.path().isEmpty() && origin.path() != QStringLiteral("/")) ||
        !positiveTaskId(projectId) || !positiveTaskId(taskId))
        return {};
    auto url = origin;
    url.setPath(QStringLiteral("/workgroups/group/%1/tasks/task/view/%2/").arg(projectId, taskId));
    return url.toString(QUrl::FullyEncoded);
}

QPersistentModelIndex messageIndex(const QAbstractItemModel *model, const QString &id)
{
    if (!model || id.isEmpty())
        return {};
    for (int row = 0; row < model->rowCount(); ++row) {
        const auto index = model->index(row, 0);
        if (index.data(workspace::ReceiptMessageId).toString() == id)
            return index;
    }
    return {};
}

QStringList attachmentNames(const QStringList &files)
{
    QStringList names;
    for (auto path : files) {
        path.replace(QLatin1Char('\\'), QLatin1Char('/'));
        const auto name = QFileInfo(path).fileName();
        if (!name.isEmpty() && !names.contains(name))
            names.append(name);
    }
    return names;
}

QString clockLabel(const QDateTime &time, bool withDate)
{
    if (!time.isValid())
        return {};
    const auto local = time.toLocalTime();
    return withDate && local.date() != QDate::currentDate()
        ? local.toString(QStringLiteral("dd.MM  HH:mm")) : local.toString(QStringLiteral("HH:mm"));
}

void showEmpty(QListWidget *list, QLabel *state, const QString &text, bool loading)
{
    list->clear();
    list->hide();
    state->setText(text);
    setLoadingIndicator(state, loading);
    state->show();
}

QString messageDayLabel(QDate day)
{
    return day == QDate::currentDate() ? QStringLiteral("Сегодня") : day.toString(QStringLiteral("dd.MM.yyyy"));
}

void presentMessages(QListWidget *list, QLabel *state, const QVector<Message> &messages,
                     MessageView view)
{
    if (messages.isEmpty()) {
        showEmpty(list, state, view == MessageView::Search
            ? QStringLiteral("Ничего не найдено") : QStringLiteral("Сообщений пока нет"));
        return;
    }

    const auto *scroll = list->verticalScrollBar();
    const int previous = scroll->value();
    const bool openingHistory = view == MessageView::History && list->count() == 0;
    const bool follow = list->count() == 0 || scroll->maximum() - previous < 24;
    QHash<QString, const Message *> replySources;
    if (std::any_of(messages.cbegin(), messages.cend(), [](const Message &message) {
            return !message.replyId.isEmpty();
        })) {
        for (const auto &message : messages)
            if (!message.id.isEmpty())
                replySources.insert(message.id, &message);
    }
    list->clear();
    QListWidgetItem *firstUnread = nullptr;
    for (int i = 0; i < messages.size(); ++i) {
        const auto &message = messages[i];
        const bool unreadBoundary = view == MessageView::History && !firstUnread &&
                                    message.unread && !message.outgoing;
        const bool grouped = !unreadBoundary && i > 0 && messages[i - 1].author == message.author &&
                             messages[i - 1].authorAvatarUrl == message.authorAvatarUrl &&
                             messages[i - 1].system == message.system &&
                             messages[i - 1].outgoing == message.outgoing &&
                             messages[i - 1].createdAt.isValid() && message.createdAt.isValid() &&
                             messages[i - 1].createdAt.secsTo(message.createdAt) >= 0 &&
                             messages[i - 1].createdAt.secsTo(message.createdAt) <= 300;
        const auto author = message.system ? QStringLiteral("Системное сообщение") : message.outgoing ? QStringLiteral("Вы")
            : (message.author.isEmpty() ? QStringLiteral("Участник") : message.author);
        const auto meta = clockLabel(message.createdAt);
        const auto title = grouped || message.outgoing || message.system ? QString() : author;
        const bool nativeReply = !message.replyId.isEmpty() || !message.replyAuthor.isEmpty() ||
                                 !message.replyText.isEmpty() || !message.replyFiles.isEmpty();
        const auto legacyQuote = workspace::leadingAttributedMessageQuote(message.text);
        const auto *replySource = nativeReply ? replySources.value(message.replyId) : nullptr;
        const auto &replyFiles = message.replyFiles.isEmpty() && replySource ? replySource->files : message.replyFiles;
        QString replyAuthor;
        QString replyExcerpt;
        if (nativeReply) {
            replyAuthor = workspace::markupPlainText(message.replyAuthor.left(512)).simplified();
            if (replyAuthor.isEmpty() && replySource)
                replyAuthor = replySource->outgoing ? QStringLiteral("Вы") : replySource->author.simplified();
            const auto &rawQuote = message.replyText.isEmpty() && replySource ? replySource->text : message.replyText;
            replyExcerpt = workspace::markupPlainText(rawQuote.left(1024)).simplified().left(240);
        }
        const bool splitQuote = legacyQuote && (!nativeReply
            || (legacyQuote->author == replyAuthor && legacyQuote->excerpt == replyExcerpt));
        auto *item = workspace::addMarkupRow(list, title, splitQuote ? legacyQuote->body : message.text, meta,
                                              message.id.isEmpty() ? QString::number(i + 1) : message.id);
        if (!title.isEmpty())
            item->setData(workspace::AvatarUrl, message.authorAvatarUrl);
        using Special = workspace::SpecialMessagePainter;
        QStringList context;
        if (!message.stickerUrl.isEmpty()) {
            item->setData(Special::StickerUrl, message.stickerUrl);
            context.append(QStringLiteral("Стикер"));
        }
        if (!message.browserUrl.isEmpty())
            item->setData(Special::BrowserUrl, message.browserUrl);
        // A message with nothing to show offers the portal page itself: one plain link, no plaque.
        const bool showsContent = !message.text.trimmed().isEmpty() || !message.files.isEmpty()
            || !message.attachments.isEmpty() || message.poll.has_value() || !message.stickerUrl.isEmpty()
            || message.forwarded || !message.replyId.isEmpty() || !message.replyText.isEmpty()
            || !message.replyFiles.isEmpty() || !message.replyAuthor.isEmpty();
        if (!showsContent && !message.system && !message.browserUrl.isEmpty()) {
            item->setData(Special::EmptyContent, true);
            context.append(Special::browserLinkCaption());
        }
        item->setData(workspace::MessageFiles, QVariant::fromValue(message.files));
        if (message.forwarded) {
            const auto origin = workspace::markupPlainText(message.forwardedAuthor.left(512)).simplified();
            const auto byline = origin.isEmpty() ? QStringLiteral("Пересланное сообщение")
                                                  : QStringLiteral("Переслано от %1").arg(origin);
            item->setData(workspace::ForwardByline, byline);
            context.append(byline);
        }
        if (nativeReply) {
            item->setData(workspace::ReplyFiles, QVariant::fromValue(replyFiles));
            const auto byline = replyAuthor.isEmpty() ? QStringLiteral("Ответ на сообщение")
                                                     : QStringLiteral("Ответ · %1").arg(replyAuthor);
            if (replyExcerpt.isEmpty() && (!replyFiles.isEmpty() || (replySource && !replySource->attachments.isEmpty())))
                replyExcerpt = QStringLiteral("Вложение");
            if (replyExcerpt.isEmpty())
                replyExcerpt = message.replyId.isEmpty() ? QStringLiteral("Исходное сообщение недоступно")
                    : QStringLiteral("Сообщение №%1").arg(message.replyId);
            item->setData(workspace::ReplyTargetId, portalTaskIdentifier(message.replyId));
            item->setData(workspace::ReplyByline, byline);
            item->setData(workspace::ReplyPreview, replyExcerpt);
            context.append(byline + QStringLiteral(". ") + replyExcerpt);
            for (const auto &file : replyFiles)
                context.append(file.name);
        } else if (splitQuote) {
            item->setData(workspace::ReplyByline, legacyQuote->author);
            item->setData(workspace::ReplyPreview, legacyQuote->excerpt);
            context.append(legacyQuote->author + QStringLiteral(". ") + legacyQuote->excerpt);
        }
        if (unreadBoundary) {
            firstUnread = item;
            item->setData(workspace::UnreadDivider, true);
        }
        if (message.createdAt.isValid()) {
            const auto day = message.createdAt.toLocalTime().date();
            item->setData(workspace::MessageCalendarDay, day);
            if (i == 0 || !messages[i - 1].createdAt.isValid() ||
                day != messages[i - 1].createdAt.toLocalTime().date()) {
                item->setData(workspace::DayDivider, messageDayLabel(day));
            }
        }
        auto plain = item->data(workspace::Detail).toString();
        auto files = attachmentNames(message.attachments);
        for (const auto &file : message.files) {
            files.removeAll(attachmentNames({file.name}).value(0));
            context.append(file.isVoice ? Special::voiceCaption(file) : file.name);
        }
        const auto fileText = files.isEmpty() ? QString() : QStringLiteral("Вложения: %1").arg(files.join(QStringLiteral(", ")));
        if (!fileText.isEmpty()) {
            if (!plain.isEmpty())
                plain += QLatin1Char('\n');
            plain += fileText;
            const auto html = item->data(workspace::MarkupHtml).toString();
            if (!html.isEmpty())
                item->setData(workspace::MarkupHtml, html + QStringLiteral("<br>") + fileText.toHtmlEscaped());
            item->setData(workspace::Detail, plain);
        }
        if (splitQuote || !fileText.isEmpty()) {
            // The delegate paints the split body, while the item retains the full text for whole-row consumers.
            auto listText = splitQuote ? workspace::markupPlainText(message.text) : plain;
            if (splitQuote && !fileText.isEmpty())
                listText += QLatin1Char('\n') + fileText;
            auto visible = QStringList{title, listText, meta};
            visible.removeAll(QString());
            item->setText(visible.join(QLatin1Char('\n')));
        }
        item->setData(workspace::Outgoing, message.outgoing);
        item->setData(workspace::MessageSeen, message.seenByOthers);
        // The read receipt belongs to the last message of the feed: it answers who saw it.
        const auto viewedBy = workspace::ViewedByLine(message.viewers);
        const auto lastWithLine = view == MessageView::History && i == messages.size() - 1 && viewedBy.visible();
        if (lastWithLine)
            item->setData(workspace::MessageViewersLine, QVariant::fromValue(message.viewers));
        item->setData(workspace::MessageUnread, view == MessageView::History && message.unread && !message.outgoing);
        item->setData(workspace::MessageAuthor, author);
        item->setData(workspace::ReceiptMessageId, portalTaskIdentifier(message.id));
        item->setData(workspace::SystemMessage, message.system);
        item->setData(workspace::RawMessageBody, message.text);
        QVariantMap reactionCounts;
        QStringList ownReactions;
        QVariantMap reactionPeople;
        for (const auto &reaction : message.reactions) {
            reactionCounts.insert(reaction.code, reaction.count);
            if (reaction.own)
                ownReactions.append(reaction.code);
            QVariantList people;
            for (const auto &person : reaction.people)
                people.append(QVariantMap{{QStringLiteral("name"), person.name}, {QStringLiteral("avatar"), person.avatarUrl}});
            if (!people.isEmpty())
                reactionPeople.insert(reaction.code, people);
        }
        item->setData(workspace::MessageReactionCounts, reactionCounts);
        item->setData(workspace::OwnMessageReactions, ownReactions);
        item->setData(workspace::MessageReactionPeople, reactionPeople);
        context.prepend(author);
        if (unreadBoundary)
            context.prepend(workspace::UnreadMessages);
        context.append(clockLabel(message.createdAt, true));
        if (message.outgoing && message.seenByOthers && !lastWithLine)
            context.append(QStringLiteral("Просмотрено"));
        if (lastWithLine)
            context.append(viewedBy.caption());
        context.removeAll(QString());
        if (message.poll) {
            item->setData(Special::BaseAccessibleText, context.join(QStringLiteral(". ")));
            Special::updatePoll(item, *message.poll);
        } else {
            if (!plain.isEmpty())
                context.append(plain);
            item->setData(Qt::AccessibleTextRole, context.join(QStringLiteral(". ")));
        }
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    }
    state->hide();
    list->show();
    if (openingHistory && firstUnread) {
        list->scrollToItem(firstUnread, QAbstractItemView::PositionAtTop);
        if (!list->isVisible()) {
            const QPersistentModelIndex boundary(list->model()->index(list->row(firstUnread), 0));
            QTimer::singleShot(0, list, [list, boundary] {
                if (boundary.isValid())
                    list->scrollToItem(list->item(boundary.row()), QAbstractItemView::PositionAtTop);
            });
        }
    } else if (follow) {
        list->scrollToBottom();
    } else {
        list->verticalScrollBar()->setValue(previous);
    }
}

void setProjectRowUnreadCount(QListWidgetItem *item, qint64 unread, bool partial)
{
    item->setData(workspace::Count, unread);
    item->setData(workspace::CountPartial, unread > 0 && partial);
    QStringList status;
    if (item->data(workspace::Pinned).toBool())
        status.append(QStringLiteral("Закреплён"));
    if (unread > 0)
        status.append((partial ? QStringLiteral("Непрочитанных сообщений: не менее %1")
                               : QStringLiteral("Непрочитанных сообщений: %1")).arg(unread));
    item->setData(Qt::AccessibleDescriptionRole, status.join(QStringLiteral(". ")));
}

void setChatRowBadges(QListWidgetItem *item, const Chat &chat)
{
    item->setData(workspace::Count, chat.unread);
    item->setData(workspace::Pinned, chat.pinned);
    item->setData(workspace::ChatMuted, chat.muted);
    item->setData(workspace::MarkedUnread, chat.markedUnread);
    item->setData(workspace::HasMention, chat.hasMention);
    item->setData(workspace::HasReaction, chat.hasReaction);
    QStringList status;
    if (chat.pinned)
        status.append(QStringLiteral("Закреплён"));
    if (chat.muted)
        status.append(QStringLiteral("Уведомления выключены"));
    if (chat.unread > 0)
        status.append(QStringLiteral("Непрочитанных: %1").arg(chat.unread));
    else if (chat.markedUnread)
        status.append(QStringLiteral("Отмечен непрочитанным"));
    if (chat.hasMention)
        status.append(QStringLiteral("Непрочитанное упоминание"));
    if (chat.hasReaction)
        status.append(QStringLiteral("Новая реакция на ваше сообщение"));
    item->setData(Qt::AccessibleDescriptionRole, status.join(QStringLiteral(". ")));
}

QListWidgetItem *addChatRow(QListWidget *list, const Chat &chat)
{
    // The detail of the row is the text of the last message; the author is the prefix role.
    const auto prefix = bx::chatPreviewPrefix(chat);
    auto *item = workspace::addRow(list, chat.title, workspace::markupPlainText(chat.lastMessage),
                                   clockLabel(chat.updated), chat.id);
    item->setData(workspace::ChatMessagePreview, true);
    item->setData(workspace::ChatPreviewPrefix, prefix);
    item->setData(workspace::AvatarUrl, chat.avatarUrl);
    item->setData(workspace::AvatarType, int(!chat.taskChat && chat.kind == QStringLiteral("im")
        ? workspace::AvatarKind::Person : workspace::AvatarKind::Chat));
    if (!chat.taskChat && chat.kind == QStringLiteral("im")) {
        item->setData(workspace::ContactOnlineUntil, chat.onlineUntil);
        item->setData(workspace::ContactPosition, chat.position);
    }
    item->setData(workspace::TaskId, chat.taskId);
    setChatRowBadges(item, chat);
    return item;
}

} // namespace bx::ui
