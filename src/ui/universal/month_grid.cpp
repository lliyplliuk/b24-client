#include "ui/universal/month_grid.h"

#include "ui/theme.h"
#include "ui/typography.h"
#include "ui/universal/item_list_accessible.h"
#include "ui/universal/time_grid_block_painter.h"
#include "ui/universal/time_grid_item_text.h"

#include <QAccessible>
#include <QApplication>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>
#include <utility>

namespace bx::ui {

using namespace monthgrid;

namespace {

constexpr int kWeekdayHeight = 26;
constexpr int kNumberHeight = 24;
constexpr int kLineHeight = 20;
constexpr int kCellPadding = 3;
constexpr int kDotSize = 7;

QString moreText(int count)
{
    return QStringLiteral("ещё %1").arg(count);
}

// The same time of day `days` later: wall time in zone for a timed item, the floating date for an all-day one.
QDateTime shiftedDays(const QDateTime &moment, const TimeGridItem &item, const QTimeZone &zone, int days)
{
    if (item.allDay)
        return moment.addDays(days);
    return (zone.isValid() ? moment.toTimeZone(zone) : moment.toLocalTime()).addDays(days);
}

} // namespace

MonthGrid::MonthGrid(QWidget *parent) : QWidget(parent)
{
    setAccessibleName(QStringLiteral("Месяц"));
    ItemListAccessible::install();
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
}

void MonthGrid::setDays(const QVector<QDate> &days, const QDate &monthStart, const QTimeZone &zone)
{
    m_state.days = days;
    m_state.monthStart = monthStart;
    m_state.zone = zone;
    relayout();
}

void MonthGrid::setItems(const QVector<TimeGridItem> &items)
{
    m_state.items = items;
    relayout();
}

void MonthGrid::setNow(const QDateTime &now)
{
    m_state.today = now.isValid()
        ? (m_state.zone.isValid() ? now.toTimeZone(m_state.zone) : now.toLocalTime()).date() : QDate();
    update();
}

void MonthGrid::setTimeFormat(const QString &format)
{
    m_state.timeFormat = format;
    update();
}

void MonthGrid::setNames(const QLocale &names)
{
    m_state.names = names;
    update();
}

bool MonthGrid::isMuted(const QDate &day) const
{
    return m_state.monthStart.isValid()
           && (day.year() != m_state.monthStart.year() || day.month() != m_state.monthStart.month());
}

int MonthGrid::moreCount(const QDate &day) const
{
    const int index = int(m_state.days.indexOf(day));
    return index >= 0 && index < m_state.layout.more.size() ? m_state.layout.more.at(index) : 0;
}

int MonthGrid::weeks() const
{
    return int(m_state.days.size() / 7);
}

QRectF MonthGrid::cellRect(int day) const
{
    if (weeks() == 0)
        return {};
    const double width = double(contentsRect().width()) / 7;
    const double height = double(contentsRect().height() - kWeekdayHeight) / weeks();
    return {(day % 7) * width, kWeekdayHeight + (day / 7) * height, width, height};
}

QRectF MonthGrid::numberRect(int day) const
{
    const auto cell = cellRect(day);
    return {cell.left() + kCellPadding, cell.top() + 2, cell.width() - 2 * kCellPadding, double(kNumberHeight - 4)};
}

QRectF MonthGrid::entryRect(const MonthEntry &entry) const
{
    const auto first = cellRect(entry.firstDay), last = cellRect(entry.lastDay);
    return {first.left() + kCellPadding, first.top() + kNumberHeight + entry.row * kLineHeight,
            last.right() - first.left() - 2 * kCellPadding, double(kLineHeight - 2)};
}

QRectF MonthGrid::moreRectOf(int day) const
{
    const auto cell = cellRect(day);
    const int line = std::max(0, m_state.rows - 1);
    return {cell.left() + kCellPadding, cell.top() + kNumberHeight + line * kLineHeight,
            cell.width() - 2 * kCellPadding, double(kLineHeight - 2)};
}

QRect MonthGrid::itemRect(const QString &key) const
{
    for (const auto &entry : m_state.layout.entries)
        if (m_state.items.at(entry.item).key == key)
            return entryRect(entry).toRect();
    return {};
}

QRect MonthGrid::moreRect(const QDate &day) const
{
    return moreCount(day) > 0 ? moreRectOf(int(m_state.days.indexOf(day))).toRect() : QRect();
}

QRect MonthGrid::dayRect(const QDate &day) const
{
    const int index = int(m_state.days.indexOf(day));
    return index >= 0 ? cellRect(index).toRect() : QRect();
}

QString MonthGrid::currentKey() const
{
    if (m_state.current < 0 || m_state.current >= m_state.stops.size())
        return {};
    const int item = m_state.stops.at(m_state.current).item;
    return item >= 0 ? m_state.items.at(item).key : QString();
}

void MonthGrid::relayout()
{
    const auto previous = m_state.current >= 0 && m_state.current < m_state.stops.size()
        ? m_state.stops.at(m_state.current) : MonthStop{};
    const auto previousKey = previous.item >= 0 && previous.item < m_state.items.size()
        ? m_state.items.at(previous.item).key : QString();
    const double cellHeight = weeks() ? double(contentsRect().height() - kWeekdayHeight) / weeks() : 0;
    m_state.rows = std::max(0, int((cellHeight - kNumberHeight - kCellPadding) / kLineHeight));
    m_state.layout = layoutMonth(m_state.items, m_state.days, m_state.zone, m_state.rows);
    m_state.stops = monthStops(m_state.layout);
    if (m_drag.item >= 0) {
        // A drag follows its item by key; it stops when the item is gone.
        const auto found = std::find_if(m_state.items.cbegin(), m_state.items.cend(),
                                        [&](const TimeGridItem &item) { return item.key == m_drag.key; });
        if (found == m_state.items.cend())
            m_drag = {};
        else
            m_drag.item = int(found - m_state.items.cbegin());
    }
    m_state.current = -1;
    for (int i = 0; i < m_state.stops.size(); ++i) {
        const auto &stop = m_state.stops.at(i);
        const bool sameItem = !previousKey.isEmpty() && stop.item >= 0 && m_state.items.at(stop.item).key == previousKey;
        const bool sameMore = previous.item < 0 && stop.item < 0 && stop.day == previous.day && previousKey.isEmpty();
        if ((sameItem && (m_state.current < 0 || stop.day == previous.day)) || (sameMore && m_state.current < 0))
            m_state.current = i;
    }
    if (m_state.focused && m_state.current < 0 && !m_state.stops.isEmpty())
        m_state.current = 0;
    update();
}

QVector<int> MonthGrid::accessibleStops() const
{
    QVector<int> result;
    QVector<int> seen;
    for (int i = 0; i < m_state.stops.size(); ++i) {
        const int item = m_state.stops.at(i).item;
        if (item >= 0 && seen.contains(item))
            continue;
        if (item >= 0)
            seen.append(item);
        result.append(i);
    }
    return result;
}

int MonthGrid::accessibleCount() const
{
    return int(accessibleStops().size());
}

QString MonthGrid::accessibleName(int position) const
{
    const auto stops = accessibleStops();
    if (position < 0 || position >= stops.size())
        return {};
    const auto &stop = m_state.stops.at(stops.at(position));
    return stop.item >= 0 ? m_state.items.at(stop.item).title : moreText(m_state.layout.more.at(stop.day));
}

QString MonthGrid::accessibleDescription(int position) const
{
    const auto stops = accessibleStops();
    if (position < 0 || position >= stops.size())
        return {};
    const auto &stop = m_state.stops.at(stops.at(position));
    if (stop.item >= 0)
        return timegrid::describeItem(m_state.items.at(stop.item), m_state.zone, m_state.names, m_state.timeFormat);
    return m_state.names.toString(m_state.days.at(stop.day), QStringLiteral("dddd, d MMMM"))
           + QStringLiteral(", открыть день");
}

QRect MonthGrid::accessibleRect(int position) const
{
    const auto stops = accessibleStops();
    if (position < 0 || position >= stops.size())
        return {};
    const auto &stop = m_state.stops.at(stops.at(position));
    return stop.item >= 0 ? itemRect(m_state.items.at(stop.item).key) : moreRectOf(stop.day).toRect();
}

int MonthGrid::accessibleCurrent() const
{
    if (m_state.current < 0 || m_state.current >= m_state.stops.size())
        return -1;
    const auto stops = accessibleStops();
    const auto &current = m_state.stops.at(m_state.current);
    for (int i = 0; i < stops.size(); ++i) {
        const auto &stop = m_state.stops.at(stops.at(i));
        if (current.item >= 0 ? stop.item == current.item : (stop.item < 0 && stop.day == current.day))
            return i;
    }
    return -1;
}

void MonthGrid::accessibleActivate(int position)
{
    const auto stops = accessibleStops();
    if (position >= 0 && position < stops.size())
        activateStop(stops.at(position));
}

void MonthGrid::activateStop(int stop)
{
    if (stop < 0 || stop >= m_state.stops.size())
        return;
    const auto &target = m_state.stops.at(stop);
    if (target.item >= 0)
        emit itemActivated(m_state.items.at(target.item).key);
    else
        emit dayActivated(m_state.days.at(target.day));
}

void MonthGrid::setCurrent(int stop)
{
    if (stop < 0 || stop >= m_state.stops.size())
        return;
    m_state.current = stop;
    update();
    if (QAccessible::isActive()) {
        QAccessibleEvent event(this, QAccessible::Focus);
        event.setChild(accessibleCurrent());
        QAccessible::updateAccessibility(&event);
    }
}

QSize MonthGrid::sizeHint() const
{
    return {700, 560};
}

QSize MonthGrid::minimumSizeHint() const
{
    return {7 * 40, kWeekdayHeight + 6 * (kNumberHeight + kLineHeight)};
}

void MonthGrid::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    relayout();
}

