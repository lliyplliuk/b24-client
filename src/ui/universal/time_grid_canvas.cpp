#include "ui/universal/time_grid_canvas.h"

#include "ui/theme.h"
#include "ui/typography.h"
#include "ui/universal/time_grid_block_painter.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

#include <algorithm>
#include <utility>

namespace bx::ui {

using namespace timegrid;

namespace {

constexpr int kSnapMinutes = 30;
constexpr int kNowDot = 8;

QDateTime inZone(const QDateTime &moment, const QTimeZone &zone)
{
    return zone.isValid() ? moment.toTimeZone(zone) : moment.toLocalTime();
}

// A drag of `minutes` rounded to the nearest step of the grid (kSnapMinutes).
int snapped(int minutes)
{
    const int half = kSnapMinutes / 2;
    return (minutes >= 0 ? minutes + half : minutes - half) / kSnapMinutes * kSnapMinutes;
}

// The same wall-clock time `days` later in zone, then `minutes` on: a move keeps the time of day
// across a change of the clocks.
QDateTime shifted(const QDateTime &moment, const QTimeZone &zone, int days, int minutes)
{
    return inZone(moment, zone).addDays(days).addSecs(qint64(minutes) * 60);
}

} // namespace

TimeGridCanvas::TimeGridCanvas(const State &state, QWidget *parent) : QWidget(parent), m_state(state)
{
    setMouseTracking(true);
    setMinimumHeight(24 * kHourHeight + 1);
    setAccessibleName(QStringLiteral("Часы"));
}

QRectF TimeGridCanvas::segmentRect(const TimedSegment &segment) const
{
    const double dayWidth = m_state.dayWidth(width());
    const double columnWidth = dayWidth / std::max(1, segment.columns);
    const double top = segment.startMinute * kHourHeight / 60.0;
    const double height = std::max(segment.endMinute - segment.startMinute, kShortestMinutes) * kHourHeight / 60.0;
    return {kGutterWidth + segment.day * dayWidth + segment.column * columnWidth + 1, top + 1,
            columnWidth - kItemGap - 1, height - 2};
}

QPoint TimeGridCanvas::pointAt(int day, const QTime &time) const
{
    const double dayWidth = m_state.dayWidth(width());
    return QPoint(int(kGutterWidth + (day + 0.5) * dayWidth), (time.hour() * 60 + time.minute()) * kHourHeight / 60);
}

int TimeGridCanvas::segmentAt(const QPoint &point) const
{
    for (int i = int(m_state.segments.size()) - 1; i >= 0; --i)
        if (segmentRect(m_state.segments.at(i)).contains(point))
            return i;
    return -1;
}

bool TimeGridCanvas::onResizeEdge(int segment, const QPoint &point) const
{
    if (segment < 0 || segment >= m_state.segments.size())
        return false;
    const auto &piece = m_state.segments.at(segment);
    if (piece.continuesAfter || !m_state.items.at(piece.item).movable)
        return false;
    // The platform's drag distance is the edge; a block too short for an edge and a body only moves.
    const auto rect = segmentRect(piece);
    const int edge = QApplication::startDragDistance();
    return rect.height() > 2 * edge && point.y() >= rect.bottom() - edge && rect.contains(point);
}

int TimeGridCanvas::dayAt(double x) const
{
    const double dayWidth = m_state.dayWidth(width());
    if (dayWidth <= 0 || m_state.days.isEmpty())
        return 0;
    return std::clamp(int((x - kGutterWidth) / dayWidth), 0, int(m_state.days.size()) - 1);
}

TimeGridItem TimeGridCanvas::ghost() const
{
    if (m_drag.active && m_drag.item >= 0 && m_drag.item < m_state.items.size()) {
        auto item = m_state.items.at(m_drag.item);
        item.start = m_drag.start;
        item.end = m_drag.end;
        return item;
    }
    return m_ghost.shown ? m_ghost.item : TimeGridItem();
}

void TimeGridCanvas::cancelDrag()
{
    if (m_drag.item < 0)
        return;
    m_drag = {};
    m_pressed = -1; // the release that follows opens nothing
    update();
}

void TimeGridCanvas::endMove()
{
    m_ghost = {};
    update();
}

void TimeGridCanvas::itemsChanged()
{
    if (m_drag.item < 0)
        return;
    const auto found = std::find_if(m_state.items.cbegin(), m_state.items.cend(),
                                    [&](const TimeGridItem &item) { return item.key == m_drag.key; });
    if (found == m_state.items.cend()) {
        cancelDrag();
        return;
    }
    m_drag.item = int(found - m_state.items.cbegin());
    m_pressed = -1;
}

void TimeGridCanvas::updateDrag(const QPoint &point)
{
    const auto &item = m_state.items.at(m_drag.item);
    const int minutes = snapped((point.y() - m_drag.origin.y()) * 60 / kHourHeight);
    if (m_drag.resize) {
        // The end moves; the block keeps at least one step (or its own length, when shorter).
        const qint64 shortest = std::min<qint64>(item.start.secsTo(item.end), qint64(kSnapMinutes) * 60);
        auto end = item.end.addSecs(qint64(minutes) * 60);
        if (item.start.secsTo(end) < shortest)
            end = item.start.addSecs(shortest);
        m_drag.start = item.start;
        m_drag.end = end;
        return;
    }
    const int days = dayAt(point.x()) - dayAt(m_drag.origin.x());
    m_drag.start = shifted(item.start, m_state.zone, days, minutes);
    m_drag.end = shifted(item.end, m_state.zone, days, minutes);
}

void TimeGridCanvas::paintGhost(QPainter &painter, const TimeGridItem &item) const
{
    // The new place, drawn hollow (the tentative look) over the grid, a piece per day as any item.
    auto shown = item;
    shown.tentative = true;
    for (const auto &segment : layoutTimed({shown}, m_state.days, m_state.zone))
        paintBlock(painter, segmentRect(segment), shown, timeCaption(shown), segment.continuesBefore);
}

QString TimeGridCanvas::timeCaption(const TimeGridItem &item) const
{
    const auto from = inZone(item.start, m_state.zone).time().toString(m_state.timeFormat);
    const auto to = inZone(item.end, m_state.zone).time().toString(m_state.timeFormat);
    return item.end > item.start ? from + QStringLiteral(" – ") + to : from;
}

void TimeGridCanvas::paintEvent(QPaintEvent *)
{
    const auto &colors = theme::palette();
    QPainter p(this);
    p.fillRect(rect(), colors.surface);
    const double dayWidth = m_state.dayWidth(width());

    // Today's column.
    const QDateTime now = m_state.now.isValid() ? inZone(m_state.now, m_state.zone) : QDateTime();
    const int today = now.isValid() ? int(m_state.days.indexOf(now.date())) : -1;
    if (today >= 0) {
        QColor tint = colors.selected;
        tint.setAlpha(110);
        p.fillRect(QRectF(kGutterWidth + today * dayWidth, 0, dayWidth, height()), tint);
    }

    QFont label = p.font();
    label.setPixelSize(secondaryTextPixels - 2);
    p.setFont(label);
    for (int hour = 0; hour <= 24; ++hour) {
        const int y = hour * kHourHeight;
        p.setPen(colors.border);
        p.drawLine(kGutterWidth, y, width(), y);
        if (hour < 24) {
            p.setPen(colors.borderSoft);
            p.drawLine(QPointF(kGutterWidth, y + kHourHeight / 2.0), QPointF(width(), y + kHourHeight / 2.0));
        }
        if (hour > 0 && hour < 24) {
            p.setPen(colors.muted);
            p.drawText(QRect(0, y - kHourHeight / 2, kGutterWidth - 8, kHourHeight), Qt::AlignRight | Qt::AlignVCenter,
                       QTime(hour, 0).toString(m_state.timeFormat));
        }
    }
    p.setPen(colors.border);
    for (int day = 0; day <= m_state.days.size(); ++day) {
        const double x = kGutterWidth + day * dayWidth;
        p.drawLine(QPointF(x, 0), QPointF(x, height()));
    }

    for (const auto &segment : m_state.segments) {
        const auto &item = m_state.items.at(segment.item);
        paintBlock(p, segmentRect(segment), item, timeCaption(item), segment.continuesBefore);
    }

    const int focusItem = m_state.focused ? m_state.currentItem() : -1;
    for (const auto &segment : m_state.segments)
        if (segment.item == focusItem)
            paintFocus(p, segmentRect(segment));

    if (const auto moving = ghost(); !moving.key.isEmpty())
        paintGhost(p, moving);

    if (today >= 0) {
        // Wall-clock minutes, as the hour scale and the segments (time_grid_layout.h).
        const double y = wallMinute(m_state.now, m_state.zone) * kHourHeight / 60.0;
        const double left = kGutterWidth + today * dayWidth;
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(colors.danger, 2));
        p.drawLine(QPointF(left, y), QPointF(left + dayWidth, y));
        p.setBrush(colors.danger);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(left, y), kNowDot / 2.0, kNowDot / 2.0);
    }
}

