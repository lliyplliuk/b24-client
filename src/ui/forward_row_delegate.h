#pragma once

#include <QStyledItemDelegate>

namespace bx::ui {

// The role of the type of the chat under its name ("Пользователь", "Групповой чат", "Чат задачи",
// "Проект", "Канал").
inline constexpr int ForwardRowTypeRole = Qt::UserRole + 41;
// The role of the mark of the row: the chat is a recipient of the forwarded message.
inline constexpr int ForwardRowMarkRole = Qt::UserRole + 42;
// The role of the id of the chat of the row.
inline constexpr int ForwardRowIdRole = Qt::UserRole + 43;

// The row of the list of the recipients: the round avatar of the chat on the left, its name and
// its type under it, the check box of the mark on the right.
class ForwardRowDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    static constexpr int AvatarSide = 40;
    static constexpr int RowHeight = 56;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};

} // namespace bx::ui
