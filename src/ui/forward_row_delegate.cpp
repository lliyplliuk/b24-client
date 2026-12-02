#include "ui/forward_row_delegate.h"

#include "ui/theme.h"

#include <QPainter>
#include <QPainterPath>

namespace bx::ui {

QSize ForwardRowDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const
{
    return {220, RowHeight};
}

void ForwardRowDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyleOptionViewItem row(option);
    initStyleOption(&row, index);
    const auto box = row.rect.adjusted(1, 1, -1, -1);
    painter->save();
    painter->setClipRect(row.rect);
    painter->setRenderHint(QPainter::Antialiasing);
    if (row.state.testFlag(QStyle::State_Selected) || row.state.testFlag(QStyle::State_MouseOver)) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(theme::palette().selected);
        painter->drawRoundedRect(box, theme::radius::Small, theme::radius::Small);
    }

    const int padding = theme::space::S;
    const int avatarTop = box.top() + (box.height() - AvatarSide) / 2;
    if (!row.icon.isNull())
        row.icon.paint(painter, QRect(box.left() + padding, avatarTop, AvatarSide, AvatarSide));

    const bool marked = index.data(ForwardRowMarkRole).toBool();
    constexpr int checkSide = 20;
    const QRect check(box.right() - padding - checkSide + 1, box.center().y() - checkSide / 2, checkSide, checkSide);
    painter->setPen(QPen(marked ? theme::palette().accent : theme::palette().inputBorder,
                         marked ? 2 : 1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(marked ? theme::palette().accent : QColor(Qt::transparent));
    painter->drawRoundedRect(check, theme::radius::Handle, theme::radius::Handle);
    if (marked) {
        painter->setPen(QPen(theme::palette().onAccent, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath tick(check.topLeft() + QPointF(5, 10));
        tick.lineTo(check.topLeft() + QPointF(8, 13));
        tick.lineTo(check.topLeft() + QPointF(15, 6));
        painter->drawPath(tick);
    }

    const auto type = index.data(ForwardRowTypeRole).toString();
    const auto textLeft = box.left() + padding + AvatarSide + theme::space::S;
    const auto textRight = check.left() - theme::space::S;
    const QRect text(textLeft, box.top() + theme::space::S, qMax(0, textRight - textLeft),
                    box.height() - 2 * theme::space::S);
    // One source of the metrics of the row: the sizes of both lines come from it.
    const auto &metrics = option.fontMetrics;
    const int nameHeight = metrics.height();
    const int typeHeight = metrics.height();
    const int top = text.top() + (text.height() - nameHeight - (type.isEmpty() ? 0 : typeHeight)) / 2;
    auto nameFont = row.font;
    nameFont.setWeight(QFont::DemiBold);
    painter->setFont(nameFont);
    painter->setPen(theme::palette().ink);
    painter->drawText(QRect(text.left(), top, text.width(), nameHeight), Qt::AlignVCenter | Qt::AlignLeft,
                      metrics.elidedText(row.text, Qt::ElideRight, text.width()));
    if (!type.isEmpty()) {
        painter->setFont(option.font);
        painter->setPen(theme::palette().muted);
        painter->drawText(QRect(text.left(), top + nameHeight, text.width(), typeHeight),
                          Qt::AlignVCenter | Qt::AlignLeft,
                          metrics.elidedText(type, Qt::ElideRight, text.width()));
    }
    painter->restore();
}

} // namespace bx::ui
