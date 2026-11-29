#include "ui/calendar/mini_calendar.h"

#include "ui/theme.h"
#include "ui/typography.h"

#include <QAbstractItemView>
#include <QEvent>
#include <QFontMetrics>
#include <QHeaderView>
#include <QMouseEvent>
#include <QPainter>
#include <QTableView>

#include <algorithm>

namespace bx::ui {

MiniCalendar::MiniCalendar(QWidget *parent) : QCalendarWidget(parent), m_today(QDate::currentDate())
{
    m_view = findChild<QAbstractItemView *>(QStringLiteral("qt_calendar_calendarview"));
    if (m_view) {
        // The hover circle follows the pointer over the view, so the view reports moves without a button.
        m_view->setMouseTracking(true);
        m_view->viewport()->setMouseTracking(true);
        m_view->viewport()->installEventFilter(this);
        m_view->installEventFilter(this);
    }
    connect(this, &QCalendarWidget::currentPageChanged, this, [this] {
        m_cells.clear(); // another month: the layout is read again by the next paint
        m_hover = {};
    });
    fitHeight();
    relaxColumns();
}

QSize MiniCalendar::minimumSizeHint() const
{
    return {0, QCalendarWidget::minimumSizeHint().height()};
}

// The calendar sizes its columns from the font (at 16 px seven of them are wider than the sidebar and
// the view would scroll sideways); the columns share the width, whatever it is.
void MiniCalendar::relaxColumns()
{
    if (auto *table = qobject_cast<QTableView *>(m_view))
        table->horizontalHeader()->setMinimumSectionSize(1);
}

bool MiniCalendar::event(QEvent *event)
{
    const bool handled = QCalendarWidget::event(event);
    switch (event->type()) {
    case QEvent::FontChange:
    case QEvent::StyleChange:
    case QEvent::Polish:
    case QEvent::Show:
    case QEvent::Resize:
        relaxColumns();
        break;
    default:
        break;
    }
    return handled;
}

void MiniCalendar::setToday(const QDate &date)
{
    if (date == m_today)
        return;
    m_today = date;
    if (m_view)
        m_view->viewport()->update();
}

// A row is the height of a digit with a gap above and below; the calendar is never lower than its
// navigation bar and the day-name row plus six such rows.
void MiniCalendar::fitHeight()
{
    QFont font = this->font();
    font.setPixelSize(secondaryTextPixels);
    const int row = QFontMetrics(font).height() + 2 * theme::space::Xs;
    int bar = 0;
    if (auto *navigation = findChild<QWidget *>(QStringLiteral("qt_calendar_navigationbar")))
        bar = navigation->sizeHint().height();
    setMinimumHeight(bar + 7 * row);
}

void MiniCalendar::setHover(const QDate &date)
{
    if (date == m_hover)
        return;
    m_hover = date;
    if (m_view)
        m_view->viewport()->update();
}

bool MiniCalendar::eventFilter(QObject *watched, QEvent *event)
{
    if (m_view && watched == m_view->viewport()) {
        if (event->type() == QEvent::MouseMove) {
            const auto point = static_cast<QMouseEvent *>(event)->position().toPoint();
            QDate hover;
            for (const auto &[rect, date] : std::as_const(m_cells)) {
                if (rect.contains(point)) {
                    hover = date;
                    break;
                }
            }
            setHover(hover);
        } else if (event->type() == QEvent::Leave) {
            setHover({});
        }
    } else if (watched == m_view && (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut)) {
        m_view->viewport()->update();
    }
    return QCalendarWidget::eventFilter(watched, event);
}

void MiniCalendar::paintCell(QPainter *painter, const QRect &rect, QDate date) const
{
    // The hover looks the cell up by the pointer: remember where each date was laid out.
    const auto known = std::find_if(m_cells.begin(), m_cells.end(), [&date](const auto &cell) { return cell.second == date; });
    if (known != m_cells.end())
        known->first = rect;
    else
        m_cells.append({rect, date});

    const auto &colors = theme::palette();
    const bool today = date == m_today;
    const bool selected = date == selectedDate();
    const bool otherMonth = date.month() != monthShown() || date.year() != yearShown();
    const bool hovered = date == m_hover && !today && !selected;
    const bool focused = selected && m_view && m_view->hasFocus();

    const double side = std::max(0, std::min(rect.width(), rect.height()) - 2 * theme::space::Xs);
    const QRectF circle(rect.center().x() - side / 2.0 + 0.5, rect.center().y() - side / 2.0 + 0.5, side, side);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    QColor ink = otherMonth ? colors.muted : colors.ink;
    QFont font = painter->font();
    font.setPixelSize(secondaryTextPixels);
    font.setWeight(QFont::Normal);
    if (today) {
        painter->setBrush(colors.accent);
        painter->drawEllipse(circle);
        ink = colors.onAccent;
        font.setWeight(QFont::Bold);
        if (selected) {
            painter->setBrush(Qt::NoBrush);
            painter->setPen(QPen(colors.accentFocus, 2));
            const double gap = theme::space::Xxs + 1; // 2 px of air, then a ring of 2 px
            painter->drawEllipse(circle.adjusted(-gap, -gap, gap, gap));
        }
    } else if (selected) {
        painter->setBrush(colors.selected);
        painter->drawEllipse(circle);
        ink = colors.accent;
        font.setWeight(QFont::DemiBold);
    } else if (hovered) {
        painter->setBrush(colors.iconHover);
        painter->drawEllipse(circle);
    }
    if (focused && !today) {
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(colors.accent, 1.5));
        painter->drawEllipse(circle.adjusted(0.75, 0.75, -0.75, -0.75));
    }
    painter->setFont(font);
    painter->setPen(ink);
    painter->drawText(rect, Qt::AlignCenter, QString::number(date.day()));
    painter->restore();
}

} // namespace bx::ui