void TimeGridCanvas::mousePressEvent(QMouseEvent *event)
{
    const auto point = event->position().toPoint();
    m_pressed = event->button() == Qt::LeftButton ? segmentAt(point) : -1;
    m_drag = {};
    // One move at a time: while the owner handles a release, the next drag waits.
    if (m_pressed >= 0 && !m_ghost.shown) {
        const int item = m_state.segments.at(m_pressed).item;
        if (m_state.items.at(item).movable) {
            m_drag.item = item;
            m_drag.key = m_state.items.at(item).key;
            m_drag.resize = onResizeEdge(m_pressed, point);
            m_drag.origin = point;
            m_drag.start = m_state.items.at(item).start;
            m_drag.end = m_state.items.at(item).end;
        }
    }
    QWidget::mousePressEvent(event);
}

void TimeGridCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_drag.active) {
        const auto drag = std::exchange(m_drag, {});
        m_pressed = -1;
        const auto &item = m_state.items.at(drag.item);
        if (drag.start != item.start || drag.end != item.end) {
            // The ghost stays at the new place while the owner decides and asks (endMove clears it).
            m_ghost.shown = true;
            m_ghost.item = item;
            m_ghost.item.start = drag.start;
            m_ghost.item.end = drag.end;
            update();
            emit moveRequested(drag.item, drag.start, drag.end);
        } else {
            update();
        }
        return;
    }
    m_drag = {};
    const int segment = event->button() == Qt::LeftButton ? segmentAt(event->position().toPoint()) : -1;
    if (segment >= 0 && segment == m_pressed)
        emit itemActivated(m_state.segments.at(segment).item);
    m_pressed = -1;
    QWidget::mouseReleaseEvent(event);
}

