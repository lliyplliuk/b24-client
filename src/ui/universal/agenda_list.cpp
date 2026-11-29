#include "ui/universal/agenda_list.h"

#include "ui/universal/agenda_row_painter.h"
#include "ui/universal/time_grid_item_text.h"
#include "ui/universal/time_grid_layout.h"

#include <QKeyEvent>
#include <QScrollBar>
#include <QWheelEvent>

#include <algorithm>
#include <map>

namespace bx::ui {

namespace {

using Row = AgendaRowPainter;

QDate dateIn(const QDateTime &moment, const QTimeZone &zone)
{
    return zone.isValid() ? moment.toTimeZone(zone).date() : moment.toLocalTime().date();
}

} // namespace

AgendaList::AgendaList(QWidget *parent) : QListWidget(parent)
{
    setAccessibleName(QStringLiteral("Список событий"));
    setObjectName(QStringLiteral("calendarAgenda"));
    setItemDelegate(new AgendaRowPainter(this));
    setFrameShape(QFrame::NoFrame);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    // Rows take the viewport width; when the vertical bar appears they shrink with it instead of
    // showing a horizontal bar one bar-width long.
    setResizeMode(QListView::Adjust);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setUniformItemSizes(false);
    setFocusPolicy(Qt::StrongFocus);
    connect(this, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        if (const auto key = item->data(Row::KeyRole).toString(); !key.isEmpty())
            emit itemActivated(key);
    });
    connect(this, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (const auto key = item->data(Row::KeyRole).toString(); !key.isEmpty())
            emit itemActivated(key);
    });
    // Dragging the scroll bar against an edge asks for more, as the wheel does.
    connect(verticalScrollBar(), &QScrollBar::actionTriggered, this, [this](int action) {
        if (action == QAbstractSlider::SliderNoAction)
            return;
        auto *bar = verticalScrollBar();
        if (bar->sliderPosition() <= bar->minimum())
            emit edgeReached(true);
        else if (bar->sliderPosition() >= bar->maximum())
            emit edgeReached(false);
    });
}

void AgendaList::setZone(const QTimeZone &zone)
{
    m_zone = zone;
}

void AgendaList::setTimeFormat(const QString &format)
{
    m_timeFormat = format;
}

void AgendaList::setNames(const QLocale &names)
{
    m_names = names;
}

void AgendaList::setToday(const QDate &today)
{
    m_today = today;
}

QString AgendaList::heading(const QDate &day) const
{
    QString text = m_names.toString(day, day.year() == m_today.year() ? QStringLiteral("dddd, d MMMM")
                                                                      : QStringLiteral("dddd, d MMMM yyyy"));
    if (day == m_today)
        text = QStringLiteral("Сегодня, ") + text;
    return text;
}

void AgendaList::setItems(const QVector<TimeGridItem> &items, const QDate &from, const QDate &to)
{
    // The row at the top stays at the top: a portion added above does not move what is read.
    const QDate keepDay = topDay();
    QString keepKey;
    if (auto *top = itemAt(viewport()->rect().topLeft() + QPoint(4, 2)))
        keepKey = top->data(Row::KeyRole).toString();
    const QString currentKey = currentItem() ? currentItem()->data(Row::KeyRole).toString() : QString();
    const QDate currentDay = currentItem() ? currentItem()->data(Row::DayRole).toDate() : QDate();

    std::map<QDate, QVector<int>> byDay;
    for (int index = 0; index < items.size(); ++index) {
        const auto &item = items.at(index);
        QDate first, last;
        if (item.allDay) {
            first = item.firstDay;
            last = item.lastDay.isValid() && item.lastDay >= first ? item.lastDay : first;
        } else {
            if (!item.start.isValid())
                continue;
            first = dateIn(item.start, m_zone);
            const auto end = item.end > item.start ? item.end.addSecs(-1) : item.start;
            last = std::max(first, dateIn(end, m_zone));
        }
        for (QDate day = std::max(first, from); day <= last && day < to; day = day.addDays(1))
            byDay[day].append(index);
    }

    setUpdatesEnabled(false);
    clear();
    int restoreTop = -1, restoreCurrent = -1;
    for (auto &[day, indexes] : byDay) {
        std::stable_sort(indexes.begin(), indexes.end(), [&](int a, int b) {
            const auto &left = items.at(a), &right = items.at(b);
            const bool leftAllDay = timegrid::belongsToAllDayStrip(left), rightAllDay = timegrid::belongsToAllDayStrip(right);
            if (leftAllDay != rightAllDay)
                return leftAllDay;
            return left.start < right.start;
        });
        auto *header = new QListWidgetItem(heading(day), this);
        header->setFlags(Qt::NoItemFlags);
        header->setData(Row::DayRole, day);
        header->setData(Row::TodayRole, day == m_today);
        if (keepKey.isEmpty() && day == keepDay)
            restoreTop = row(header);
        for (const int index : std::as_const(indexes)) {
            const auto &item = items.at(index);
            auto *entry = new QListWidgetItem(this);
            const auto time = timegrid::itemTimeOn(item, day, m_zone, m_timeFormat);
            entry->setText(time + QLatin1Char(' ') + item.title);
            entry->setData(Qt::AccessibleTextRole, item.title);
            entry->setData(Qt::AccessibleDescriptionRole, timegrid::describeItem(item, m_zone, m_names, m_timeFormat));
            entry->setData(Row::DayRole, day);
            entry->setData(Row::KeyRole, item.key);
            entry->setData(Row::TimeRole, time);
            entry->setData(Row::DetailRole, item.detail);
            entry->setData(Row::ColorRole, item.color);
            entry->setData(Row::TentativeRole, item.tentative);
            if (!keepKey.isEmpty() && day == keepDay && item.key == keepKey)
                restoreTop = row(entry);
            if (!currentKey.isEmpty() && day == currentDay && item.key == currentKey)
                restoreCurrent = row(entry);
        }
    }
    if (restoreCurrent >= 0)
        setCurrentRow(restoreCurrent);
    if (restoreTop >= 0)
        scrollToItem(item(restoreTop), QAbstractItemView::PositionAtTop);
    setUpdatesEnabled(true);
}

