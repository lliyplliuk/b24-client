#pragma once

#include "core/universal/field_descriptor.h"
#include "core/universal/field_value.h"
#include "ui/requisite_avatar.h"
#include "ui/universal/field_cell_culture.h"

class QWidget;

namespace bx::ui {

// The full view of one field value in a record card. One-line texts come from FieldCellRenderer
// (the list's renderer), item by item, so a value reads the same in a list and a card; the card only
// lays the items out in full: every phone with its type, every client binding and file as a link,
// every person with an avatar, every part of a composite with its caption, and Text through the
// task description editor in view-only mode (BBCode). An empty value reads «не заполнено». Links
// are not opened here: the labels emit QLabel::linkActivated for the card to route.
QWidget *createCardValueView(const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture,
                             const RequisiteAvatarSource &avatars, QWidget *parent);

} // namespace bx::ui