void MonthGrid::paintEvent(QPaintEvent *)
{
    const auto &colors = theme::palette();
    QPainter p(this);
    p.fillRect(rect(), colors.surface);
    if (m_state.days.isEmpty())
        return;

    QFont small = p.font();
    small.setPixelSize(secondaryTextPixels - 1);
    p.setFont(small);
    p.setPen(colors.inkSoft);
    for (int day = 0; day < 7; ++day) {
        const auto cell = cellRect(day);
        p.drawText(QRectF(cell.left(), 0, cell.width(), kWeekdayHeight), Qt::AlignCenter,
                   m_state.names.dayName(m_state.days.at(day).dayOfWeek(), QLocale::ShortFormat));
    }

    for (int day = 0; day < m_state.days.size(); ++day) {
        const QDate date = m_state.days.at(day);
        const auto cell = cellRect(day);
        if (isMuted(date))
            p.fillRect(cell, colors.background);
        const auto number = numberRect(day);
        QFont numberFont = small;
        const bool today = date == m_state.today;
        numberFont.setWeight(today ? QFont::Bold : QFont::Normal);
        p.setFont(numberFont);
        const QString text = date.day() == 1 ? m_state.names.toString(date, QStringLiteral("d MMM"))
                                             : QString::number(date.day());
        if (today) {
            const double side = number.height();
            const double width = std::max(side, QFontMetricsF(numberFont).horizontalAdvance(text) + 10);
            const QRectF mark(number.left(), number.top(), width, side);
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(colors.accent);
            p.drawRoundedRect(mark, side / 2, side / 2);
            p.restore();
            p.setPen(colors.onAccent);
            p.drawText(mark, Qt::AlignCenter, text);
        } else {
            p.setPen(isMuted(date) ? colors.muted : colors.ink);
            p.drawText(number.adjusted(4, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, text);
        }
    }

    p.setPen(colors.border);
    const double width = double(contentsRect().width()) / 7;
    for (int column = 1; column < 7; ++column)
        p.drawLine(QPointF(column * width, kWeekdayHeight), QPointF(column * width, height()));
    for (int week = 0; week < weeks(); ++week) {
        const double y = cellRect(week * 7).top();
        p.drawLine(QPointF(0, y), QPointF(contentsRect().width(), y));
    }

    const int focusStop = m_state.focused ? m_state.current : -1;
    const auto focusOf = focusStop >= 0 && focusStop < m_state.stops.size() ? m_state.stops.at(focusStop) : MonthStop{};
    QFont line = small;
    line.setPixelSize(secondaryTextPixels - 2);
    const QFontMetricsF lineMetrics(line);
    for (const auto &entry : m_state.layout.entries) {
        const auto &item = m_state.items.at(entry.item);
        const auto box = entryRect(entry);
        if (entry.span) {
            timegrid::paintBlock(p, box, item, {}, entry.continuesBefore);
        } else {
            const QColor color = item.color.isValid() ? item.color : colors.accent;
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            const QRectF dot(box.left() + 2, box.center().y() - kDotSize / 2.0, kDotSize, kDotSize);
            p.setPen(item.tentative ? QPen(color, 1.4) : Qt::NoPen);
            p.setBrush(item.tentative ? QBrush(colors.surface) : QBrush(color));
            p.drawEllipse(dot);
            p.restore();
            const auto start = m_state.zone.isValid() ? item.start.toTimeZone(m_state.zone) : item.start.toLocalTime();
            const QString time = start.date() == m_state.days.at(entry.firstDay)
                ? start.time().toString(m_state.timeFormat) + QLatin1Char(' ') : QString();
            const QRectF textBox = box.adjusted(kDotSize + 6, 0, 0, 0);
            p.setFont(line);
            p.setPen(item.tentative ? colors.inkSoft : colors.ink);
            p.drawText(textBox, Qt::AlignLeft | Qt::AlignVCenter,
                       lineMetrics.elidedText(time + item.title, Qt::ElideRight, textBox.width()));
        }
        if (focusOf.item == entry.item && focusOf.day >= entry.firstDay && focusOf.day <= entry.lastDay)
            timegrid::paintFocus(p, box);
    }
    p.setFont(line);
    for (int day = 0; day < m_state.layout.more.size(); ++day) {
        const int count = m_state.layout.more.at(day);
        if (count <= 0)
            continue;
        const auto box = moreRectOf(day);
        p.setPen(colors.accent);
        p.drawText(box.adjusted(4, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, moreText(count));
        if (focusOf.item < 0 && focusStop >= 0 && focusOf.day == day)
            timegrid::paintFocus(p, box);
    }

    // The dragged or pending item on its new day: hollow (the tentative look), the day outlined.
    const int ghostDayIndex = m_drag.active ? m_drag.target : m_ghost.day;
    if (ghostDayIndex >= 0 && ghostDayIndex < m_state.days.size()) {
        auto ghost = m_drag.active ? m_state.items.at(m_drag.item) : m_ghost.item;
        ghost.tentative = true;
        timegrid::paintBlock(p, ghostRect(ghostDayIndex), ghost, {});
        timegrid::paintFocus(p, cellRect(ghostDayIndex));
    }
}

int MonthGrid::entryAt(const QPointF &point) const
{
    for (int i = 0; i < m_state.layout.entries.size(); ++i)
        if (entryRect(m_state.layout.entries.at(i)).contains(point))
            return i;
    return -1;
}

int MonthGrid::dayAt(const QPointF &point) const
{
    for (int day = 0; day < m_state.days.size(); ++day)
        if (cellRect(day).contains(point))
            return day;
    return -1;
}

QRectF MonthGrid::ghostRect(int day) const
{
    // The first line of the cell, over whatever is drawn there.
    const auto cell = cellRect(day);
    return {cell.left() + kCellPadding, cell.top() + kNumberHeight, cell.width() - 2 * kCellPadding,
            double(kLineHeight - 2)};
}

QDate MonthGrid::ghostDay() const
{
    const int day = m_drag.active ? m_drag.target : m_ghost.day;
    return day >= 0 && day < m_state.days.size() ? m_state.days.at(day) : QDate();
}

void MonthGrid::cancelDrag()
{
    if (m_drag.item < 0)
        return;
    m_drag = {};
    update();
}

void MonthGrid::endMove()
{
    m_ghost = {};
    update();
}

void MonthGrid::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return QWidget::mousePressEvent(event);
    const QPointF point = event->position();
    m_drag = {};
    // An item opens on the release, so the press may start a drag instead.
    if (const int entry = entryAt(point); entry >= 0) {
        const int item = m_state.layout.entries.at(entry).item;
        m_drag.item = item;
        m_drag.key = m_state.items.at(item).key;
        m_drag.day = dayAt(point);
        m_drag.target = m_drag.day;
        m_drag.origin = event->position().toPoint();
        event->accept();
        return;
    }
    for (int day = 0; day < m_state.days.size(); ++day) {
        if (moreCount(m_state.days.at(day)) > 0 && moreRectOf(day).contains(point))
            return emit dayActivated(m_state.days.at(day));
        if (numberRect(day).contains(point))
            return emit dayActivated(m_state.days.at(day));
    }
    QWidget::mousePressEvent(event);
}

void MonthGrid::mouseMoveEvent(QMouseEvent *event)
{
    if (m_drag.item >= 0 && (event->buttons() & Qt::LeftButton) && m_state.items.at(m_drag.item).movable
        && m_ghost.day < 0) {
        const auto point = event->position().toPoint();
        if (!m_drag.active && (point - m_drag.origin).manhattanLength() >= QApplication::startDragDistance())
            m_drag.active = true;
        if (m_drag.active) {
            if (const int day = dayAt(event->position()); day >= 0)
                m_drag.target = day;
            setCursor(Qt::ClosedHandCursor);
            update();
            event->accept();
            return;
        }
    }
    setCursor(entryAt(event->position()) >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    QWidget::mouseMoveEvent(event);
}

void MonthGrid::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || m_drag.item < 0)
        return QWidget::mouseReleaseEvent(event);
    const auto drag = std::exchange(m_drag, {});
    const auto &item = m_state.items.at(drag.item);
    if (!drag.active) {
        // A click: the item under the release is the one pressed.
        const int entry = entryAt(event->position());
        if (entry >= 0 && m_state.layout.entries.at(entry).item == drag.item) {
            const QString key = item.key;
            emit itemActivated(key);
        }
        return;
    }
    update();
    if (drag.target < 0 || drag.day < 0 || drag.target == drag.day)
        return;
    const int days = drag.target - drag.day; // the days are consecutive
    const auto start = shiftedDays(item.start, item, m_state.zone, days);
    const auto end = shiftedDays(item.end, item, m_state.zone, days);
    const QString key = item.key; // the owner may replace the items while it handles the request
    m_ghost.day = drag.target;
    m_ghost.item = item;
    m_ghost.item.start = start;
    m_ghost.item.end = end;
    emit itemMoveRequested(key, start, end);
}

