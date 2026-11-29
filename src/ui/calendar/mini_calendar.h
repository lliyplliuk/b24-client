#pragma once

#include <QCalendarWidget>
#include <QDate>
#include <QRect>
#include <QVector>

class QAbstractItemView;

namespace bx::ui {

// The sidebar's month mini-calendar. A day is a circle by its state, as «сегодня» is in the month
// grid: today is the solid accent, the selected day the tinted one (with a ring when it is today),
// the hovered day the icon-hover tint, a day of another month is muted. The cells have no frames and
// the view is transparent, so the sidebar's own background shows through.
class MiniCalendar final : public QCalendarWidget {
    Q_OBJECT
public:
    explicit MiniCalendar(QWidget *parent = nullptr);

    // The date marked as today; the sidebar's owner moves it with the clock.
    QDate today() const { return m_today; }
    void setToday(const QDate &date);

    // A day column may be as narrow as the sidebar makes it, not as wide as the font would ask for.
    QSize minimumSizeHint() const override;

protected:
    bool event(QEvent *event) override;
    void paintCell(QPainter *painter, const QRect &rect, QDate date) const override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void setHover(const QDate &date);
    void relaxColumns();
    void fitHeight();

    QDate m_today;
    QAbstractItemView *m_view = nullptr;
    mutable QDate m_hover;
    mutable QVector<std::pair<QRect, QDate>> m_cells; // as the last paint laid them out
};

} // namespace bx::ui
