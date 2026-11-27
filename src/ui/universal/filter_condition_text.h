#pragma once

#include "core/universal/filter_condition.h"
#include "ui/universal/field_cell_culture.h"

namespace bx::ui {

// The text of a filter chip: «Сумма: от 100 до 500», «Срок: сегодня», «Ответственный: я, Борис Орлов»,
// «Название содержит «вело»». Values are written like list cells (dates in the portal format,
// people by name); the signed-in user is «я».
QString filterConditionText(const FilterCondition &condition, const FieldDescriptor &field,
                            const FieldCellCulture &culture, const QString &currentUserId);

} // namespace bx::ui