QVector<QDate> AgendaList::days() const
{
    QVector<QDate> result;
    for (int i = 0; i < count(); ++i)
        if (item(i)->data(Row::KeyRole).toString().isEmpty())
            result.append(item(i)->data(Row::DayRole).toDate());
    return result;
}

QVector<QPair<QDate, QString>> AgendaList::entries() const
{
    QVector<QPair<QDate, QString>> result;
    for (int i = 0; i < count(); ++i)
        if (const auto key = item(i)->data(Row::KeyRole).toString(); !key.isEmpty())
            result.append({item(i)->data(Row::DayRole).toDate(), key});
    return result;
}

int AgendaList::rowOf(const QDate &day, const QString &key) const
{
    for (int i = 0; i < count(); ++i)
        if (item(i)->data(Row::DayRole).toDate() == day && item(i)->data(Row::KeyRole).toString() == key)
            return i;
    return -1;
}

QDate AgendaList::topDay() const
{
    if (count() == 0)
        return {};
    const auto *top = itemAt(viewport()->rect().topLeft() + QPoint(4, 2));
    return (top ? top : item(0))->data(Row::DayRole).toDate();
}

void AgendaList::scrollToDay(const QDate &day)
{
    for (int i = 0; i < count(); ++i) {
        auto *row = item(i);
        if (row->data(Row::KeyRole).toString().isEmpty() && row->data(Row::DayRole).toDate() >= day) {
            scrollToItem(row, QAbstractItemView::PositionAtTop);
            return;
        }
    }
    scrollToBottom();
}

int AgendaList::itemRow(int from, int step) const
{
    for (int i = from + step; i >= 0 && i < count(); i += step)
        if (!item(i)->data(Row::KeyRole).toString().isEmpty())
            return i;
    return -1;
}

void AgendaList::keyPressEvent(QKeyEvent *event)
{
    const int current = currentRow();
    int next = -2;
    switch (event->key()) {
    case Qt::Key_Up: next = itemRow(current < 0 ? count() : current, -1); break;
    case Qt::Key_Down: next = itemRow(current, 1); break;
    case Qt::Key_Home: next = itemRow(-1, 1); break;
    case Qt::Key_End: next = itemRow(count(), -1); break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        if (auto *row = currentItem(); row && !row->data(Row::KeyRole).toString().isEmpty())
            emit itemActivated(row->data(Row::KeyRole).toString());
        event->accept();
        return;
    default:
        return QListWidget::keyPressEvent(event);
    }
    event->accept();
    if (next >= 0) {
        setCurrentRow(next);
        // The heading of the first item of a day stays in sight.
        if (next > 0 && item(next - 1)->data(Row::KeyRole).toString().isEmpty())
            scrollToItem(item(next - 1));
        scrollToItem(item(next));
    } else if (event->key() == Qt::Key_Up) {
        scrollToTop();
        emit edgeReached(true);
    } else if (event->key() == Qt::Key_Down) {
        scrollToBottom();
        emit edgeReached(false);
    }
}

bool AgendaList::viewportEvent(QEvent *event)
{
    if (event->type() == QEvent::Wheel) {
        const auto *wheel = static_cast<QWheelEvent *>(event);
        auto *bar = verticalScrollBar();
        const int delta = wheel->angleDelta().y();
        if (delta > 0 && bar->value() <= bar->minimum())
            emit edgeReached(true);
        else if (delta < 0 && bar->value() >= bar->maximum())
            emit edgeReached(false);
    }
    return QListWidget::viewportEvent(event);
}

} // namespace bx::ui
