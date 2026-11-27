#include "ui/universal/time_grid_header.h"

#include "ui/theme.h"
#include "ui/typography.h"
#include "ui/universal/time_grid_block_painter.h"

#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QPainter>

namespace bx::ui {

using namespace timegrid;

namespace {

constexpr int kStripPadding = 3;

} // namespace

TimeGridHeader::TimeGridHeader(const State &state, QWidget *parent) : QWidget(parent), m_state(state)
{
    setMouseTracking(true);
    setAccessibleName(QStringLiteral("Весь день"));
    updateHeight();
}

int TimeGridHeader::lanes() const
{
    return std::max(1, laneCount(m_state.spans));
}

void TimeGridHeader::updateHeight()
{
    setFixedHeight(kDayHeaderHeight + lanes() * kLaneHeight + 2 * kStripPadding);
    update();
}

double TimeGridHeader::dayWidth() const
{
    return m_state.dayWidth(contentsRect().width());
}

QRectF TimeGridHeader::spanRect(const AllDaySpan &span) const
{
    const double width = dayWidth();
    return {kGutterWidth + span.firstDay * width + 1, double(kDayHeaderHeight + kStripPadding + span.lane * kLaneHeight),
            (span.lastDay - span.firstDay + 1) * width - kItemGap - 1, double(kLaneHeight - kItemGap)};
}

QPoint TimeGridHeader::stripPointAt(int day) const
{
    return QPoint(int(kGutterWidth + (day + 0.5) * dayWidth()),
                  kDayHeaderHeight + kStripPadding + laneCount(m_state.spans) * kLaneHeight + kStripPadding / 2 + 1);
}

int TimeGridHeader::spanAt(const QPoint &point) const
{
    for (int i = int(m_state.spans.size()) - 1; i >= 0; --i)
        if (spanRect(m_state.spans.at(i)).contains(point))
            return i;
    return -1;
}

void TimeGridHeader::paintEvent(QPaintEvent *)
{
    const auto &colors = theme::palette();
    QPainter p(this);
    p.fillRect(rect(), colors.surface);
    const double width = dayWidth();
    const QDate today = m_state.now.isValid()
        ? (m_state.zone.isValid() ? m_state.now.toTimeZone(m_state.zone) : m_state.now.toLocalTime()).date() : QDate();

    QFont names = p.font();
    names.setPixelSize(secondaryTextPixels);
    for (int day = 0; day < m_state.days.size(); ++day) {
        const QDate date = m_state.days.at(day);
        const QRectF cell(kGutterWidth + day * width, 0, width, kDayHeaderHeight);
        const bool isToday = date == today;
        names.setWeight(isToday ? QFont::Bold : QFont::Normal);
        p.setFont(names);
        p.setPen(isToday ? colors.accent : colors.inkSoft);
        p.drawText(cell, Qt::AlignCenter, m_state.names.toString(date, QStringLiteral("ddd, d")));
        if (isToday) {
            QColor tint = colors.selected;
            tint.setAlpha(110);
            p.fillRect(QRectF(cell.left(), kDayHeaderHeight, width, height() - kDayHeaderHeight), tint);
        }
    }

    QFont label = p.font();
    label.setPixelSize(secondaryTextPixels - 3);
    label.setWeight(QFont::Normal);
    p.setFont(label);
    p.setPen(colors.muted);
    p.drawText(QRect(0, kDayHeaderHeight, kGutterWidth - 6, height() - kDayHeaderHeight),
               Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("весь\nдень"));

    p.setPen(colors.border);
    p.drawLine(kGutterWidth, kDayHeaderHeight, contentsRect().right() + 1, kDayHeaderHeight);
    p.drawLine(0, height() - 1, width * m_state.days.size() + kGutterWidth, height() - 1);
    for (int day = 0; day <= m_state.days.size(); ++day) {
        const double x = kGutterWidth + day * width;
        p.drawLine(QPointF(x, kDayHeaderHeight), QPointF(x, height()));
    }
    const int focusItem = m_state.focused ? m_state.currentItem() : -1;
    for (const auto &span : m_state.spans) {
        paintBlock(p, spanRect(span), m_state.items.at(span.item), {}, span.continuesBefore);
        if (span.item == focusItem)
            paintFocus(p, spanRect(span));
    }
}

void TimeGridHeader::mousePressEvent(QMouseEvent *event)
{
    m_pressed = event->button() == Qt::LeftButton ? spanAt(event->position().toPoint()) : -1;
    QWidget::mousePressEvent(event);
}

void TimeGridHeader::mouseReleaseEvent(QMouseEvent *event)
{
    const int span = event->button() == Qt::LeftButton ? spanAt(event->position().toPoint()) : -1;
    if (span >= 0 && span == m_pressed)
        emit itemActivated(m_state.spans.at(span).item);
    m_pressed = -1;
    QWidget::mouseReleaseEvent(event);
}

void TimeGridHeader::mouseDoubleClickEvent(QMouseEvent *event)
{
    const auto point = event->position().toPoint();
    const double width = dayWidth();
    if (event->button() != Qt::LeftButton || spanAt(point) >= 0 || point.y() < kDayHeaderHeight
        || point.x() < kGutterWidth || width <= 0)
        return QWidget::mouseDoubleClickEvent(event);
    const int day = int((point.x() - kGutterWidth) / width);
    if (day >= 0 && day < m_state.days.size())
        emit createRequested(m_state.days.at(day));
}

void TimeGridHeader::contextMenuEvent(QContextMenuEvent *event)
{
    const int span = spanAt(event->pos());
    if (span < 0)
        return QWidget::contextMenuEvent(event);
    emit menuRequested(m_state.spans.at(span).item, event->globalPos());
    event->accept();
}

void TimeGridHeader::mouseMoveEvent(QMouseEvent *event)
{
    setCursor(spanAt(event->position().toPoint()) >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    QWidget::mouseMoveEvent(event);
}

} // namespace bx::ui
