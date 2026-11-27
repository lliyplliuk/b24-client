#include "ui/universal/time_grid_canvas.h"

#include "ui/theme.h"
#include "ui/typography.h"
#include "ui/universal/time_grid_block_painter.h"

#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

namespace bx::ui {

using namespace timegrid;

namespace {

constexpr int kSnapMinutes = 30;
constexpr int kNowDot = 8;

QDateTime inZone(const QDateTime &moment, const QTimeZone &zone)
{
    return zone.isValid() ? moment.toTimeZone(zone) : moment.toLocalTime();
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
    m_pressed = event->button() == Qt::LeftButton ? segmentAt(event->position().toPoint()) : -1;
    QWidget::mousePressEvent(event);
}

void TimeGridCanvas::mouseReleaseEvent(QMouseEvent *event)
{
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
    setCursor(segmentAt(event->position().toPoint()) >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    QWidget::mouseMoveEvent(event);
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
