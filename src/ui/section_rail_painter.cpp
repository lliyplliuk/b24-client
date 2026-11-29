#include "ui/section_rail_painter.h"
#include "ui/theme.h"

#include "ui/glyphs.h"
#include "ui/workspace_style.h"

namespace bx::ui {

SectionRailPainter::SectionRailPainter(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

QSize SectionRailPainter::sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const
{
    return {79, 65};
}

QFont SectionRailPainter::captionFont(bool active)
{
    return workspace::rowFont(bodyTextPixels, active);
}

int SectionRailPainter::captionWidth(const QString &caption)
{
    // The selected item is drawn bold, which is the widest variant.
    return QFontMetrics(captionFont(true)).horizontalAdvance(caption);
}

int SectionRailPainter::preferredItemWidth(const QStringList &captions, int minimumItemWidth)
{
    int width = minimumItemWidth;
    for (const auto &caption : captions)
        width = qMax(width, captionWidth(caption) + CaptionInset);
    return width;
}

void SectionRailPainter::paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    if (!index.isValid())
        return;
    auto caption = index.data(SectionRailCaption).toString();
    if (caption.isEmpty())
        caption = index.data().toString();
    const auto row = option.rect.adjusted(2, 2, -2, -2);
    const bool active = option.state & QStyle::State_Selected;
    const bool focused = option.state & QStyle::State_HasFocus;
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const auto &colors = theme::palette();
    p->setPen(focused ? QPen(colors.railFocus, 1.2) : Qt::NoPen);
    p->setBrush(active ? colors.railActive : (option.state & QStyle::State_MouseOver
        ? colors.railHover : QColor(Qt::transparent)));
    p->drawRoundedRect(row, 9, 9);
    const auto color = active ? colors.railActiveInk : colors.railMuted;
    const auto elapsed = index.data(SectionRailSubtitle).toString();
    const bool running = index.data(SectionRailLive).toBool();
    const auto clockColor = running ? colors.railLive : color;
    const int iconTop = row.top() + (elapsed.isEmpty() ? 7 : 3);
    paintGlyph(*p, Glyph(index.data(SectionGlyph).toInt()), QRectF(row.center().x() - 10, iconTop, 21, 21), clockColor);
    p->setPen(color);
    p->setFont(captionFont(active));
    const int captionTop = elapsed.isEmpty() ? 33 : 25;
    p->drawText(row.adjusted(2, captionTop, -2, -4), Qt::AlignHCenter | Qt::AlignTop, caption);
    if (!elapsed.isEmpty()) {
        p->setPen(clockColor);
        p->setFont(workspace::rowFont(secondaryTextPixels, true));
        p->drawText(row.adjusted(2, 43, -2, -1), Qt::AlignHCenter | Qt::AlignTop, elapsed);
    }
    if (running) {
        p->setPen(Qt::NoPen);
        p->setBrush(clockColor);
        p->drawEllipse(QRect(row.center().x() + 10, iconTop + 1, 5, 5));
    }
    const auto count = index.data(SectionUnreadCount).toLongLong();
    if (count > 0) {
        const auto text = count > 99 ? QStringLiteral("99+") : QString::number(count);
        p->setFont(workspace::rowFont(secondaryTextPixels, true));
        const int width = qMax(19, p->fontMetrics().horizontalAdvance(text) + 6);
        const QRect badge(row.right() - width, row.top(), width, 19);
        p->setPen(Qt::NoPen);
        p->setBrush(colors.danger);
        p->drawRoundedRect(badge, 7, 7);
        p->setPen(colors.onDanger);
        p->drawText(badge, Qt::AlignCenter, text);
    }
    p->restore();
}

} // namespace bx::ui
