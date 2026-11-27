#pragma once

#include "ui/universal/time_grid_item.h"

#include <QRectF>

class QPainter;

namespace bx::ui::timegrid {

// One look for an item block in the hour grid and in the all-day strip: a tint of the item's colour
// with a bar of the full colour on the left; a tentative item is hollow with a dashed outline.
// caption: the time line under the title; empty for the strip. continuesBefore: the item began
// before the visible piece, so the piece has no starting bar.
void paintBlock(QPainter &painter, const QRectF &rect, const TimeGridItem &item, const QString &caption,
                bool continuesBefore = false);

// The keyboard focus mark around an item block.
void paintFocus(QPainter &painter, const QRectF &rect);

} // namespace bx::ui::timegrid
