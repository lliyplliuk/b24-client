#include "ui/universal/agenda_row_painter.h"

#include "ui/theme.h"
#include "ui/typography.h"

#include <QPainter>

namespace bx::ui {

namespace {

constexpr int kHeadingHeight = 34;
constexpr int kRowHeight = 30;
constexpr int kSide = 16;
constexpr int kDotSize = 9;
constexpr int kTimeWidth = 120;

bool isHeading(const QModelIndex &index)
{
    return index.data(AgendaRowPainter::KeyRole).toString().isEmpty();
}

} // namespace

QSize AgendaRowPainter::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    return {option.rect.width(), isHeading(index) ? kHeadingHeight : kRowHeight};
}

void AgendaRowPainter::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const auto &colors = theme::palette();
    const QRect row = option.rect;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    QFont font = option.font;
    if (isHeading(index)) {
        painter->fillRect(row, colors.directory);
        painter->setPen(colors.border);
        painter->drawLine(row.bottomLeft(), row.bottomRight());
        const bool today = index.data(TodayRole).toBool();
        font.setPixelSize(secondaryTextPixels);
        font.setWeight(QFont::DemiBold);
        painter->setFont(font);
        painter->setPen(today ? colors.accent : colors.inkSoft);
        painter->drawText(row.adjusted(kSide, 0, -kSide, 0), Qt::AlignLeft | Qt::AlignVCenter, index.data().toString());
        painter->restore();
        return;
    }
    const bool selected = option.state & QStyle::State_Selected;
    painter->fillRect(row, selected ? colors.selected : colors.surface);
    if (option.state & QStyle::State_HasFocus && selected) {
        painter->setPen(QPen(colors.accent, 1));
        painter->drawRect(QRectF(row).adjusted(0.5, 0.5, -0.5, -0.5));
    }
    QColor color = index.data(ColorRole).value<QColor>();
    if (!color.isValid())
        color = colors.accent;
    const bool tentative = index.data(TentativeRole).toBool();
    const QRectF dot(row.left() + kSide, row.center().y() - kDotSize / 2.0 + 1, kDotSize, kDotSize);
    painter->setPen(tentative ? QPen(color, 1.5) : Qt::NoPen);
    painter->setBrush(tentative ? QBrush(colors.surface) : QBrush(color));
    painter->drawEllipse(dot);

    font.setPixelSize(secondaryTextPixels);
    font.setWeight(QFont::Normal);
    painter->setFont(font);
    painter->setPen(colors.muted);
    const QRect time(row.left() + kSide + kDotSize + 10, row.top(), kTimeWidth, row.height());
    painter->drawText(time, Qt::AlignLeft | Qt::AlignVCenter, index.data(TimeRole).toString());

    const QRect text(time.right() + 8, row.top(), row.right() - kSide - time.right() - 8, row.height());
    QFont title = font;
    title.setWeight(QFont::DemiBold);
    const QFontMetrics plain = painter->fontMetrics(); // of the painter's device, as the text is drawn
    const QString name = index.data(Qt::AccessibleTextRole).toString();
    const QString detail = index.data(DetailRole).toString();
    painter->setFont(title);
    const QFontMetrics titleMetrics = painter->fontMetrics();
    const int titleWidth = std::min(titleMetrics.horizontalAdvance(name) + 1, text.width());
    painter->setPen(tentative ? colors.inkSoft : colors.ink);
    painter->drawText(QRect(text.left(), text.top(), titleWidth, text.height()), Qt::AlignLeft | Qt::AlignVCenter,
                      titleMetrics.elidedText(name, Qt::ElideRight, titleWidth));
    if (!detail.isEmpty() && titleWidth + 12 < text.width()) {
        painter->setFont(font);
        painter->setPen(colors.muted);
        const QRect rest(text.left() + titleWidth + 12, text.top(), text.width() - titleWidth - 12, text.height());
        painter->drawText(rest, Qt::AlignLeft | Qt::AlignVCenter, plain.elidedText(detail, Qt::ElideRight, rest.width()));
    }
    painter->restore();
}

} // namespace bx::ui
