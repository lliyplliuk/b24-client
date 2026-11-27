#include "ui/universal/time_grid_block_painter.h"

#include "ui/theme.h"
#include "ui/typography.h"

#include <QPainter>
#include <QPainterPath>

namespace bx::ui::timegrid {

namespace {

constexpr int kBarWidth = 3;
constexpr int kPadding = 4;
constexpr int kTintAlpha = 56;

} // namespace

void paintBlock(QPainter &painter, const QRectF &rect, const TimeGridItem &item, const QString &caption,
                bool continuesBefore)
{
    const auto &colors = theme::palette();
    const QColor color = item.color.isValid() ? item.color : colors.accent;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    const qreal radius = theme::radius::Small;
    const QRectF box = rect.adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath shape;
    shape.addRoundedRect(box, radius, radius);
    if (item.tentative) {
        painter.fillPath(shape, colors.surface);
        QPen outline(color, 1.4, Qt::DashLine);
        painter.setPen(outline);
        painter.drawPath(shape);
    } else {
        QColor tint = color;
        tint.setAlpha(kTintAlpha);
        painter.fillPath(shape, colors.surface);
        painter.fillPath(shape, tint);
        painter.save();
        painter.setClipPath(shape);
        if (!continuesBefore)
            painter.fillRect(QRectF(box.left(), box.top(), kBarWidth, box.height()), color);
        painter.restore();
    }

    QRectF text = box.adjusted(kBarWidth + kPadding, 1, -kPadding, -1);
    if (continuesBefore)
        text.adjust(-kBarWidth, 0, 0, 0);
    painter.setClipRect(box);
    QFont title = painter.font();
    title.setPixelSize(secondaryTextPixels - 1);
    title.setWeight(QFont::DemiBold);
    QFont small = title;
    small.setPixelSize(secondaryTextPixels - 2);
    small.setWeight(QFont::Normal);
    const QFontMetricsF titleMetrics(title), smallMetrics(small);
    const QColor ink = item.tentative ? colors.inkSoft : colors.ink;

    const bool oneLine = text.height() < titleMetrics.height() + smallMetrics.height();
    // A block lower than the title line (a quarter-hour event) gets the smaller font, centred.
    const bool tiny = text.height() < titleMetrics.height();
    QFont lineFont = title;
    if (tiny)
        lineFont.setPixelSize(small.pixelSize());
    const QFontMetricsF lineMetrics(lineFont);
    painter.setFont(lineFont);
    painter.setPen(ink);
    QString line = item.title;
    if (oneLine && !caption.isEmpty())
        line = caption + QLatin1Char(' ') + item.title;
    const QRectF lineRect = tiny ? QRectF(text.left(), box.top(), text.width(), box.height())
                                 : QRectF(text.left(), text.top(), text.width(), titleMetrics.height());
    painter.drawText(lineRect, Qt::AlignLeft | Qt::AlignVCenter,
                     lineMetrics.elidedText(line, Qt::ElideRight, text.width()));
    if (oneLine) {
        painter.restore();
        return;
    }
    painter.setFont(small);
    painter.setPen(colors.muted);
    qreal y = text.top() + titleMetrics.height();
    for (const auto &extra : {caption, item.detail}) {
        if (extra.isEmpty() || y + smallMetrics.height() > text.bottom() + 1)
            continue;
        painter.drawText(QRectF(text.left(), y, text.width(), smallMetrics.height()), Qt::AlignLeft | Qt::AlignVCenter,
                         smallMetrics.elidedText(extra, Qt::ElideRight, text.width()));
        y += smallMetrics.height();
    }
    painter.restore();
}

void paintFocus(QPainter &painter, const QRectF &rect)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(theme::palette().accent, 2));
    const qreal radius = theme::radius::Small + 1;
    painter.drawRoundedRect(rect.adjusted(-1, -1, 1, 1), radius, radius);
    painter.restore();
}

} // namespace bx::ui::timegrid
