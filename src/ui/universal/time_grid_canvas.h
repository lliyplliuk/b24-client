#pragma once

#include "ui/universal/time_grid_state.h"

#include <QWidget>

namespace bx::ui {

// The hour part of a TimeGrid: hour scale, day columns, timed segments and the current-time line.
class TimeGridCanvas final : public QWidget {
    Q_OBJECT
public:
    TimeGridCanvas(const timegrid::State &state, QWidget *parent);

    QRectF segmentRect(const timegrid::TimedSegment &segment) const;
    QPoint pointAt(int day, const QTime &time) const;
    int segmentAt(const QPoint &point) const; // index into state.segments, -1 — none

signals:
    void itemActivated(int item);
    void createRequested(const QDateTime &start);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    bool event(QEvent *event) override;

private:
    QString timeCaption(const TimeGridItem &item) const;

    const timegrid::State &m_state;
    int m_pressed = -1;
};

} // namespace bx::ui
