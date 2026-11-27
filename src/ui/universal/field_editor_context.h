#pragma once

#include "ui/requisite_avatar.h"
#include "ui/universal/field_cell_culture.h"

namespace bx {
class EntitySearch;
}

namespace bx::ui {

// What editors need besides the field: the user's zone and language (dates and times are edited in
// the user's zone), avatars for people, and the entity search for people and links. search is not
// owned and must outlive the editors; without one, people and links can only be removed.
struct FieldEditorContext {
    FieldCellCulture culture{};
    RequisiteAvatarSource avatars{};
    EntitySearch *search = nullptr;
};

} // namespace bx::ui