void TimeGridCanvas::mouseDoubleClickEvent(QMouseEvent *event)
{
    const auto point = event->position().toPoint();
    const double dayWidth = m_state.dayWidth(width());
    if (event->button() != Qt::LeftButton || segmentAt(point) >= 0 || point.x() < kGutterWidth || dayWidth <= 0)
        return QWidget::mouseDoubleClickEvent(event);
    const int day = int((point.x() - kGutterWidth) / dayWidth);
    if (day < 0 || day >= m_state.days.size())
        return;
    const int minute = std::clamp(point.y() * 60 / kHourHeight, 0, kMinutesPerDay - 1);
    const int snapped = minute - minute % kSnapMinutes;
    // The wall-clock time under the pointer, as the hour scale shows it.
    const QTime time(snapped / 60, snapped % 60);
    const QDate date = m_state.days.at(day);
    emit createRequested(m_state.zone.isValid() ? QDateTime(date, time, m_state.zone) : QDateTime(date, time));
}

void TimeGridCanvas::mouseMoveEvent(QMouseEvent *event)
{
    const auto point = event->position().toPoint();
    if (m_drag.item >= 0 && (event->buttons() & Qt::LeftButton)) {
        if (!m_drag.active && (point - m_drag.origin).manhattanLength() >= QApplication::startDragDistance())
            m_drag.active = true;
        if (m_drag.active) {
            updateDrag(point);
            setCursor(m_drag.resize ? Qt::SizeVerCursor : Qt::ClosedHandCursor);
            update();
            event->accept();
            return;
        }
    }
    const int segment = segmentAt(point);
    setCursor(onResizeEdge(segment, point) ? Qt::SizeVerCursor
              : segment >= 0              ? Qt::PointingHandCursor
                                          : Qt::ArrowCursor);
    QWidget::mouseMoveEvent(event);
}

void TimeGridCanvas::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape && m_drag.active) {
        cancelDrag();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void TimeGridCanvas::contextMenuEvent(QContextMenuEvent *event)
{
    const int segment = segmentAt(event->pos());
    if (segment < 0 || m_drag.active)
        return QWidget::contextMenuEvent(event);
    emit menuRequested(m_state.segments.at(segment).item, event->globalPos());
    event->accept();
}

bool TimeGridCanvas::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        auto *help = static_cast<QHelpEvent *>(event);
        const int segment = segmentAt(help->pos());
        if (segment < 0) {
            QToolTip::hideText();
            return true;
        }
        const auto &item = m_state.items.at(m_state.segments.at(segment).item);
        auto text = item.title + QLatin1Char('\n') + timeCaption(item);
        if (!item.detail.isEmpty())
            text += QLatin1Char('\n') + item.detail;
        QToolTip::showText(help->globalPos(), plainTooltip(text).replace(QLatin1Char('\n'), QStringLiteral("<br>")), this);
        return true;
    }
    return QWidget::event(event);
}

} // namespace bx::ui
