#pragma once

#include "core/universal/field_descriptor.h"
#include "core/universal/field_value.h"
#include "ui/universal/field_cell.h"
#include "ui/universal/field_cell_culture.h"

namespace bx::ui {

// Turns a field value into what a list cell shows. One table of renderers indexed by FieldType;
// every type has one, an unknown (Opaque) one included. Shared: RecordListModel, and later cards and
// kanban cards that show a value in one line.
class FieldCellRenderer {
public:
    static FieldCell render(const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture);
    // The one-line text only; Composite summaries are built from their parts with it.
    static QString text(const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture);
};

} // namespace bx::ui
