#pragma once

#include "ui/universal/accessible_items.h"
#include "ui/universal/month_grid_layout.h"

#include <QDateTime>
#include <QLocale>
#include <QWidget>

namespace bx::ui {

// Weeks of a month, a cell per day: the day number, the bars of all-day items, the timed items as
// «время название» lines, and «ещё N» when the cell has no room for all (a click opens the day).
// Days outside the month are muted; today is marked. A click on an item asks to open it, on a day
// number to open the day; a double click on an empty place asks to create an all-day item there.
// Keyboard and screen readers as in TimeGrid: Tab enters, arrows move (up/down in the day, then to the
// week above or below; left/right across days), Enter or Space opens; items are accessible children.
// A movable item (TimeGridItem::movable) is dragged to another day, keeping its time of day; Esc
// cancels the drag; the release asks the owner (itemMoveRequested) and a ghost stays on the new day
// until endMove(). A right click on an item asks for its menu (itemMenuRequested).
// Shared with any other month of items; the calendar's month view is the first user.
class MonthGrid final : public QWidget, public AccessibleItems {
    Q_OBJECT
public:
    struct State {
        QVector<QDate> days;       // whole weeks
        QDate monthStart;          // the month shown; other days are muted
        QTimeZone zone;
        QVector<TimeGridItem> items;
        monthgrid::MonthLayout layout;
        QVector<monthgrid::MonthStop> stops;
        int rows = 0;              // item lines a cell has room for
        QDate today;
        QString timeFormat = QStringLiteral("HH:mm");
        QLocale names;
        int current = -1;          // keyboard stop
        bool focused = false;
    };

    explicit MonthGrid(QWidget *parent = nullptr);

    void setDays(const QVector<QDate> &days, const QDate &monthStart, const QTimeZone &zone = {});
    void setItems(const QVector<TimeGridItem> &items);
    void setNow(const QDateTime &now);
    void setTimeFormat(const QString &format);
    void setNames(const QLocale &names);

    const State &state() const { return m_state; }
    bool isMuted(const QDate &day) const;
    // How many items «ещё N» of the day stands for; 0 — all are drawn.
    int moreCount(const QDate &day) const;
    // Where the item's first piece is drawn, in this widget's coordinates; empty when not drawn.
    QRect itemRect(const QString &key) const;
    QRect moreRect(const QDate &day) const;
    QRect dayRect(const QDate &day) const;
    QString currentKey() const;

    bool isDragging() const { return m_drag.active; }
    bool isMovePending() const { return m_ghost.day >= 0; }
    // The day the dragged or pending item would land on; invalid — none.
    QDate ghostDay() const;
    void cancelDrag();
    void endMove();

    // AccessibleItems: every drawn item once, then each «ещё N», in keyboard order.
    int accessibleCount() const override;
    QString accessibleName(int position) const override;
    QString accessibleDescription(int position) const override;
    QRect accessibleRect(int position) const override;
    int accessibleCurrent() const override;
    void accessibleActivate(int position) override;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void itemActivated(const QString &key);
    void dayActivated(const QDate &day);
    void createRequested(const QDateTime &start, bool allDay);
    // A movable item dropped on another day: its start and end that many days later.
    void itemMoveRequested(const QString &key, const QDateTime &start, const QDateTime &end);
    void itemMenuRequested(const QString &key, const QPoint &globalPos);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    void relayout();
    void setCurrent(int stop);
    void activateStop(int stop);
    QRectF cellRect(int day) const;
    QRectF entryRect(const monthgrid::MonthEntry &entry) const;
    QRectF moreRectOf(int day) const;
    QRectF numberRect(int day) const;
    int weeks() const;
    // Stops shown to screen readers: index into stops for each accessible position.
    QVector<int> accessibleStops() const;
    int entryAt(const QPointF &point) const; // index into layout.entries, -1 — none
    int dayAt(const QPointF &point) const;   // index into days, -1 — none
    QRectF ghostRect(int day) const;

    struct Drag {
        int item = -1;       // index into items: pressed on its entry
        QString key;
        int day = -1;        // the day pressed on
        int target = -1;     // the day under the pointer
        bool active = false; // moved past the drag distance (movable items only)
        QPoint origin;
    };
    struct Ghost {
        int day = -1;        // the day the pending move lands on; -1 — none
        TimeGridItem item;
    };

    State m_state;
    Drag m_drag;
    Ghost m_ghost;
};

} // namespace bx::ui
