#pragma once

#include "ui/row_painter.h"

#include <iterator>

class QListWidgetItem;

namespace bx::workspace {

struct SpecialMessagePainter {
    const RowPainter &rows;
    enum Role { Poll = NoticeTargets + 1, StickerUrl, BrowserUrl, EmptyContent, BaseAccessibleText };
    static constexpr int rowRoles[] = {Id, Title, Detail, Meta, Count, Outgoing, MarkupHtml, MarkupBlock, DayDivider,
        UnreadDivider, AvatarUrl,
        AvatarImage, AvatarType, Pinned, TaskId, MarkedUnread, ForwardByline, ReplyByline, ReplyPreview,
        NoticePresentation, MessageFiles, ReplyFiles, SystemMessage, HasMention, HasReaction, ProjectAvatarColor,
        ProjectAvatarVariant, ProjectAvatarType, ReceiptMessageId, ContactOnlineUntil, ContactPosition,
        ReplyTargetId, MessageAuthor, RawMessageBody, MessageReactionCounts, OwnMessageReactions, MessageSeen,
        MessageUnread, MessageCalendarDay, MessageLinks, CountPartial, ChatMessagePreview, NoticeTargets,
        ContactWorkday, MessageReactionPeople, MessageReactionAvatars,
        Poll, StickerUrl, BrowserUrl, EmptyContent, BaseAccessibleText};
    static constexpr bool distinctRoles()
    {
        for (std::size_t i = 0; i < std::size(rowRoles); ++i)
            for (std::size_t j = i + 1; j < std::size(rowRoles); ++j)
                if (rowRoles[i] == rowRoles[j])
                    return false;
        return true;
    }

    static QString voiceCaption(const MessageFile &file);
    static QString browserLinkCaption();
    static void updatePoll(QListWidgetItem *item, const MessagePoll &poll);
    static bool hasCard(const QModelIndex &index);
    static int height(const QModelIndex &index, int width);
    void paint(QPainter &p, const QModelIndex &index, const QRect &row) const;
    QRect optionRect(const QModelIndex &index, const QRect &row, qsizetype option) const;
    QRect browserActionRect(const QModelIndex &index, const QRect &row) const;
    std::function<void()> actionAt(const QModelIndex &index, const QRect &row, const QPoint &point) const;
    void paintVoice(QPainter &p, const QRect &rect, const MessageFile &file) const;
    void paintSticker(QPainter &p, const QRect &rect, const MessageFile &file) const;

private:
    QPoint origin(const QModelIndex &index, const QRect &row) const;
};

static_assert(SpecialMessagePainter::distinctRoles(), "two item data roles of a message row share a number");

} // namespace bx::workspace
