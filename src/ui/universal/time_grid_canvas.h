#pragma once

#include "ui/universal/time_grid_state.h"

#include <QWidget>

class QPainter;

namespace bx::ui {

// The hour part of a TimeGrid: hour scale, day columns, timed segments and the current-time line.
// A movable item is dragged with the mouse to another time or day, or its bottom edge to another end,
// in steps of the grid's half hours; the item stays and a hollow ghost shows the new place. Esc cancels
// the drag. After the release the ghost stays until endMove() (the owner's request is under way).
class TimeGridCanvas final : public QWidget {
    Q_OBJECT
public:
    TimeGridCanvas(const timegrid::State &state, QWidget *parent);

    QRectF segmentRect(const timegrid::TimedSegment &segment) const;
    QPoint pointAt(int day, const QTime &time) const;
    int segmentAt(const QPoint &point) const; // index into state.segments, -1 — none
    // Whether point is on the bottom edge of a movable item's last piece: dragging there changes the end.
    bool onResizeEdge(int segment, const QPoint &point) const;

    bool isDragging() const { return m_drag.active; }
    bool isMovePending() const { return m_ghost.shown; }
    // The ghost of the drag or of the pending move: the item with its new start and end; empty key — none.
    TimeGridItem ghost() const;
    void cancelDrag();
    void endMove();
    // The items changed (TimeGrid::setItems): a drag follows its item by key, or stops when it is gone.
    void itemsChanged();

signals:
    void itemActivated(int item);
    void createRequested(const QDateTime &start);
    void moveRequested(int item, const QDateTime &start, const QDateTime &end);
    void menuRequested(int item, const QPoint &globalPos);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    bool event(QEvent *event) override;

private:
    struct Drag {
        int item = -1;       // index into state.items; -1 — no press on a movable item
        QString key;
        bool resize = false; // the bottom edge: only the end moves
        bool active = false; // moved past the drag distance
        QPoint origin;
        QDateTime start;
        QDateTime end;
    };
    struct Ghost {
        bool shown = false;
        TimeGridItem item;
    };

    QString timeCaption(const TimeGridItem &item) const;
    int dayAt(double x) const;
    void updateDrag(const QPoint &point);
    void paintGhost(QPainter &painter, const TimeGridItem &item) const;

    const timegrid::State &m_state;
    int m_pressed = -1;
    Drag m_drag;
    Ghost m_ghost;
};

} // namespace bx::ui
