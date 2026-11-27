#pragma once

#include "ui/universal/field_editor.h"
#include "ui/universal/field_cell_culture.h"

#include <QDateTime>

namespace bx::ui {

class NullableDateTimeInput;

// Date and DateTime through the shared NullableDateTimeInput (the task deadline's editor) with
// «Не задано» to clear. DateTime is shown and typed in the user's zone (culture.zone; the system
// zone when it is invalid) and written back as a moment in that zone; a moment the user did not
// change comes back exactly as loaded, seconds and zone included.
class DateFieldEditor final : public FieldEditor {
public:
    DateFieldEditor(const FieldDescriptor &field, const FieldCellCulture &culture, QWidget *parent);

    NullableDateTimeInput *input() const { return m_input; }

protected:
    void load(const FieldValue &value) override;
    FieldValue current() const override;

private:
    bool withTime() const { return field().type == FieldType::DateTime; }
    QDateTime shown(const QDateTime &moment) const;
    QDateTime moment(const QDateTime &shown) const;

    QTimeZone m_zone;
    NullableDateTimeInput *m_input;
    QDateTime m_loadedShown;
    bool m_loadedEmpty = true;
};

} // namespace bx::ui
