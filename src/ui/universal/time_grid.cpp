#include "ui/universal/time_grid.h"

#include "ui/universal/item_list_accessible.h"
#include "ui/universal/time_grid_canvas.h"
#include "ui/universal/time_grid_header.h"
#include "ui/universal/time_grid_item_text.h"

#include <QAccessible>
#include <QEvent>
#include <QKeyEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

#include <algorithm>

namespace bx::ui {

using namespace timegrid;

TimeGrid::TimeGrid(QWidget *parent)
    : QWidget(parent)
    , m_header(new TimeGridHeader(m_state, this))
    , m_scroll(new QScrollArea(this))
    , m_canvas(new TimeGridCanvas(m_state, m_scroll))
{
    setAccessibleName(QStringLiteral("Сетка календаря"));
    ItemListAccessible::install();
    setFocusPolicy(Qt::StrongFocus);
    m_scroll->setFocusPolicy(Qt::NoFocus);
    m_canvas->setFocusPolicy(Qt::NoFocus);
    m_header->setFocusPolicy(Qt::NoFocus);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    m_scroll->setWidget(m_canvas);
    m_scroll->viewport()->installEventFilter(this);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_header);
    layout->addWidget(m_scroll, 1);

    const auto activate = [this](int item) {
        if (item >= 0 && item < m_state.items.size())
            emit itemActivated(m_state.items.at(item).key);
    };
    connect(m_canvas, &TimeGridCanvas::itemActivated, this, activate);
    connect(m_header, &TimeGridHeader::itemActivated, this, activate);
    connect(m_canvas, &TimeGridCanvas::createRequested, this,
            [this](const QDateTime &start) { emit createRequested(start, false); });
    connect(m_header, &TimeGridHeader::createRequested, this, [this](const QDate &day) {
        emit createRequested(m_state.zone.isValid() ? day.startOfDay(m_state.zone) : day.startOfDay(), true);
    });
    connect(m_canvas, &TimeGridCanvas::moveRequested, this,
            [this](int item, const QDateTime &start, const QDateTime &end) {
                if (item < 0 || item >= m_state.items.size())
                    return;
                const QString key = m_state.items.at(item).key; // the owner may replace the items meanwhile
                emit itemMoveRequested(key, start, end);
            });
    const auto menu = [this](int item, const QPoint &globalPos) {
        if (item < 0 || item >= m_state.items.size())
            return;
        const QString key = m_state.items.at(item).key;
        emit itemMenuRequested(key, globalPos);
    };
    connect(m_canvas, &TimeGridCanvas::menuRequested, this, menu);
    connect(m_header, &TimeGridHeader::menuRequested, this, menu);
}

bool TimeGrid::isDragging() const
{
    return m_canvas->isDragging();
}

bool TimeGrid::isMovePending() const
{
    return m_canvas->isMovePending();
}

TimeGridItem TimeGrid::ghost() const
{
    return m_canvas->ghost();
}

void TimeGrid::cancelDrag()
{
    m_canvas->cancelDrag();
}

void TimeGrid::endMove()
{
    m_canvas->endMove();
}

void TimeGrid::setDays(const QVector<QDate> &days, const QTimeZone &zone)
{
    m_state.days = days;
    m_state.zone = zone;
    relayout();
}

void TimeGrid::setItems(const QVector<TimeGridItem> &items)
{
    m_state.items = items;
    relayout();
}

void TimeGrid::setNow(const QDateTime &now)
{
    m_state.now = now;
    repaintParts();
}

void TimeGrid::setTimeFormat(const QString &format)
{
    m_state.timeFormat = format;
    m_canvas->update();
}

void TimeGrid::setNames(const QLocale &names)
{
    m_state.names = names;
    m_header->update();
}

void TimeGrid::scrollToTime(const QTime &time)
{
    // A little above the hour, so its label is not cut by the top edge.
    m_scrollTarget = std::max(0, (time.hour() * 60 + time.minute()) * kHourHeight / 60 - kHourHeight / 4);
    applyScroll();
}

QRect TimeGrid::itemRect(const QString &key) const
{
    for (const auto &segment : m_state.segments) {
        if (m_state.items.at(segment.item).key == key) {
            const auto rect = m_canvas->segmentRect(segment).toRect();
            return QRect(m_canvas->mapTo(this, rect.topLeft()), rect.size()).intersected(
                QRect(m_scroll->viewport()->mapTo(this, QPoint()), m_scroll->viewport()->size()));
        }
    }
    for (const auto &span : m_state.spans) {
        if (m_state.items.at(span.item).key == key) {
            const auto rect = m_header->spanRect(span).toRect();
            return QRect(m_header->mapTo(this, rect.topLeft()), rect.size());
        }
    }
    return {};
}

QPoint TimeGrid::pointAt(int day, const QTime &time) const
{
    return m_canvas->mapTo(this, m_canvas->pointAt(day, time));
}

QPoint TimeGrid::allDayPointAt(int day) const
{
    return m_header->mapTo(this, m_header->stripPointAt(day));
}

bool TimeGrid::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_scroll->viewport() && event->type() == QEvent::Resize) {
        alignHeader();
        applyScroll();
    }
    return QWidget::eventFilter(watched, event);
}

