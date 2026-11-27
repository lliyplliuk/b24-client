#pragma once

#include "ui/universal/time_grid_state.h"

#include <QWidget>

namespace bx::ui {

// The top part of a TimeGrid: day names and the all-day strip with its lanes.
class TimeGridHeader final : public QWidget {
    Q_OBJECT
public:
    TimeGridHeader(const timegrid::State &state, QWidget *parent);

    // Called when the spans change: the strip grows by a lane per row of spans.
    void updateHeight();
    QRectF spanRect(const timegrid::AllDaySpan &span) const;
    QPoint stripPointAt(int day) const; // below every lane
    int spanAt(const QPoint &point) const;

signals:
    void itemActivated(int item);
    void createRequested(const QDate &day);
    void menuRequested(int item, const QPoint &globalPos);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    double dayWidth() const;
    int lanes() const;

    const timegrid::State &m_state;
    int m_pressed = -1;
};

} // namespace bx::ui
