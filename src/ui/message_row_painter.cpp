#include "ui/special_message_painter.h"
#include "ui/message_row_painter.h"
#include "ui/row_paint_primitives.h"
#include "ui/link_preview_painter.h"
#include "ui/file_preview_painter.h"
#include "ui/avatar_painter.h"

#include <QPainterPath>

namespace bx::workspace {

QSize MessageRowPainter::sizeHint(int width, const QModelIndex &index) const
{
    const auto detail = index.data(Detail).toString();
    const int bubbleWidth = rows.messageBubbleWidth(width, index);
    const int bodyWidth = index.data(Id).toString().isEmpty() ? width - 2 * rows.emptyNoteInset() : bubbleWidth - 24;
    const auto entries = rows.files(index, MessageFiles);
    const int textHeight = detail.isEmpty() && (!entries.isEmpty() || SpecialMessagePainter::hasCard(index)) ? 0 : rows.bodyHeight(index, detail, bodyWidth);
    return QSize(0, RowPainter::messageRowTop + RowPainter::messageRowBottom + RowPainter::messageBodyTop + RowPainter::messageBodyBottom
                     + SpecialMessagePainter::height(index, bubbleWidth - 20) + textHeight + rows.messageHeader(index) +
                     rows.messageContext(index) + rows.fileHeight(entries, bubbleWidth - 20, RowPainter::AttachmentSection::Media)
                     + rows.fileHeight(entries, bubbleWidth - 20, RowPainter::AttachmentSection::Documents) +
                     rows.linkPreviewHeight(index) +
                     rows.messageTime(index) + rows.messageDividers(index) + rows.viewedByLineHeight(index));
}

void MessageRowPainter::paintMessage(QPainter &p, const QStyleOptionViewItem &option, const QModelIndex &index,
                              const QString &title, const QString &detail) const
{
    const QRect r = option.rect;
    const auto &colors = theme::palette();
    if (index.data(Id).toString().isEmpty()) {
        rows.body(p, rows.messageContentRect(r, index), index, detail, Muted);
        return;
    }
    const auto day = index.data(DayDivider).toString();
    if (!day.isEmpty()) {
        const int width = QFontMetrics(rowFont(ui::secondaryTextPixels, true)).horizontalAdvance(day) + 20;
        const QRect stamp(r.center().x() - width / 2, r.top() + 3, width, 19);
        paintBadge(p, stamp, day, ui::secondaryTextPixels, colors.messageDayBadge, colors.messageDayInk, 9);
    }
    if (index.data(UnreadDivider).toBool()) {
        const auto band = QRect(r.left() + 8, r.top() + rows.messageDay(index) + 3, r.width() - 16, 24);
        const int width = qMin(band.width(),
            QFontMetrics(rowFont(ui::secondaryTextPixels, true)).horizontalAdvance(UnreadMessages) + 18);
        const auto caption = QRect(band.center().x() - width / 2, band.top(), width, band.height());
        p.setPen(colors.messageUnreadLine);
        if (caption.left() > band.left() + 6) {
            const int y = band.center().y();
            p.drawLine(band.left(), y, caption.left() - 6, y);
            p.drawLine(caption.right() + 6, y, band.right(), y);
        }
        paintBadge(p, caption, UnreadMessages, ui::secondaryTextPixels, colors.messageUnreadBadge, Accent, 7);
    }
    const bool outgoing = index.data(Outgoing).toBool();
    const QRect bubble = rows.messageBubble(r, index);
    const bool system = index.data(SystemMessage).toBool();
    if (!system && !outgoing && !title.isEmpty() && rows.messageAvatarSpace(r.width())) {
        const QRect avatar(r.left() + 4, bubble.top() + 4, 26, 26);
        paintAvatar(p, avatar, title, AvatarKind::Person, index.data(AvatarImage).value<QPixmap>());
    }
    // The accent contour goes with the list's focus; a selection nobody is looking at must not read as
    // a special message.
    const auto outline = itemOutline(option, system ? colors.messageSystemBorder
        : outgoing ? colors.messageOutBorder : colors.messageInBorder);
    if (rows.m_style != Row::TaskContent && index.data(SpecialMessagePainter::StickerUrl).toUrl().isEmpty())
        fill(p, bubble, system ? colors.messageSystemFill : outgoing ? colors.messageOutFill : Surface,
             outline, system ? 7 : 12);
    if (!title.isEmpty())
        line(p, QRect(bubble.left() + 12, bubble.top() + 4, bubble.width() - 23, RowPainter::messageHeaderHeight),
             title, ui::secondaryTextPixels, Accent, true);
    int contextTop = bubble.top() + 5 + rows.messageHeader(index);
    const auto forward = index.data(ForwardByline).toString();
    if (!forward.isEmpty()) {
        const QPoint mark(bubble.left() + 12, contextTop + 8);
        QPainterPath arrow;
        arrow.moveTo(mark + QPoint(0, 4));
        arrow.quadTo(mark + QPoint(1, -2), mark + QPoint(10, 0));
        arrow.moveTo(mark + QPoint(7, -3));
        arrow.lineTo(mark + QPoint(10, 0));
        arrow.lineTo(mark + QPoint(7, 3));
        p.setPen(QPen(Accent, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(arrow);
        line(p, QRect(bubble.left() + 28, contextTop, bubble.width() - 39, RowPainter::messageForwardHeight),
             forward, ui::secondaryTextPixels, Accent, true);
        contextTop += RowPainter::messageForwardHeight;
    }
    const FilePreviewPainter attachments{rows};
    using Section = RowPainter::AttachmentSection;
    if (!index.data(ReplyByline).toString().isEmpty())
        attachments.paintQuote(p, rows.replyHeaderRect(r, index), index, outgoing);
    const auto entries = rows.files(index, MessageFiles);
    SpecialMessagePainter{rows}.paint(p, index, r);
    attachments.paintFiles(p, rows.firstFileRect(r, index, Section::Media), entries, Section::Media);
    if (!detail.isEmpty() || (entries.isEmpty() && !SpecialMessagePainter::hasCard(index)))
        rows.body(p, rows.messageContentRect(r, index), index, detail, Ink);
    attachments.paintFiles(p, rows.firstFileRect(r, index, Section::Documents), entries, Section::Documents);
    if (rows.m_linkPreview)
        LinkPreviewPainter{rows}.paintLinkCards(p, r, index);
    const auto delivery = rows.deliveryText(index);
    if (rows.m_style == Row::Message && !system) {
        for (const auto &target : rows.reactionTargets(index, bubble)) {
            fill(p, target.rect, target.own ? colors.reactionOwnFill : colors.reactionFill,
                 target.own ? colors.reactionOwnBorder : colors.reactionBorder, 6);
            const QRect emojiRect(target.rect.left() + RowPainter::reactionIconPadding, target.rect.top(),
                                  RowPainter::reactionGlyphBox, target.rect.height());
            p.setFont(reactionFont(17));
            p.setPen(Ink);
            p.drawText(emojiRect, Qt::AlignCenter, reactionGlyph(target.code));
            if (!target.person.isEmpty()) {
                const auto photos = index.data(MessageReactionAvatars).toMap();
                const auto url = target.person.value(QStringLiteral("avatar")).toUrl();
                const QRect photo(target.rect.left() + RowPainter::reactionCountOffset,
                                  target.rect.top() + (target.rect.height() - RowPainter::reactionAvatarSide) / 2,
                                  RowPainter::reactionAvatarSide, RowPainter::reactionAvatarSide);
                paintAvatar(p, photo, target.person.value(QStringLiteral("name")).toString(), AvatarKind::Person,
                            url.isEmpty() ? QPixmap() : photos.value(url.toString()).value<QPixmap>());
                continue;
            }
            p.setFont(rowFont(ui::secondaryTextPixels, target.own));
            p.setPen(target.own ? colors.reactionOwnInk : colors.reactionInk);
            p.drawText(target.rect.adjusted(RowPainter::reactionCountOffset, 0, -RowPainter::reactionCountPadding, 0),
                       Qt::AlignCenter | Qt::TextSingleLine, target.count);
        }
    }
    if (!delivery.isEmpty())
        paintRowTime(p, rows.deliveryRect(bubble), delivery, ConversationMetaInk);
    const auto viewed = rows.viewedByLine(index, r);
    if (!viewed.plainRect.isEmpty()) {
        // The read receipt of the last message: the same double check as in the delivery line,
        // the name and the «ещё N» open the list of the viewers.
        p.setFont(rowFont(ui::secondaryTextPixels));
        p.setPen(Muted);
        p.drawText(viewed.plainRect, Qt::AlignLeft | Qt::AlignVCenter, viewed.plain);
        if (!viewed.moreRect.isEmpty()) {
            p.setPen(Accent);
            p.drawText(viewed.moreRect, Qt::AlignLeft | Qt::AlignVCenter, viewed.more);
            p.drawLine(viewed.moreRect.left(), viewed.moreRect.bottom() - 1,
                       viewed.moreRect.right(), viewed.moreRect.bottom() - 1);
        }
    }
}

} // namespace bx::workspace
