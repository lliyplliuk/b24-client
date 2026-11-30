#pragma once

#include "ui/requisite_avatar.h"

#include <QStyledItemDelegate>

#include <utility>

namespace bx::ui {

// The one delegate of record lists: paints the FieldCell a model gives in FieldCellRole
// (FieldCellRenderer made it by field type): an avatar, a colour mark, then the text. Types differ
// only in the cell, not in the delegate.
class FieldCellPainter final : public QStyledItemDelegate {
    Q_OBJECT
public:
    explicit FieldCellPainter(QObject *parent = nullptr);

    // Photos of people by avatar url; nullptr or a null pixmap draws the initials.
    void setAvatarSource(RequisiteAvatarSource source) { m_avatars = std::move(source); }

    // The height of a row in `font`: one line, or the text with a caption under it (FieldCell::caption).
    static int rowHeight(const QFont &font, bool caption);
    // The caption's font: the secondary step of the type ladder.
    static QFont captionFont(const QFont &font);

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;

private:
    RequisiteAvatarSource m_avatars;
};

} // namespace bx::ui
