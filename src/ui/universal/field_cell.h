#pragma once

#include "ui/glyphs.h"

#include <QColor>
#include <QMetaType>
#include <QString>
#include <QUrl>
#include <QVariant>

#include <optional>

namespace bx::ui {

// What one list cell shows, as FieldCellRenderer made it from a field value: the text, the name a
// screen reader reads, and the optional marks FieldCellPainter draws before the text.
struct FieldCell {
    QString text;           // "Анна Смирнова, ещё 2"; empty when the value is empty
    QString accessibleName; // "Ответственный: Анна Смирнова, ещё 2"; "Ответственный: пусто"
    QColor color{};         // list and status option colour; invalid: no mark
    bool avatar = false;    // a person: the avatar of avatarName comes before the text
    QString avatarName{};
    QUrl avatarUrl{};
    bool numeric = false;   // numbers and money align right
    bool flag = false;      // one yes/no value: drawn as a mark («Да») or nothing («Нет»), text stays for readers
    bool check = false;     // the flag is «Да»
    // Added by a section, not by the renderer (RecordListView::setCellDecorator): a quieter second line
    // under the text, and a small mark on the avatar's corner in its colour.
    QString caption{};
    std::optional<Glyph> badge{};
    QColor badgeColor{};
};

// Model role that carries a FieldCell (QVariant) to FieldCellPainter.
inline constexpr int FieldCellRole = Qt::UserRole + 40;

} // namespace bx::ui

Q_DECLARE_METATYPE(bx::ui::FieldCell)