void MonthGrid::contextMenuEvent(QContextMenuEvent *event)
{
    const int entry = entryAt(event->pos());
    if (entry < 0 || m_drag.active)
        return QWidget::contextMenuEvent(event);
    const QString key = m_state.items.at(m_state.layout.entries.at(entry).item).key;
    emit itemMenuRequested(key, event->globalPos());
    event->accept();
}

void MonthGrid::mouseDoubleClickEvent(QMouseEvent *event)
{
    const QPointF point = event->position();
    for (const auto &entry : std::as_const(m_state.layout.entries))
        if (entryRect(entry).contains(point))
            return;
    for (int day = 0; day < m_state.days.size(); ++day) {
        if (!cellRect(day).contains(point) || numberRect(day).contains(point)
            || (moreCount(m_state.days.at(day)) > 0 && moreRectOf(day).contains(point)))
            continue;
        const QDate date = m_state.days.at(day);
        return emit createRequested(m_state.zone.isValid() ? date.startOfDay(m_state.zone) : date.startOfDay(), true);
    }
}

void MonthGrid::keyPressEvent(QKeyEvent *event)
{
    const auto move = [&](timegrid::NavMove direction) {
        const int next = moveMonthStop(m_state.stops, m_state.current, direction);
        if (next >= 0)
            setCurrent(next);
    };
    switch (event->key()) {
    case Qt::Key_Left: move(timegrid::NavMove::Left); break;
    case Qt::Key_Right: move(timegrid::NavMove::Right); break;
    case Qt::Key_Up: move(timegrid::NavMove::Up); break;
    case Qt::Key_Down: move(timegrid::NavMove::Down); break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space: activateStop(m_state.current); break;
    case Qt::Key_Escape:
        if (!m_drag.active)
            return QWidget::keyPressEvent(event);
        cancelDrag();
        break;
    default: return QWidget::keyPressEvent(event);
    }
    event->accept();
}

void MonthGrid::focusInEvent(QFocusEvent *event)
{
    QWidget::focusInEvent(event);
    m_state.focused = true;
    if (m_state.current < 0 && !m_state.stops.isEmpty()) {
        // Start on today's first stop when today is shown, else on the first one.
        int start = 0;
        const int today = int(m_state.days.indexOf(m_state.today));
        for (int i = 0; i < m_state.stops.size() && today >= 0; ++i) {
            if (m_state.stops.at(i).day >= today) {
                start = i;
                break;
            }
        }
        setCurrent(start);
    } else {
        setCurrent(m_state.current);
    }
    update();
}

void MonthGrid::focusOutEvent(QFocusEvent *event)
{
    QWidget::focusOutEvent(event);
    m_state.focused = false;
    update();
}

} // namespace bx::ui
