#pragma once

#include "ui/universal/time_grid_item.h"

#include <QListWidget>
#include <QLocale>
#include <QPair>
#include <QTimeZone>

namespace bx::ui {

// Items by day: a heading for each day that has items, then the day's items by time (an item lasting
// several days is under each of its days). Keyboard: arrows move between items, Home and End go to
// the first and last, Enter opens. Going past the first or last item, or scrolling against an edge,
// asks for more (edgeReached); the owner loads it and calls setItems again with the wider span.
// Shared: the calendar's list view.
class AgendaList final : public QListWidget {
    Q_OBJECT
public:
    explicit AgendaList(QWidget *parent = nullptr);

    void setZone(const QTimeZone &zone);
    void setTimeFormat(const QString &format);
    void setNames(const QLocale &names);
    void setToday(const QDate &today);
    // Items shown on days [from, to). Keeps the row at the top where it was.
    void setItems(const QVector<TimeGridItem> &items, const QDate &from, const QDate &to);

    // Days with a heading, in order.
    QVector<QDate> days() const;
    // (day, key) of each item row, in order.
    QVector<QPair<QDate, QString>> entries() const;
    int rowOf(const QDate &day, const QString &key) const;
    // The day of the row at the top of the viewport; invalid when empty.
    QDate topDay() const;
    // Puts the heading of the first day on or after day at the top.
    void scrollToDay(const QDate &day);

signals:
    void itemActivated(const QString &key);
    void edgeReached(bool past);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    bool viewportEvent(QEvent *event) override;

private:
    int itemRow(int from, int step) const; // the nearest item row from `from` (exclusive) going step
    QString heading(const QDate &day) const;

    QTimeZone m_zone;
    QString m_timeFormat = QStringLiteral("HH:mm");
    QLocale m_names;
    QDate m_today;
};

} // namespace bx::ui
