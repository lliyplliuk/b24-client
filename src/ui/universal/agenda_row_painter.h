#pragma once

#include <QStyledItemDelegate>

namespace bx::ui {

// Rows of an AgendaList: a day heading (today marked), or an item: colour dot (hollow when
// tentative), its time on that day, the title and the detail.
class AgendaRowPainter final : public QStyledItemDelegate {
public:
    enum DataRole {
        DayRole = Qt::UserRole + 1, // QDate of the row
        KeyRole,                    // the item's key; empty for a heading
        TimeRole,                   // «10:00 – 11:00», «весь день»
        DetailRole,
        ColorRole,
        TentativeRole,
        TodayRole,                  // a heading of today
    };

    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};

} // namespace bx::ui