void TimeGrid::relayout()
{
    // The keyboard stays on the same item (and day) when it is still shown.
    const auto previous = m_state.current >= 0 && m_state.current < m_state.stops.size()
        ? m_state.stops.at(m_state.current) : NavStop{};
    const auto previousKey = previous.item >= 0 && previous.item < m_state.items.size()
        ? m_state.items.at(previous.item).key : QString();
    m_state.segments = layoutTimed(m_state.items, m_state.days, m_state.zone);
    m_state.spans = layoutAllDay(m_state.items, m_state.days, m_state.zone);
    m_state.stops = navigationStops(m_state.segments, m_state.spans);
    m_canvas->itemsChanged();
    m_state.current = -1;
    if (!previousKey.isEmpty()) {
        for (int i = 0; i < m_state.stops.size(); ++i) {
            const auto &stop = m_state.stops.at(i);
            if (m_state.items.at(stop.item).key == previousKey && (m_state.current < 0 || stop.day == previous.day))
                m_state.current = i;
        }
    }
    m_header->updateHeight();
    repaintParts();
}

void TimeGrid::repaintParts()
{
    m_header->update();
    m_canvas->update();
}

QString TimeGrid::currentKey() const
{
    const int item = m_state.currentItem();
    return item >= 0 ? m_state.items.at(item).key : QString();
}

QVector<int> TimeGrid::accessibleItems() const
{
    QVector<int> items;
    for (const auto &stop : m_state.stops)
        if (!items.contains(stop.item))
            items.append(stop.item);
    return items;
}

QString TimeGrid::describe(int index) const
{
    if (index < 0 || index >= m_state.items.size())
        return {};
    return describeItem(m_state.items.at(index), m_state.zone, m_state.names, m_state.timeFormat);
}

int TimeGrid::accessibleCount() const
{
    return int(accessibleItems().size());
}

QString TimeGrid::accessibleName(int position) const
{
    const auto items = accessibleItems();
    return position >= 0 && position < items.size() ? m_state.items.at(items.at(position)).title : QString();
}

QString TimeGrid::accessibleDescription(int position) const
{
    const auto items = accessibleItems();
    return position >= 0 && position < items.size() ? describe(items.at(position)) : QString();
}

QRect TimeGrid::accessibleRect(int position) const
{
    const auto items = accessibleItems();
    return position >= 0 && position < items.size() ? itemRectOf(items.at(position)) : QRect();
}

int TimeGrid::accessibleCurrent() const
{
    return int(accessibleItems().indexOf(m_state.currentItem()));
}

void TimeGrid::accessibleActivate(int position)
{
    const auto items = accessibleItems();
    if (position >= 0 && position < items.size())
        emit itemActivated(m_state.items.at(items.at(position)).key);
}

QRect TimeGrid::itemRectOf(int item) const
{
    return item >= 0 && item < m_state.items.size() ? itemRect(m_state.items.at(item).key) : QRect();
}

void TimeGrid::setCurrent(int stop)
{
    if (stop < 0 || stop >= m_state.stops.size())
        return;
    m_state.current = stop;
    const auto &current = m_state.stops.at(stop);
    for (const auto &segment : std::as_const(m_state.segments)) {
        if (segment.item == current.item && segment.day == current.day) {
            const auto rect = m_canvas->segmentRect(segment).toRect();
            m_scroll->ensureVisible(rect.center().x(), rect.center().y(), 0, rect.height() / 2 + 8);
            break;
        }
    }
    repaintParts();
    if (QAccessible::isActive()) {
        QAccessibleEvent event(this, QAccessible::Focus);
        event.setChild(int(accessibleItems().indexOf(current.item)));
        QAccessible::updateAccessibility(&event);
    }
}

void TimeGrid::keyPressEvent(QKeyEvent *event)
{
    const auto move = [&](NavMove direction) {
        const int next = moveStop(m_state.stops, m_state.current, direction);
        if (next >= 0)
            setCurrent(next);
    };
    switch (event->key()) {
    case Qt::Key_Left: move(NavMove::Left); break;
    case Qt::Key_Right: move(NavMove::Right); break;
    case Qt::Key_Up: move(NavMove::Up); break;
    case Qt::Key_Down: move(NavMove::Down); break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        if (const auto key = currentKey(); !key.isEmpty())
            emit itemActivated(key);
        break;
    case Qt::Key_Escape:
        // The keyboard is on the grid while the mouse drags in its hours: Esc puts the item back.
        if (!m_canvas->isDragging())
            return QWidget::keyPressEvent(event);
        m_canvas->cancelDrag();
        break;
    default:
        return QWidget::keyPressEvent(event);
    }
    event->accept();
}

void TimeGrid::focusInEvent(QFocusEvent *event)
{
    QWidget::focusInEvent(event);
    m_state.focused = true;
    if (m_state.current < 0 && !m_state.stops.isEmpty()) {
        // Start on today's first item when today is shown, else on the first item.
        int start = 0;
        const QDate today = m_state.now.isValid()
            ? (m_state.zone.isValid() ? m_state.now.toTimeZone(m_state.zone) : m_state.now.toLocalTime()).date() : QDate();
        const int todayIndex = int(m_state.days.indexOf(today));
        for (int i = 0; i < m_state.stops.size() && todayIndex >= 0; ++i) {
            if (m_state.stops.at(i).day == todayIndex) {
                start = i;
                break;
            }
        }
        setCurrent(start);
    } else {
        setCurrent(m_state.current);
    }
    repaintParts();
}

void TimeGrid::focusOutEvent(QFocusEvent *event)
{
    QWidget::focusOutEvent(event);
    m_state.focused = false;
    repaintParts();
}

void TimeGrid::applyScroll()
{
    auto *bar = m_scroll->verticalScrollBar();
    if (m_scrollTarget < 0 || bar->maximum() <= 0)
        return;
    bar->setValue(m_scrollTarget);
    m_scrollTarget = -1;
}

void TimeGrid::alignHeader()
{
    // The header spans the scroll bar too; its columns stop where the canvas columns stop.
    m_header->setContentsMargins(0, 0, m_scroll->width() - m_scroll->viewport()->width(), 0);
    m_header->update();
}

} // namespace bx::ui
