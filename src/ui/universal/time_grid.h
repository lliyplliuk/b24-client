#pragma once

#include "ui/universal/accessible_items.h"
#include "ui/universal/time_grid_state.h"

#include <QWidget>

class QScrollArea;

namespace bx::ui {

class TimeGridCanvas;
class TimeGridHeader;

// Day columns over an hour scale: day names, an all-day strip on top (multi-day spans included),
// timed items in the hours below with overlaps side by side, and a line at the current time.
// A click on an item asks to open it; a double click on an empty place asks to create one there.
// A movable item (TimeGridItem::movable) is dragged to another time or day, or its bottom edge to
// another end, in the grid's half-hour steps; Esc cancels the drag. The release asks the owner
// (itemMoveRequested) and leaves a ghost at the new place until endMove(). A right click on an item
// asks for its menu (itemMenuRequested).
// Keyboard: Tab enters the grid, arrows move between items (left/right across days, up/down in the
// day, the all-day strip on top), Enter or Space opens; each item is an accessible child.
// Shared: the calendar's day and week views; the booking board is the next user.
class TimeGrid final : public QWidget, public AccessibleItems {
    Q_OBJECT
public:
    explicit TimeGrid(QWidget *parent = nullptr);

    void setDays(const QVector<QDate> &days, const QTimeZone &zone = {});
    void setItems(const QVector<TimeGridItem> &items);
    void setNow(const QDateTime &now);
    void setTimeFormat(const QString &format);
    void setNames(const QLocale &names);
    void scrollToTime(const QTime &time);

    bool isDragging() const;
    bool isMovePending() const;
    // The item with its new start and end while it is dragged or its move is pending; empty key — none.
    TimeGridItem ghost() const;
    void cancelDrag();
    // The owner is done with the move it was asked for: the ghost goes (the item is where setItems puts it).
    void endMove();

    const timegrid::State &state() const { return m_state; }
    // Where an item is drawn, in this widget's coordinates; its first piece; empty when not shown.
    QRect itemRect(const QString &key) const;
    // A point of the hour grid at time of day on days()[day], in this widget's coordinates.
    QPoint pointAt(int day, const QTime &time) const;
    // A point of the all-day strip on days()[day] below every lane.
    QPoint allDayPointAt(int day) const;

    // The item the keyboard is on; empty — none.
    QString currentKey() const;
    // Items in keyboard order (each once), as indexes into state().items: the accessible children.
    QVector<int> accessibleItems() const;
    // «четверг, 26 ноября, 10:00 – 11:00, …»: the item's date, time and description, for screen readers.
    QString describe(int item) const;
    QRect itemRectOf(int item) const;

    // AccessibleItems: the items of accessibleItems(), each once.
    int accessibleCount() const override;
    QString accessibleName(int position) const override;
    QString accessibleDescription(int position) const override;
    QRect accessibleRect(int position) const override;
    int accessibleCurrent() const override;
    void accessibleActivate(int position) override;

signals:
    void itemActivated(const QString &key);
    // allDay: start.date() is the day; otherwise start is the clicked half hour.
    void createRequested(const QDateTime &start, bool allDay);
    // A movable item dropped at a new place: its new start and end.
    void itemMoveRequested(const QString &key, const QDateTime &start, const QDateTime &end);
    void itemMenuRequested(const QString &key, const QPoint &globalPos);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    void relayout();
    void applyScroll();
    void alignHeader();
    void setCurrent(int stop);
    void repaintParts();

    timegrid::State m_state;
    TimeGridHeader *m_header;
    QScrollArea *m_scroll;
    TimeGridCanvas *m_canvas;
    int m_scrollTarget = -1; // pixel row to bring to the top once the grid has its size
};

} // namespace bx::ui
