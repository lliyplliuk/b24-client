#pragma once

#include "core/calendar/calendar_busy.h"

#include <QDateTime>
#include <QTimeZone>
#include <QVector>
#include <QWidget>

#include <optional>

namespace bx::ui {

// The planner of the event form: one line per attendee and the chosen meeting room over the shown
// span (the event's day, or its working day), with the busy times as bands coloured by kind and the
// meeting's own interval drawn over all lines. The bands are busyBands of the span: what is painted is
// what bandsOf() returns. The lines and their busy times are also the accessible description.
class BusyPlanner final : public QWidget {
    Q_OBJECT
public:
    explicit BusyPlanner(QWidget *parent = nullptr);

    // The span the lines show; zone — the hours on the scale (invalid — local time).
    void setSpan(const QDateTime &from, const QDateTime &to, const QTimeZone &zone);
    void setRows(const QVector<BusyRow> &rows);
    // The meeting's interval drawn over the lines; invalid times — none.
    void setMeeting(const QDateTime &start, const QDateTime &end);

    const QVector<BusyRow> &rows() const { return m_rows; }
    QDateTime spanStart() const { return m_from; }
    QDateTime spanEnd() const { return m_to; }
    // The bands of line `row` as painted; empty for an unknown line.
    QVector<BusyBand> bandsOf(int row) const;
    // The meeting's band; nullopt — outside the span or not set.
    std::optional<BusyBand> meetingBand() const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int rowHeight() const;
    int nameWidth() const;
    void describe();

    QDateTime m_from;
    QDateTime m_to;
    QTimeZone m_zone;
    QVector<BusyRow> m_rows;
    QDateTime m_meetingStart;
    QDateTime m_meetingEnd;
};

} // namespace bx::ui
