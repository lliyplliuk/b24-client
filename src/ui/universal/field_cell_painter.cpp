#include "ui/universal/field_cell_painter.h"

#include "ui/theme.h"
#include "ui/universal/field_cell.h"
#include "ui/avatar_painter.h"

#include <QPainter>

#include <algorithm>

namespace bx::ui {

namespace {

constexpr int kRowHeight = 34;
constexpr int kSide = 10;
constexpr int kAvatarSize = 22;
constexpr int kMarkSize = 9;
constexpr int kGap = 7;

} // namespace

FieldCellPainter::FieldCellPainter(QObject *parent) : QStyledItemDelegate(parent) {}

QSize FieldCellPainter::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const QSize base = QStyledItemDelegate::sizeHint(option, index);
    return {base.width() + kAvatarSize + kGap, std::max(base.height(), kRowHeight)};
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
        text.setLeft(mark.right() + kGap);
    }
    if (cell.color.isValid()) {
        const QRectF mark(text.left(), box.center().y() - kMarkSize / 2.0 + 1, kMarkSize, kMarkSize);
        painter->setPen(Qt::NoPen);
        painter->setBrush(cell.color);
        painter->drawEllipse(mark);
        text.setLeft(int(mark.right()) + kGap);
    }
    painter->setFont(option.font);
    painter->setPen(colors.ink);
    const Qt::Alignment align = (cell.numeric ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter;
    painter->drawText(text, int(align), option.fontMetrics.elidedText(cell.text, Qt::ElideRight, text.width()));
    painter->restore();
}

} // namespace bx::ui
