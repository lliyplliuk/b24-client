#include "ui/universal/field_cell_painter.h"

#include "ui/glyphs.h"
#include "ui/theme.h"
#include "ui/universal/field_cell.h"
#include "ui/avatar_painter.h"
#include "ui/typography.h"

#include <QPainter>

#include <algorithm>

namespace bx::ui {

namespace {

constexpr int kRowHeight = 34;
constexpr int kSide = theme::space::S; // the header text starts at the same x
constexpr int kCheckSize = 16;
constexpr int kAvatarSize = 22;
constexpr int kMarkSize = 9;
constexpr int kGap = theme::space::S;

} // namespace

FieldCellPainter::FieldCellPainter(QObject *parent) : QStyledItemDelegate(parent) {}

QFont FieldCellPainter::captionFont(const QFont &font)
{
    QFont caption(font);
    caption.setPixelSize(secondaryTextPixels);
    return caption;
}

int FieldCellPainter::rowHeight(const QFont &font, bool caption)
{
    if (!caption)
        return kRowHeight;
    const int lines = QFontMetrics(font).height() + QFontMetrics(captionFont(font)).height();
    return std::max(kRowHeight, lines + 2 * theme::space::Xs);
}

QSize FieldCellPainter::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const QSize base = QStyledItemDelegate::sizeHint(option, index);
    const FieldCell cell = index.data(FieldCellRole).value<FieldCell>();
    // What paint() lays out: the side gaps, the avatar or colour mark, and the text or the check mark.
    int width = 2 * kSide;
    if (cell.avatar)
        width += kAvatarSize + kGap;
    if (cell.color.isValid())
        width += kMarkSize + kGap;
    // elidedText cuts a text that fills its box to the pixel: a little slack keeps the last letter.
    const int line = cell.flag ? kCheckSize : option.fontMetrics.horizontalAdvance(cell.text);
    const int caption = cell.caption.isEmpty() ? 0 : QFontMetrics(captionFont(option.font)).horizontalAdvance(cell.caption);
    width += std::max(line, caption) + (cell.flag ? 0 : theme::space::Xxs);
    return {width, std::max(base.height(), rowHeight(option.font, !cell.caption.isEmpty()))};
}

void FieldCellPainter::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const auto &colors = theme::palette();
    const QRect box = option.rect;
    const FieldCell cell = index.data(FieldCellRole).value<FieldCell>();
    const bool selected = option.state & QStyle::State_Selected;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->fillRect(box, selected ? colors.selected : colors.surface);
    painter->setPen(colors.borderSoft);
    painter->drawLine(box.bottomLeft(), box.bottomRight());
    if (option.state & QStyle::State_HasFocus) {
        painter->setPen(QPen(colors.accent, 1));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(QRectF(box).adjusted(0.5, 0.5, -0.5, -0.5));
    }
    QRect text = box.adjusted(kSide, 0, -kSide, 0);
    if (cell.avatar) {
        const QIcon avatar = requisiteAvatarIcon(m_avatars, cell.avatarName, cell.avatarUrl, workspace::AvatarKind::Person);
        const QRect mark(text.left(), box.center().y() - kAvatarSize / 2 + 1, kAvatarSize, kAvatarSize);
        avatar.paint(painter, mark);
        if (cell.badge && cell.badgeColor.isValid())
            workspace::paintAvatarMark(*painter, mark, *cell.badge, cell.badgeColor);
        text.setLeft(mark.right() + kGap);
    }
    if (cell.color.isValid()) {
        const QRectF mark(text.left(), box.center().y() - kMarkSize / 2.0 + 1, kMarkSize, kMarkSize);
        painter->setPen(Qt::NoPen);
        painter->setBrush(cell.color);
        painter->drawEllipse(mark);
        text.setLeft(int(mark.right()) + kGap);
    }
    if (cell.flag) {
        if (cell.check)
            paintGlyph(*painter, Glyph::Check,
                       QRectF(text.left(), box.center().y() - kCheckSize / 2.0 + 1, kCheckSize, kCheckSize), colors.accent);
        else { // «Нет» is a pale dash: it must differ from an empty value, which stays blank
            painter->setFont(option.font);
            painter->setPen(colors.muted);
            painter->drawText(text, int(Qt::AlignLeft | Qt::AlignVCenter), QStringLiteral("—"));
        }
        painter->restore();
        return;
    }
    painter->setFont(option.font);
    painter->setPen(colors.ink);
    const Qt::Alignment align = (cell.numeric ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter;
    if (!cell.caption.isEmpty()) {
        // Two lines centred together: the text, and the caption under it in the quieter ink.
        const QFont small = captionFont(option.font);
        const QFontMetrics smallMetrics(small);
        const int height = option.fontMetrics.height() + smallMetrics.height();
        const int top = box.top() + (box.height() - height) / 2;
        const QRect first(text.left(), top, text.width(), option.fontMetrics.height());
        const QRect second(text.left(), first.bottom() + 1, text.width(), smallMetrics.height());
        painter->drawText(first, int(align), option.fontMetrics.elidedText(cell.text, Qt::ElideRight, first.width()));
        painter->setFont(small);
        painter->setPen(selected ? colors.inkSoft : colors.muted);
        painter->drawText(second, int(align), smallMetrics.elidedText(cell.caption, Qt::ElideRight, second.width()));
        painter->restore();
        return;
    }
    painter->drawText(text, int(align), option.fontMetrics.elidedText(cell.text, Qt::ElideRight, text.width()));
    painter->restore();
}

} // namespace bx::ui
